// In a fight the game asks, for every body part of every fighter, whether an effect or a weapon wants that part's place: it
// walks a list and nearly always finds nobody. The question is always put through a pointer, so each one comes back to the
// dispatch loop: a dispatch of its own that only reads the list. It is answered here instead: the same registers, stack words and
// cycles, one dispatch at a time. When somebody is found, the module does the whole question.
// SKIES_PART_SEARCH=0 turns it off, =verify compares each dispatch with the module's own.
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "host.h"

#include <array>
#include <cstdlib>
#include <cstring>

namespace host::partsearch
{
constexpr std::array<u32, 3> PLACES = {0x8007629C, 0x800765B0, 0x800762E4};  // USA, Europe, Japan
constexpr u32 WORDS = 42, FOUND = 12, NOBODY = 33;  // words FOUND to NOBODY - 1: somebody was found, the module's
constexpr u32 HEAD = 7;                             // the word whose low half says where the list begins
constexpr u64 CODE = 0x5d00e4f22bd6b61cull;         // FNV-1a over the others, HEAD's low half as 0: the same on the three discs
constexpr u32 TOP = 0x24, RETURN = 0xA4;            // the loop's top and the last instruction, from the start
constexpr u32 PAGE = 0x80310000;                    // (in r4 afterwards)
// The module hands control back at the loop's top once a dispatch has taken 256 cycles
constexpr u32 BEFORE = 11, ENTRY = 6, AFTER = 7;    // cycles to the loop, for an entry, from the loop's end to the caller
constexpr u32 MOST_START = 41, MOST_TOP = 43;       // entries a dispatch does from the start (11 + 41 * 6), from the top (43 * 6)
inline u32 start = 0, head = 0;                     // this disc's; 0: not here, or off
inline int mode = 0;                                // 0 off, 1 on, 2 verify
inline u64 dispatches = 0, entries = 0, left = 0, checked = 0, errors = 0;  // left: the module's (somebody found, mostly)
inline u32 length = 0, longest = 0;                 // of the list, over all dispatches of a question

inline void Setup()
{
  const char* env = std::getenv("SKIES_PART_SEARCH");
  mode = env && env[0] == '0' ? 0 : env && !std::strcmp(env, "verify") ? 2 : 1;
  start = head = 0;
  for (const u32 place : PLACES)
  {
    u64 hash = 0xcbf29ce484222325ull;
    for (u32 i = 0; i < WORDS; ++i)
    {
      if (i < FOUND || i >= NOBODY)
        hash = (hash ^ (Read32(place + i * 4) & (i == HEAD ? 0xffff0000u : ~0u))) * 0x100000001b3ull;
    }
    if (mode == 0 || hash != CODE)
      continue;
    start = place;
    head = PAGE + static_cast<u32>(static_cast<s32>(static_cast<s16>(Read32(place + HEAD * 4) & 0xffff)));
  }
}

inline bool Here(u32 pc)
{
  return pc - start <= TOP && start && (pc == start || pc == start + TOP);
}

inline bool Plain(u32 address, u32 size)
{
  return address >= 0x80000000u && address <= 0x81800000u - size && !(address & 3);
}

inline u8* At(u8* ram, u32 address)
{
  return ram + (address & 0x01FFFFFFu);
}

inline void Put(u8* ram, u32 address, u32 value)
{
  u8* const p = At(ram, address);
  p[0] = static_cast<u8>(value >> 24);
  p[1] = static_cast<u8>(value >> 16);
  p[2] = static_cast<u8>(value >> 8);
  p[3] = static_cast<u8>(value);
}

// One dispatch from c.pc, where Here: its cycles, or 0 with the registers as they were: the module's. (The four stack words
// may be written then. The module writes the same ones at once.)
inline u32 Once(CPUState& c, u8* ram)
{
  const bool begins = c.pc == start;
  const u32 frame = begins ? c.gpr[1] - 16 : c.gpr[1];
  if (!Plain(frame, 24))
    return 0;
  const u32 caller = begins ? c.lr : BE32(At(ram, frame + 20));
  // A caller in the same 512 bytes as the return: the module would go on there without coming back
  if ((caller ^ (start + RETURN)) >> 9 == 0)
    return 0;
  if (begins)
  {
    Put(ram, frame, c.gpr[1]);
    Put(ram, frame + 20, c.lr);
    Put(ram, frame + 12, c.gpr[31]);
    Put(ram, frame + 8, c.gpr[30]);
  }
  const u32 part = begins ? c.gpr[3] : c.gpr[30];
  const u32 most = begins ? MOST_START : MOST_TOP;
  u32 entry = begins ? BE32(At(ram, head)) : c.gpr[31];
  if (!begins && entry == 0)
    return 0;  // (never at the loop's top)
  u32 whose = c.gpr[0], count = 0;
  while (entry != 0 && count < most)
  {
    if (!Plain(entry, 12))
      return 0;
    whose = BE32(At(ram, entry + 8));
    if (whose == part)
      return 0;
    entry = BE32(At(ram, entry));
    ++count;
  }

  if (begins)
  {
    c.gpr[4] = PAGE;
    length = 0;
  }
  length += count;
  longest = length > longest ? length : longest;
  entries += count;
  const u32 overflow = c.xer >> 31;
  const u32 cycles = (begins ? BEFORE : 0) + count * ENTRY;
  if (entry != 0)
  {
    c.gpr[0] = whose;
    c.gpr[1] = frame;
    c.gpr[30] = part;
    c.gpr[31] = entry;
    c.cr = (c.cr & 0x0FFFFFFFu) | (4 | overflow) << 28;  // more to come
    c.pc = start + TOP;
    return cycles;
  }
  c.gpr[0] = c.lr = caller;
  c.gpr[31] = BE32(At(ram, frame + 12));
  c.gpr[30] = BE32(At(ram, frame + 8));
  c.gpr[1] = frame + 16;
  c.cr = (c.cr & 0x0FFFFFFFu) | (2 | overflow) << 28;  // the end of the list
  c.pc = caller & ~3u;
  return cycles + AFTER;
}

// SKIES_PART_SEARCH=verify: what this would do for one dispatch, against what the module does
struct Check
{
  bool armed = false;
  u32 pc = 0, frame = 0;
  CPUState want;
  std::array<u8, 24> stack;

  void Predict(const CPUState& c, u8* ram)
  {
    std::memcpy(&want, &c, sizeof(want));
    pc = c.pc;
    frame = pc == start ? c.gpr[1] - 16 : c.gpr[1];
    if (!Plain(frame, 24))
      return;
    std::array<u8, 24> before;
    std::memcpy(before.data(), At(ram, frame), before.size());
    const u32 cycles = Once(want, ram);
    std::memcpy(stack.data(), At(ram, frame), stack.size());
    std::memcpy(At(ram, frame), before.data(), before.size());
    armed = cycles != 0;
    want.downcount = c.downcount - static_cast<s64>(cycles);
    checked += armed;
    left += !armed;
  }
  void Compare(const CPUState& c, u8* ram)
  {
    if (!armed)
      return;
    const bool memory = !std::memcmp(stack.data(), At(ram, frame), stack.size());
    if ((!std::memcmp(&want, &c, sizeof(want)) && memory) || ++errors > 4)
      return;
    size_t k = 0;
    while (k < sizeof(c) && reinterpret_cast<const u8*>(&want)[k] == reinterpret_cast<const u8*>(&c)[k])
      ++k;
    Log("[partsearch] differs at %08x: state byte %u of %u, stack %s, pc %08x\n", pc, static_cast<unsigned>(k),
        static_cast<unsigned>(sizeof(c)), memory ? "same" : "differs", c.pc);
  }
};
}  // namespace host::partsearch
