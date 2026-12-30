// Save states: the whole machine in one file. Every part writes its own state through StateIO
// (state.h) in a fixed order with a named marker before each; the result is zstd-compressed behind
// a header that names the game, the DOL and the recompiled module, since a state only makes sense
// with the very code it was taken from.
//
// The files are where and as the Dolphin build kept its states (menu.cpp: StateSaves/state-skies-
// slotN.sav, recovery-skies-*.sav), so the launchers list, Continue from, move and back them up as
// before; the header starts as Dolphin's does (the game ID first) and tells the two apart. A Dolphin
// build's state loads too: dolphin_state.cpp converts it.
//
// States are taken and put back by the run loop between two dispatches (cpu.cpp), once the next
// frame's display copy is done (hw_gpu.cpp calls StateFrameEnd): the picture is presented and the
// next frame not started, so after a load Aurora only needs the GP registers again
// (DffReloadAurora). A load that fails partway puts back the state from just before it.
//
// Debug / tests: SKIES_SAVE_AT=SECONDS:PATH saves a state at the first frame end after that guest
// time, SKIES_LOAD_AT=SECONDS:PATH loads one there (as the menu does); --load-state PATH starts
// from one (at the first frame end: Aurora's EFB then is a frame's, as at any later load).
// SPDX-License-Identifier: GPL-3.0-or-later
#include "dolphin_state.h"
#include "host.h"
#include "state.h"
#include "worker_cores.h"

#include <zstd.h>

#include <algorithm>
#include <chrono>
#include <future>
#include <stdexcept>
#include <condition_variable>
#include <deque>
#include <memory>
#include <mutex>
#include <span>
#include <thread>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <exception>
#include <filesystem>
#include <fstream>
#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#elif defined(__APPLE__)
#include <sys/sysctl.h>
#else
#include <unistd.h>
#endif

namespace host
{
double g_run_start_seconds = 0.0;

bool g_state_request = false;

namespace
{
namespace fs = std::filesystem;

constexpr u32 MAGIC = 0x54534B53;  // "SKST"
constexpr u32 VERSION = 2;
// Dolphin's version cookie (StateFile.h COOKIE_BASE + STATE_VERSION) of the states the Dolphin build
// writes
constexpr u32 DOLPHIN_COOKIE = 0xBAADBABE + 191;
// Dolphin's state time: seconds since 2000-01-01 (Common::Timer DOUBLE_TIME_OFFSET)
constexpr double DOLPHIN_TIME_OFFSET = 946684800.0;
constexpr u64 MAX_RAW_SIZE = 512ull << 20;
// A request waits for a display copy this long at most (a game that stops drawing, a load screen)
constexpr u64 FRAME_WAIT = CPU_HZ / 2;

struct Header
{
  // As a Dolphin state starts (StateFile.h StateHeaderLegacy, then the version cookie): the game ID,
  // which the launcher reads to move a version's states into its folder (MoveDiscStates), and a
  // cookie an older Dolphin build reads as a version it doesn't know, so it refuses the file cleanly
  char game_id[6];
  u8 reserved1[2];
  u32 lzo_size;  // 0
  u8 reserved2[4];
  double dolphin_time;  // when it was saved, as Dolphin counts
  u32 magic;
  u32 version_string_length;  // 0
  u32 version;
  u32 reserved3;
  u64 dol_hash;     // FNV-1a 64 of the DOL booted
  u64 module_hash;  // ModuleFingerprint
  double guest_seconds;
  s64 saved_at;  // time(), for the record
  u64 raw_size;  // the state before compression
};
static_assert(sizeof(Header) == 80);

enum class Kind
{
  None,
  Save,
  Load,
};
struct Request
{
  Kind kind = Kind::None;
  std::string path, message;
  u64 since = 0;
  bool fatal = false;  // --load-state: no game to go back to
};
Request s_request;
bool s_frame_ended = false;
std::string s_user_dir, s_state_dir;

// SKIES_SAVE_AT, SKIES_LOAD_AT
struct TestAt
{
  u64 cycles = 0;
  std::string path;
  bool done = false;
};
TestAt s_save_at, s_load_at;

TestAt ParseTestAt(const char* name)
{
  TestAt at;
  if (const char* value = std::getenv(name))
  {
    char* end = nullptr;
    const double seconds = std::strtod(value, &end);
    if (end && *end == ':' && end[1])
    {
      at.cycles = static_cast<u64>(seconds * CPU_HZ);
      at.path = end + 1;
    }
    else
      Log("[state] %s=SECONDS:PATH, not '%s'\n", name, value);
  }
  return at;
}

u64 Fnv(const u8* data, size_t size)
{
  u64 hash = 0xCBF29CE484222325ull;
  for (size_t i = 0; i < size; ++i)
    hash = (hash ^ data[i]) * 0x100000001B3ull;
  return hash;
}

u64 DolHash()
{
  static const u64 hash = Fnv(DiscDol().data(), DiscDol().size());
  return hash;
}

void DoAll(StateIO& p)
{
  p.Marker("scheduler");
  SchedDoState(p);
  p.Marker("cpu");
  CpuDoState(p);
  p.Marker("ram");
  p.DoMemory(g_ram, RAM_SIZE);
  p.Marker("pi");
  PiDoState(p);
  p.Marker("vi");
  ViDoState(p);
  p.Marker("gpu");
  GpuDoState(p);
  p.Marker("gp registers");
  DffDoState(p);
  p.Marker("dsp");
  DspDoState(p);
  p.Marker("di");
  DiDoState(p);
  p.Marker("si");
  SiDoState(p);
  p.Marker("exi");
  ExiDoState(p);
  p.Marker("ai");
  AiDoState(p);
  p.Marker("video");
  VideoDoState(p);
  p.Marker("end");
}

bool WriteAtomic(const fs::path& path, std::span<const u8> bytes, std::string* error)
{
  std::error_code ec;
  fs::create_directories(path.parent_path(), ec);
  const fs::path temp = path.string() + ".tmp";
  bool wrote = false;
  {
    std::ofstream file(temp, std::ios::binary | std::ios::trunc);
    file.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    file.close();  // writes the rest: a full disk shows here
    wrote = static_cast<bool>(file);
  }
  if (!wrote)
  {
    fs::remove(temp, ec);
    Log("[state] couldn't write %s\n", temp.string().c_str());
    error->clear();  // the disk: TakeWriteResults has the words
    return false;
  }
  fs::rename(temp, path, ec);
  if (ec)
  {
    Log("[state] couldn't replace %s: %s\n", path.string().c_str(), ec.message().c_str());
    error->clear();
    fs::remove(temp, ec);
    return false;
  }
  return true;
}

// Compression and the file write run on a background thread: the game thread only serializes (its
// copy of the machine), so a save no longer holds the game for the whole 130-330 ms. Jobs are written
// in order; a load or the end of the run waits for them; results come back to the game thread
// (StateFrameEnd) for the menu's message.
struct WriteJob
{
  std::string path;
  Header header;
  std::vector<u8> raw;
  std::string message;
  double serialize_ms = 0;
  u64 frame = 0;
};
struct WriteResult
{
  bool ok = false;
  std::string error;  // empty with !ok: the disk
  std::string message;
  std::string path;
};
std::mutex s_write_lock;
std::condition_variable s_write_cv;
std::deque<WriteJob> s_write_jobs;
std::vector<WriteResult> s_write_results;
bool s_write_busy = false;
bool s_write_quit = false;
std::thread s_writer;  // joined at the end of the run (a detached one waiting on the condition variable
                       // hung the exit when the statics were destroyed)

// One budget for state payloads, independent of GPU and codec internals.
// Serialize one save at a time. A load waits on the worker for any previous
// write and consumes its cache. The game thread starts no save until the
// prepared state is committed or discarded.
constexpr size_t MIB = 1u << 20;
constexpr size_t ROLLBACK_BYTES = 64 * MIB;

// The computer's memory in bytes, 0 if it isn't known
u64 PhysicalMemory()
{
#if defined(_WIN32)
  MEMORYSTATUSEX status{};
  status.dwLength = sizeof status;
  return GlobalMemoryStatusEx(&status) ? status.ullTotalPhys : 0;
#elif defined(__APPLE__)
  u64 bytes = 0;
  size_t size = sizeof bytes;
  return sysctlbyname("hw.memsize", &bytes, &size, nullptr, 0) == 0 ? bytes : 0;
#else
  const long pages = sysconf(_SC_PHYS_PAGES), page = sysconf(_SC_PAGESIZE);
  return pages > 0 && page > 0 ? static_cast<u64>(pages) * static_cast<u64>(page) : 0;
#endif
}

// An eighth of the memory, 256 MiB to 1 GiB: a state holds the EFB copies at the internal resolution, 57 MB without them
// and 142 MB in the pyramid at 6x. With 256 MiB everywhere (v0.95) such a save was refused, and so were older big states.
size_t StateBudget()
{
  static const size_t budget = [] {
    if (const char* value = std::getenv("SKIES_STATE_BUDGET_MIB"))
    {
      char* end = nullptr;
      const long n = std::strtol(value, &end, 10);
      if (end && !*end && n >= 160 && n <= 1024)
        return static_cast<size_t>(n) * MIB;
    }
    return static_cast<size_t>(std::clamp<u64>(PhysicalMemory() / 8, 256 * MIB, 1024 * MIB));
  }();
  return budget;
}

struct RecentState
{
  std::vector<u8> packed, raw;
};
RecentState s_recent;

void WriteJobNow(WriteJob& job)
{
  const auto start = std::chrono::steady_clock::now();
  WriteResult result{false, {}, job.message, job.path};
  const size_t bound = ZSTD_compressBound(job.raw.size());
  // The bound is close to the uncompressed size. Zeroing all of it before
  // compression can evict the live guest and the recent save. Only publish
  // the header and the bytes actually produced by a successful compressor.
  const size_t capacity = sizeof(Header) + bound;
  auto storage = std::make_unique_for_overwrite<u8[]>(capacity);
  std::span<u8> out(storage.get(), capacity);
  std::memcpy(out.data(), &job.header, sizeof(Header));
  const size_t packed = ZSTD_compress(out.data() + sizeof(Header), bound, job.raw.data(), job.raw.size(), 1);
  if (ZSTD_isError(packed))
    result.error = std::string("compression failed: ") + ZSTD_getErrorName(packed);
  else
  {
    out = out.first(sizeof(Header) + packed);
    result.ok = WriteAtomic(job.path, out, &result.error);
  }
  if (result.ok)
  {
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
    Log("[state] saved %s at %.3f s guest, frame %llu (%.1f MB, %.1f MB packed; %.0f ms on the game thread, "
        "%.0f ms packing and writing)\n",
        job.path.c_str(), job.header.guest_seconds, static_cast<unsigned long long>(job.frame),
        job.raw.size() / 1048576.0, out.size() / 1048576.0, job.serialize_ms, ms);
  }
  RecentState recent;
  const char* cache = std::getenv("SKIES_RECENT_STATE");
  const size_t limit = std::min(96 * MIB, StateBudget() / 2);
  if (result.ok && cache && std::strcmp(cache, "1") == 0 &&
      job.raw.capacity() + out.size() <= limit &&
      job.raw.capacity() + capacity + out.size() <= StateBudget())
  {
    try
    {
      recent.packed.assign(out.begin(), out.end());
      recent.raw = std::move(job.raw);
    }
    catch (const std::bad_alloc&)
    {
      // The file is already safely on disk. Caching it is optional.
    }
  }
  std::lock_guard lk(s_write_lock);
  s_recent = std::move(recent);
  s_write_results.push_back(std::move(result));
}

void WriterThread()
{
  std::unique_lock lk(s_write_lock);
  for (;;)
  {
    s_write_cv.wait(lk, [] { return !s_write_jobs.empty() || s_write_quit; });
    if (s_write_jobs.empty())
      return;
    WriteJob job = std::move(s_write_jobs.front());
    s_write_jobs.pop_front();
    s_write_busy = true;
    lk.unlock();
    try
    {
      WriteJobNow(job);
    }
    catch (const std::exception& e)
    {
      std::lock_guard guard(s_write_lock);
      s_write_results.push_back({false, e.what(), job.message, job.path});
    }
    lk.lock();
    s_write_busy = false;
    s_write_cv.notify_all();
  }
}

// Until every queued save is on disk (before a load, which may read one, and at the end of the run)
void WaitForWrites()
{
  std::unique_lock lk(s_write_lock);
  s_write_cv.wait(lk, [] { return s_write_jobs.empty() && !s_write_busy; });
}

// Serializes now and queues the rest; false (and the error) only for what fails here.
bool Save(const std::string& path, const std::string& message)
{
  const auto start = std::chrono::steady_clock::now();
  WaitForWrites();
  {
    std::lock_guard lk(s_write_lock);
    s_recent = {};
  }
  WriteJob job;
  job.path = path;
  job.message = message;
  job.raw.reserve(72u << 20);
  StateIO p(&job.raw, false, StateBudget() / 2);
  DoAll(p);
  if (sizeof(Header) + ZSTD_compressBound(job.raw.size()) > StateBudget() - job.raw.capacity())
    throw std::runtime_error("it is too big for the memory; a lower Resolution makes it smaller");

  Header& header = job.header;
  header = {};
  std::memcpy(header.game_id, DiscHeader(), 6);
  header.saved_at = static_cast<s64>(std::time(nullptr));
  header.dolphin_time = static_cast<double>(header.saved_at) - DOLPHIN_TIME_OFFSET;
  header.magic = MAGIC;
  header.version = VERSION;
  header.dol_hash = DolHash();
  header.module_hash = ModuleFingerprint();
  header.guest_seconds = static_cast<double>(g_cycles) / CPU_HZ;
  header.raw_size = job.raw.size();
  job.frame = GpuFrameCount();
  job.serialize_ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();

  std::lock_guard lk(s_write_lock);
  if (!s_writer.joinable())
    s_writer = std::thread([] {
      skies::worker_cores::LeaveGameCores();
      WriterThread();
    });
  s_write_jobs.push_back(std::move(job));
  s_write_cv.notify_all();
  return true;
}

bool s_exit_failed = false;  // a state of the player's that never reached the disk, its message shown to nobody

// The finished saves' messages, on the game thread (the menu's list is its own); false when one of the player's failed
bool TakeWriteResults()
{
  bool all = true;
  std::vector<WriteResult> results;
  {
    std::lock_guard lk(s_write_lock);
    results.swap(s_write_results);
  }
  for (const WriteResult& r : results)
  {
    const bool automatic = MenuAutoSaveWritten(r.path, r.ok);
    if (!r.ok)
    {
      all = all && automatic;
      MenuMessage(std::string(automatic ? "Auto-save failed" : "Couldn't save the state") +
                      (r.error.empty() ? ". Is the disk full?" : ": " + r.error), 5000);
    }
    else if (!r.message.empty())
      MenuMessage(r.message, 2500);
  }
  return all;
}

// After 9,000 pictures without input (five minutes) the game darkens its picture, to spare the screen. A state made
// then brings the darkness along, and who continues takes it for a fault. With the count at 0 the game itself lightens
// the picture again, over 11 pictures, as after a button. The count stands at 9,000 only once the picture is dark or
// getting dark, so every other state stays as it was saved. SKIES_STATE_LIGHTEN=0 leaves it dark.
void LightenIdlePicture()
{
  constexpr u32 IDLE_LIMIT = 9000;
  const u8 region = DiscHeader()[3];
  const u32 idle_count = region == 'P' ? 0x8034AC0C : region == 'J' ? 0x80346F74 : 0x803474F4;
  if (Read32(idle_count) != IDLE_LIMIT)
    return;
  const char* option = std::getenv("SKIES_STATE_LIGHTEN");
  if (option && std::strcmp(option, "0") == 0)
    return;
  Write32(idle_count, 0);
  Log("[state] saved after five minutes without input: the dark picture lightens\n");
}

// After a load: Aurora gets the EFB copies and the GP registers, the Dreamcast music its song, the
// wall-clock pacing starts over
void Loaded(const std::string& path, double guest_seconds, std::chrono::steady_clock::time_point start,
            const char* what)
{
  static bool s_first = true;
  const bool recover = !s_first && !*what && Throttled();
  if (s_first)
    g_run_start_seconds = guest_seconds;
  s_first = false;
  CardStateLoaded();
  AudioResetPacket();
  CpuRestoreBootDol();
  LightenIdlePicture();
  RestoreGraphicsAndDisc(recover);
#ifdef SKIES_STANDALONE_AURORA
  DreamcastStateLoaded();
#endif
  TwinForget();
  ShotForget();
  DffReloadAurora();
  ThrottleRestart();
  if (recover)
  {
    const char* option = std::getenv("SKIES_RESTORE_LEAD");
    if (option && std::string_view(option) == "1")
      ThrottleRestoreLead(start);
  }
  const double ms =
      std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
  Log("[state] loaded %s%s: %.3f s guest, frame %llu (%.0f ms)\n", what, path.c_str(), guest_seconds,
      static_cast<unsigned long long>(GpuFrameCount()), ms);
}

// A single worker owns all load buffers. It never touches guest RAM, the scheduler,
// the GPU or the menu. A later request supersedes this one without waiting in Queue().
struct Prepared
{
  Header header{};
  std::vector<u8> raw, backup;
  dsr::StateWalk walk;  // borrows raw's allocation, which survives moves
  fs::file_time_type modified{};
  std::uintmax_t size = 0;
  bool hit = false;
  double prepare_ms = 0;
};
std::future<Prepared> s_read;
bool s_superseded = false;

bool Unchanged(const std::string& path, const Prepared& state)
{
  return fs::file_size(path) == state.size && fs::last_write_time(path) == state.modified;
}

Prepared Prepare(const std::string& path, const std::string& game_id)
{
  const auto start = std::chrono::steady_clock::now();
  WaitForWrites();
  // No new save can start while s_read is outstanding. Consume the optional
  // cache on any attempt, releasing it before allocating a different raw state.
  RecentState recent;
  {
    std::lock_guard lk(s_write_lock);
    recent = std::move(s_recent);
  }
  Prepared result;
  result.modified = fs::last_write_time(path);
  result.size = fs::file_size(path);
  if (result.size < sizeof(Header))
    throw std::runtime_error("not a save state");
  const size_t budget = StateBudget();
  if (result.size > budget)
    throw std::runtime_error("file exceeds the state memory budget");
  if (recent.raw.capacity() + recent.packed.capacity() > budget - result.size)
    recent = {};
  std::vector<u8> bytes(static_cast<size_t>(result.size));
  {
    std::ifstream file(path, std::ios::binary);
    if (!file.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(bytes.size())) ||
        file.peek() != std::ifstream::traits_type::eof() || !Unchanged(path, result))
      throw std::runtime_error("couldn't read a consistent save file");
  }
  Header& h = result.header;
  std::memcpy(&h, bytes.data(), sizeof(h));
  if (h.magic != MAGIC && h.magic != DOLPHIN_COOKIE)
    throw std::runtime_error("not a save state");
  if (std::memcmp(h.game_id, game_id.data(), 6) != 0)
    throw std::runtime_error("a save state of another game (" + std::string(h.game_id, 6) + ")");
  if (h.magic == DOLPHIN_COOKIE)
  {
    recent = {};
    dsr::SavInfo info;
    result.raw = dsr::unpack_sav_data(bytes, &info, budget - bytes.capacity());
    if (info.state_version != 191)
      throw std::runtime_error("a Dolphin state of another version");
  }
  else
  {
    if (h.version != VERSION)
      throw std::runtime_error("a save state of another version (" + std::to_string(h.version) + ")");
    if (!h.raw_size || h.raw_size > MAX_RAW_SIZE)
      throw std::runtime_error("a damaged save state");
    result.hit = recent.raw.size() == h.raw_size && recent.packed == bytes;
    if (result.hit)
      result.raw = std::move(recent.raw);
    recent = {};
    if (!result.hit)
    {
      if (h.raw_size > budget - bytes.capacity())
        throw std::runtime_error("decoded state exceeds the state memory budget");
      result.raw.resize(static_cast<size_t>(h.raw_size));
      const size_t n = ZSTD_decompress(result.raw.data(), result.raw.size(),
                                       bytes.data() + sizeof(Header), bytes.size() - sizeof(Header));
      if (ZSTD_isError(n) || n != result.raw.size())
        throw std::runtime_error("a damaged save state");
    }
  }
  std::vector<u8>().swap(bytes);
  if (result.raw.capacity() > budget - ROLLBACK_BYTES)
    throw std::runtime_error("no room for rollback in the state memory budget");
  if (h.magic == DOLPHIN_COOKIE)
  {
    result.walk = dsr::walk_state(result.raw.data(), result.raw.size());
    if (!result.walk.ended_exactly || result.walk.is_wii || result.walk.u64("mem1_size") != RAM_SIZE)
      throw std::runtime_error("incompatible Dolphin GameCube state");
  }
  // Keep the existing cap. Native rollback omits the three bulk regions,
  // so fault in only the space typical register and device data need.
  result.backup.reserve(ROLLBACK_BYTES);
  result.backup.resize(h.magic == DOLPHIN_COOKIE ? ROLLBACK_BYTES : 2 * MIB);
  result.backup.clear();
  result.prepare_ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
  return result;
}

bool Commit(const std::string& path, Prepared& state, std::string* error)
{
  const auto start = std::chrono::steady_clock::now();
  const auto& h = state.header;
  const bool dolphin = h.magic == DOLPHIN_COOKIE;
  if (!dolphin && (h.dol_hash != DolHash() || h.module_hash != ModuleFingerprint()))
    Log("[state] %s was saved with another game patch or module build\n", path.c_str());
  VideoSync([] {});
  CardBeforeStateLoad();
  StateIO w(&state.backup, false, ROLLBACK_BYTES);
  if (!dolphin)
    w.memory_mode = StateIO::MemoryMode::Omit;
  w.with_gpu = false;
  DoAll(w);
  if (!Unchanged(path, state))
    throw std::runtime_error("the save changed while loading");
  double seconds = h.guest_seconds;
  bool ok = false;
  if (dolphin)
    ok = DolphinStateApply(state.walk, &seconds, error);
  else
  {
    StateIO r(&state.raw, true);
    r.memory_mode = StateIO::MemoryMode::Exchange;
    try
    {
      DoAll(r);
    }
    catch (const std::exception& e)
    {
      r.Fail(std::string("a damaged save state (") + e.what() + ")");
    }
    ok = r.Ok();
    if (!ok)
    {
      // Restore memory before device deserialization observes guest RAM.
      r.UndoMemory();
      *error = r.Error();
    }
  }
  if (!ok)
  {
    StateIO b(&state.backup, true);
    if (!dolphin)
      b.memory_mode = StateIO::MemoryMode::Omit;
    DoAll(b);
    if (!b.Ok())
      Fatal("state rollback failed: %s\n", b.Error().c_str());
    return false;
  }
  Loaded(path, seconds, start, dolphin ? "the Dolphin build's state " : "");
  Log("[state] prepared %.1f ms, cache %s, commit buffers %zu KiB, budget %zu MiB\n",
      state.prepare_ms, state.hit ? "hit" : "miss",
      (state.raw.capacity() + state.backup.capacity()) >> 10, StateBudget() >> 20);
  return true;
}

void Queue(Kind kind, const std::string& path, const std::string& message)
{
  s_superseded = s_read.valid();
  s_request = {kind, path, message, g_cycles};
  s_frame_ended = false;
  g_state_request = true;
}
}  // namespace

void StateSetUserDir(const std::string& user_dir, const std::string& state_dir)
{
  s_user_dir = user_dir;
  s_state_dir = state_dir;
  s_save_at = ParseTestAt("SKIES_SAVE_AT");
  s_load_at = ParseTestAt("SKIES_LOAD_AT");
}

std::string StateDirectory()
{
  if (s_user_dir.empty())
    return {};
  return s_state_dir.empty() ? (fs::path(s_user_dir) / "StateSaves").string() : s_state_dir;
}

void StateRequestSave(const std::string& path, const std::string& message)
{
  Queue(Kind::Save, path, message);
}

void StateRequestLoad(const std::string& path, const std::string& message)
{
  Queue(Kind::Load, path, message);
}

void StateLoadAtStart(const std::string& path)
{
  Queue(Kind::Load, path, "");
  s_request.fatal = true;
}

void StateFrameEnd()
{
  TakeWriteResults();
  if (g_state_request)
    s_frame_ended = true;
  for (TestAt* at : {&s_save_at, &s_load_at})
  {
    if (at->path.empty() || at->done || g_cycles < at->cycles || g_state_request)
      continue;
    at->done = true;
    Queue(at == &s_save_at ? Kind::Save : Kind::Load, at->path, "");
    s_frame_ended = true;
  }
}

// Game thread only. No additional safe point or request delay.
bool RestorePreparing()
{
  return s_read.valid() && !s_superseded && !s_request.fatal && s_request.kind == Kind::Load;
}
void StateRun()
{
  // Only poll on a safe frame boundary (or the existing no-display timeout).
  if (!s_frame_ended && g_cycles - s_request.since < FRAME_WAIT)
    return;
  s_frame_ended = false;
  s_request.since = g_cycles;
  std::string error;
  bool ok = false;
  try
  {
    if (s_superseded)
    {
      if (s_read.wait_for(std::chrono::seconds(0)) != std::future_status::ready)
        return;
      s_read = {};  // discard the old result, including any worker exception
      s_superseded = false;
    }
    if (s_request.kind == Kind::Save)
      ok = Save(s_request.path, s_request.message);
    else
    {
      if (!s_read.valid())
      {
        const std::string game_id(reinterpret_cast<const char*>(DiscHeader()), 6);
        s_read = std::async(std::launch::async, [path = s_request.path, game_id] {
          skies::worker_cores::LeaveGameCores();
          return Prepare(path, game_id);
        });
      }
      // Boot must not run past the first frame. In play, continue producing
      // audio and drawing frames until a complete snapshot is available.
      if (!s_request.fatal && s_read.wait_for(std::chrono::seconds(0)) != std::future_status::ready)
        return;
      Prepared state = s_read.get();
      ok = Commit(s_request.path, state, &error);
    }
  }
  catch (const std::exception& e)
  {
    error = e.what();
  }
  const Request request = std::move(s_request);
  s_request = {};
  g_state_request = false;
  if (!ok)
  {
    if (request.fatal)
      Fatal("can't load %s: %s\n", request.path.c_str(), error.c_str());
    Log("[state] %s failed: %s\n", request.kind == Kind::Load ? "load" : "save", error.c_str());
    MenuMessage((request.kind == Kind::Load ? "Couldn't load the state: " : "Couldn't save the state: ") +
                    error, 5000);
  }
  else if (request.kind == Kind::Load && !request.message.empty())
    MenuMessage(request.message, 2500);
}

void StateFinishWrites()
{
  {
    std::lock_guard lk(s_write_lock);
    s_write_quit = true;
    s_write_cv.notify_all();
  }
  if (s_writer.joinable())
    s_writer.join();  // after the queued saves (the thread drains them first)
  if (s_read.valid())
  {
    s_read.wait();
    s_read = {};
  }
  s_recent = {};
  s_exit_failed = !TakeWriteResults();
}

bool StateExitFailed()
{
  return s_exit_failed;
}
}  // namespace host
