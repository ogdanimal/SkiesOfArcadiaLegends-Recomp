// The sound driver's reverb, the loop over one channel's 160 samples: 96,000 turns a second, also in menus, 3.7% of the game's
// thread on a phone. This file has the turns themselves and what a time slice of the module does with them; reverbloop.h joins it to the
// program. It needs nothing of the program, so it can be tested alone.
//
// A sample goes through three comb lines side by side, their sum through two all-pass lines, a low-pass and a third all-pass line, and
// is mixed with the sample itself. A line is a ring of singles in RAM with a place to write and a place to read.
//
// The same single operations in the same order. Every fused step rounds once: with the processor's own on ARM, in doubles elsewhere,
// where the product is exact and only an inexact sum half-way between two singles could round differently. Such a turn is the module's.
// So is any number that is neither zero nor between 2^-40 and 2^40: then all products are multiples of 2^-126, and nothing comes near
// the denormals, which have rules of their own.
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "../module/vertices.h"

#include <cmath>

namespace reverb
{
using vertices::At;
using vertices::Bits;
using vertices::Byte;
using vertices::Get;
using vertices::InRam;
using vertices::Put;
using vertices::Single;
using vertices::Word;

constexpr Word INSTRUCTIONS = 102;
constexpr uint64_t CODE = 0x19d5e083397464a1ull;  // FNV-1a over them, the same on the three discs
// The loop's top; an edge of the generated code's 512-byte parts inside the turn, and the cycles from the top to it (0: none)
struct Place
{
  Word top, edge, edge_cycles;
};
constexpr std::array<Place, 3> PLACES = {{{0x80286124, 0x80286200, 39}, {0x80288910, 0x80288A00, 44}, {0x80285BD4, 0, 0}}};
constexpr Word TURN = 80;        // cycles, and one more for each place that goes back to its line's start
constexpr Word MOST_TURNS = 8;   // in a go
constexpr Word MOST_LEFT = 4096;  // turns in a call: 159
constexpr Word LEAST = (127 - 40) << 23, INEXACT = 0x02000000, FRACTION = 0x00020000;

// Where the registers of a line are. The all-pass lines' addresses, and the third one's length, stand in the driver's record at r27.
struct Names
{
  Word write, read, length, held;
};
constexpr std::array<Names, 3> COMB = {{{21, 20, 25, 16}, {19, 18, 24, 17}, {17, 16, 23, 18}}};
constexpr std::array<Names, 3> PASS = {{{12, 11, 15, 19}, {10, 9, 14, 20}, {8, 7, 0, 21}}};
constexpr std::array<Word, 3> PASS_BASE = {0x0C, 0x20, 0x34};
constexpr Word LAST_LENGTH = 0x30, RECORD = 0x38, STACK = 0x58;

inline bool Unusual(float v) { return vertices::Unusual(v, LEAST); }

// a * b + c, rounded once. `tie`: here it may have been rounded the wrong way
inline float Fused(float a, float b, float c, bool& tie)
{
#ifdef SKIES_VERTEX_NEON
  (void)tie;
  return std::fma(a, b, c);
#else
  const double product = static_cast<double>(a) * b, added = c, sum = product + added;
  if ((std::bit_cast<uint64_t>(sum) & 0x1fffffffu) == 0x10000000u) [[unlikely]]
  {
    const double part = sum - product;  // what the sum lost, exactly (Knuth's two-sum)
    tie |= (product - (sum - part)) + (added - part) != 0;
  }
  return static_cast<float>(sum);
#endif
}

// What a go has written, to take it back
struct Written
{
  static constexpr Word MOST = MOST_TURNS * 7;
  Word count = 0;
  std::array<Byte*, MOST> at;
  std::array<Word, MOST> before;

  void operator()(Byte* to, Word value)
  {
    at[count] = to;
    std::memcpy(&before[count++], to, 4);
    Put(to, value);
  }
  void Back()
  {
    while (count)
    {
      --count;
      std::memcpy(at[count], &before[count], 4);
    }
  }
};

struct Line
{
  Byte* base;
  Word write, read, length;  // bytes
  float gain, held;          // held: what was read last

  void Store(float v, Written& out) const { out(base + write, Bits(v)); }
  void Load() { held = std::bit_cast<float>(Get(base + read)); }
  void Step()
  {
    write = write + 4 == length ? 0 : write + 4;
    read = read + 4 == length ? 0 : read + 4;
  }
  // The number of the turn, from 1, in which a place goes back for the first time
  Word First() const { return (length - std::max(write, read)) / 4; }
  Word Backs(Word turn) const  // how many of the two do in this one
  {
    return ((write / 4 + turn) % (length / 4) == 0) + ((read / 4 + turn) % (length / 4) == 0);
  }
};

// Everything the turns change, out of the registers
struct State
{
  std::array<Line, 3> comb, pass;
  Byte* sample;                       // the present one
  float next;                         // and its value
  float wet, dry, damp, low, scale;   // the mix, the low-pass and its last value, the factor before it
  Word left, turns;                   // the counter; done so far
  float input, direct, stored, mixed; // of the last turn: the sample, its share, into the last line, the sum
  Word word;                          // the sample after it
};

// One go: from the top back to the top, in one time slice or in two with the edge between them
struct Go
{
  Word turns = 0, slices = 0;
  std::array<Word, 2> cycles = {};
};

inline bool Apart(const Word (&fixed)[2][2], Word at, Word bytes)
{
  return vertices::Apart(at, bytes, fixed[0][0], fixed[0][1]) && vertices::Apart(at, bytes, fixed[1][0], fixed[1][1]);
}

// False: something is out of the ordinary, and the module does it
inline bool Take(const CPUState& c, Byte* ram, State& s)
{
  const Word record = c.gpr[27], stack = c.gpr[1] + STACK, samples = c.gpr[3];
  // (the pre-delay line in front of all this is off: "equal" in the last field)
  if (!(c.cr & 2) || !(c.fpscr & INEXACT) || c.ctr < 2 || c.ctr > MOST_LEFT || !vertices::Usable(c) || ((record | stack | samples) & 3) ||
      !InRam(record, RECORD) || !InRam(stack, 8) || !InRam(samples, (c.ctr + 1) * 4) || Get(At(ram, stack)) != 0x43300000 ||
      c.fpr[5] != 4503601774854144.0)  // 2^52 + 2^31
    return false;
  const Word fixed[2][2] = {{record, RECORD}, {stack, 8}};
  if (!Apart(fixed, samples, (c.ctr + 1) * 4))
    return false;
  const Byte* const from = At(ram, record);
  float g;
  bool good = Single(c.fpr[2], g) && Single(c.fpr[12], s.next) && Single(c.fpr[3], s.wet) && Single(c.fpr[4], s.dry) &&
              Single(c.fpr[15], s.damp) && Single(c.fpr[25], s.low) && Single(c.fpr[6], s.scale);
  if (!good || Unusual(g) || Unusual(s.next) || Unusual(s.wet) || Unusual(s.dry) || Unusual(s.damp) || Unusual(s.low) || Unusual(s.scale))
    return false;
  const auto line = [&](Line& to, const Names& names, Word base, Word length) {
    to.write = c.gpr[names.write];
    to.read = c.gpr[names.read];
    to.length = length;
    if (((base | to.write | to.read | length) & 3) || to.write >= length || to.read >= length || !InRam(base, length) ||
        !Apart(fixed, base, length) || !Single(c.fpr[names.held], to.held) || Unusual(to.held))
      return false;
    to.base = At(ram, base);
    return true;
  };
  for (Word i = 0; i < 3; ++i)
  {
    s.pass[i].gain = g;
    if (!Single(c.fpr[22 + i], s.comb[i].gain) || Unusual(s.comb[i].gain) ||
        !line(s.comb[i], COMB[i], c.gpr[4 + i], c.gpr[COMB[i].length]) ||
        !line(s.pass[i], PASS[i], Get(from + PASS_BASE[i]), i == 2 ? Get(from + LAST_LENGTH) : c.gpr[PASS[i].length]))
      return false;
  }
  s.sample = At(ram, samples);
  s.left = c.ctr;
  s.turns = 0;
  return true;
}

// The next go's turns and cycles: a slice ends at the edge or at the top with 256 cycles or more behind it. No slices: the call's end
// comes first, or the second slice would stop at the edge as well; the module's.
inline Go Plan(const State& s, const Place& place)
{
  Go go;
  Word first = ~0u, sum = 0;
  for (Word i = 0; i < 3; ++i)
    first = std::min({first, s.comb[i].First(), s.pass[i].First()});
  while (go.turns < MOST_TURNS && go.turns + 1 < s.left)
  {
    const Word turn = ++go.turns;
    Word combs = 0, passes = 0;
    if (turn >= first)
      for (Word i = 0; i < 3; ++i)
      {
        combs += s.comb[i].Backs(turn);
        passes += s.pass[i].Backs(turn);
      }
    if (place.edge_cycles && sum + place.edge_cycles + combs > vertices::MOST_CYCLES)
    {
      if (go.slices)
        break;
      go.cycles[go.slices++] = sum + place.edge_cycles + combs;
      sum = TURN - place.edge_cycles + passes;
    }
    else
      sum += TURN + combs + passes;
    if (sum > vertices::MOST_CYCLES)
    {
      go.cycles[go.slices++] = sum;
      return go;
    }
  }
  go.slices = 0;
  return go;
}

// One sample. False: the module's; what is in `out` has to be taken back
inline bool Turn(State& s, Written& out)
{
  auto& [a, b, c] = s.comb;
  auto& [p, q, r] = s.pass;
  bool odd = false;
  const auto fused = [&odd](float x, float y, float z) {
    const float v = Fused(x, y, z, odd);
    odd |= Unusual(v);
    return v;
  };
  const auto usual = [&odd](float v) {
    odd |= Unusual(v);
    return v;
  };
  // (the module's order in memory: lines may lie anywhere, and a place to read may be the one just written)
  const float x = s.next;
  const Word word = Get(s.sample + 4);
  a.Store(fused(a.gain, a.held, x), out);
  b.Store(fused(b.gain, b.held, x), out);
  a.Load();
  b.Load();
  c.Store(fused(c.gain, c.held, x), out);
  c.Load();
  float v = usual(usual(usual(a.held) + usual(b.held)) + usual(c.held));

  const auto pass = [&](Line& line, float in) {
    const float into = fused(line.gain, line.held, in);
    line.Store(into, out);
    const float left = -fused(line.gain, into, -line.held);
    line.Load();
    odd |= Unusual(line.held);
    s.stored = into;
    return left;
  };
  v = pass(q, pass(p, v));
  s.low = fused(s.damp, s.low, usual(v * s.scale));
  v = pass(r, s.low);
  s.input = x;
  s.direct = usual(s.dry * x);
  s.mixed = fused(s.wet, v, s.direct);
  if (odd || !(std::fabs(s.mixed) < 2147483648.0f))
    return false;
  out(s.sample, static_cast<Word>(static_cast<int32_t>(s.mixed)));
  s.sample += 4;
  s.word = word;
  s.next = static_cast<float>(static_cast<int32_t>(word));
  for (Word i = 0; i < 3; ++i)
  {
    s.comb[i].Step();
    s.pass[i].Step();
  }
  return true;
}

// The go's turns. False, with nothing changed: the module's
inline bool Do(State& s, const Go& go, Written& out)
{
  const State before = s;
  out.count = 0;
  for (Word i = 0; i < go.turns; ++i)
    if (!Turn(s, out))
    {
      out.Back();
      s = before;
      return false;
    }
  s.left -= go.turns;
  s.turns += go.turns;
  return true;
}

// Back into the registers, as they are at the loop's top; after at least one go
inline void Give(CPUState& c, Byte* ram, const State& s)
{
  const auto both = [&c](Word reg, float v) { c.fpr[reg] = c.ps1[reg] = v; };
  c.gpr[3] += s.turns * 4;
  c.ctr = s.left;
  for (Word i = 0; i < 3; ++i)
  {
    c.gpr[COMB[i].write] = s.comb[i].write;
    c.gpr[COMB[i].read] = s.comb[i].read;
    c.gpr[PASS[i].write] = s.pass[i].write;
    c.gpr[PASS[i].read] = s.pass[i].read;
    if (i)  // (the first one's is moved from another register: its second half stays)
      both(COMB[i].held, s.comb[i].held);
    both(PASS[i].held, s.pass[i].held);
  }
  c.fpr[COMB[0].held] = s.comb[0].held;
  c.fpr[25] = s.low;
  c.fpr[13] = s.input;
  both(8, s.direct);
  both(9, s.stored);
  both(12, s.next);

  const Word flipped = s.word ^ 0x80000000u;
  const int32_t whole = static_cast<int32_t>(s.mixed);
  c.gpr[26] = Get(At(ram, c.gpr[27]) + PASS_BASE[2]);
  c.gpr[29] = flipped;
  c.gpr[31] = ~3u;
  Put(At(ram, c.gpr[1] + STACK + 4), flipped);
  c.fpr[10] = std::bit_cast<double>(0x4330000000000000ull | flipped);
  // The conversion's result, with its mark for a negative number that became 0
  c.fpr[14] = std::bit_cast<double>(0xfff8000000000000ull | static_cast<Word>(whole) |
                                    (whole == 0 && std::signbit(s.mixed) ? 0x100000000ull : 0));
  c.ps1[14] = s.mixed;

  // The second and third all-pass line's places against the length: a place that is 0 now was equal to it, the others were below
  const Word over = c.xer >> 31;
  const auto field = [&](Word number, Word place) {
    const Word shift = 28 - 4 * number;
    c.cr = (c.cr & ~(15u << shift)) | ((place ? 8u : 2u) | over) << shift;
  };
  field(0, s.pass[1].write);
  field(1, s.pass[1].read);
  field(5, s.pass[2].write);
  field(6, s.pass[2].read);
  vertices::Classify(c, s.next);
  c.fpscr = (c.fpscr & ~0x60000u) | (static_cast<float>(whole) != s.mixed ? FRACTION : 0);
}
}  // namespace reverb
