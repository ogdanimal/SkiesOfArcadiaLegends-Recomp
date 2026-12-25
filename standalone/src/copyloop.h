// The game's memcpy (0x80005520 on the three discs) copies byte by byte, and the module hands control back every 256
// cycles: 64 bytes a dispatch. A display list copies the GX state twice (0x4F8 bytes each), so an attack with effects
// copies 3 MB a picture that way, about a tenth of the game thread's time. Here whole dispatches of its two loops
// (forwards, backwards) are done at once: the same bytes, registers, cycles and number of dispatches, and never past
// the next event, so the game sees no difference. The length of a dispatch is taken from the module itself: the first
// one of a loop runs as before. SKIES_COPY_LOOP=0 turns all of it off, =verify compares each dispatch with the module's own.
//
// The heap's best-fit search (0x80005BD0, the same on the three discs) walks the whole list of free blocks, once per
// triangle of a model that breaks apart. It reads memory only; a dispatch ends at the loop's top once it has taken 256
// cycles or more, one per instruction. Done here the same way, but for the dispatch that comes to the list's end.
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "host.h"

#include <array>
#include <cstdlib>
#include <cstring>

namespace host::copyloop
{
// lbzu r0,1(r4) / stbu r0,1(r6) / addic. r5,r5,-1 / bne back; the other one with -1
struct Loop
{
  u32 pc;
  std::array<u32, 4> code;
  s32 step;
  u32 bytes = 0, cycles = 0;  // one dispatch from the loop's top back to it; 0: not seen yet
  bool here = false;          // this disc has it
};
inline std::array<Loop, 2> loops = {{{0x80005538, {0x8C040001, 0x9C060001, 0x34A5FFFF, 0x4082FFF4}, 1},
                                     {0x8000555C, {0x8C04FFFF, 0x9C06FFFF, 0x34A5FFFF, 0x4082FFF4}, -1}}};
constexpr u32 SEARCH = 0x80005BD0;
constexpr u32 PAGE = SEARCH >> 12;  // all three are in it
constexpr std::array<u32, 11> SEARCH_CODE = {0x80040008, 0x7C070000, 0x41810018, 0x7C070050, 0x7C050000, 0x4081000C,
                                             0x7C050378, 0x7C832378, 0x80840004, 0x28040000, 0x4082FFD8};
inline bool search_here = false;
inline u64 search_goes = 0, search_dispatches = 0;
inline int mode = 0;  // 0 off, 1 on, 2 verify
inline u64 folds = 0, dispatches = 0, checked = 0, errors = 0;

inline void Setup()
{
  const char* env = std::getenv("SKIES_COPY_LOOP");
  mode = env && env[0] == '0' ? 0 : env && !std::strcmp(env, "verify") ? 2 : 1;
  search_here = mode != 0;
  for (u32 i = 0; i < SEARCH_CODE.size(); ++i)
    search_here = search_here && Read32(SEARCH + i * 4) == SEARCH_CODE[i];
  for (Loop& loop : loops)
  {
    loop.bytes = loop.cycles = 0;
    loop.here = true;
    for (u32 i = 0; i < 4; ++i)
      loop.here = loop.here && Read32(loop.pc + i * 4) == loop.code[i];
  }
}

// One dispatch of the search from its top back to it: the registers after it, and its cycles. 0 (nothing changed): the
// list ends within it, or a block isn't in main memory, so the module does it.
inline u32 SearchOnce(CPUState& c, const u8* ram)
{
  const auto word = [ram](u32 at) {
    const u8* p = ram + (at & 0x01FFFFFFu);
    return static_cast<u32>(p[0]) << 24 | static_cast<u32>(p[1]) << 16 | static_cast<u32>(p[2]) << 8 | p[3];
  };
  const s32 wanted = static_cast<s32>(c.gpr[7]);
  u32 r0 = c.gpr[0], best = c.gpr[3], block = c.gpr[4], least = c.gpr[5], cycles = 0;
  while (cycles < 256)
  {
    if (block < 0x80000000u || block > 0x81800000u - 12 || (block & 3))
      return 0;
    r0 = word(block + 8);
    cycles += 6;
    if (wanted <= static_cast<s32>(r0))
    {
      r0 -= static_cast<u32>(wanted);
      cycles += 3;
      if (static_cast<s32>(least) > static_cast<s32>(r0))
        least = r0, best = block, cycles += 2;
    }
    block = word(block + 4);
    if (block == 0)
      return 0;
  }
  c.gpr[0] = r0;
  c.gpr[3] = best;
  c.gpr[4] = block;
  c.gpr[5] = least;
  return cycles;
}

inline Loop* At(u32 pc)
{
  for (Loop& loop : loops)
    if (loop.pc == pc)
      return loop.here && mode ? &loop : nullptr;
  return nullptr;
}

// Both ranges of `count` bytes in cached main memory: where the module reads and writes plain bytes
inline bool Plain(const Loop& loop, u32 from, u32 to, u32 count)
{
  const auto inside = [&](u32 before) {
    const u64 first = loop.step > 0 ? u64{before} + 1 : u64{before} - count;
    return first >= 0x80000000u && first + count <= 0x81800000u;
  };
  return inside(from) && inside(to);
}

// `count` bytes on from the loop's top, with the registers after it (r0 the last byte; the condition and carry bits are
// what the turn before left: more bytes to go)
inline void Copy(const Loop& loop, CPUState& c, u8* ram, u32 count)
{
  const u32 move = loop.step > 0 ? count : 0u - count;
  const u32 from = (loop.step > 0 ? c.gpr[4] + 1 : c.gpr[4] - count) & 0x01FFFFFFu;
  const u32 to = (loop.step > 0 ? c.gpr[6] + 1 : c.gpr[6] - count) & 0x01FFFFFFu;
  // (forwards only when the target is below the source, backwards when above: what memmove gives. Called straight at
  // the loop with other registers, bytes would repeat: Usable refuses it)
  std::memmove(ram + to, ram + from, count);
  c.gpr[4] += move;
  c.gpr[6] += move;
  c.gpr[5] -= count;
  c.gpr[0] = ram[loop.step > 0 ? to + count - 1 : to];
}

inline bool Usable(const Loop& loop, const CPUState& c, u32 count)
{
  if (!Plain(loop, c.gpr[4], c.gpr[6], count))
    return false;
  return loop.step > 0 ? c.gpr[6] <= c.gpr[4] || c.gpr[6] - c.gpr[4] >= count :
                         c.gpr[6] >= c.gpr[4] || c.gpr[4] - c.gpr[6] >= count;
}

// A dispatch of the module went from the loop's top to the loop's top: how much one does, once. Only when it was one
// copy all along (its two addresses and its count moved alike), not one that ended and another that began.
struct Before
{
  u32 from, to, left;
};
inline void Learn(Loop& loop, const Before& before, const CPUState& c, s64 charge)
{
  const u32 count = before.left - c.gpr[5], move = loop.step > 0 ? count : 0u - count;
  if (loop.bytes || c.pc != loop.pc || c.gpr[5] == 0 || c.gpr[5] >= before.left || charge <= 0 ||
      c.gpr[4] - before.from != move || c.gpr[6] - before.to != move)
    return;
  loop.bytes = count;
  loop.cycles = static_cast<u32>(charge);
}
}  // namespace host::copyloop
