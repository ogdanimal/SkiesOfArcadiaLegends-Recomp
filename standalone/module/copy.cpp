// SPDX-License-Identifier: GPL-3.0-or-later
// The game's memcpy (0x80005520 on every disc) copies byte by byte. This does a time slice's bytes at once (but the copy's last
// one) and lets the recompiled routine go on from there, with the registers, flags and cycles of the bytes done; so the
// slices end where they did. In the Linux x86-64 module only: SKIES_COPY=1, which the Steam Deck tuning sets
// (standalone/src/deck_profile.cpp). Anything out of the ordinary is left to the routine. Linked with
// -Wl,--wrap=func_80005500,--wrap=func_80005500_budget (tools/module-linux.sh); tools/sa-affine-test.sh compares the two.
#include "chain.h"
#include "parts.h"
#include "moderngekko/cpu_state.h"
#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <cstring>

extern "C" void (*g_mem_write_journal)(uint32_t, uint32_t, void*);
// (see parts.h)
extern "C" __attribute__((visibility("hidden"))) void __real_func_80005500_budget(CPUState*, uint64_t*, uint64_t);

namespace
{
static_assert(sizeof(CPUState) == 3560);
constexpr uint32_t ENTRY = 0x80005520, UP = 0x80005538, DOWN = 0x8000555c;
constexpr uint32_t RAM = 0x80000000, RAM_SIZE = 24 * 1024 * 1024;
using namespace chain;

bool InRam(uint32_t first, uint32_t size)
{
  return first >= RAM && first - RAM < RAM_SIZE && size <= RAM_SIZE - (first - RAM);
}

// Where the recompiled routine goes on
uint64_t Copy(CPUState& c, uint64_t* chain, uint64_t route)
{
  uint32_t at = static_cast<uint32_t>(route), from = c.gpr[4], to = c.gpr[6], left = c.gpr[5];
  if (at != ENTRY && at != UP && at != DOWN)
    return route;
  const uint64_t back = chain[BACK];
  uint64_t pending = chain[PENDING];
  if (at == ENTRY)
  {
    // Its 8 instructions up to the loop
    at = from < c.gpr[3] ? DOWN : UP;
    from = at == UP ? from - 1 : from + left;
    to = at == UP ? c.gpr[3] - 1 : c.gpr[3] + left;
    pending += 8;
  }
  if (left < 2 || left > RAM_SIZE || g_mem_write_journal || c.host_call || !c.ram || c.ram_size != RAM_SIZE ||
      c.reserve_valid || c.exception || chain[CYCLES] > MOST_CYCLES || pending > MOST_CYCLES - chain[CYCLES] ||
      back > MOST_BACK)
    return route;
  const uint32_t n = static_cast<uint32_t>(std::min<uint64_t>(
      {left - 1, (MOST_CYCLES - chain[CYCLES] - pending) / 4 + 1, MOST_BACK - back}));
  if (n == 0)
    return route;
  const uint32_t source = at == UP ? from + 1 : from - n, target = at == UP ? to + 1 : to - n;
  if (!InRam(source, n) || !InRam(target, n))
    return route;
  // Onto bytes it still has to read, it repeats them
  if (at == UP ? target > source && target - source < n : target < source && source - target < n)
    return route;
  std::memmove(c.ram + (target - RAM), c.ram + (source - RAM), n);
  const uint32_t step = at == UP ? n : 0u - n;
  c.gpr[0] = c.ram[(at == UP ? target + n - 1 : target) - RAM];
  c.gpr[4] = from + step;
  c.gpr[5] = left - n;
  c.gpr[6] = to + step;
  c.cr = (c.cr & 0x0fffffffu) | ((4u | c.xer >> 31) << 28);
  c.xer |= 0x20000000u;
  chain[BACK] = back + n;
  chain[PENDING] = pending + 4 * n;
  return (route & 0xffffffff00000000ull) | at;
}
}  // namespace

extern "C" __attribute__((visibility("hidden"))) uint64_t SkiesCopyRoute(CPUState* cpu, uint64_t* chain, uint64_t route)
{
  static const bool use = [] {
    const char* option = std::getenv("SKIES_COPY");
    return option && std::strcmp(option, "1") == 0;
  }();
  return use ? Copy(*cpu, chain, route) : route;
}

extern "C" __attribute__((visibility("hidden"))) void __wrap_func_80005500_budget(CPUState*, uint64_t*, uint64_t);
#if !defined(SKIES_PRESERVE_NONE) || !defined(__x86_64__)  // (else calls.S has it; elsewhere only the test compiles this)
extern "C" void __wrap_func_80005500_budget(CPUState* cpu, uint64_t* chain, uint64_t route)
{
  __real_func_80005500_budget(cpu, chain, SkiesCopyRoute(cpu, chain, route));
}
#endif

// What the dispatcher calls: every slice after the first comes in here
extern "C" __attribute__((visibility("hidden"))) void __wrap_func_80005500(CPUState* cpu)
{
  uint64_t chain[chain::WORDS] = {};
  parts::Call(__wrap_func_80005500_budget, cpu, chain, uint64_t(cpu->lr & ~3u) << 32 | cpu->pc);
}
