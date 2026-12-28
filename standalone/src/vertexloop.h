// The time slices that begin inside a call of the game's three vertex routines (standalone/module/vertices.h has the routines): at the loop's top, or at
// the edge of the generated code inside a turn. The game's largest functions after PSMTXConcat: 7 to 9% of its thread.
// The module hands control back there every 256 cycles, 5 to 8 vertices. Whole dispatches are done here at once, as in copyloop.h: the same
// registers, memory and cycles, never past the next event. So is a call's last one: the vertices left, the saved registers
// and the return, where the module's dispatch ends too. The start of a call is the module's (standalone/module/vertices.cpp in a new one).
// SKIES_VERTEX_LOOP=0 turns it off, =verify compares each dispatch with the module's own.
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "host.h"  // (before the next one: its CPUState has the types' short names)

#include "../module/vertices.h"

#include <cstdlib>
#include <cstring>

namespace host::vertexloop
{
using namespace vertices;
struct Loop
{
  u32 instructions;
  u64 code;  // FNV-1a over them, the same on the three discs
};
constexpr std::array<Loop, KINDS> LOOPS = {{{32, 0x115099e3e5875e49ull}, {34, 0xb44a17239d0a2e71ull}, {66, 0x5997cee4cb52f3ceull}}};
constexpr u32 CONSTANT = 16;                           // WEIGHTS' one instruction with an address of the disc
inline const Place* places = nullptr;                  // this disc's; nullptr: not here, or off
inline u32 tops[KINDS] = {}, edge = 0, low = 0, span = 0;  // where such a slice begins, and the range they lie in
inline int mode = 0;                                   // 0 off, 1 on, 2 verify
inline u64 goes = 0, dispatches = 0, ends = 0, checked = 0, errors = 0;

inline void Setup()
{
  const char* env = std::getenv("SKIES_VERTEX_LOOP");
  mode = env && env[0] == '0' ? 0 : env && !std::strcmp(env, "verify") ? 2 : 1;
  places = nullptr;
  span = 0;
  for (const auto& disc : PLACES)
  {
    bool same = mode != 0;
    for (u32 kind = 0; kind < KINDS && same; ++kind)
    {
      u64 hash = 0xcbf29ce484222325ull;
      for (u32 i = 0; i < LOOPS[kind].instructions; ++i)
        hash = (hash ^ (Read32(disc[kind].Top() + i * 4) & (kind == WEIGHTS && i == CONSTANT ? 0xffff0000u : ~0u))) * 0x100000001b3ull;
      same = hash == LOOPS[kind].code;
    }
    if (!same)
      continue;
    places = disc;
    for (u32 kind = 0; kind < KINDS; ++kind)
      tops[kind] = disc[kind].Top();
    edge = Edge(disc[WORD]);
    low = tops[PLAIN];
    span = tops[WEIGHTS] - low + 4;
  }
}

inline bool Here(u32 pc)
{
  return pc - low < span && (pc == tops[PLAIN] || pc == tops[WORD] || pc == tops[WEIGHTS] || pc == edge);
}

// One dispatch from c.pc, where Here: its cycles, or 0 with nothing changed: the module's
inline u32 Once(CPUState& c, u8* ram)
{
  Walk walk;
  const u32 pc = c.pc;
  const bool done = pc == tops[PLAIN]     ? Slice<PLAIN>(c, ram, places[PLAIN], From::TOP, 0, 0, false, 0, walk)
                    : pc == tops[WEIGHTS] ? Slice<WEIGHTS>(c, ram, places[WEIGHTS], From::TOP, 0, 0, false, 0, walk)
                                          : Slice<WORD>(c, ram, places[WORD], pc == edge ? From::EDGE : From::TOP, 0, 0, false, 0, walk);
  return !done ? 0 : walk.cycles + (walk.stop == Walk::EDGE ? places[WORD].turn_edge : 0);
}

// SKIES_VERTEX_LOOP=verify: what this would do for one dispatch, against what the module does
struct Check
{
  bool armed = false;
  u32 pc = 0;
  CPUState want;
  Touched before, after;

  void Predict(const CPUState& c, u8* ram)
  {
    std::memcpy(&want, &c, sizeof(want));
    pc = c.pc;
    if (pc == tops[PLAIN])
      before.Of<PLAIN>(c, ram, false);
    else if (pc == tops[WEIGHTS])
      before.Of<WEIGHTS>(c, ram, false);
    else
      before.Of<WORD>(c, ram, false);
    before.Keep(ram);
    const u32 cycles = Once(want, ram);
    armed = cycles != 0;
    if (!armed)
      return;
    after = before;
    after.Keep(ram);
    before.Back(ram);
    want.downcount = c.downcount - static_cast<s64>(cycles);
    ends += !Here(want.pc);
    ++checked;
  }
  void Compare(const CPUState& c, const u8* ram)
  {
    const bool memory = after.Same(ram);
    if (!armed || (!std::memcmp(&want, &c, sizeof(want)) && memory) || ++errors > 4)
      return;
    size_t k = 0;
    while (k < sizeof(c) && reinterpret_cast<const u8*>(&want)[k] == reinterpret_cast<const u8*>(&c)[k])
      ++k;
    Log("[vertexloop] differs at %08x: state byte %u of %u, memory %s, pc %08x\n", pc, static_cast<unsigned>(k), static_cast<unsigned>(sizeof(c)),
        memory ? "same" : "differs", c.pc);
  }
};
}  // namespace host::vertexloop
