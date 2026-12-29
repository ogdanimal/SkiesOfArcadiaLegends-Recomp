// The time slices that begin at the top of the reverb's loop (reverb.h has the turns): the module hands control back every 256 cycles, 3 or 4
// samples. Whole goes from the top to the top are done here at once, as in vertexloop.h: the same registers, memory, cycles and number of
// dispatches, never past the next event. The start of a call, its last turns and all that is out of the ordinary stay the module's.
// SKIES_REVERB_LOOP=0 turns it off, =verify compares each go with the module's own.
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "host.h"  // (before the next one: its CPUState has the types' short names)

#include "reverb.h"

#include <cstdlib>
#include <cstring>

namespace host::reverbloop
{
inline reverb::Place place{};  // this disc's; top 0: not here, or off
inline int mode = 0;           // 0 off, 1 on, 2 verify
inline u64 goes = 0, dispatches = 0, turns = 0, declined = 0, checked = 0, errors = 0;

inline void Setup()
{
  const char* env = std::getenv("SKIES_REVERB_LOOP");
  mode = env && env[0] == '0' ? 0 : env && !std::strcmp(env, "verify") ? 2 : 1;
  place = {};
  for (const auto& disc : reverb::PLACES)
  {
    u64 hash = 0xcbf29ce484222325ull;
    for (u32 i = 0; i < reverb::INSTRUCTIONS && mode; ++i)
      hash = (hash ^ Read32(disc.top + i * 4)) * 0x100000001b3ull;
    if (hash == reverb::CODE)
      place = disc;
  }
}

// SKIES_REVERB_LOOP=verify: what this would do for one go, against the one or two dispatches of the module
struct Check
{
  bool armed = false;
  u32 slice = 0, stack = 0;
  reverb::Go go;
  reverb::Written written;
  std::array<u32, reverb::Written::MOST> after;
  u32 stack_after = 0;
  CPUState want;

  void Predict(const CPUState& c, u8* ram)
  {
    reverb::State s;
    armed = false;
    slice = 0;
    if (!reverb::Take(c, ram, s))
    {
      ++declined;
      return;
    }
    go = reverb::Plan(s, place);
    if (!go.slices)
      return;
    if (!reverb::Do(s, go, written))
    {
      ++declined;
      return;
    }
    std::memcpy(&want, &c, sizeof(want));
    u8* const word = reverb::At(ram, stack = c.gpr[1] + reverb::STACK + 4);
    const u32 before = reverb::Get(word);
    reverb::Give(want, ram, s);
    stack_after = reverb::Get(word);
    reverb::Put(word, before);
    for (u32 i = 0; i < written.count; ++i)
      std::memcpy(&after[i], written.at[i], 4);
    // (Back counts down, and the places are needed again)
    const u32 count = written.count;
    written.Back();
    written.count = count;
    armed = true;
    ++checked;
  }
  // After a dispatch that took `cycles`
  void Compare(const CPUState& c, const u8* ram, s64 cycles)
  {
    if (!armed)
      return;
    const u32 part = slice++;
    const bool last = slice == go.slices;
    armed = !last;
    const char* what = cycles != static_cast<s64>(go.cycles[part]) ? "cycles" : c.pc != (last ? place.top : place.edge) ? "place" : nullptr;
    u32 at = 0;
    if (!what && last)
    {
      want.timebase = c.timebase;  // (moved on between the two)
      want.downcount = c.downcount;
      while (at < sizeof(c) && reinterpret_cast<const u8*>(&want)[at] == reinterpret_cast<const u8*>(&c)[at])
        ++at;
      if (at < sizeof(c))
        what = "state byte";
      for (u32 i = 0; i < written.count && !what; ++i)
        if (std::memcmp(&after[i], written.at[i], 4))
          what = "memory", at = i;
      if (!what && reverb::Get(ram + (stack & 0x01ffffffu)) != stack_after)
        what = "stack";
    }
    if (!what)
      return;
    armed = false;
    if (++errors <= 4)
      Log("[reverbloop] differs: %s %u, slice %u of %u, %u turns, %lld cycles for %u, pc %08x\n", what, at, part + 1, go.slices, go.turns,
          static_cast<long long>(cycles), go.cycles[part], c.pc);
  }
};
inline Check check;
}  // namespace host::reverbloop
