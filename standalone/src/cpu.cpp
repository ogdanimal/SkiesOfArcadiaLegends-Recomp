// The CPU side: the recompiled module, its CPUState hooks, the dispatch loop, exceptions and the
// special-purpose registers the module leaves to its host.
// SPDX-License-Identifier: GPL-3.0-or-later
#include "dolphin_state.h"
#include "dsp_wait.h"
#include "host.h"
#include "cacheloop.h"
#include "copyloop.h"
#include "partsearch.h"
#include "reverbloop.h"
#include "vertexloop.h"
#include "dsphle/sound_blocks.h"
#include "state.h"
#if defined(__ANDROID__) && defined(SKIES_STANDALONE_AURORA)
#include "minimap.h"
#endif

#include "StaticRecompABI.h"
#include "interp/interp.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdarg>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include "music_wait.h"
#include <cstring>
#include <iterator>
#include <mutex>
#include <string>
#include <system_error>
#include <thread>
#include <type_traits>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#else
#include <dlfcn.h>
#endif

#include <cstdio>
#if defined(__linux__) && !defined(__ANDROID__)
#include <link.h>
#include <sys/mman.h>
#include <unistd.h>

namespace
{
// Optional file-cache hint for this module only. No page pinning or changes
// to executable permissions. Keep the normal demand-paging fallback.
void HintModuleCode(const void* entry)
{
  Dl_info info{};
  if (!dladdr(entry, &info))
    return;
  const auto page = sysconf(_SC_PAGESIZE);
  if (page <= 0 || page > 65536 || (page & (page - 1)))
    return;
  struct Plan { void* base; size_t page; size_t sent; unsigned failures; };
  Plan plan{info.dli_fbase, static_cast<size_t>(page), 0, 0};
  dl_iterate_phdr([](dl_phdr_info* image, size_t, void* user) {
    auto& p = *static_cast<Plan*>(user);
    if (reinterpret_cast<void*>(image->dlpi_addr) != p.base)
      return 0;
    constexpr size_t limit = 160u << 20;
    for (unsigned i = 0; i < image->dlpi_phnum; ++i)
    {
      const auto& seg = image->dlpi_phdr[i];
      if (seg.p_type != PT_LOAD || !(seg.p_flags & PF_X) || (seg.p_flags & PF_W) ||
          !seg.p_filesz || seg.p_filesz > limit - p.sent)
        continue;
      const uintptr_t start = image->dlpi_addr + seg.p_vaddr;
      uintptr_t at = start & ~(p.page - 1);
      const uintptr_t end = start + seg.p_filesz;
      // Small ranges avoid the kernel's per-request readahead limit.
      while (at < end && p.sent < limit)
      {
        size_t size = end - at;
        if (size > (1u << 20)) size = 1u << 20;
        if (size > limit - p.sent) size = limit - p.sent;
        if (madvise(reinterpret_cast<void*>(at), size, MADV_WILLNEED))
          ++p.failures;
        p.sent += size;
        at += size;
      }
    }
    return 1;
  }, &plan);
  std::fprintf(stderr,"[module-hint] requested=%zu failures=%u\n",plan.sent,plan.failures);
}
}  // namespace
#endif

namespace host
{
CPUState g_cpu;
InUse g_in_use{};
u8* g_ram = nullptr;
bool g_log_mmio = false;

namespace
{
// Players attach the log to reports: the home folder (which names the user) is written as "~"
std::string Redact(std::string text)
{
#if defined(_WIN32)
  const char* home_env = std::getenv("USERPROFILE");
#else
  const char* home_env = std::getenv("HOME");
#endif
  std::string home = home_env ? home_env : "";
  while (home.size() > 1 && (home.back() == '/' || home.back() == '\\'))
    home.pop_back();
  if (home.size() < 2)
    return text;
  std::string other = home;  // Windows paths are logged with either separator
  for (char& c : other)
    c = c == '\\' ? '/' : c == '/' ? '\\' : c;
  for (const std::string& from : {home, other})
  {
    for (size_t at = 0; (at = text.find(from, at)) != std::string::npos;)
    {
      text.replace(at, from.size(), "~");
      at += 1;
    }
  }
  return text;
}

// The log file in the data folder (LogAlsoToFile), written beside stderr
std::FILE* s_log_file = nullptr;

void WriteLog(const std::string& text)
{
  std::fwrite(text.data(), 1, text.size(), stderr);
  if (s_log_file)
    std::fwrite(text.data(), 1, text.size(), s_log_file);
}

// The log line fmt makes; empty if it can't be made
std::string Line(const char* fmt, va_list args)
{
  char small[1024];
  va_list copy;
  va_copy(copy, args);
  const int n = std::vsnprintf(small, sizeof(small), fmt, copy);
  va_end(copy);
  if (n < 0)
    return {};
  std::string text;
  if (static_cast<size_t>(n) < sizeof(small))
  {
    text.assign(small, static_cast<size_t>(n));
  }
  else
  {
    text.resize(static_cast<size_t>(n) + 1);
    std::vsnprintf(text.data(), text.size(), fmt, args);
    text.resize(static_cast<size_t>(n));
  }
  return Redact(std::move(text));
}

void VLog(const char* fmt, va_list args)
{
  WriteLog(Line(fmt, args));
}

// Lines the game's thread doesn't write itself (LogLater). A write can take 20 ms and more while the disk is busy
// (Steam Deck), and the sound's queue is hardly longer. In plain memory, so the crash handler can still write them:
// s_later waits for the thread, s_writing is what it writes just now. The lock is held for copies only, never for a
// write. It and the signal are never destroyed: the thread waits on them until the process ends.
struct LaterSignal
{
  std::mutex mutex;
  std::condition_variable ready;
};
LaterSignal& s_later_signal = *new LaterSignal;
char s_later[4096], s_writing[4096];
std::atomic<size_t> s_later_size{0}, s_writing_size{0};
bool s_later_on = false;  // set before the game's thread starts

void WriteLater()
{
  for (;;)
  {
    {
      std::unique_lock lock(s_later_signal.mutex);
      s_later_signal.ready.wait(lock, [] { return s_later_size.load() != 0; });
      const size_t size = s_later_size.load();
      std::memcpy(s_writing, s_later, size);
      s_writing_size.store(size);
      s_later_size.store(0);
    }
    WriteLog(std::string(s_writing, s_writing_size.load()));
    s_writing_size.store(0);
  }
}
}  // namespace

// Before the game's thread pins itself to a core: a thread it starts would share that core. SKIES_LOG_THREAD=0: every
// line is written where it is made, as up to v0.95.5.
void LogLaterStart()
{
  const char* v = std::getenv("SKIES_LOG_THREAD");
  if (s_later_on || (v && std::atoi(v) == 0))
    return;
  try
  {
    std::thread(WriteLater).detach();
    s_later_on = true;
  }
  catch (const std::system_error&)
  {
  }
}

// For the regular status lines. Everything else goes through Log: written before it returns.
void LogLater(const char* fmt, ...)
{
  va_list args;
  va_start(args, fmt);
  const std::string text = Line(fmt, args);
  va_end(args);
  if (!s_later_on)
  {
    WriteLog(text);
    return;
  }
  {
    std::lock_guard lock(s_later_signal.mutex);
    const size_t size = s_later_size.load();
    if (text.size() > sizeof(s_later) - size)
      return;  // the disk has stood still for a minute: this line is lost, the game goes on
    std::memcpy(s_later + size, text.data(), text.size());
    s_later_size.store(size + text.size());
  }
  s_later_signal.ready.notify_one();
}

namespace
{
thread_local bool t_game_thread = false;
std::chrono::steady_clock::duration s_waits_noted{};  // (the game's thread only)
}  // namespace

void WaitThread()
{
  t_game_thread = true;
}

std::chrono::steady_clock::duration WaitsNoted()
{
  return s_waits_noted;
}

// SKIES_WAIT_LOG=N: lines for waits from N ms on (5 or more; 50 without it), 0: none
std::chrono::milliseconds WaitNoteFrom()
{
  static const int from = [] {
    const char* v = std::getenv("SKIES_WAIT_LOG");
    if (!v)
      return 50;
    const int n = std::atoi(v);
    return n == 0 ? 3600000 : n < 5 ? 50 : n;
  }();
  return std::chrono::milliseconds(from);
}

// Without this a gap in the sound says how long the thread stood still, but not for what (the Pocket 5's 150 to 200 ms
// in a fight). Never written by the thread that waited: that would make the stop longer.
void WaitNote(std::chrono::steady_clock::duration took, const char* fmt, ...)
{
  if (!t_game_thread)
    return;
  s_waits_noted += took;
  if (took < WaitNoteFrom() || !s_later_on)
    return;
  static int s_left = WaitNoteFrom() < std::chrono::milliseconds(50) ? 600 : 60;  // a slow disk must not fill a player's log
  if (s_left == 0)
    return;
  --s_left;
  va_list args;
  va_start(args, fmt);
  const std::string what = Line(fmt, args);
  va_end(args);
  LogLater("[wait] %.0f ms at %.3f s: %s%s\n", std::chrono::duration<double, std::milli>(took).count(),
           static_cast<double>(g_cycles) / CPU_HZ, what.c_str(), s_left == 0 ? " (the last line of this kind)" : "");
}

// At the end of the program: what still waits is written first. A disk that doesn't answer holds it up for half a second.
void LogLaterFinish()
{
  for (int i = 0; i < 100 && (s_later_size.load() || s_writing_size.load()); ++i)
    std::this_thread::sleep_for(std::chrono::milliseconds(5));
}

// For the crash handler: no lock, no memory. A line the thread was writing just then may stand in the log twice.
void LogLaterCrash(void (*out)(const char* text, size_t size))
{
  if (const size_t size = s_writing_size.load())
    out(s_writing, size);
  if (const size_t size = s_later_size.load())
    out(s_later, size);
}

void LogAlsoToFile(const std::string& path)
{
  if (s_log_file)
    return;
  s_log_file = std::fopen(path.c_str(), "w");
  if (s_log_file)
    std::setvbuf(s_log_file, nullptr, _IONBF, 0);  // unbuffered: a crash keeps every line written before it
}

int LogFileFd()
{
#if defined(_WIN32)
  return s_log_file ? _fileno(s_log_file) : -1;
#else
  return s_log_file ? fileno(s_log_file) : -1;
#endif
}

void Log(const char* fmt, ...)
{
  va_list args;
  va_start(args, fmt);
  const auto start = std::chrono::steady_clock::now();
  VLog(fmt, args);
  va_end(args);
  WaitNote(std::chrono::steady_clock::now() - start, "a line written to the log");
}

void Fatal(const char* fmt, ...)
{
  va_list args;
  va_start(args, fmt);
  LogLaterFinish();
  WriteLog("[fatal] ");
  VLog(fmt, args);
  va_end(args);
  char regs[160];
  std::snprintf(regs, sizeof(regs), "[fatal] pc=%08x lr=%08x r1=%08x msr=%08x srr0=%08x srr1=%08x cycles=%llu\n",
                g_cpu.pc, g_cpu.lr, g_cpu.gpr[1], g_cpu.msr, g_cpu.srr0, g_cpu.srr1,
                static_cast<unsigned long long>(g_cycles));
  WriteLog(regs);
  GpuStartSurvived();  // a deliberate stop, not the graphics driver: the renderer's crash safeguard stays out of it
  std::_Exit(1);  // no static destructors: Dawn aborts when torn down mid-frame
}

u32 Read32Mmio(u32 address)
{
  return static_cast<u32>(MmioRead(address, 4));
}
u16 Read16(u32 address)
{
  const u8* p = RamPtr(address, 2);
  return p ? BE16(p) : static_cast<u16>(MmioRead(address, 2));
}
u8 Read8(u32 address)
{
  const u8* p = RamPtr(address, 1);
  return p ? *p : static_cast<u8>(MmioRead(address, 1));
}
void Write32(u32 address, u32 value)
{
  if (u8* p = RamPtr(address, 4))
  {
    p[0] = u8(value >> 24);
    p[1] = u8(value >> 16);
    p[2] = u8(value >> 8);
    p[3] = u8(value);
    return;
  }
  MmioWrite(address, value, 4);
}
void Write16(u32 address, u16 value)
{
  if (u8* p = RamPtr(address, 2))
  {
    p[0] = u8(value >> 8);
    p[1] = u8(value);
    return;
  }
  MmioWrite(address, value, 2);
}
void Write8(u32 address, u8 value)
{
  if (u8* p = RamPtr(address, 1))
  {
    *p = value;
    return;
  }
  MmioWrite(address, value, 1);
}

namespace
{
// SPR numbers (Gekko user manual; Dolphin's Gekko.h)
enum : u16
{
  SPR_DEC = 22,
  SPR_SPRG0 = 272,
  SPR_TL_W = 284,
  SPR_TU_W = 285,
  SPR_PVR = 287,
  SPR_WPAR = 921,
  SPR_DMAU = 922,
  SPR_DMAL = 923,
  SPR_UMMCR0 = 936,
  SPR_UPMC1 = 937,
  SPR_UPMC2 = 938,
  SPR_UMMCR1 = 940,
  SPR_UPMC3 = 941,
  SPR_UPMC4 = 942,
  SPR_MMCR0 = 952,
  SPR_PMC1 = 953,
  SPR_PMC2 = 954,
  SPR_MMCR1 = 956,
  SPR_PMC3 = 957,
  SPR_PMC4 = 958,
  SPR_HID0 = 1008,
  SPR_HID1 = 1009,
};

const StaticRecompModuleDesc* s_module = nullptr;
// standalone/module/sine.cpp's, in a module that has them: mode, calls, from the table, kept, too late in the slice, left to the
// routine, differ; and the first difference's kind, angle and entry
const u64* s_sine = nullptr;
// standalone/module/vertices.cpp's: mode, calls, the whole call at once, to a slice's end, to one that the module finds, left to the
// routine, differ; and the first difference's kind, entry and vertices
const u64* s_vertices = nullptr;
u32 s_spr[1024];
u8 s_locked_cache[0x4000];
constexpr u32 LC_BASE = 0xE0000000u;

bool s_quit = false;
u32 s_idle_pc = 0;
FrameWait s_wait;
// The places the main loop looks for by their address, as one bit each (by the address's low 14 bits, so another place may share one:
// then the loop looks as before). SKIES_PLACES_FILTER=0: every bit set.
struct SpecialPlaces
{
  std::array<u64, 64> rows{};
  void Add(u32 pc)
  {
    if (pc)
      rows[pc >> 8 & 63] |= 1ull << (pc >> 2 & 63);
  }
  bool Maybe(u32 pc) const { return rows[pc >> 8 & 63] >> (pc >> 2 & 63) & 1; }
} s_special;
u64 s_wait_skips = 0;
bool s_external_asserted = false;
bool s_decrementer_pending = false;
u64 s_dec_start_cycles = 0;
u32 s_dec_start_value = 0;
u64 s_tb_remainder = 0;
// The overclock (g_overclock) in whole numbers of 2^-32 cycles, so that many trips of a loop counted at once (LoadWait)
// end at the very same cycle as one by one: the fraction it left over, and a processor cycle's share
u64 s_overclock_left = 0;
u64 OverclockShare()
{
  static float speed = 1.0f;
  static u64 share = 1ull << 32;
  if (speed != g_overclock)
  {
    speed = g_overclock;
    share = static_cast<u64>(4294967296.0 / speed + 0.5);
  }
  return share;
}

// The OS exception vectors (SDK __OSExceptionLocations order = exception number).
constexpr u32 kVectors[] = {0x100, 0x200, 0x300, 0x400, 0x500, 0x600, 0x700, 0x800,
                            0x900, 0xC00, 0xD00, 0xF00, 0x1300, 0x1400, 0x1700};

u64 HookExternalRead(CPUState*, u32 ea, u8 size)
{
  return MmioRead(ea, size);
}
void HookExternalWrite(CPUState*, u32 ea, u64 value, u8 size)
{
  MmioWrite(ea, value, size);
}
u32 HookExternalRead32(CPUState*, u32 ea, u8)
{
  return static_cast<u32>(MmioRead(ea, 4));
}
void HookExternalWrite32(CPUState*, u32 ea, u32 value, u8)
{
  MmioWrite(ea, value, 4);
}
void* HookExternalPointer(CPUState*, u32 ea, u32 size)
{
  if (ea >= LC_BASE && ea - LC_BASE + size <= sizeof(s_locked_cache))
    return s_locked_cache + (ea - LC_BASE);
  return nullptr;
}

// The module resumes mid-block (an rfi into a non-entry address) one instruction at a time
// through here, as RecompCore does with Dolphin's interpreter.
u64 s_fallback_instructions = 0;
void HookInstructionFallback(CPUState* cpu, u32 raw, u32 cia)
{
  ++s_fallback_instructions;
  if (!interp::ExecuteOne(cpu, raw, cia))
    Fatal("unknown instruction %08x at %08x\n", raw, cia);
}

void LockedCacheDma()
{
  const u32 dmau = s_spr[SPR_DMAU];
  const u32 dmal = s_spr[SPR_DMAL];
  const u32 mem = dmau & ~0x1Fu;
  const u32 lc = (dmal & ~0x1Fu) & 0x3FFFu;
  u32 lines = ((dmau & 0x1F) << 2) | ((dmal >> 2) & 3);
  if (lines == 0)
    lines = 128;
  const u32 bytes = lines * 32;
  u8* ram = RamPtr(mem, bytes);
  if (!ram || lc + bytes > sizeof(s_locked_cache))
  {
    Log("[cpu] locked cache DMA out of range: mem %08x lc %08x %u bytes\n", mem, dmal, bytes);
    return;
  }
  if (dmal & 0x10)
    std::memcpy(s_locked_cache + lc, ram, bytes);
  else
    std::memcpy(ram, s_locked_cache + lc, bytes);
}

u32 HookSprRead(CPUState* cpu, u16 spr, u32 cia)
{
  if (spr >= 1024)
    Fatal("mfspr %u at %08x\n", spr, cia);
  switch (spr)
  {
  case SPR_DEC:
    return DecrementerValue();
  case SPR_PVR:
    return 0x00083214u;  // Gekko
  case SPR_WPAR:
    // bit 0 (BNE) reads clear, as Dolphin's GPFifo::IsBNE: GX's redirect/restore of the pipe
    // (display lists) waits for it, and a partial burst never empties on its own
    return 0x0C008000u;
  case SPR_UPMC1:
    return s_spr[SPR_PMC1];
  case SPR_UPMC2:
    return s_spr[SPR_PMC2];
  case SPR_UPMC3:
    return s_spr[SPR_PMC3];
  case SPR_UPMC4:
    return s_spr[SPR_PMC4];
  case SPR_UMMCR0:
    return s_spr[SPR_MMCR0];
  case SPR_UMMCR1:
    return s_spr[SPR_MMCR1];
  default:
    return s_spr[spr];
  }
}

void HookSprWrite(CPUState* cpu, u16 spr, u32 value, u32 cia)
{
  if (spr >= 1024)
    Fatal("mtspr %u at %08x\n", spr, cia);
  const u32 old_value = s_spr[spr];
  s_spr[spr] = value;
  switch (spr)
  {
  case SPR_TL_W:
  case SPR_TU_W:
    // The module already moved cpu->timebase.
    return;
  case SPR_PVR:
    s_spr[spr] = old_value;
    return;
  case SPR_HID0:
    s_spr[spr] &= ~0x800u;  // ICFI self-clears
    return;
  case SPR_HID1:
    s_spr[spr] &= 0xF8000000u;
    return;
  case SPR_WPAR:
    if (cpu->gather_pipe_ptr_ref)
      *cpu->gather_pipe_ptr_ref = cpu->gather_pipe_base;
    return;
  case SPR_DMAL:
    if (value & 2)
      LockedCacheDma();
    s_spr[spr] &= ~2u;
    return;
  case SPR_DEC:
    if ((old_value >> 31) == 0 && (value >> 31) != 0)
      s_decrementer_pending = true;
    DecrementerWritten();
    return;
  default:
    return;
  }
}

void HookCacheControl(CPUState*, u8 operation, u32 ea, u32)
{
  // No caches are modelled: RAM is coherent, and an icbi has nothing to invalidate in the
  // recompiled code (its SMC sites are listed by the module and not patched by Skies).
  (void)operation;
  (void)ea;
}

u32 ExceptionMsr(u32 msr)
{
  const u32 clear = PPC_MSR_POW | PPC_MSR_EE | PPC_MSR_PR | PPC_MSR_FP | PPC_MSR_FE0 | PPC_MSR_SE |
                    PPC_MSR_BE | PPC_MSR_FE1 | PPC_MSR_IR | PPC_MSR_DR | PPC_MSR_PM | PPC_MSR_RI |
                    PPC_MSR_LE;
  u32 next = msr & ~clear;
  if (msr & PPC_MSR_ILE)
    next |= PPC_MSR_LE;
  return next;
}

void TakeInterrupt(u32 vector)
{
  g_cpu.srr0 = g_cpu.pc;
  g_cpu.srr1 = g_cpu.msr & PPC_MSR_RFI_MASK;
  g_cpu.msr = ExceptionMsr(g_cpu.msr);
  g_cpu.pc = vector;
}

void Rfi()
{
  g_cpu.msr = ((g_cpu.msr & ~PPC_MSR_RFI_MASK) | (g_cpu.srr1 & PPC_MSR_RFI_MASK)) & ~PPC_MSR_POW;
  g_cpu.pc = g_cpu.srr0 & ~3u;
}

// Run the vector's code. The stub runs with translation off; the host does what its 38
// instructions do and leaves the CPU at the handler, translation on, r3 = exception number,
// r4 = OSCurrentContext. Before OSInit installs the stubs a vector holds BS2's lone rfi.
void RunVector(u32 vector)
{
  const u8* code = RamPtr(vector, 0x98);
  if (!code)
    Fatal("exception vector %08x outside RAM\n", vector);
  if (BE32(code) == 0x4C000064)
  {
    Rfi();
    return;
  }
  // __OSInitSystemCall's handler at 0xC00 (SystemCallVector): mfspr r9,HID0; ori r10,r9,8;
  // mtspr HID0,r10; isync; sync; mtspr HID0,r9; rfi
  static const u32 kSyscall[] = {0x7D30FAA6, 0x612A0008, 0x7D50FBA6, 0x4C00012C,
                                 0x7C0004AC, 0x7D30FBA6, 0x4C000064};
  if (std::memcmp(code, "\x7D\x30\xFA\xA6", 4) == 0)
  {
    for (u32 i = 0; i < 7; ++i)
    {
      if (BE32(code + i * 4) != kSyscall[i])
        Fatal("vector %04x: unknown system call handler (word %u: %08x)\n", vector, i, BE32(code + i * 4));
    }
    g_cpu.gpr[9] = s_spr[SPR_HID0];
    g_cpu.gpr[10] = g_cpu.gpr[9] | 8;
    Rfi();
    return;
  }
  // The SDK's stub (OSExceptionVector, __OSEVStart..__OSEVEnd) word by word as OSExceptionInit
  // copies it; 0 marks the words that differ per copy or per region (the debugger hook nop, the
  // li r3,N, OSDefaultExceptionHandler's address).
  static const u32 kStubWords[] = {
      0x7C9043A6, 0x808000C0, 0x9064000C, 0x7C7042A6, 0x90640010, 0x90A40014, 0xA06401A2,
      0x60630002, 0xB06401A2, 0x7C600026, 0x90640080, 0x7C6802A6, 0x90640084, 0x7C6902A6,
      0x90640088, 0x7C6102A6, 0x9064008C, 0x7C7A02A6, 0x90640198, 0x7C7B02A6, 0x9064019C,
      0x7C651B78, 0,          0x7C6000A6, 0x60630030, 0x7C7B03A6, 0,          0x808000D4,
      0x54A507BD, 0x40820014, 0,          0,          0x7CBA03A6, 0x4C000064, 0x546515BA,
      0x80A53000, 0x7CBA03A6, 0x4C000064,
  };
  for (u32 i = 0; i < sizeof(kStubWords) / 4; ++i)
  {
    if (kStubWords[i] != 0 && BE32(code + i * 4) != kStubWords[i])
      Fatal("vector %04x holds unknown code (word %u: %08x)\n", vector, i, BE32(code + i * 4));
  }
  if (BE32(code + 0x58) != 0x60000000)
    Fatal("vector %04x has the debugger hook installed\n", vector);
  const u32 li = BE32(code + 0x68);
  if ((li & 0xFFFF0000u) != 0x38600000u)
    Fatal("vector %04x: no li r3,N at its number slot (%08x)\n", vector, li);
  const u32 number = li & 0xFFFF;
  const u32 lis = BE32(code + 0x78), addi = BE32(code + 0x7C);
  const u32 default_handler = ((lis & 0xFFFF) << 16) + static_cast<u32>(static_cast<s16>(addi & 0xFFFF));

  CPUState& c = g_cpu;
  s_spr[SPR_SPRG0] = c.gpr[4];
  const u32 context = Read32(0x800000C0);  // OSPhysicalContext (a physical address)
  Write32(context + 0x0C, c.gpr[3]);
  Write32(context + 0x10, c.gpr[4]);
  Write32(context + 0x14, c.gpr[5]);
  Write16(context + 0x1A2, Read16(context + 0x1A2) | 2);
  Write32(context + 0x80, c.cr);
  Write32(context + 0x84, c.lr);
  Write32(context + 0x88, c.ctr);
  Write32(context + 0x8C, c.xer);
  Write32(context + 0x198, c.srr0);
  Write32(context + 0x19C, c.srr1);
  c.gpr[5] = c.srr1;
  c.srr1 = c.msr | 0x30;
  c.gpr[3] = number;
  c.gpr[4] = Read32(0x800000D4);  // OSCurrentContext
  if (c.gpr[5] & 2)  // MSR[RI]: recoverable, take the OS handler from __OSExceptionTable
    c.srr0 = Read32(0x80003000 + number * 4);
  else
    c.srr0 = default_handler;
  c.gpr[5] &= 2;  // rlwinm. r5,r5,0,30,30
  Rfi();
}
}  // namespace

bool LoadModule(const char* path)
{
#ifdef _WIN32
  HMODULE handle = LoadLibraryA(path);
  if (!handle)
  {
    Log("[cpu] cannot load %s: error %lu\n", path, GetLastError());
    return false;
  }
  auto get = reinterpret_cast<StaticRecompGetModuleFn>(
      reinterpret_cast<void*>(GetProcAddress(handle, STATICRECOMP_GET_MODULE_SYMBOL)));
  const auto* sine = reinterpret_cast<const u64*>(reinterpret_cast<void*>(GetProcAddress(handle, "skies_sine_counters")));
  const auto* vertices = reinterpret_cast<const u64*>(reinterpret_cast<void*>(GetProcAddress(handle, "skies_vertices_counters")));
#else
  void* handle = dlopen(path, RTLD_NOW | RTLD_LOCAL);
  if (!handle)
  {
    Log("[cpu] cannot load %s: %s\n", path, dlerror());
    return false;
  }
  auto get = reinterpret_cast<StaticRecompGetModuleFn>(dlsym(handle, STATICRECOMP_GET_MODULE_SYMBOL));
  const auto* sine = static_cast<const u64*>(dlsym(handle, "skies_sine_counters"));
  const auto* vertices = static_cast<const u64*>(dlsym(handle, "skies_vertices_counters"));
#endif
  if (!get)
  {
    Log("[cpu] %s has no %s\n", path, STATICRECOMP_GET_MODULE_SYMBOL);
    return false;
  }
  const StaticRecompModuleDesc* desc = get();
  if (!desc || desc->abi_version != STATICRECOMP_ABI_VERSION ||
      desc->cpu_abi_version != GXRUNTIME_CPU_ABI_VERSION || desc->cpu_state_size != sizeof(CPUState))
  {
    Log("[cpu] %s: ABI mismatch (module abi %u cpu %u size %u; host abi %u cpu %u size %zu)\n", path,
        desc ? desc->abi_version : 0, desc ? desc->cpu_abi_version : 0, desc ? desc->cpu_state_size : 0,
        STATICRECOMP_ABI_VERSION, GXRUNTIME_CPU_ABI_VERSION, sizeof(CPUState));
    return false;
  }
#if defined(__linux__) && !defined(__ANDROID__)
  const char* hint = std::getenv("SKIES_HINT_CODE");
  if (hint && !std::strcmp(hint, "1"))
    HintModuleCode(reinterpret_cast<const void*>(get));
#endif
  s_module = desc;
  s_sine = sine;
  s_vertices = vertices;
  Log("[cpu] module %s for %s: %u code ranges, %u chunks, entry %08x\n", path, desc->game_id,
      desc->num_code_ranges, desc->num_chunk_ranges, desc->entry_point);
  return true;
}

u8* LockedCache()
{
  return s_locked_cache;
}

// The module's chunk hashes against the DOL in RAM (FNV-1a 64 of each chunk's original text, as
// RecompCore's SMC check): a module built for another DOL (a different game patch) would run the
// wrong code. Most chunks must match (a test's DOL may differ in a few), with exact all of them: two
// releases' game patches differ in only 80 to 90 of the 5,460 chunks.
bool VerifyModule(bool exact)
{
  u32 matched = 0, checked = 0;
  for (u32 i = 0; i < s_module->num_chunk_ranges; ++i)
  {
    const StaticRecompRange& chunk = s_module->chunk_ranges[i];
    const u64 expected = s_module->chunk_hashes ? s_module->chunk_hashes[i] : 0;
    const u8* bytes = RamPtr(chunk.start, chunk.end - chunk.start);
    if (expected == 0 || !bytes)
      continue;
    u64 hash = 0xCBF29CE484222325ull;
    for (u32 k = 0; k < chunk.end - chunk.start; ++k)
      hash = (hash ^ bytes[k]) * 0x100000001B3ull;
    ++checked;
    matched += hash == expected;
  }
  Log("[cpu] module chunks matching the DOL: %u of %u\n", matched, checked);
  if (matched < checked - (exact ? 0 : checked / 50))
  {
    Log("[cpu] the module was built for another DOL (another game patch?)\n");
    return false;
  }
  return true;
}

// A legacy US ws_frame_end called the retrace wait instead of tail-calling it.
// A Dolphin state inside that wait can still have the old wrapper on the stack.
// Only relocate a live, matching frame when the new patch has the same epilogue.
static u32 LegacyFrameEndSlot()
{
  if (std::strcmp(ModuleGameId(), "GEAE8P") != 0 || Read32(0x80001dd4) != 0x481da64d)
    return 0;
  // Restore f31, r30, LR and the 32-byte stack frame, then return.
  constexpr u32 epilogue[] = {0xcbe10018, 0x83c10010, 0x80010024,
                              0x38210020, 0x7c0803a6, 0x4e800020};
  for (u32 i = 0; i < 6; ++i)
    if (Read32(0x80001dd8 + 4 * i) != epilogue[i])
      return 0;

  u32 sp = g_cpu.gpr[1];
  for (unsigned depth = 0; depth < 24; ++depth)
  {
    if ((sp & 7) || sp < 0x80003100 || sp > 0x80000000u + RAM_SIZE - 40)
      break;
    const u32 next = Read32(sp);
    if (next <= sp)
      break;
    if (Read32(sp + 4) == 0x80001dd8 && next == sp + 32 && Read32(next + 4) == 0x801dcd6c)
      return sp + 4;
    sp = next;
  }
  return 0;
}

// The pace of the five playable people: the way in a picture with the stick fully pushed, and from which way on they run and
// jog. The European disc has 1.2 times America's for its 50 Hz, which the game patch puts right in the DOL
// (widescreen.json, ws65); a state made before that brings the old words back, in the table and in the player's copies.
static void RestoreWalk(const std::vector<u8>& dol)
{
  if (DiscHeader()[3] != 'P')
    return;
  constexpr u32 TABLE = 0x802E4170, ROWS = 5, ROW = 0xA4, FIRST = 0x94;
  constexpr u32 COPIES[] = {0x8034AB40, 0x8034AB44, 0x8034AB48, 0x8034AB4C};
  for (u32 i = 0; i < 11; ++i)
  {
    const u32 offset = BE32(dol.data() + 0x1C + i * 4), address = BE32(dol.data() + 0x64 + i * 4),
              size = BE32(dol.data() + 0xAC + i * 4);
    if (TABLE < address || TABLE - address >= size || size - (TABLE - address) < ROWS * ROW ||
        u64{offset} + size > dol.size())
      continue;
    u32 changed = 0;
    for (u32 word = 0; word < ROWS * 3; ++word)
    {
      const u32 at = TABLE + word / 3 * ROW + FIRST + word % 3 * 4, ours = BE32(dol.data() + offset + (at - address));
      const u32 theirs = Read32(at);
      if (theirs == ours)
        continue;
      Write32(at, ours);
      ++changed;
      // None of the old words is one of the new, so no copy changes twice
      for (const u32 copy : COPIES)
        if (Read32(copy) == theirs)
          Write32(copy, ours);
    }
    if (changed)
      Log("[cpu] state load: %u walking speeds of the European disc's 50 Hz put right\n", changed);
    return;
  }
}

// After a state load (the Dolphin build's RestoreBootDolCode): a state carries the guest code of the
// DOL it was made with, and an update patches the game's DOL anew (the module is built from the new
// one), so an older state brings old code back. Where the DOL's text sections differ from RAM they are
// put back, with its sections below the usual DOL start (0x80003100), where the game patch keeps
// code and data of its own. Nothing changes when RAM already matches.
void CpuRestoreBootDol()
{
  const std::vector<u8>& dol = DiscDol();
  if (dol.size() < 0x100)
    return;
  RestoreWalk(dol);
  const auto be32 = [&](u32 at) { return BE32(dol.data() + at); };
  struct Section
  {
    u32 offset, address, size;
  };
  const auto fits = [&](const Section& sec) {
    return sec.size != 0 && sec.address >= 0x80000000u && sec.address - 0x80000000u <= RAM_SIZE &&
           sec.size <= RAM_SIZE - (sec.address - 0x80000000u) && u64{sec.offset} + sec.size <= dol.size();
  };
  u32 restored = 0;
  for (u32 i = 0; i < 7; ++i)
  {
    const Section sec{be32(i * 4), be32(0x48 + i * 4), be32(0x90 + i * 4)};
    if (!fits(sec))
      continue;
    u8* dst = g_ram + (sec.address - 0x80000000u);
    if (sec.address == 0x80001900 && sec.size >= 0x4f0)
    {
      // Compare all six instructions against the incoming text before replacing RAM.
      const u8* code = dol.data() + sec.offset;
      if (const u32 slot = LegacyFrameEndSlot();
          slot && std::memcmp(dst + 0x4d8, code + 0x4d8, 24) != 0 &&
          std::memcmp(dst + 0x4d8, code + 0x1bc, 24) == 0)
      {
        Write32(slot, 0x80001abc);
        Log("[cpu] state load: relocated legacy frame-end return\n");
      }
    }
    if (std::memcmp(dst, dol.data() + sec.offset, sec.size) != 0)
    {
      std::memcpy(dst, dol.data() + sec.offset, sec.size);
      ++restored;
    }
  }
  if (restored == 0)
    return;
  // The patch's data goes back to its defaults with them, but not the words that describe what is running in
  // the state: nothing sets them again until the game gets there (the same places in every patch of version
  // 0B, all three discs).
  struct Kept
  {
    u32 address, size;
  };
  static constexpr Kept KEPT[] = {
      {0x80002A08, 0x10},  // the picture's shape as applied: the state's projection fits it (the first picture)
      {0x80002B9C, 0x0D},  // battle speed's counts, the data already scaled, "a ship battle is running"
      {0x80002BE0, 0x38},  // the running cutscene shot
  };
  const auto known = [] { return Read32(0x80002A00) == 0x57534346 && Read32(0x80002A04) == 0x0B; };
  const bool keep = known();
  u8 kept[0x10 + 0x0D + 0x38];
  if (keep)
  {
    u8* to = kept;
    for (const Kept& k : KEPT)
      to = std::copy_n(g_ram + (k.address - 0x80000000u), k.size, to);
  }
  for (u32 i = 0; i < 11; ++i)
  {
    const Section sec{be32(0x1C + i * 4), be32(0x64 + i * 4), be32(0xAC + i * 4)};
    if (sec.address < 0x80003100u && fits(sec))
      std::memcpy(g_ram + (sec.address - 0x80000000u), dol.data() + sec.offset, sec.size);
  }
  MenuApplyPicture();
  if (keep && known())
  {
    const u8* from = kept;
    for (const Kept& k : KEPT)
    {
      std::memcpy(g_ram + (k.address - 0x80000000u), from, k.size);
      from += k.size;
    }
  }
  Log("[cpu] state load: restored %u code section(s) of the boot DOL (the state was made with "
      "different code)\n",
      restored);
}

const char* ModuleGameId()
{
  return s_module ? s_module->game_id : "";
}

const TuningDisc& Tuning()
{
  static const TuningDisc* s_disc = nullptr;
  if (!s_disc && s_module)
    s_disc = FindTuningDisc(ModuleGameId());
  return s_disc ? *s_disc : TUNING_DISCS[0];
}

static void DecrementerDue(u64);

// Guest MEM1, page-aligned (a static array: MSVC has no std::aligned_alloc)
alignas(4096) static u8 s_ram_storage[RAM_SIZE];

// Debug: SKIES_WATCH=ADDR (hex) logs the block (and lr) after which the word at ADDR changed (the
// first 40 changes, or SKIES_WATCH_MAX). Read in CpuInit, not at static init (Android applies env.txt
// in main()), and kept a plain variable since Watch() runs after every block.
static u32 s_watch_address = 0;

void CpuInit()
{
  {
    const char* v = std::getenv("SKIES_WATCH");
    s_watch_address = v ? static_cast<u32>(std::strtoul(v, nullptr, 16)) : 0u;
  }
  std::memset(&g_cpu, 0, sizeof(g_cpu));
  std::memset(s_spr, 0, sizeof(s_spr));
  g_ram = s_ram_storage;
  std::memset(g_ram, 0, RAM_SIZE);
  CPUState& c = g_cpu;
  c.ram = g_ram;
  c.ram_size = RAM_SIZE;
  c.external_read = HookExternalRead;
  c.external_write = HookExternalWrite;
  c.external_read32 = HookExternalRead32;
  c.external_write32 = HookExternalWrite32;
  c.external_pointer = HookExternalPointer;
  c.instruction_fallback = HookInstructionFallback;
  c.host_call = nullptr;
  c.spr_read = HookSprRead;
  c.spr_write = HookSprWrite;
  c.cache_control = HookCacheControl;
  GatherPipeInstall(&c);
  // The state Dolphin's BS2 emulation leaves (Boot_BS2Emu.cpp SetupMSR / SetupHID)
  c.msr = PPC_MSR_RI | PPC_MSR_DR | PPC_MSR_IR | PPC_MSR_FP;
  s_spr[SPR_HID0] = 0x0011C464u;
  s_spr[SPR_HID1] = 0x80000000u;
  c.hid2 = 0xE0000000u;  // LSQE | WPE | PSE
  s_spr[SPR_WPAR] = 0x0C008000u;
  SchedRegister(EV_DEC, DecrementerDue);
}

// The registers up to the host's hooks (CPUState's pointers stay this run's), the SPRs, the
// locked cache and the decrementer / time base bookkeeping.
void CpuDoState(StateIO& p)
{
  p.DoBytes(&g_cpu, offsetof(CPUState, external_read));
  p.DoArray(s_spr, 1024);
  p.DoArray(s_locked_cache, sizeof(s_locked_cache));
  p.Do(s_external_asserted);
  p.Do(s_decrementer_pending);
  p.Do(s_dec_start_cycles);
  p.Do(s_dec_start_value);
  p.Do(s_tb_remainder);
  double left = static_cast<double>(s_overclock_left) / 4294967296.0;
  p.Do(left);
  if (p.Reading())
    s_overclock_left = left >= 0.0 && left < 1.0 ? static_cast<u64>(left * 4294967296.0) : 0;
  if (p.Reading())
  {
    g_cpu.downcount = 0;
    g_cpu.exception = 0;
    g_cpu.program_exception = 0;
    if (s_module && s_module->on_state_loaded)
      s_module->on_state_loaded(&g_cpu);
  }
}

u64 ModuleFingerprint()
{
  u64 hash = 0xCBF29CE484222325ull;
  const auto mix = [&](u64 value) {
    for (int i = 0; i < 8; ++i)
      hash = (hash ^ ((value >> (8 * i)) & 0xFF)) * 0x100000001B3ull;
  };
  if (!s_module)
    return 0;
  mix(s_module->entry_point);
  mix(s_module->num_chunk_ranges);
  for (u32 i = 0; i < s_module->num_chunk_ranges; ++i)
  {
    mix(s_module->chunk_ranges[i].start);
    mix(s_module->chunk_hashes ? s_module->chunk_hashes[i] : 0);
  }
  return hash;
}

u32 GetSpr(u16 spr)
{
  return s_spr[spr];
}
void SetSpr(u16 spr, u32 value)
{
  s_spr[spr] = value;
}

void SetIdlePc(u32 pc)
{
  s_idle_pc = pc;
}

void SetFrameWait(const FrameWait& wait)
{
  s_wait = wait;
  if (const char* v = std::getenv("SKIES_NO_WAIT_SKIP"); v && v[0] == '1')
    s_wait = {};  // A/B runs: the game runs its waits
}

void RequestQuit()
{
  s_quit = true;
}
bool QuitRequested()
{
  return s_quit;
}

void SetExternalInterrupt(bool asserted)
{
  s_external_asserted = asserted;
}

void RaiseDecrementer()
{
  s_decrementer_pending = true;
}

u32 DecrementerValue()
{
  return s_dec_start_value - static_cast<u32>((g_cycles - s_dec_start_cycles) / TIMER_RATIO);
}

// A Dolphin state's CPU: its PowerPCState as the Dolphin build's StaticRecompCore::SyncIn hands
// it to the same module (Dolphin's CR in its 64-bit field form, XER split in three, LR / CTR / SRRs /
// GQRs among the SPRs), its time base and decrementer from CoreTiming's fake start values, and the
// locked cache from its L1 cache memory.
void CpuFromDolphin(const DolphinState& d)
{
  constexpr u16 LR = 8, CTR = 9, DSISR = 18, DAR = 19, SRR0 = 26, SRR1 = 27, EAR = 282, GQR0 = 912,
                HID2 = 920;
  constexpr u32 EXCEPTION_DECREMENTER = 1;
  d.Array("ppc/ppcState/gpr", g_cpu.gpr, 32);
  u64 ps[64];
  d.Array("ppc/ppcState/ps", ps, 64);
  for (int i = 0; i < 32; ++i)
  {
    std::memcpy(&g_cpu.fpr[i], &ps[i * 2], 8);
    std::memcpy(&g_cpu.ps1[i], &ps[i * 2 + 1], 8);
  }
  d.Array("ppc/ppcState/spr", s_spr, 1024);
  g_cpu.pc = static_cast<u32>(d.U("ppc/ppcState/pc"));
  g_cpu.lr = s_spr[LR];
  g_cpu.ctr = s_spr[CTR];
  // ConditionRegister::GetField: LT and SO from bits 62 and 59, EQ when the low word is 0, GT when
  // the field is positive
  u64 cr_fields[8];
  d.Array("ppc/ppcState/cr_fields", cr_fields, 8);
  g_cpu.cr = 0;
  for (int i = 0; i < 8; ++i)
  {
    const u64 v = cr_fields[i];
    const u32 field = (static_cast<u32>(v >> 59) & 9) | (static_cast<u32>(v) == 0 ? 2u : 0u) |
                      (static_cast<s64>(v) > 0 ? 4u : 0u);
    g_cpu.cr |= field << (28 - i * 4);
  }
  g_cpu.xer = static_cast<u32>(d.U("ppc/ppcState/xer_stringctrl")) |
              static_cast<u32>(d.U("ppc/ppcState/xer_ca")) << 29 |
              static_cast<u32>(d.U("ppc/ppcState/xer_so_ov")) << 30;
  g_cpu.fpscr = static_cast<u32>(d.U("ppc/ppcState/fpscr"));
  g_cpu.msr = static_cast<u32>(d.U("ppc/ppcState/msr"));
  g_cpu.srr0 = s_spr[SRR0];
  g_cpu.srr1 = s_spr[SRR1];
  g_cpu.dar = s_spr[DAR];
  g_cpu.dsisr = s_spr[DSISR];
  g_cpu.ear = s_spr[EAR];
  g_cpu.hid2 = s_spr[HID2];
  d.Array("ppc/ppcState/sr", g_cpu.sr, 16);
  for (int i = 0; i < 8; ++i)
    g_cpu.gqr[i] = s_spr[GQR0 + i];
  g_cpu.reserve_addr = static_cast<u32>(d.U("ppc/ppcState/reserve_address"));
  g_cpu.reserve_valid = d.Bool("ppc/ppcState/reserve");
  // The module's own lookups start over (they cache nothing of the state's)
  std::memset(g_cpu.locked_cache_valid, 0, sizeof(g_cpu.locked_cache_valid));
  g_cpu.tlb_last_vps = g_cpu.tlb_last_index = 0;

  // SystemTimers: TB = start value + ticks since the start ticks / 12; DEC counts down from its
  // start value the same way
  const u64 now = d.Now();
  const u64 tb_ticks = now - d.U("coretiming/fake_TB_start_ticks");
  g_cpu.timebase = d.U("coretiming/fake_TB_start_value") + tb_ticks / TIMER_RATIO;
  s_tb_remainder = tb_ticks % TIMER_RATIO;
  s_dec_start_value = static_cast<u32>(d.U("coretiming/fake_dec_start_value"));
  s_dec_start_cycles = d.U("coretiming/fake_dec_start_ticks");
  s_decrementer_pending = (d.U("ppc/ppcState/Exceptions") & EXCEPTION_DECREMENTER) != 0;
  s_overclock_left = 0;
  const std::span<const u8> l1 = d.Bytes("hw/memory/l1_cache");
  if (l1.size() < sizeof(s_locked_cache))
    throw dsr::ParseError("the state's L1 cache is smaller than the locked cache");
  std::memcpy(s_locked_cache, l1.data(), sizeof(s_locked_cache));

  g_cpu.downcount = 0;
  g_cpu.exception = 0;
  g_cpu.program_exception = 0;
  if (s_module && s_module->on_state_loaded)
    s_module->on_state_loaded(&g_cpu);
}

static void DecrementerDue(u64)
{
  s_decrementer_pending = true;
}

void DecrementerWritten()
{
  // As Dolphin's SystemTimers::DecrementerSet: count down from the written value; the
  // exception comes when it passes zero (bit 31 set).
  const u32 value = s_spr[SPR_DEC];
  s_dec_start_cycles = g_cycles;
  s_dec_start_value = value;
  Deschedule(EV_DEC);
  if ((value & 0x80000000u) == 0)
    Schedule(EV_DEC, static_cast<u64>(value) * TIMER_RATIO, DecrementerDue);
}

// (kept out of Watch: with it the compiler made every dispatch a call)
SKIES_RARE static void WatchChanged(u32 pc, u32 address)
{
  static u32 last = Read32(address);
  static int logged = 0;
  static const int most = [] {
    const char* v = std::getenv("SKIES_WATCH_MAX");
    return v ? std::atoi(v) : 40;
  }();
  const u32 now = Read32(address);
  if (now != last && logged < most)
  {
    ++logged;
    Log("[watch] %08x: %08x -> %08x after block %08x (now pc %08x, lr %08x, %.3f s)\n", address,
        last, now, pc, g_cpu.pc, g_cpu.lr, static_cast<double>(g_cycles) / CPU_HZ);
  }
  last = now;
}

inline void Watch(u32 pc)
{
  if (s_watch_address)
    WatchChanged(pc, s_watch_address);
}

// Guest time jumps to `when` (a wait skip): the cycle count and the timebase move as if the code
// had run till then.
void SkipTo(CPUState& c, u64 when)
{
  const u64 skip = when - g_cycles;
  g_cycles = when;
  s_tb_remainder += skip;
  c.timebase += s_tb_remainder / TIMER_RATIO;
  s_tb_remainder %= TIMER_RATIO;
}

// At the frame-end wait with nothing to do: the loop's head, the loader entered from the loop, or
// the return from it, while the retrace count is the last handled one and the loader's queue is
// empty. With interrupts off the count can't move, so the loop runs as it is.
// LoadWait: the loops that ask the drive or a file for its state until it is done, their places in tuning_disc.h (USA
// addresses here): a file's next part (0x801C6578 and 0x801C6EA0, and the game patch's unpack_wait), music and sound banks
// (music_wait.h has three of the calls; it knows a few files and jumps to the event itself, this takes the rest), the sound
// system's start, the frame-end wait on a packed file, and MusyX's full queue. They only look: a trip that leaves every
// register as it was and takes as long as the one before is the same again until the next event, so whole trips are
// skipped up to just before it. Not while Start + B + X are held: 0x801DBF94 times those for the reset.
// And the loops that wait for the memory card (0x801A2564 and two more). They read the clock too, for the reset button
// (OSGetResetButtonState), but with the button up nothing of it is left at a trip's end; with it down or just let go the time
// since stays in r7, so no two trips are the same. Their place is the return from the look at the button: only a function that
// turns interrupts on comes back through the main loop. SKIES_CARD_WAIT=0: these run as they are.
// SKIES_LOAD_WAIT=0 turns it off.
u64 g_processor_cycles = 0;  // run, not skipped

struct LoadWait
{
  CPUState state;
  u64 tick = 0, end = 0, runs = 0, step = 0, trips = 0, card_trips = 0;
  u32 site = 0;
  bool known = false;  // state is this place's

  // All but the clock
  bool Same(const CPUState& c) const
  {
    constexpr size_t clock = offsetof(CPUState, timebase), after = clock + sizeof(c.timebase);
    const auto *a = reinterpret_cast<const char*>(&c), *b = reinterpret_cast<const char*>(&state);
    return std::memcmp(a, b, clock) == 0 && std::memcmp(a + after, b + after, sizeof(c) - after) == 0;
  }

  bool Skip(CPUState& c, u32 pc, u64 dispatches)
  {
    // At 3x and 4x (the processor clocked up) in its own cycles, before they become the clock's
    const u64 took = g_processor_cycles - tick, ran = dispatches - runs;
    // Compared where it is and copied only when it changed: this runs at every trip until one is skipped
    const bool here = site == pc, kept = here && known && Same(c);
    const bool same = kept && end == g_next_event;
    const bool again = same && took == step >> 16 && ran == (step & 0xffff);
    step = same && ran < 0x10000 ? took << 16 | ran : 0;
    if (here && !kept)
      std::memcpy(&state, &c, sizeof(state));
    known = here;
    site = pc;
    end = g_next_event;
    tick = g_processor_cycles;
    runs = dispatches;
    if (!again || !took || took >> 24)
      return false;
    // As many as end before the event
    const u64 left = std::min<u64>(g_next_event - g_cycles, 1u << 30);
    u64 turns, cycles;
    if (g_overclock != 1.0f)
    {
      const u64 turn = took * OverclockShare();
      turns = ((left << 32) - 1 - s_overclock_left) / turn;
      s_overclock_left += turns * turn;
      cycles = s_overclock_left >> 32;
      s_overclock_left &= 0xffffffff;
    }
    else
    {
      turns = (left - 1) / took;
      cycles = turns * took;
    }
    if (!turns)
      return false;
    SkipTo(c, g_cycles + cycles);
    trips += turns;
    return true;
  }
};
// Its places: two 64-bit filters first, as the main loop asks at every return of a function. (One alone let about a
// quarter of them through to the search.)
struct LoadWaits
{
  u32 places[16] = {};
  u64 filter = 0, filter_high = 0;
  u32 asks[2] = {}, queue = 0, card = 0;

  // The game patch's unpack_wait (unpack.c): it moves with the patch, so from the game's call to it (USA 0x801C6DF0) to the
  // return from its first question. 0: not there. (A number here went stale once, and nothing said so.)
  static u32 PatchedWait(const TuningDisc& disc)
  {
    const auto target = [](u32 pc) {
      const u32 word = Read32(pc);
      return word >> 26 == 18 && (word & 3) == 1 ? pc + static_cast<u32>(static_cast<s32>(word << 6) >> 6 & ~3) : 0;
    };
    const u32 start = target(0x801c6df0 + disc.decoder_shift);
    for (u32 pc = start; pc >= 0x80003100 && pc < 0x81000000 && pc < start + 0x200; pc += 4)
    {
      if (target(pc) == disc.read_state)
        return pc + 4;
    }
    Log("[loadwait] the game patch's wait isn't where it is looked for: not skipped\n");
    return 0;
  }

  void Setup(const TuningDisc& disc)
  {
    u32 n = 0;
    places[n++] = PatchedWait(disc);
    for (const u32 pc : disc.load_wait)
      places[n++] = pc;
    for (const u32 pc : disc.music_wait)
      places[n++] = pc;
    for (const u32 pc : disc.waits)
      places[n++] = pc;
    for (const u32 pc : disc.card_wait)
      places[n++] = pc;
    // By type: to clang the size of a reference parameter's member is no constant
    static_assert(1 + std::extent_v<decltype(TuningDisc::load_wait)> + std::extent_v<decltype(TuningDisc::music_wait)> +
                      std::extent_v<decltype(TuningDisc::waits)> + std::extent_v<decltype(TuningDisc::card_wait)> ==
                  std::extent_v<decltype(LoadWaits::places)>);
    asks[0] = disc.drive_state;
    asks[1] = disc.read_state;
    const char* option = std::getenv("SKIES_CARD_WAIT");
    card = option && std::string_view(option) == "0" ? 0 : disc.reset_look;
    queue = disc.sound_queue;
    filter = 1ull << (queue >> 2 & 63);
    filter_high = 1ull << (queue >> 8 & 63);
    for (const u32 pc : places)
      filter |= 1ull << (pc >> 2 & 63), filter_high |= 1ull << (pc >> 8 & 63);
  }

  // c.lr == pc: just back from the call before it
  bool At(const CPUState& c, u32 pc) const
  {
    if (!(filter >> (pc >> 2 & 63) & filter_high >> (pc >> 8 & 63) & 1))
      return false;
    if (pc == queue)
      return true;
    if (std::find(std::begin(places), std::end(places), pc) == std::end(places))
      return false;
    const u32 call = Read32(pc - 4);  // bl
    const u32 to = pc - 4 + (static_cast<s32>(call << 6) >> 6 & ~3);
    if ((call & 0xfc000003) != 0x48000001)
      return false;
    // The card: only with the button up (0), and not after a reset that asked for one of the games on a disc (the low six
    // bits): then the button counts as pressed for a moment at a time on the clock, which no register tells before. That the
    // card is still busy needs no look: its answer comes with an event, and then no trip counts as the same
    if (to == card)
      return c.gpr[3] == 0 && (Read8(0x800030e3) & 0x3f) == 0;
    return c.gpr[3] != 0 && (to == asks[0] || to == asks[1]);
  }
};

// What a speed-up looks for in the game's code can move with the game patch; then it only stops acting, and nobody is told
// (LoadWaits::PatchedWait: weeks). One line at the start that every test asks for: each place in tuning_disc.h, and each call the
// game patch takes over for the menu, still is what the program takes it for. (SKIES_PLACES_BREAK=1, a test of the line itself: one isn't.)
void LogPlaces(const TuningDisc& disc, const LoadWaits& waits)
{
  u32 right = 0, all = 0;
  const auto check = [&](const char* what, u32 pc, bool ok) {
    static const bool wrong = std::getenv("SKIES_PLACES_BREAK") != nullptr;
    ok = ok && !(wrong && all == 0);
    ++all;
    right += ok;
    if (!ok)
      Log("[places] %s at %08x isn't what the program knows\n", what, pc);
  };
  const auto called = [](u32 back) -> u32 {  // by the call before BACK; 0: none there
    const u32 word = back ? Read32(back - 4) : 0;
    return (word & 0xfc000003) == 0x48000001 ? back - 4 + static_cast<u32>(static_cast<s32>(word << 6) >> 6 & ~3) : 0;
  };
  for (const u32 pc : waits.places)
    check("a wait for the drive or the memory card", pc,
          called(pc) == disc.drive_state || called(pc) == disc.read_state || called(pc) == disc.reset_look);
  for (u32 i = 0; i < 3; ++i)
    check("a music wait", disc.music_wait[i], Read32(disc.music_wait[i] - 4) == disc.music_call[i]);
  for (u32 i = 0; i < 2; ++i)
    check("a stream header's wait", disc.dsp_wait[i], Read32(disc.dsp_wait[i] - 4) == disc.dsp_call[i] &&
          Read32(disc.dsp_wait[i]) == 0x2c03ffff && Read32(disc.dsp_wait[i] + 4) == 0x41820008);
  check("the sound queue's wait", disc.sound_queue, Read32(disc.sound_queue) == 0x4bfffe90);  // b, back to the loop's top
  check("the frame's end", disc.poll, called(disc.poll) == 0x801c6248 + disc.decoder_shift && Read32(disc.poll + 16) == 0x4180ffe8);
  check("a script's sound bank", disc.script_bank, called(disc.script_bank) == disc.bank_load);
  // Where the menu's camera, battle speed and title hang (menu.cpp HOOK_SITE), and the call the unpatched game has there
  struct Hook
  {
    const char* what;
    u32 at[3], unpatched[3];
  };
  static constexpr Hook HOOKS[] = {
      {"the camera's hook", {0x8022D910, 0x80230BB0, 0x8022D494}, {0x4bfff8e9, 0x4bfff8e9, 0x4bfff8e9}},
      {"the battle speed's hook", {0x800C207C, 0x800C2430, 0x800C2064}, {0x4819cc49, 0x4819efd5, 0x4819c711}},
      {"the title's hook", {0x801DC350, 0x801DDFDC, 0x801DC170}, {0x4804c6d1, 0x4804dc89, 0x4804c625}}};
  const u32 region = &disc == &TUNING_DISCS[1] ? 1 : &disc == &TUNING_DISCS[2] ? 2 : 0;
  for (const Hook& hook : HOOKS)
  {
    const u32 to = called(hook.at[region] + 4);  // a function: it keeps its return first
    check(hook.what, hook.at[region], to >= 0x80003100 && Read32(to) == 0x7c0802a6 && Read32(hook.at[region]) != hook.unpatched[region]);
  }
  Log("[places] %u of %u as expected\n", right, all);
}
constexpr u32 RESET_BUTTONS = 0x1600;

bool InFrameWait(const CPUState& c, u32 pc)
{
  if (s_wait.head == 0 || !(c.msr & PPC_MSR_EE))
    return false;
  if (pc != s_wait.head && pc != s_wait.after_loader && !(pc == s_wait.loader && c.lr == s_wait.after_loader))
    return false;
  return Read32(s_wait.counter) == Read32(s_wait.last) && Read32(s_wait.queue) == 0;
}

// A dispatch's cycles on the game's clock
inline void Charge(CPUState& c, u64 cycles)
{
  g_processor_cycles += cycles;
  if (g_overclock != 1.0f)
  {
    // The speed options' overclock (menu.cpp): the same code in fewer guest cycles
    s_overclock_left += cycles * OverclockShare();
    cycles = s_overclock_left >> 32;
    s_overclock_left &= 0xffffffff;
  }
  g_cycles += cycles;
  s_tb_remainder += cycles;
  c.timebase += s_tb_remainder / TIMER_RATIO;
  s_tb_remainder %= TIMER_RATIO;
}

// SKIES_COPY_LOOP=verify: what copyloop.h would do for one dispatch, against what the module does
struct CopyCheck
{
  bool armed = false;
  CPUState want;
  u32 at = 0, count = 0;
  std::array<u8, 4096> bytes;
  void Predict(const copyloop::Loop& loop, const CPUState& c)
  {
    count = loop.bytes;
    if (count > bytes.size())
      return;
    armed = true;
    at = (loop.step > 0 ? c.gpr[6] + 1 : c.gpr[6] - count) & 0x01FFFFFFu;
    std::array<u8, 4096> before;
    std::memcpy(before.data(), g_ram + at, count);
    std::memcpy(&want, &c, sizeof(want));
    copyloop::Copy(loop, want, g_ram, count);
    want.downcount = c.downcount - static_cast<s64>(loop.cycles);
    std::memcpy(bytes.data(), g_ram + at, count);
    std::memcpy(g_ram + at, before.data(), count);
  }
  void PredictSearch(const CPUState& c)
  {
    std::memcpy(&want, &c, sizeof(want));
    const u32 cycles = copyloop::SearchOnce(want, g_ram);
    want.downcount = c.downcount - static_cast<s64>(cycles);
    armed = cycles != 0;
    copyloop::search_dispatches += armed;
    at = count = 0;
  }
  void Compare(u32 pc, const CPUState& c)
  {
    if (!armed)
      return;
    ++copyloop::checked;
    if (!std::memcmp(&want, &c, sizeof(want)) && !std::memcmp(bytes.data(), g_ram + at, count))
      return;
    if (++copyloop::errors > 4)
      return;
    size_t k = 0;
    while (k < sizeof(c) && reinterpret_cast<const u8*>(&want)[k] == reinterpret_cast<const u8*>(&c)[k])
      ++k;
    Log("[copyloop] differs at %08x: state byte %u of %u, memory %s, pc %08x, %u bytes\n", pc, static_cast<unsigned>(k),
        static_cast<unsigned>(sizeof(c)), std::memcmp(bytes.data(), g_ram + at, count) ? "differs" : "same", c.pc, count);
  }
};

// A dispatch at one of copyloop.h's loops that the module does itself: the first one of a loop (how much it does), the
// last one, and all of them with verify. In a function of its own to keep all this out of RunCpu's loop.
#if defined(_MSC_VER) && !defined(__clang__)
__declspec(noinline)
#else
__attribute__((noinline))
#endif
void DispatchCopy(CPUState& c, u32 pc, copyloop::Loop* copy)
{
  const copyloop::Before before{c.gpr[4], c.gpr[6], c.gpr[5]};
  CopyCheck check;
  if (copyloop::mode == 2)
  {
    if (pc == copyloop::SEARCH)
      check.PredictSearch(c);
    else if (copy->bytes && c.gpr[5] > copy->bytes && copyloop::Usable(*copy, c, copy->bytes))
      check.Predict(*copy, c);
  }
  if (!s_module->dispatch(&c, pc))
    Fatal("no recompiled code at %08x\n", pc);
  const s64 charge = -c.downcount;
  if (copy)
    copyloop::Learn(*copy, before, c, charge);
  check.Compare(pc, c);
  c.downcount = 0;
  Charge(c, charge > 0 ? static_cast<u64>(charge) : 1);
  c.exception = 0;
  c.program_exception = 0;
}

// A dispatch at cacheloop.h's loop that the module does itself: the first one, the last one of a range, all with verify
#if defined(_MSC_VER) && !defined(__clang__)
__declspec(noinline)
#else
__attribute__((noinline))
#endif
void DispatchCacheLines(CPUState& c, u32 pc)
{
  const u32 address = c.gpr[3], count = c.ctr;
  const bool check = cacheloop::mode == 2 && cacheloop::Whole(c);
  CPUState want;
  if (check)
  {
    std::memcpy(&want, &c, sizeof(want));
    cacheloop::Turn(want, cacheloop::turns);
    want.downcount = c.downcount - static_cast<s64>(cacheloop::cycles);
  }
  if (!s_module->dispatch(&c, pc))
    Fatal("no recompiled code at %08x\n", pc);
  const s64 charge = -c.downcount;
  cacheloop::Learn(address, count, c, charge);
  if (check)
  {
    ++cacheloop::checked;
    if (std::memcmp(&want, &c, sizeof(want)) && ++cacheloop::errors <= 4)
      Log("[cacheloop] differs: from %08x, %u lines left; now %08x, %u, pc %08x\n", address, count, c.gpr[3], c.ctr, c.pc);
  }
  c.downcount = 0;
  Charge(c, charge > 0 ? static_cast<u64>(charge) : 1);
  c.exception = 0;
  c.program_exception = 0;
}

// SKIES_VERTEX_LOOP=verify: a dispatch where vertexloop.h could take over
#if defined(_MSC_VER) && !defined(__clang__)
__declspec(noinline)
#else
__attribute__((noinline))
#endif
void CheckVertices(CPUState& c, u32 pc)
{
  vertexloop::Check check;
  check.Predict(c, g_ram);
  if (!s_module->dispatch(&c, pc))
    Fatal("no recompiled code at %08x\n", pc);
  check.Compare(c, g_ram);
  const s64 charge = -c.downcount;
  c.downcount = 0;
  Charge(c, charge > 0 ? static_cast<u64>(charge) : 1);
  c.exception = 0;
  c.program_exception = 0;
}

// SKIES_PART_SEARCH=verify: a dispatch where partsearch.h could take over
#if defined(_MSC_VER) && !defined(__clang__)
__declspec(noinline)
#else
__attribute__((noinline))
#endif
void CheckPartSearch(CPUState& c, u32 pc)
{
  partsearch::Check check;
  check.Predict(c, g_ram);
  if (!s_module->dispatch(&c, pc))
    Fatal("no recompiled code at %08x\n", pc);
  check.Compare(c, g_ram);
  const s64 charge = -c.downcount;
  c.downcount = 0;
  Charge(c, charge > 0 ? static_cast<u64>(charge) : 1);
  c.exception = 0;
  c.program_exception = 0;
}

// SKIES_REVERB_LOOP=verify: a dispatch at the reverb's loop, or the second one of a go
#if defined(_MSC_VER) && !defined(__clang__)
__declspec(noinline)
#else
__attribute__((noinline))
#endif
void CheckReverb(CPUState& c, u32 pc)
{
  if (pc == reverbloop::place.top)
    reverbloop::check.Predict(c, g_ram);
  if (!s_module->dispatch(&c, pc))
    Fatal("no recompiled code at %08x\n", pc);
  const s64 charge = -c.downcount;
  c.downcount = 0;
  reverbloop::check.Compare(c, g_ram, charge);
  Charge(c, charge > 0 ? static_cast<u64>(charge) : 1);
  c.exception = 0;
  c.program_exception = 0;
}

// The reverb's whole goes from its loop's top, as many as lie before the next event: the number of dispatches they stand for
#if defined(_MSC_VER) && !defined(__clang__)
__declspec(noinline)
#else
__attribute__((noinline))
#endif
u32 RunReverb(CPUState& c)
{
  reverb::State state;
  if (!reverb::Take(c, g_ram, state))
  {
    ++reverbloop::declined;
    return 0;
  }
  reverb::Written written;
  u32 done = 0;
  while (g_cycles < g_next_event)
  {
    const reverb::Go go = reverb::Plan(state, reverbloop::place);
    if (!go.slices)
      break;
    // The event may not lie between the two slices: the module would let it in there
    const u64 first = g_overclock == 1.0f ? go.cycles[0] : (s_overclock_left + go.cycles[0] * OverclockShare()) >> 32;
    if (go.slices == 2 && g_cycles + first >= g_next_event)
      break;
    if (!reverb::Do(state, go, written))
    {
      ++reverbloop::declined;
      break;
    }
    for (u32 i = 0; i < go.slices; ++i)
      Charge(c, go.cycles[i]);
    done += go.slices;
    ++reverbloop::goes;
  }
  if (done)
    reverb::Give(c, g_ram, state);
  reverbloop::dispatches += done;
  reverbloop::turns += state.turns;
  return done;
}

// One dispatch of the module, as it is
inline void RunModule(CPUState& c, u32 pc)
{
  if (!s_module->dispatch(&c, pc))
    Fatal("no recompiled code at %08x\n", pc);
  Watch(pc);

  // The module's per-block cycle charges, at least one cycle per dispatch.
  const s64 charge = -c.downcount;
  c.downcount = 0;
  Charge(c, charge > 0 ? static_cast<u64>(charge) : 1);

  // The module already moved pc/msr/srr to the vector; the flags only report it.
  c.exception = 0;
  c.program_exception = 0;

  // The scheduler's idle spin (game ini StaticRecompIdlePC): nothing can change until the next
  // event, so time jumps there. After a dispatch, not before: the spin's own code checks the run
  // queue (an interrupt may have readied a thread) and turns interrupts on.
  if (c.pc == s_idle_pc && s_idle_pc != 0 && g_next_event > g_cycles && g_next_event != ~0ull)
    SkipTo(c, g_next_event);
}

// Every place the main loop looks for by its address
void AddPlaces(const TuningDisc& disc, const LoadWaits& waits)
{
  const char* env = std::getenv("SKIES_PLACES_FILTER");
  if (env && env[0] == '0')
    s_special.rows.fill(~0ull);
  for (const u32 pc : {s_wait.head, s_wait.loader, s_wait.after_loader, disc.poll, waits.queue, copyloop::SEARCH, cacheloop::top,
                       reverbloop::place.top, reverbloop::place.edge, vertexloop::edge})
    s_special.Add(pc);
  for (const u32 pc : disc.dsp_wait)
    s_special.Add(pc);
  for (const u32 pc : disc.music_wait)
    s_special.Add(pc);
  for (const u32 pc : waits.places)
    s_special.Add(pc);
  for (const copyloop::Loop& loop : copyloop::loops)
    s_special.Add(loop.pc);
  for (const u32 pc : vertexloop::tops)
    s_special.Add(pc);
  if (partsearch::start)
  {
    s_special.Add(partsearch::start);
    s_special.Add(partsearch::start + partsearch::TOP);
  }
}

void RunCpu()
{
  CPUState& c = g_cpu;
  copyloop::Setup();
  cacheloop::Setup();
  partsearch::Setup();
  vertexloop::Setup();
  reverbloop::Setup();
  dsphle::soundblocks::Setup();
  if (s_module->on_state_loaded)
    s_module->on_state_loaded(&c);
  u64 pollTick=0,pollRuns=0,pollEnd=0,pollStride=0,folded=0;
  u32 pollKey=0;
  static LoadWait s_load_wait;
  const char* load_option = std::getenv("SKIES_LOAD_WAIT");
  const TuningDisc& disc = Tuning();
  const bool load_wait = !(load_option && load_option[0] == '0') && FindTuningDisc(ModuleGameId());
  LoadWaits waits;
  waits.Setup(disc);
  if (FindTuningDisc(ModuleGameId()))
    LogPlaces(disc, waits);
  AddPlaces(disc, waits);
#if defined(__ANDROID__) && defined(SKIES_STANDALONE_AURORA)
  const u32 area_entry = MinimapAreaEntry();
  // The module can yield inside the layer loop, even between the last
  // layer and the arrow. Cover the whole region through the last visibility
  // read. The task is in r3 at entry and r30 here on all three discs.
  constexpr u32 area_begin = 0x2a8, area_end = 0x358;
  s_special.Add(area_entry);
  for (u32 offset = area_begin; offset <= area_end; offset += 4)
    s_special.Add(area_entry + offset);
#endif
  u64 dispatches = 0;
  while (!s_quit)
  {
    // A save state taken or put back here, between dispatches (not while a piece of a set stands in a copy's place)
    if (g_state_request && !TwinDrawing())
      StateRun();
    if (g_next_event <= g_cycles)
      RunDue();

    // External interrupts and the decrementer, when the guest has them enabled.
    if (c.msr & PPC_MSR_EE)
    {
      if (s_external_asserted)
        TakeInterrupt(0x500);
      else if (s_decrementer_pending)
      {
        s_decrementer_pending = false;
        TakeInterrupt(0x900);
      }
    }

    const u32 pc = c.pc;
    if (pc < 0x3000)
    {
      RunVector(pc);
      Watch(pc);
      continue;
    }

    // None of the places below: nearly every one of the millions of dispatches a second
    if (!s_special.Maybe(pc)) [[likely]]
    {
      RunModule(c, pc);
      ++dispatches;
      continue;
    }

#if defined(__ANDROID__) && defined(SKIES_STANDALONE_AURORA)
    const u32 area_offset = pc - area_entry;
    if (area_offset == 0 || (area_offset >= area_begin && area_offset <= area_end))
    {
      ScopedAreaDisplay display(c.gpr[area_offset == 0 ? 3 : 30]);
      RunModule(c, pc);
      ++dispatches;
      continue;
    }
#endif

    if (dspwait::deadline &&
        dspwait::wait(disc, c, pc, g_cycles, g_next_event, [](u32 a) { return Read32(a); }))
    {
      SkipTo(c, g_next_event);
      continue;
    }

    // The game's frame-end wait (SetFrameWait), while nothing it looks at can change before the next
    // event: time jumps there before the loop runs (a dispatch spins up to the module's step budget,
    // ~2048 loop turns, before it returns).
    if (g_next_event > g_cycles && g_next_event != ~0ull && InFrameWait(c, pc))
    {
      SkipTo(c, g_next_event);
      ++s_wait_skips;
      continue;
    }

    if ((pc == disc.music_wait[0] || pc == disc.music_wait[1] || pc == disc.music_wait[2] ||
         (pc == disc.poll && s_wait.after_loader == pc)) &&
        g_overclock_yields)
      g_overclock = 1.0f;  // until the next pad poll (menu.cpp)

    if ((pc == disc.music_wait[0] || pc == disc.music_wait[1] || pc == disc.music_wait[2]) &&
        (!musicwait::voice || (g_overclock == 1.0f && !s_watch_address)) &&
        musicwait::wait(disc, c, pc, g_cycles, g_next_event, [](u32 a) { return Read32(a); }, dispatches))
    {
      SkipTo(c, musicwait::target(g_cycles, g_next_event, disc));
      continue;
    }

    if (c.lr == pc && load_wait && waits.At(c, pc) && !s_watch_address && (c.msr & PPC_MSR_EE) &&
        g_next_event > g_cycles && g_next_event != ~0ull)
    {
      const u32 pads = Read32(disc.pad_now);
      if (!pads || Read32(pads) != RESET_BUTTONS)
      {
        const u64 before = s_load_wait.trips;
        if (s_load_wait.Skip(c, pc, dispatches) &&
            std::find(std::begin(disc.card_wait), std::end(disc.card_wait), pc) != std::end(disc.card_wait))
          s_load_wait.card_trips += s_load_wait.trips - before;
      }
    }

    // Fold whole repeat trips and stop strictly before the next event.
    if (pc == disc.poll && s_wait.after_loader == pc && c.lr == pc &&
        g_overclock == 1.0f && !s_watch_address && (c.msr & PPC_MSR_EE) &&
        g_next_event > g_cycles && g_next_event != ~0ull &&
        Read32(s_wait.counter) == Read32(s_wait.last))
    {
      const u32 q = Read32(s_wait.queue);
      const bool drive = q >= 0x80004000 && q <= 0x817fff00 && !(q & 3) && Read32(q+132) == 0 && Read32(q+76) != 0 &&
                         Read32(q+68) != 1 && Read32(q) == 3 && Read32(q+16) == 1 && Read32(s_wait.queue+4) == 1;
      const u8 state = drive ? Read8(q+92) : 0;
      if (state == 7)
      {
        // The next part of a packed file: a trip like the one before, as at the loading loops
        if (load_wait)
          s_load_wait.Skip(c, pc, dispatches);
      }
      else if (state == 2 || state == 4)
      {
        const auto key = q | (state >> 1);
        const auto step = g_cycles - pollTick;
        static const bool poll_trace = std::getenv("SKIES_POLL_TRACE") != nullptr;
        if (poll_trace && key == pollKey)
          Log("[poll] %u: %llu dispatches, %llu cycles\n", state, static_cast<unsigned long long>(dispatches - pollRuns),
              static_cast<unsigned long long>(step));
        const bool same = key == pollKey && pollEnd == g_next_event &&
                          dispatches == pollRuns+disc.drive_runs && step >= 90 && step <= 160;
        if (same && pollStride == step)
        {
          const auto turns = (g_next_event-g_cycles-1)/step;
          if (turns)
          {
            SkipTo(c, g_cycles+turns*step);
            folded += turns;
          }
        }
        pollStride = same ? step : 0;
        pollTick = g_cycles;
        pollEnd = g_next_event;
        pollRuns = dispatches;
        pollKey = key;
      }
    }
    // [copyloop.h] The game's memcpy: whole dispatches of its loop at once, up to the next event. Not the last one,
    // which returns to the caller.
    // (one compare for every other dispatch: there are millions a second)
    const bool copy_page = pc >> 12 == copyloop::PAGE;
    copyloop::Loop* const copy = copy_page ? copyloop::At(pc) : nullptr;
    if (copy && copy->bytes && copyloop::mode == 1 && !s_watch_address && c.gpr[5] > copy->bytes &&
        g_next_event > g_cycles && g_next_event != ~0ull)
    {
      const u32 most = (c.gpr[5] - 1) / copy->bytes;
      if (copyloop::Usable(*copy, c, most * copy->bytes))
      {
        u32 done = 0;
        do
        {
          Charge(c, copy->cycles);
          ++done;
        } while (done < most && g_cycles < g_next_event);
        copyloop::Copy(*copy, c, g_ram, done * copy->bytes);
        dispatches += done;
        ++copyloop::folds;
        copyloop::dispatches += done;
        continue;
      }
    }
    const bool search = copy_page && pc == copyloop::SEARCH && copyloop::search_here;
    if (search && copyloop::mode == 1 && !s_watch_address && g_next_event > g_cycles && g_next_event != ~0ull)
    {
      u64 done = 0;
      for (u32 cycles; g_cycles < g_next_event && (cycles = copyloop::SearchOnce(c, g_ram)) != 0; ++done)
        Charge(c, cycles);
      if (done)
      {
        dispatches += done;
        ++copyloop::search_goes;
        copyloop::search_dispatches += done;
        continue;
      }
    }
    if (copy_page && (copy || search))
    {
      DispatchCopy(c, pc, copy);
      ++dispatches;
      Watch(pc);
      continue;
    }

    // [cacheloop.h] The drawing buffer out of the cache, the same way
    if (pc == cacheloop::top && !s_watch_address)
    {
      const u32 most = cacheloop::mode == 1 && g_next_event > g_cycles && g_next_event != ~0ull ? cacheloop::Whole(c) : 0;
      if (most)
      {
        u32 done = 0;
        do
        {
          Charge(c, cacheloop::cycles);
          ++done;
        } while (done < most && g_cycles < g_next_event);
        cacheloop::Turn(c, done * cacheloop::turns);
        dispatches += done;
        ++cacheloop::goes;
        cacheloop::dispatches += done;
        continue;
      }
      DispatchCacheLines(c, pc);
      ++dispatches;
      Watch(pc);
      continue;
    }

    // [vertexloop.h] The model vertices' loops, the same way
    if (vertexloop::Here(pc) && !s_watch_address)
    {
      if (vertexloop::mode == 1 && g_next_event > g_cycles && g_next_event != ~0ull)
      {
        u64 done = 0;
        for (u32 cycles; vertexloop::Here(c.pc) && g_cycles < g_next_event && (cycles = vertexloop::Once(c, g_ram)) != 0; ++done)
          Charge(c, cycles);
        if (done)
        {
          dispatches += done;
          ++vertexloop::goes;
          vertexloop::dispatches += done;
          vertexloop::ends += !vertexloop::Here(c.pc);
          continue;
        }
      }
      if (vertexloop::mode == 2)
      {
        CheckVertices(c, pc);
        ++dispatches;
        continue;
      }
    }

    // [partsearch.h] A body part's question in a fight. One dispatch for one of the module's, so no event is passed.
    if (partsearch::Here(pc) && !s_watch_address)
    {
      if (partsearch::mode == 1)
      {
        if (const u32 cycles = partsearch::Once(c, g_ram))
        {
          Charge(c, cycles);
          ++dispatches;
          ++partsearch::dispatches;
          continue;
        }
        ++partsearch::left;
      }
      else
      {
        CheckPartSearch(c, pc);
        ++dispatches;
        continue;
      }
    }

    // [reverbloop.h] The sound driver's reverb, the same way
    if (pc == reverbloop::place.top && !s_watch_address)
    {
      if (reverbloop::mode == 1 && g_next_event > g_cycles && g_next_event != ~0ull)
        if (const u32 done = RunReverb(c))
        {
          dispatches += done;
          continue;
        }
      if (reverbloop::mode == 2)
      {
        CheckReverb(c, pc);
        ++dispatches;
        continue;
      }
    }
    else if (reverbloop::check.armed && pc == reverbloop::place.edge)
    {
      CheckReverb(c, pc);
      ++dispatches;
      continue;
    }

    RunModule(c, pc);
    ++dispatches;
  }
  Log("[mapfold] %llu trips\n", static_cast<unsigned long long>(folded));
  Log("[copyloop] mode %d: %u and %u bytes a dispatch, %llu dispatches in %llu goes; %llu checked, %llu differ\n", copyloop::mode,
      copyloop::loops[0].bytes, copyloop::loops[1].bytes, static_cast<unsigned long long>(copyloop::dispatches),
      static_cast<unsigned long long>(copyloop::folds), static_cast<unsigned long long>(copyloop::checked),
      static_cast<unsigned long long>(copyloop::errors));
  Log("[vertexloop] mode %d at %08x: %llu dispatches in %llu goes, %llu to the end; %llu checked, %llu differ\n", vertexloop::mode, vertexloop::tops[vertices::PLAIN],
      static_cast<unsigned long long>(vertexloop::dispatches), static_cast<unsigned long long>(vertexloop::goes), static_cast<unsigned long long>(vertexloop::ends),
      static_cast<unsigned long long>(vertexloop::checked), static_cast<unsigned long long>(vertexloop::errors));
  if (s_sine)
  {
    unsigned long long n[10];
    std::copy(s_sine, s_sine + 10, n);
    Log("[sine] mode %llu: %llu calls, %llu from the table, %llu kept, %llu late in a slice, %llu left; %llu differ\n", n[0], n[1], n[2], n[3],
        n[4], n[5], n[6]);
    if (n[6])
      Log("[sine] the first difference: kind %llu, angle %016llx, routine %08llx\n", n[7], n[8], n[9]);
  }
  if (s_vertices)
  {
    unsigned long long n[10];
    std::copy(s_vertices, s_vertices + 10, n);
    Log("[vertices] mode %llu: %llu calls, %llu whole, %llu to a slice's end, %llu handed on, %llu left; %llu differ\n", n[0], n[1], n[2], n[3],
        n[4], n[5], n[6]);
    if (n[6])
      Log("[vertices] the first difference: kind %llu, routine %08llx, %llu vertices\n", n[7], n[8], n[9]);
  }
  Log("[reverbloop] mode %d at %08x: %llu turns, %llu dispatches in %llu goes; %llu declined; %llu checked, %llu differ\n",
      reverbloop::mode, reverbloop::place.top, static_cast<unsigned long long>(reverbloop::turns),
      static_cast<unsigned long long>(reverbloop::dispatches), static_cast<unsigned long long>(reverbloop::goes),
      static_cast<unsigned long long>(reverbloop::declined), static_cast<unsigned long long>(reverbloop::checked),
      static_cast<unsigned long long>(reverbloop::errors));
  Log("[cacheloop] mode %d at %08x: %u lines a dispatch, %llu dispatches in %llu goes; %llu checked, %llu differ\n",
      cacheloop::mode, cacheloop::top, cacheloop::turns, static_cast<unsigned long long>(cacheloop::dispatches),
      static_cast<unsigned long long>(cacheloop::goes), static_cast<unsigned long long>(cacheloop::checked),
      static_cast<unsigned long long>(cacheloop::errors));
  Log("[partsearch] mode %d at %08x: %llu dispatches, %llu entries, the longest list %u; %llu left; %llu checked, %llu differ\n",
      partsearch::mode, partsearch::start, static_cast<unsigned long long>(partsearch::dispatches),
      static_cast<unsigned long long>(partsearch::entries), partsearch::longest, static_cast<unsigned long long>(partsearch::left),
      static_cast<unsigned long long>(partsearch::checked), static_cast<unsigned long long>(partsearch::errors));
  Log("[soundblocks] mode %d: %llu pieces with %llu samples, %llu samples alone; %llu checked, %llu differ\n",
      dsphle::soundblocks::mode, static_cast<unsigned long long>(dsphle::soundblocks::pieces),
      static_cast<unsigned long long>(dsphle::soundblocks::samples), static_cast<unsigned long long>(dsphle::soundblocks::singles),
      static_cast<unsigned long long>(dsphle::soundblocks::checked), static_cast<unsigned long long>(dsphle::soundblocks::errors));
  Log("[copyloop] heap search: %llu dispatches in %llu goes\n", static_cast<unsigned long long>(copyloop::search_dispatches),
      static_cast<unsigned long long>(copyloop::search_goes));
  Log("[places] in use: the edge %llu by the patch, %llu by us; cuts held %llu in scenes, %llu in battles\n",
      static_cast<unsigned long long>(g_in_use.edge_patch), static_cast<unsigned long long>(g_in_use.edge_own),
      static_cast<unsigned long long>(g_in_use.held_scene), static_cast<unsigned long long>(g_in_use.held_battle));
  Log("[loadwait] %llu trips, %llu of them at the memory card\n", static_cast<unsigned long long>(s_load_wait.trips),
      static_cast<unsigned long long>(s_load_wait.card_trips));
  Log("[entrywait] %llu skips\n", static_cast<unsigned long long>(musicwait::entry_skips));
  Log("[tuning] acted: music on return %llu, music on entry %llu, voices %llu, headers %llu, %s, %s\n",
      static_cast<unsigned long long>(musicwait::return_skips),
      static_cast<unsigned long long>(musicwait::entry_skips - musicwait::voice_skips),
      static_cast<unsigned long long>(musicwait::voice_skips), static_cast<unsigned long long>(dspwait::skips),
      DspTuningReport().c_str(), DiTuningReport().c_str());
  Log("[cpu] stopped after %llu dispatches (%llu fallback instructions, %llu wait skips), %llu cycles (%.2f s guest)\n",
      static_cast<unsigned long long>(dispatches), static_cast<unsigned long long>(s_fallback_instructions),
      static_cast<unsigned long long>(s_wait_skips), static_cast<unsigned long long>(g_cycles),
      static_cast<double>(g_cycles) / CPU_HZ);
}
}  // namespace host
