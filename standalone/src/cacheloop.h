// The game throws its drawing buffer of 1.5 MB out of the data cache once a picture: 47,088 turns of three instructions,
// 368 dispatches. No cache is modelled here, so a turn does nothing but move the address and count, and still each one was
// a call out of the module. Whole dispatches of that loop are done here at once, as in copyloop.h: the same registers, cycles and
// number of dispatches, never past the next event. How much one dispatch does is taken from the module's first one.
// The last one, which returns to the caller, stays the module's.
// SKIES_CACHE_LOOP=0 turns it off, =verify compares each dispatch with the module's own.
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "host.h"

#include <array>
#include <cstdlib>
#include <cstring>

namespace host::cacheloop
{
constexpr u32 LINE = 32, USER_MODE = 0x4000;  // (in user mode the instruction would raise an exception)
constexpr std::array<u32, 3> PLACES = {0x80232E54, 0x802360F4, 0x802329D8};  // USA, Europe, Japan
constexpr std::array<u32, 3> CODE = {0x7C001BAC, 0x38630020, 0x4200FFF8};    // dcbi 0,r3 / addi r3,r3,32 / bdnz back
inline u32 top = 0;                // this disc's loop; 0: not found, or off
inline u32 turns = 0, cycles = 0;  // one dispatch from the top back to it; 0: not seen yet
inline int mode = 0;               // 0 off, 1 on, 2 verify
inline u64 goes = 0, dispatches = 0, checked = 0, errors = 0;

inline void Setup()
{
  const char* env = std::getenv("SKIES_CACHE_LOOP");
  mode = env && env[0] == '0' ? 0 : env && !std::strcmp(env, "verify") ? 2 : 1;
  top = turns = cycles = 0;
  for (const u32 place : PLACES)
  {
    bool same = mode != 0;
    for (u32 i = 0; i < CODE.size(); ++i)
      same = same && Read32(place + i * 4) == CODE[i];
    if (same)
      top = place;
  }
}

// How many whole dispatches are left before the one that ends the loop (a count of 0 means 2^32 turns: the module's)
inline u32 Whole(const CPUState& c)
{
  return turns && c.ctr > turns && !(c.msr & USER_MODE) ? (c.ctr - 1) / turns : 0;
}

inline void Turn(CPUState& c, u32 count)
{
  c.gpr[3] += count * LINE;
  c.ctr -= count;
}

// A dispatch of the module went from the top to the top, `before` it the address and the count
inline void Learn(u32 address, u32 count, const CPUState& c, s64 charge)
{
  const u32 done = count - c.ctr;
  if (turns || c.pc != top || c.ctr == 0 || c.ctr >= count || charge <= 0 || c.gpr[3] - address != done * LINE)
    return;
  turns = done;
  cycles = static_cast<u32>(charge);
}
}  // namespace host::cacheloop
