// The disc, served from an extracted game folder (sys/ + files/, Dolphin's "Extract Entire Disc"
// layout). The disc's own FST (sys/fst.bin) keeps the original file offsets, and the game reads
// files at those offsets, so a read is mapped back to the file that held those bytes. A file can be
// served from another of the same size (dreamcast.cpp: a Dreamcast stream, the European disc's 60 Hz
// copy, an uncensored model), as the Dolphin build's DirectoryBlob does.
// SPDX-License-Identifier: GPL-3.0-or-later
#include "host.h"
#include "worker_cores.h"

#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <filesystem>
#include <fstream>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <thread>
#include <unordered_map>
#include <vector>
#if defined(__linux__)
#include <sys/resource.h>
#endif
#if defined(__linux__) && !defined(__ANDROID__)
#include <fcntl.h>
#include <future>
#include <unistd.h>
#endif
#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <chrono>
#include <thread>
#endif

namespace host
{
namespace
{
struct Extent
{
  u64 offset;
  u64 size;
  std::string path;
  std::vector<u8> data;  // system files are kept in memory
  u64 on_disk = 0;       // how long the file was at the start: a changed one may be shorter than the disc's table says
};
std::vector<Extent> s_extents;  // sorted by offset
std::vector<u8> s_boot;
std::vector<u8> s_dol;  // sys/main.dol, whole: a patched DOL can outgrow its slot on the disc

struct OpenFile
{
  std::string path;
  std::ifstream stream;
};
OpenFile s_open[8];
u32 s_open_next = 0;

std::vector<u8> ReadAll(const std::filesystem::path& path)
{
  std::ifstream f(path, std::ios::binary);
  return std::vector<u8>((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
}

void AddSystemFile(u64 offset, std::vector<u8> data, const char* name)
{
  Extent e;
  e.offset = offset;
  e.size = data.size();
  e.path = name;
  e.data = std::move(data);
  s_extents.push_back(std::move(e));
}

std::ifstream* Stream(const std::string& path, DiscReadStats* stats)
{
  for (OpenFile& f : s_open)
  {
    if (f.path == path)
    {
      if (stats)
        ++stats->hits;
      return &f.stream;
    }
  }
  if (stats)
    ++stats->opens;
  OpenFile& f = s_open[s_open_next++ % std::size(s_open)];
  // A new stream, not close() and open() on the old one: libc++ (macOS, Android) reads a reopened one without a proper buffer,
  // 512 KB took 5 to 30 ms on a Snapdragon 865 in place of 0.2 to 1.
  f.stream = std::ifstream(path, std::ios::binary);
  f.path = f.stream ? path : std::string();
  return f.stream ? &f.stream : nullptr;
}

// n bytes of path at in_file (what the file doesn't have stays zero; got: how many it had); false when it can't be opened
bool ReadFile(const std::string& path, u64 in_file, u8* out, u64 n, u64* got, DiscReadStats* stats)
{
  using Clock = std::chrono::steady_clock;
  auto stamp = stats ? Clock::now() : Clock::time_point{};
  auto elapsed = [&] {
    const auto now = Clock::now();
    const auto ms = std::chrono::duration<double, std::milli>(now - stamp).count();
    stamp = now;
    return ms;
  };
  std::ifstream* f = Stream(path, stats);
  if (stats)
    stats->open_ms += elapsed();
  if (!f)
    return false;
  f->clear();
  f->seekg(static_cast<std::streamoff>(in_file));
  if (stats)
    stats->seek_ms += elapsed();
  f->read(reinterpret_cast<char*>(out), static_cast<std::streamsize>(n));
  *got = static_cast<u64>(f->gcount());
  if (stats)
    stats->read_ms += elapsed();
  return true;
}

// SKIES_DISC_FAIL=+T[:N] (tests): from T guest seconds after the start on, N reads (all without N) come back short
bool TestFail()
{
  static double s_from = -1.0;
  static int s_left = [] {
    const char* v = std::getenv("SKIES_DISC_FAIL");
    int left = -1;  // without an end
    if (!v || std::sscanf(v, "+%lf:%d", &s_from, &left) < 1)
      return 0;
    return left;
  }();
  if (s_left == 0 || static_cast<double>(Now()) / CPU_HZ < g_run_start_seconds + s_from)
    return false;
  if (s_left > 0)
    --s_left;
  return true;
}

// One of the disc's own files. `have`: how many of the n bytes it had at the start. Fewer than n only in a file that somebody
// changed, which is shorter than the disc's table says: the rest stays zero, as ever. Fewer than `have` now mean that the card or
// the drive is gone: once more with a new stream, then for up to 3 seconds (after a sleep a card or a USB drive is back a moment
// later than the game), then a read error, which the game shows. Before, it got zeros. After that hw_di.cpp tries the read once a
// second until the file is back: only the first of these reads waits, until one is good again.
bool ReadOwnFile(const std::string& path, u64 in_file, u8* out, u64 n, u64 have, DiscReadStats* stats)
{
  if (have == 0)
    return true;
  n = have;
  static bool s_gone = false;
  const int tries = s_gone ? 2 : 14;
  for (int tried = 0; tried < tries; ++tried)
  {
    if (tried >= 2)
    {
      if (QuitRequested())
        break;
      std::this_thread::sleep_for(std::chrono::milliseconds(250));
    }
    u64 got = 0;
    const bool opened = ReadFile(path, in_file, out, n, &got, stats);
    if (TestFail())
      got = 0;
    if (opened && got == n)
    {
      if (tried > 0)
        Log("[disc] %s: there again at try %d\n", path.c_str(), tried + 1);
      s_gone = false;
      return true;
    }
    static int s_logged = 0;
    if (s_logged++ < 16)
      Log("[disc] %s: %llu of %llu bytes at %llu%s\n", path.c_str(), static_cast<unsigned long long>(got),
          static_cast<unsigned long long>(n), static_cast<unsigned long long>(in_file),
          tried + 1 < tries ? ", trying again" : ": a read error");
    for (OpenFile& f : s_open)
      if (f.path == path)
        f = {};
  }
  s_gone = true;
  return false;
}
}  // namespace

namespace
{
// SKIES_DISC_DUMP=DIR:REL[,REL...] (a test): those files (relative to files/) read through DiscRead as
// the game would read them, into DIR: what the disc serves (dreamcast.cpp's redirects included)
void DumpFiles(const std::string& files_dir)
{
  const char* spec = std::getenv("SKIES_DISC_DUMP");
  if (!spec)
    return;
  const std::string all = spec;
  const size_t colon = all.find(':', all.size() > 2 && all[1] == ':' ? 2 : 0);  // C:\... on Windows
  if (colon == std::string::npos)
    return;
  const std::filesystem::path out_dir = all.substr(0, colon);
  std::filesystem::create_directories(out_dir);
  for (size_t at = colon + 1; at < all.size();)
  {
    const size_t comma = all.find(',', at);
    const std::string rel = all.substr(at, comma == std::string::npos ? std::string::npos : comma - at);
    at = comma == std::string::npos ? all.size() : comma + 1;
    const std::string path = (std::filesystem::path(files_dir) / rel).string();
    const auto it = std::find_if(s_extents.begin(), s_extents.end(),
                                 [&](const Extent& e) { return e.path == path; });
    if (it == s_extents.end())
    {
      Log("[disc] dump: no %s\n", rel.c_str());
      continue;
    }
    std::vector<u8> data(it->size);
    DiscRead(it->offset, data.data(), static_cast<u32>(data.size()));
    std::ofstream(out_dir / std::filesystem::path(rel).filename(), std::ios::binary)
        .write(reinterpret_cast<const char*>(data.data()), static_cast<std::streamsize>(data.size()));
    Log("[disc] dump: %s, %zu bytes\n", rel.c_str(), data.size());
  }
}
}  // namespace

#if defined(_WIN32)
namespace
{
// Windows checks a file when it is first opened (a virus scanner such as Defender): 6 ms for most of the game's files, up to
// 190 for some, 0.1 from then on. The game's thread opened them as a scene asked for them, so the picture stood still
// at every new place. Each is opened once here, on a thread of its own, from the start on; the voices come last.
// SKIES_OPEN_AHEAD=0: as before.
void OpenAhead()
{
  const char* env = std::getenv("SKIES_OPEN_AHEAD");
  if (env && env[0] == '0')
    return;
  std::vector<std::string> paths;
  for (const Extent& e : s_extents)
    if (!e.path.empty() && e.data.empty())  // not the five system parts: they are in memory already
      paths.push_back(e.path);
  std::stable_partition(paths.begin(), paths.end(), [](const std::string& path) { return !path.ends_with(".dsp"); });
  try
  {
    static std::jthread s_thread;  // its end asks it to stop and waits for the file it is at
    s_thread = std::jthread([files = std::move(paths)](std::stop_token stop) {
      using Clock = std::chrono::steady_clock;
      // Its processor time and its disk reads come after everyone else's: on a hard disk the game's own reads go first
      SetThreadPriority(GetCurrentThread(), THREAD_MODE_BACKGROUND_BEGIN);
      const auto start = Clock::now();
      double slowest = 0.0;
      u32 slow = 0;
      for (const std::string& path : files)
      {
        if (stop.stop_requested())
          return;
        const auto before = Clock::now();
        std::ifstream(path, std::ios::binary).get();
        const double ms = std::chrono::duration<double, std::milli>(Clock::now() - before).count();
        slowest = std::max(slowest, ms);
        slow += ms > 16.0;
      }
      Log("[disc] %zu files opened ahead in %.1f s: %u took over 16 ms, the slowest %.0f\n", files.size(),
          std::chrono::duration<double>(Clock::now() - start).count(), slow, slowest);
    });
  }
  catch (const std::system_error&)
  {
    // No thread: the files are opened as the game asks for them
  }
}
}  // namespace
#endif

namespace
{
struct Ahead;
Ahead& TheAhead();
}  // namespace

bool DiscOpen(const std::string& game_dir, const std::string& dol_path)
{
  namespace fs = std::filesystem;
  const fs::path sys = fs::path(game_dir) / "sys";
  const fs::path files = fs::path(game_dir) / "files";
  s_boot = ReadAll(sys / "boot.bin");
  std::vector<u8> bi2 = ReadAll(sys / "bi2.bin");
  std::vector<u8> apploader = ReadAll(sys / "apploader.img");
  std::vector<u8> dol = ReadAll(dol_path.empty() ? sys / "main.dol" : std::filesystem::path(dol_path));
  std::vector<u8> fst = ReadAll(sys / "fst.bin");
  if (s_boot.size() != 0x440 || bi2.size() != 0x2000 || apploader.empty() || dol.empty() || fst.empty())
  {
    Log("[disc] %s is not an extracted GameCube disc (sys/boot.bin, bi2.bin, apploader.img, "
        "main.dol, fst.bin)\n",
        game_dir.c_str());
    return false;
  }
  const u32 dol_offset = BE32(&s_boot[0x420]);
  const u32 fst_offset = BE32(&s_boot[0x424]);
  AddSystemFile(0, s_boot, "boot.bin");
  AddSystemFile(0x440, std::move(bi2), "bi2.bin");
  AddSystemFile(0x2440, std::move(apploader), "apploader.img");
  s_dol = dol;
  // The disc's DOL slot ends where the FST begins; a game-patched DOL is longer (its patch
  // sections come last), so the slot serves only what fits and boot loads s_dol itself.
  if (fst_offset > dol_offset && dol.size() > fst_offset - dol_offset)
    dol.resize(fst_offset - dol_offset);
  AddSystemFile(dol_offset, std::move(dol), "main.dol");

  // FST: 12-byte entries (flags/name offset, file offset or parent, size or next index), then the
  // name table. Directory entries nest until their "next" index.
  const u32 count = BE32(&fst[8]);
  if (count < 1 || u64{count} * 12 > fst.size())
  {
    Log("[disc] fst.bin is truncated\n");
    return false;
  }
  const char* names = reinterpret_cast<const char*>(fst.data() + count * 12);
  const size_t names_size = fst.size() - size_t{count} * 12;
  std::vector<std::pair<u32, fs::path>> dirs{{count, files}};
  u32 added = 0, shorter = 0;
  for (u32 i = 1; i < count; ++i)
  {
    while (dirs.size() > 1 && i >= dirs.back().first)
      dirs.pop_back();
    const u8* entry = &fst[i * 12];
    const u32 name_offset = BE32(entry) & 0x00FFFFFF;
    // A name inside the table, ended in it, and a plain name (the files are read from files/ by these paths)
    const char* name = names + name_offset;
    const void* end = name_offset < names_size ? std::memchr(name, 0, names_size - name_offset) : nullptr;
    const std::string_view text = end ? std::string_view(name, static_cast<const char*>(end) - name) : "";
    if (text.empty() || text == "." || text == ".." || text.find_first_of("/\\:") != std::string_view::npos)
    {
      Log("[disc] fst.bin entry %u has a bad name: not a disc this host takes\n", i);
      return false;
    }
    const fs::path path = dirs.back().second / fs::path(std::string(text));
    if (entry[0] & 1)
    {
      dirs.push_back({BE32(entry + 8), path});
      continue;
    }
    Extent e;
    e.offset = BE32(entry + 4);
    e.size = BE32(entry + 8);
    e.path = path.string();
    std::error_code ec;
    const auto length = fs::file_size(path, ec);
    if (ec)
    {
      Log("[disc] missing %s\n", e.path.c_str());
      continue;
    }
    e.on_disk = length;
    if (e.on_disk < e.size && ++shorter <= 16)
      Log("[disc] %s is shorter than on the disc (%llu of %llu bytes): zeros for the rest\n", e.path.c_str(),
          static_cast<unsigned long long>(e.on_disk), static_cast<unsigned long long>(e.size));
#ifdef SKIES_STANDALONE_AURORA
    DreamcastDiscFile(e.path);
#endif
    s_extents.push_back(std::move(e));
    ++added;
  }
  AddSystemFile(fst_offset, std::move(fst), "fst.bin");
  std::sort(s_extents.begin(), s_extents.end(),
            [](const Extent& a, const Extent& b) { return a.offset < b.offset; });
  Log("[disc] %.6s: %u files from %s\n", reinterpret_cast<const char*>(s_boot.data()), added,
      game_dir.c_str());
  DumpFiles(files.string());
#if defined(_WIN32)
  OpenAhead();
#endif
  TheAhead();  // its lists take some milliseconds: here, not in the first fight
  return true;
}

// After a state load: the file table the game has in RAM (OSBootInfo's FST, 0x80000038 / 0x8000003C)
// is the one its reads use. The Dolphin build lays an extracted game out anew (DiscIO's
// DirectoryBlob: other file offsets than sys/fst.bin's), so a state it made reads files at those
// offsets: the files are served at the RAM table's offsets, matched by path. The system files the
// game reads only at boot (main.dol, fst.bin) go when the layout changes, so they can't shadow a
// file. A table the same as the disc's (this host's own states) changes nothing.
// SKIES_DISC_TABLE=1, for tests: the other way round, the state's table gets the disc's own offsets, so a scene from a
// Dolphin build's state reads its files where a player's normal start does.
void DiscAdoptGuestFst()
{
  namespace fs = std::filesystem;
  const u32 start = Read32(0x80000038), max = Read32(0x8000003C);
  const u8* fst = RamPtr(start, 12);
  if (!fst || max < 12 || max > 0x400000 || !RamPtr(start, max))
    return;
  fst = RamPtr(start, max);
  const u32 count = BE32(fst + 8);
  if (count < 1 || u64{count} * 12 > max)
    return;
  const char* names = reinterpret_cast<const char*>(fst + count * 12);
  const u32 names_size = max - count * 12;
  // The disc's own files by path (the extents built from sys/fst.bin)
  std::vector<std::pair<std::string, size_t>> by_path;
  for (size_t i = 0; i < s_extents.size(); ++i)
  {
    if (s_extents[i].data.empty())
      by_path.emplace_back(s_extents[i].path, i);
  }
  std::sort(by_path.begin(), by_path.end());
  const fs::path files = by_path.empty() ? fs::path() : [&] {
    // the files/ folder: the first file's path above its FST directories doesn't matter, any
    // file's prefix up to "files" does
    fs::path p = s_extents[by_path.front().second].path;
    while (!p.empty() && p.filename() != "files")
      p = p.parent_path();
    return p;
  }();
  if (files.empty())
    return;
  static const bool disc_table = std::getenv("SKIES_DISC_TABLE") != nullptr;
  std::vector<std::pair<u32, u32>> own;  // table entry, the disc's offset
  std::vector<Extent> adopted;
  std::vector<std::pair<u32, fs::path>> dirs{{count, files}};
  u32 moved = 0;
  for (u32 i = 1; i < count; ++i)
  {
    while (dirs.size() > 1 && i >= dirs.back().first)
      dirs.pop_back();
    const u8* entry = fst + i * 12;
    const u32 name_offset = BE32(entry) & 0x00FFFFFF;
    if (name_offset >= names_size || !std::memchr(names + name_offset, 0, names_size - name_offset))
      return;
    const fs::path path = dirs.back().second / (names + name_offset);
    if (entry[0] & 1)
    {
      dirs.push_back({BE32(entry + 8), path});
      continue;
    }
    const std::string key = path.string();
    const auto it = std::lower_bound(by_path.begin(), by_path.end(), std::make_pair(key, size_t{0}));
    if (it == by_path.end() || it->first != key)
      return;  // a file the disc doesn't have: not a table of this game
    Extent e;
    e.offset = BE32(entry + 4);
    e.size = BE32(entry + 8);
    e.path = key;
    e.on_disk = s_extents[it->second].on_disk;
    if (e.offset != s_extents[it->second].offset)
      ++moved;
    own.emplace_back(start + i * 12 + 4, static_cast<u32>(s_extents[it->second].offset));
    adopted.push_back(std::move(e));
  }
  if (moved == 0)
    return;
  if (disc_table)
  {
    for (const auto& [entry, offset] : own)
      Write32(entry, offset);
    Log("[disc] the state's file table: %u of its files put back at the disc's own offsets (SKIES_DISC_TABLE)\n", moved);
    return;
  }
  for (Extent& e : s_extents)
  {
    if (!e.data.empty() && e.path != "main.dol" && e.path != "fst.bin")
      adopted.push_back(std::move(e));
  }
  std::sort(adopted.begin(), adopted.end(), [](const Extent& a, const Extent& b) { return a.offset < b.offset; });
  s_extents = std::move(adopted);
  Log("[disc] the state's file table: %u of its files are at other offsets (another layout), served there\n",
      moved);
}

const u8* DiscHeader()
{
  return s_boot.data();
}

bool DiscFile(std::string_view name, std::vector<u8>& out)
{
  for (const Extent& e : s_extents)
  {
    if (!e.data.empty() || std::filesystem::path(e.path).filename().string() != name)
      continue;
    out.assign(static_cast<size_t>(std::min<u64>(e.size, e.on_disk)), 0);
    std::ifstream file(e.path, std::ios::binary);
    file.read(reinterpret_cast<char*>(out.data()), static_cast<std::streamsize>(out.size()));
    return static_cast<size_t>(file.gcount()) == out.size();
  }
  return false;
}

bool DiscRunsAsNtsc()
{
  return s_boot[3] != 'P' || std::memcmp(s_boot.data(), "GEAP8P", 6) == 0;
}

const std::vector<u8>& DiscDol()
{
  return s_dol;
}

bool DiscReadFile(const std::string& path, std::vector<u8>* out)
{
  const std::string end = (std::filesystem::path("files") / std::filesystem::path(path).make_preferred()).string();
  const auto it = std::find_if(s_extents.begin(), s_extents.end(),
                               [&](const Extent& e) { return e.data.empty() && e.path.ends_with(end); });
  if (it == s_extents.end())
    return false;
  // Its own stream, not DiscRead's: the minimap reads on a thread of its own, and DiscRead's open files are the game
  // thread's. The file list doesn't change once the game runs.
  std::ifstream f(it->path, std::ios::binary);
  if (!f)
    return false;
  out->assign(it->size, 0);
  f.read(reinterpret_cast<char*>(out->data()), static_cast<std::streamsize>(out->size()));
  return f.gcount() > 0;
}

std::string DiscPathAt(u64 offset, u64* place)
{
  auto it = std::upper_bound(s_extents.begin(), s_extents.end(), offset,
                             [](u64 value, const Extent& e) { return value < e.offset; });
  if (it == s_extents.begin())
    return {};
  --it;
  if (offset >= it->offset + it->size)
    return {};
  if (place)
    *place = offset - it->offset;
  return it->path.empty() ? std::string("(system)") : std::filesystem::path(it->path).filename().string();
}

// Best effort only. Never share a seek position, cache slot or game memory
// with the worker. The normal DI read remains authoritative on every path.
void DiscPrefetchReturn()
{
#if defined(__linux__) && !defined(__ANDROID__)
  static std::future<void> worker;
  if (worker.valid() && worker.wait_for(std::chrono::seconds(0)) != std::future_status::ready)
    return;
  std::vector<std::string> paths;
  for (const auto& e : s_extents)
  {
    // The last one is the EXP screen's, after every fight; the others are the world map's
    if (e.path.ends_with("/field/ts000110.gvr") || e.path.ends_with("/field/me099e.sct") || e.path.ends_with("/field/hrs_bend.bin"))
      paths.push_back(e.path);
    if (paths.size() == 3)
      break;
  }
  if (paths.empty())
    return;
  try
  {
    worker = std::async(std::launch::async, [files = std::move(paths)] {
      skies::worker_cores::LeaveGameCores();
      for (const auto& path : files)
      {
        const int fd = open(path.c_str(), O_RDONLY | O_CLOEXEC | O_NONBLOCK);
        if (fd >= 0)
        {
          // A single WILLNEED hint left the second 128 KiB chunk cold on
          // SteamOS. Read through a private buffer with a hard per-file cap.
          char scratch[64 * 1024];
          for (size_t left = 1024 * 1024; left;)
          {
            const auto count = read(fd, scratch, std::min(left, sizeof(scratch)));
            if (count <= 0)
              break;
            left -= static_cast<size_t>(count);
          }
          close(fd);
        }
      }
    });
    if (std::getenv("SKIES_RETURN_TRACE"))
      Log("[return-prefetch] started\n");
  }
  catch (const std::system_error&)
  {
    // Worker unavailable. The ordinary read will still run.
  }
#endif
}

namespace
{
// The files wait here for the thread that reads them. Never destroyed, and the thread never joined: at the end of the program
// it may hang in a read on a card that is gone.
struct Ahead
{
  std::mutex mutex;
  std::condition_variable ready;
  std::deque<std::string> paths;
  bool running = false;
  // Only the game's thread uses these: the fight's files by name, and the small ones that come in any fight
  std::unordered_map<std::string, std::string> files;
  std::vector<std::string> any_fight;
};

void ReadAhead(Ahead& a)
{
  skies::worker_cores::LeaveGameCores();
#if defined(_WIN32)
  // Not THREAD_MODE_BACKGROUND_BEGIN: the game would wait for a slow read of the same page
  SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_LOWEST);
#elif defined(__linux__)
  setpriority(PRIO_PROCESS, 0, 10);  // on Linux this thread only; its disk reads come later than the game's too
#endif
  using Clock = std::chrono::steady_clock;
  std::vector<char> scratch(64 * 1024);
  int lines = 40;  // a slow card must not fill a player's log
  for (;;)
  {
    std::string path;
    {
      std::unique_lock lock(a.mutex);
      a.ready.wait(lock, [&a] { return !a.paths.empty(); });
      path = std::move(a.paths.front());
      a.paths.pop_front();
    }
    const auto start = Clock::now();
    std::ifstream f(path, std::ios::binary);
    // The largest of these files has 2.8 MB
    for (size_t left = 4 * 1024 * 1024; left && f.read(scratch.data(), static_cast<std::streamsize>(scratch.size()));)
      left -= scratch.size();
    const double ms = std::chrono::duration<double, std::milli>(Clock::now() - start).count();
    if (ms >= 20.0 && lines > 0)
    {
      --lines;
      LogLater("[ahead] %.0f ms for %s\n", ms, std::filesystem::path(path).filename().string().c_str());
    }
  }
}

Ahead& TheAhead()
{
  static Ahead& a = *[] {
    auto* made = new Ahead;
    std::vector<std::string> small[6];
    for (const Extent& e : s_extents)
    {
      if (e.path.empty() || !e.data.empty())
        continue;
      const std::filesystem::path path(e.path);
      const std::string dir = path.parent_path().filename().string(), name = path.filename().string();
      const auto is = [&name](const char* head, const char* tail) { return name.starts_with(head) && name.ends_with(tail); };
      if (dir != "battle" && dir != "bchara" && dir != "beff" && !(dir == "sound" && (is("m04", ".info") || is("stv", ".info"))))
        continue;
      made->files.emplace(name, e.path);
      // m?###0.std: who fights; the game reads it more than a second before the figure itself. e99: the first files that stood
      // still on a phone (a Pocket 5: 112 ms for 16 KB). f05, pcp: the effects at the start.
      const int at = is("epevent", ".evp") || is("stsicon", ".mld")                                          ? 0 :
                     name.size() == 10 && (is("ma", "0.std") || is("mg", "0.std") || is("mb", "0.std"))      ? 1 :
                     is("e99", ".mld")                                                                       ? 2 :
                     is("f05", ".mlk")                                                                       ? 3 :
                     is("pcp", ".mlk") || name == "common.std" || name == "damage.std"                       ? 4 :
                                                                                                               -1;
      if (at >= 0)
        small[at].push_back(e.path);
    }
    for (const auto& part : small)
      made->any_fight.insert(made->any_fight.end(), part.begin(), part.end());
    return made;
  }();
  return a;
}

// With the lock held
void WakeAhead(Ahead& a)
{
  if (!a.running)
  {
    try
    {
      std::thread([&a] { ReadAhead(a); }).detach();
      a.running = true;
    }
    catch (const std::system_error&)
    {
      a.paths.clear();  // no thread: the game reads for itself, as ever
    }
  }
  a.ready.notify_one();
}
}  // namespace

void DiscFightAhead(u32 arena)
{
  Ahead& a = TheAhead();
  std::lock_guard lock(a.mutex);
  a.paths.clear();
  char name[16];
  for (const char* form : {"s%03u.sml", "s%03u.sst"})
  {
    std::snprintf(name, sizeof(name), form, arena % 1000);
    if (const auto it = a.files.find(name); it != a.files.end())
      a.paths.push_back(it->second);
  }
  a.paths.insert(a.paths.end(), a.any_fight.begin(), a.any_fight.end());
  WakeAhead(a);
}

void DiscAhead(const std::vector<std::string>& names, bool first)
{
  Ahead& a = TheAhead();
  std::lock_guard lock(a.mutex);
  size_t place = 0;
  for (const std::string& name : names)
  {
    const auto it = a.files.find(name);
    if (it == a.files.end())
      continue;
    std::erase(a.paths, it->second);
    a.paths.insert(first ? a.paths.begin() + static_cast<std::ptrdiff_t>(place++) : a.paths.end(), it->second);
  }
  WakeAhead(a);
}

bool DiscRead(u64 offset, void* out, u32 length, DiscReadStats* stats)
{
  u8* dst = static_cast<u8*>(out);
  std::memset(dst, 0, length);
  const u64 end = offset + length;
  // First extent that ends after offset
  auto it = std::upper_bound(s_extents.begin(), s_extents.end(), offset,
                             [](u64 value, const Extent& e) { return value < e.offset; });
  if (it != s_extents.begin())
    --it;
  for (; it != s_extents.end() && it->offset < end; ++it)
  {
    const u64 from = std::max(offset, it->offset);
    const u64 to = std::min(end, it->offset + it->size);
    if (from >= to)
      continue;
    const u64 in_file = from - it->offset;
    const u64 n = to - from;
    const u64 have = it->on_disk > in_file ? std::min(n, it->on_disk - in_file) : 0;
    if (!it->data.empty())
    {
      std::memcpy(dst + (from - offset), it->data.data() + in_file, n);
      continue;
    }
#ifdef SKIES_STANDALONE_AURORA
    const std::string path = DreamcastRedirect(it->path, in_file);
#else
    const std::string& path = it->path;
#endif
    if (path == it->path)
    {
      if (!ReadOwnFile(path, in_file, dst + (from - offset), n, have, stats))
        return false;
      continue;
    }
    // A served copy may be shorter than the disc's file: the rest stays zero
    u64 got = 0;
    if (ReadFile(path, in_file, dst + (from - offset), n, &got, stats))
      continue;
    // A served copy that went away (removed with the game running, a cache cleared): the disc's
    // own file rather than a read error (the Dolphin build's review D8, D19)
    static int s_warned = 0;
    if (s_warned++ < 8)
      Log("[disc] %s can't be read: the disc's own %s instead\n", path.c_str(), it->path.c_str());
    if (!ReadOwnFile(it->path, in_file, dst + (from - offset), n, have, stats))
      return false;
  }
  return true;
}
}  // namespace host
