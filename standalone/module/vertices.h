// The game's three vertex routines, for the module (vertices.cpp: a call's start) and for the program (vertexloop.h: a time slice
// that begins inside a call). All take position and normal, 6 floats, through the current matrix:
//   PLAIN    USA 802A21C4  24 bytes a vertex
//   WORD     USA 802A5D20  28 bytes, the last word copied (the world map's land)
//   WEIGHTS  USA 802A5F2C  28 bytes, the last word a weight and the place in the output; stored, or added to what is there (people)
// The same registers, memory and cycles as the recompiled ones, and the time slices end where theirs do: at the loop's top, at an edge of the
// generated code's 512-byte parts inside a turn (WORD), or at the call's end.
//
// The same single operations in the same order; the fused step in doubles, whose product is exact, so only an inexact sum
// that lies half-way between two singles could round differently: the module does those. So it does any number above 2^40,
// and any so small that a step could come near the denormals. What counts there is a vertex's number times its column of
// the matrix (the rest of a quarter turn, 2^-44 or so, is common): each such product that isn't zero must be 2^-80 or
// more. Then every product, and every sum of them, is a multiple of 2^-126, the smallest number that is not a denormal.
// Weighting comes after that; there the results themselves are looked at.
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "moderngekko/cpu_state.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cstdint>
#include <cstdlib>
#include <cstring>

#if defined(__aarch64__) || defined(_M_ARM64)
#include <arm_neon.h>
#define SKIES_VERTEX_NEON 1
#else
#include <emmintrin.h>
#endif

namespace vertices
{
using Byte = uint8_t;
using Word = uint32_t;

enum Kind : Word { PLAIN, WORD, WEIGHTS };
constexpr Word KINDS = 3;

// Where a disc has a routine, and after how many cycles of its start, of a turn and of its end a part of the generated code ends (0: none)
struct Place
{
  Word entry, start_edge, turn_edge, end_edge;
  constexpr Word Top() const { return entry + 46 * 4; }
};
constexpr Place PLACES[3][KINDS] = {
    {{0x802A21C4, 15, 0, 0}, {0x802A5D20, 0, 11, 0}, {0x802A5F2C, 0, 7, 0}},    // USA
    {{0x802A4B94, 27, 0, 0}, {0x802A86F0, 0, 23, 0}, {0x802A88FC, 0, 19, 0}},   // Europe
    {{0x802A1C74, 0, 0, 21}, {0x802A57D0, 12, 0, 0}, {0x802A59DC, 9, 0, 25}}};  // Japan
constexpr Word LATE = 23;  // WORD's edge in Europe, in the normal's half; the USA's is in the position's
// The place inside WORD's turn, 0 without one (the turn's first instruction counts two cycles)
constexpr Word Edge(const Place& place) { return place.turn_edge ? place.Top() + (place.turn_edge - 1) * 4 : 0; }

template <Kind K> struct Shape
{
  static constexpr Word IN = K == PLAIN ? 24 : 28, OUT = K == WORD ? 28 : 24;
  static constexpr Word FRAME = K == WEIGHTS ? 0x140 : 0x130, START = K == WEIGHTS ? 46 : 47, END = 38;
  static constexpr std::array<Word, 6> MATRIX =
      K == WEIGHTS ? std::array<Word, 6>{7, 8, 9, 13, 31, 30} : std::array<Word, 6>{6, 7, 8, 9, 31, 30};
};
constexpr Word MOST_TURNS = 8;  // in a time slice
constexpr Word MOST_CYCLES = 255, MOST_BACK = 2047;

#ifdef SKIES_VERTEX_NEON
using Four = float32x4_t;
using Sizes = uint32x4_t;
inline Four Set(float a, float b, float c, float d) { const float v[4] = {a, b, c, d}; return vld1q_f32(v); }
inline Sizes SetSizes(Word a, Word b, Word c, Word d) { const Word v[4] = {a, b, c, d}; return vld1q_u32(v); }
inline Four Load(const Byte* p) { return vreinterpretq_f32_u8(vrev32q_u8(vld1q_u8(p))); }
inline void Store(Byte* p, Four v) { vst1q_u8(p, vrev32q_u8(vreinterpretq_u8_f32(v))); }
inline void Out(float* p, Four v) { vst1q_f32(p, v); }
template <int LANE> Four Lane(Four v) { return vdupq_laneq_f32(v, LANE); }
inline Four Times(Four a, Four b) { return vmulq_f32(a, b); }
inline Four Plus(Four a, Four b) { return vaddq_f32(a, b); }
inline Four Fused(Four a, Four b, Four c, bool&) { return vfmaq_f32(c, a, b); }
// Some lane is neither a zero nor of a magnitude from `least` (as bits) to 2^40
inline bool Unusual(Four v, Sizes least)
{
  const uint32x4_t size = vandq_u32(vreinterpretq_u32_f32(v), vdupq_n_u32(0x7fffffff));
  const uint32x4_t small = vbicq_u32(vcltq_u32(size, least), vceqzq_u32(size));
  return vmaxvq_u32(vorrq_u32(vcgtq_u32(size, vdupq_n_u32(0x53800000)), small)) != 0;
}
// Some lane of `made` is zero where `from` isn't
inline bool Vanished(Four made, Four from) { return vmaxvq_u32(vbicq_u32(vceqzq_f32(made), vceqzq_f32(from))) != 0; }
inline Four Last(Four v, Four last) { return vsetq_lane_f32(vgetq_lane_f32(last, 0), v, 3); }  // its fourth lane in v
inline bool PlainRounding() { uint64_t v; __asm__("mrs %0, fpcr" : "=r"(v)); return (v & 0x00c00000u) == 0; }
#else
using Four = __m128;
using Sizes = __m128i;
inline Four Set(float a, float b, float c, float d) { return _mm_setr_ps(a, b, c, d); }
inline Sizes SetSizes(Word a, Word b, Word c, Word d)
{
  return _mm_setr_epi32(static_cast<int>(a), static_cast<int>(b), static_cast<int>(c), static_cast<int>(d));
}
inline __m128i Swapped(__m128i v)
{
  v = _mm_or_si128(_mm_slli_epi16(v, 8), _mm_srli_epi16(v, 8));
  return _mm_shufflehi_epi16(_mm_shufflelo_epi16(v, 0xB1), 0xB1);
}
inline Four Load(const Byte* p) { return _mm_castsi128_ps(Swapped(_mm_loadu_si128(reinterpret_cast<const __m128i*>(p)))); }
inline void Store(Byte* p, Four v) { _mm_storeu_si128(reinterpret_cast<__m128i*>(p), Swapped(_mm_castps_si128(v))); }
inline void Out(float* p, Four v) { _mm_storeu_ps(p, v); }
template <int LANE> Four Lane(Four v) { return _mm_shuffle_ps(v, v, LANE * 85); }
inline Four Times(Four a, Four b) { return _mm_mul_ps(a, b); }
inline Four Plus(Four a, Four b) { return _mm_add_ps(a, b); }
inline Four Fused(Four a, Four b, Four c, bool& tie)
{
  const auto half = [&tie](__m128 x, __m128 y, __m128 z) {
    const __m128d product = _mm_mul_pd(_mm_cvtps_pd(x), _mm_cvtps_pd(y)), added = _mm_cvtps_pd(z);
    const __m128d sum = _mm_add_pd(product, added);
    const __m128i low = _mm_and_si128(_mm_castpd_si128(sum), _mm_set_epi32(-1, 0x1fffffff, -1, 0x1fffffff));
    // (the words with the 29 bits that a single drops; the other two stay out of it)
    const __m128i halfway = _mm_cmpeq_epi32(low, _mm_set1_epi32(0x10000000));
    if (_mm_movemask_epi8(halfway) & 0x0f0f) [[unlikely]]
    {
      // What the sum lost, exactly (Knuth's two-sum); nothing lost: the single rounds as the fused step does
      const __m128d part = _mm_sub_pd(sum, product);
      const __m128d lost = _mm_add_pd(_mm_sub_pd(product, _mm_sub_pd(sum, part)), _mm_sub_pd(added, part));
      const __m128i inexact = _mm_castpd_si128(_mm_cmpneq_pd(lost, _mm_setzero_pd()));
      tie |= (_mm_movemask_epi8(_mm_and_si128(halfway, inexact)) & 0x0f0f) != 0;
    }
    return _mm_cvtpd_ps(sum);
  };
  const __m128 low = half(a, b, c);
  const __m128 high = half(_mm_movehl_ps(a, a), _mm_movehl_ps(b, b), _mm_movehl_ps(c, c));
  return _mm_movelh_ps(low, high);
}
// Some lane is neither a zero nor of a magnitude from `least` (as bits) to 2^40
inline bool Unusual(Four v, Sizes least)
{
  const __m128i size = _mm_and_si128(_mm_castps_si128(v), _mm_set1_epi32(0x7fffffff));
  const __m128i large = _mm_cmpgt_epi32(size, _mm_set1_epi32(0x53800000));
  const __m128i small = _mm_andnot_si128(_mm_cmpeq_epi32(size, _mm_setzero_si128()), _mm_cmpgt_epi32(least, size));
  return _mm_movemask_epi8(_mm_or_si128(large, small)) != 0;
}
// Some lane of `made` is zero where `from` isn't
inline bool Vanished(Four made, Four from)
{
  const __m128 none = _mm_setzero_ps();
  return _mm_movemask_ps(_mm_andnot_ps(_mm_cmpeq_ps(from, none), _mm_cmpeq_ps(made, none))) != 0;
}
// `last`'s first lane as the fourth
inline Four Last(Four v, Four last) { return _mm_shuffle_ps(v, _mm_shuffle_ps(v, last, 0x0a), 0x84); }
inline bool PlainRounding() { return (_mm_getcsr() & 0x6000) == 0; }
#endif

constexpr Word SMALLEST = 0x00800000, LEAST_PLACE = (127 - 103) << 23;  // the smallest normal number; 2^-103
inline Sizes All(Word least) { return SetSizes(least, least, least, least); }
inline Word Bits(float v) { return std::bit_cast<Word>(v); }
// Neither a zero nor of ordinary size
inline bool Unusual(float v, Word least = SMALLEST)
{
  const Word size = Bits(v) & 0x7fffffffu;
  return size > 0x53800000u || (size && size < least);
}
// The single a register holds; false: it holds no single
inline bool Single(double from, float& to)
{
  to = static_cast<float>(from);
  return to == from;
}

inline Byte* At(Byte* ram, Word address) { return ram + (address & 0x01ffffffu); }
// The other byte order (std::byteswap is C++23; the Windows program is built by MSVC, which has no __builtin)
inline Word Swap(Word v)
{
#if defined(_MSC_VER) && !defined(__clang__)
  return _byteswap_ulong(v);
#else
  return __builtin_bswap32(v);
#endif
}
inline Word Get(const Byte* p)
{
  Word v;
  std::memcpy(&v, p, 4);
  return Swap(v);
}
inline void Put(Byte* p, Word v)
{
  v = Swap(v);
  std::memcpy(p, &v, 4);
}
inline bool InRam(Word at, Word bytes) { return at >= 0x80003000u && at <= 0x81800000u - 16 && bytes <= 0x81800000u - 16 - at; }
inline bool Apart(Word a, Word a_bytes, Word b, Word b_bytes) { return a + a_bytes <= b || b + b_bytes <= a; }

struct Matrix
{
  Four columns[4];              // of three rows; the fourth lane is 0
  Sizes point, direction;       // the least magnitudes for a vertex's x y z nx and z nx ny nz, as bits
};

// The least magnitude, as bits, of what may be multiplied with these three: 2^-80 over the smallest of them that isn't 0
inline Word LeastBeside(float a, float b, float c)
{
  Word smallest = 0x7fffffffu;
  for (const float v : {a, b, c})
    if (const Word size = Bits(v) & 0x7fffffffu)
      smallest = std::min(smallest, size);
  const Word exponent = smallest >> 23;  // 1 to 167, as Take checks; 255: all are 0, and so is every product
  return exponent > 167 ? SMALLEST : (2 * 127 - 80 - exponent) << 23;
}

inline bool Take(const std::array<float, 12>& m, Matrix& out)
{
  for (Word i = 0; i < 4; ++i)
  {
    out.columns[i] = Set(m[i], m[4 + i], m[8 + i], 0);
    if (Unusual(out.columns[i], All(i == 3 ? LEAST_PLACE : SMALLEST)))
      return false;
  }
  const Word x = LeastBeside(m[0], m[4], m[8]), y = LeastBeside(m[1], m[5], m[9]), z = LeastBeside(m[2], m[6], m[10]);
  out.point = SetSizes(x, y, z, x);
  out.direction = SetSizes(z, x, y, z);
  return true;
}
// The matrix in its registers, as the routine's start left it there
template <Kind K> bool TakeRegisters(const CPUState& c, Matrix& out)
{
  std::array<float, 12> m;
  for (Word i = 0; i < 6; ++i)
    if (!Single(c.fpr[Shape<K>::MATRIX[i]], m[2 * i]) || !Single(c.ps1[Shape<K>::MATRIX[i]], m[2 * i + 1]))
      return false;
  return Take(m, out);
}

// Paired singles without a scale, rounding to nearest, nothing pending
inline bool Usable(const CPUState& c)
{
  return !(c.fpscr & 3) && (c.hid2 & 0xa0000000u) == 0xa0000000u && (c.msr & 0x2000) && !c.gqr[0] && !c.reserve_valid &&
         !((c.gpr[4] | c.gpr[5]) & 3) && PlainRounding();
}

// Where a time slice ends that has `sum` cycles and `back` guards behind it: how many whole turns it does first, and the cycles and
// guards up to there
struct Walk
{
  enum Stop { NONE, TOP, EDGE, END, END_EDGE } stop;  // NONE: before the first turn. END_EDGE: in the end, after `turns` and one more
  Word turns, cycles, guards;
};
enum class From { START, TOP, EDGE };
template <Kind K> Walk Follow(const Place& place, From from, Word turn, Word left, uint64_t sum, uint64_t back)
{
  Word cycles = 0, guards = 0, turns = 0;
  const auto ends = [&](Word at) { return ++guards, sum + at > MOST_CYCLES || back + guards > MOST_BACK; };
  if (from == From::START)
  {
    if (place.start_edge && ends(place.start_edge))
      return {Walk::NONE, 0, 0, 0};
    cycles = Shape<K>::START;
    // (a loop that lies in one part looks at its top each time, also the first one; one across an edge where it goes back)
    if (!place.turn_edge && ends(cycles))
      return {Walk::NONE, 0, 0, 0};
  }
  if (from == From::EDGE)
  {
    cycles = turn - place.turn_edge;
    turns = 1;
    if (turns != left && ends(cycles))
      return {Walk::TOP, turns, cycles, guards};
  }
  Walk before{Walk::END_EDGE, 0, 0, 0};
  while (turns < left)
  {
    before = {Walk::END_EDGE, turns, cycles, guards};
    if (place.turn_edge && ends(cycles + place.turn_edge))
      return {Walk::EDGE, turns, cycles, before.guards};
    cycles += turn;
    if (++turns < left && ends(cycles))
      return {Walk::TOP, turns, cycles, guards};
  }
  if (place.end_edge && ends(cycles + place.end_edge))
    return before;
  return {Walk::END, turns, cycles + Shape<K>::END, guards};
}

inline void Classify(CPUState& c, float last)
{
  const Word bits = Bits(last);
  const Word kind = (bits & 0x7fffffffu) ? (bits >> 31 ? 0x08u : 0x04u) : (bits >> 31 ? 0x12u : 0x02u);
  c.fpscr = (c.fpscr & ~0x1f000u) | kind << 12;
}
// A register for each of the three rows
inline void Keep(CPUState& c, Word reg, Four first, Four second)
{
  float a[4], b[4];
  Out(a, first);
  Out(b, second);
  for (Word row = 0; row < 3; ++row)
  {
    c.fpr[reg + row] = a[row];
    c.ps1[reg + row] = b[row];
  }
}
inline bool KeptRows(const CPUState& c, Word reg, Four& first, Four& second)
{
  float a[4]{}, b[4]{};
  for (Word row = 0; row < 3; ++row)
    if (!Single(c.fpr[reg + row], a[row]) || !Single(c.ps1[reg + row], b[row]))
      return false;
  first = Set(a[0], a[1], a[2], 0);
  second = Set(b[0], b[1], b[2], 0);
  return !Unusual(first, All(LEAST_PLACE)) && !Unusual(second, All(LEAST_PLACE));
}

// The steps of a turn, a register for each of the three rows (f0 to f5, f10 to f15)
struct Steps
{
  Four x, y, place, place_half;       // place: PLAIN and WORD add the two halves at once, WEIGHTS keeps them
  Four sum, y_half, normal, normal_half;
};
inline void Position(const Matrix& m, Four point, Steps& s, bool& declined)
{
  const auto& [x, y, z, w] = m.columns;
  s.x = Times(x, Lane<0>(point));
  s.y = Times(y, Lane<1>(point));
  s.place = Fused(z, Lane<2>(point), s.x, declined);
  s.place_half = Plus(w, s.y);  // (the fused step with 1.0)
}
inline void Direction(const Matrix& m, Four direction, Steps& s, bool& declined)
{
  const auto& [x, y, z, w] = m.columns;
  s.y_half = Times(y, Lane<2>(direction));
  s.sum = Plus(Times(x, Lane<1>(direction)), s.y_half);
  s.normal = Fused(z, Lane<3>(direction), s.sum, declined);
  s.normal_half = Plus(w, s.y_half);
}

// The turn that a slice left at the edge, from its registers: up to the place or, with LATE, to the normal's second row
inline bool Resume(const CPUState& c, const Matrix& m, const Byte* in, Word edge, Steps& s, bool& declined)
{
  float nx, ny, nz = std::bit_cast<float>(Get(in + 20));
  if (!KeptRows(c, 0, s.x, s.y) || !KeptRows(c, 3, s.place, s.place_half) || !Single(c.fpr[29], nx) || !Single(c.ps1[29], ny) ||
      (edge == LATE && !Single(c.fpr[28], nz)))
    return false;
  const Four direction = Set(0, nx, ny, nz);
  declined |= Unusual(direction, m.direction);
  Direction(m, direction, s, declined);
  if (edge != LATE)
    s.place = Plus(s.place, s.place_half);
  else
  {
    Four first, second;
    float a[4], b[4], d[4], e[4], f[4];
    if (!KeptRows(c, 10, first, second))
      return false;
    Out(a, first);
    Out(b, second);
    Out(d, s.sum);
    Out(e, s.y_half);
    Out(f, Times(m.columns[0], Lane<1>(direction)));
    for (Word row = 0; row < 3; ++row)
      declined |= Bits(a[row]) != Bits(row < 2 ? d[row] : f[row]) || Bits(b[row]) != Bits(e[row]);
  }
  return true;
}

// PLAIN's and WORD's `turns` vertices, 1 to 8; `resumes`: the first one goes on from the edge; `stops`: one more, up to the edge.
// False, with nothing changed: the module's.
template <Kind K> bool Turns(CPUState& c, const Matrix& matrix, Byte* ram, Word turns, Word edge, bool resumes, bool stops)
{
  using S = Shape<K>;
  const Byte* in = At(ram, c.gpr[5]);
  std::array<Byte, (MOST_TURNS + 1) * S::OUT + 4> made;
  Steps s{}, next{};
  bool declined = false;
  Word i = 0;
  const auto store = [&] {
    Byte* const to = made.data() + i * S::OUT;
    Store(to, s.place);
    Store(to + 12, s.normal);  // (its fourth lane is in the next one's place, or the word's)
    if constexpr (K == WORD)
      std::memcpy(to + 24, in + 24, 4);
    ++i;
    in += S::IN;
  };
  if constexpr (K == WORD)
    if (resumes)
    {
      if (!Resume(c, matrix, in, edge, s, declined))
        return false;
      store();
    }
  while (i < turns)
  {
    const Four point = Load(in), direction = Load(in + 8);  // x y z nx, z nx ny nz
    declined |= Unusual(point, matrix.point) || Unusual(direction, matrix.direction);
    Position(matrix, point, s, declined);
    s.place = Plus(s.place, s.place_half);
    Direction(matrix, direction, s, declined);
    store();
  }
  Word bytes = turns * S::OUT;
  if (stops)
  {
    const Four point = Load(in), direction = Load(in + 8);
    declined |= Unusual(point, matrix.point) || Unusual(direction, matrix.direction);
    Position(matrix, point, next, declined);
    if (edge == LATE)
    {
      next.place = Plus(next.place, next.place_half);
      Direction(matrix, direction, next, declined);
      Store(made.data() + bytes, next.place);
      bytes += 12;
    }
  }
  if (declined)
    return false;
  float last[4], result[4];
  Keep(c, 10, s.sum, s.y_half);
  Keep(c, 13, s.normal, s.normal_half);
  if constexpr (K == WORD)
    c.gpr[3] = Get(in - 4);
  if (!stops)
  {
    Keep(c, 0, s.x, s.y);
    Keep(c, 3, s.place, s.place_half);
    Out(last, Load(in - S::IN + 8));
    Out(result, s.normal);
    c.fpr[28] = last[3];
  }
  else
  {
    Keep(c, 0, next.x, next.y);
    Keep(c, 3, next.place, next.place_half);
    Out(last, Load(in + 8));
    Out(result, next.place);
    c.fpr[28] = last[0];
    if (edge == LATE)
    {
      Keep(c, 10, next.sum, next.y_half);
      Out(result, next.sum);
      result[2] = result[1];
      float third[4];
      Out(third, Times(matrix.columns[0], Lane<1>(Load(in + 8))));
      c.fpr[12] = third[2];
      c.fpr[28] = last[3];
    }
  }
  c.ps1[28] = 1.0;
  c.fpr[29] = last[1];
  c.ps1[29] = last[2];
  Classify(c, result[2]);
  std::memcpy(At(ram, c.gpr[4]), made.data(), bytes);
  c.gpr[4] += turns * S::OUT;
  c.gpr[5] += turns * S::IN;
  return true;
}

// WEIGHTS' `turns` vertices, with the routine's frame on the stack. `adds`: to what is in the output (as the game does it, the normal
// is added to itself). False, with nothing changed: the module's.
inline bool Weighted(CPUState& c, const Matrix& matrix, Byte* ram, Word turns, bool adds, float scale, Word frame)
{
  constexpr Word IN = Shape<WEIGHTS>::IN, OUT = Shape<WEIGHTS>::OUT, FRAME = Shape<WEIGHTS>::FRAME;
  const Byte* in = At(ram, c.gpr[5]);
  std::array<Byte, OUT> old[MOST_TURNS];
  Byte* where[MOST_TURNS];
  float held, weight = 0;  // held: f28's second half, the caller's, times every weight
  if (!Single(c.ps1[28], held))
    return false;
  Steps s{};
  Four point{}, place{}, normal{}, a{}, b{};
  Word word = 0, to = 0, i = 0;
  bool declined = Unusual(held);
  for (; i < turns && !declined; ++i, in += IN)
  {
    point = Load(in);
    const Four direction = Load(in + 8);
    declined |= Unusual(point, matrix.point) || Unusual(direction, matrix.direction);
    Position(matrix, point, s, declined);
    Direction(matrix, direction, s, declined);
    word = Get(in + 24);
    to = c.gpr[4] + (word & 0xffff) * OUT;
    if (declined || !InRam(to, OUT) || !Apart(to, OUT, c.gpr[5], turns * IN) || !Apart(to, OUT, frame, FRAME))
    {
      declined = true;
      break;
    }
    weight = static_cast<float>(word >> 16) * scale;
    where[i] = At(ram, to);
    std::memcpy(old[i].data(), where[i], OUT);
    place = Last(Plus(s.place, s.place_half), Set(held, held, held, held));
    normal = Last(s.normal, Lane<2>(s.normal_half));
    const Four times = Set(weight, weight, weight, weight);
    if (adds)
    {
      Byte before[16] = {};
      std::memcpy(before, where[i], 12);
      const Four there = Load(before);
      declined |= Unusual(there, All(SMALLEST));
      a = Fused(place, times, Last(there, Set(1, 1, 1, 1)), declined);
      b = Fused(normal, times, normal, declined);
    }
    else
    {
      a = Times(place, times);
      b = Times(normal, times);
    }
    // Nothing near the denormals came out, and no zero that isn't one
    declined |= Unusual(weight) || Unusual(a, All(SMALLEST)) || Unusual(b, All(SMALLEST)) ||
                (weight != 0 && (Vanished(a, place) || Vanished(b, normal)));
    Byte made[28];
    Store(made, a);
    Store(made + 12, b);
    std::memcpy(where[i], made, OUT);
    if (!adds)
    {
      float left[4];
      Out(left, a);
      held = left[3];
    }
  }
  if (declined)
  {
    while (i-- > 0)
      std::memcpy(where[i], old[i].data(), OUT);
    return false;
  }
  Keep(c, 0, s.x, s.y);
  Keep(c, 3, s.place, s.place_half);
  Keep(c, 10, s.sum, s.y_half);
  float p[4], n[4], v[4], w[4], h[4], from[4];
  Out(p, place);
  Out(n, normal);
  Out(v, a);
  Out(w, b);
  Out(h, s.normal_half);
  Out(from, point);
  const auto pair = [&c](Word reg, double first, double second) {
    c.fpr[reg] = first;
    c.ps1[reg] = second;
  };
  pair(14, n[1], h[1]);
  pair(21, weight, weight);
  if (adds)
  {
    pair(22, w[2], w[3]);
    pair(23, w[0], w[1]);
    pair(24, n[2], n[3]);
    pair(25, n[0], n[1]);
    pair(26, v[0], v[1]);
    pair(27, v[2], v[3]);
    pair(28, p[2], p[3]);
    pair(29, p[0], p[1]);
  }
  else
  {
    pair(24, w[2], w[3]);
    pair(25, w[0], w[1]);
    pair(26, 4503599627370496.0, from[1]);
    pair(27, weight, weight);
    pair(28, v[2], v[3]);
    pair(29, v[0], v[1]);
  }
  Classify(c, w[2]);
  c.fpscr &= ~0x60000u;
  Put(At(ram, frame + 8), Bits(weight));
  Put(At(ram, frame + 0x10), 0x43300000);
  Put(At(ram, frame + 0x14), word >> 16);
  c.gpr[0] = (word & 0xffff) * OUT;
  c.gpr[3] -= turns;
  c.gpr[5] += turns * IN;
  c.gpr[7] = to;
  c.gpr[8] = word;
  c.cr = (c.cr & 0x0fffffffu) | (c.gpr[3] ? 0x40000000u : 0x20000000u) | (c.xer >> 31) << 28;
  c.xer |= 0x20000000u;
  return true;
}

// f14 to f31 as the routine keeps them in its frame: the first half as the double it is, then both as singles. It takes the double and
// the second single back
struct Saved
{
  static constexpr Word FIRST = 14, COUNT = 18;
  std::array<uint64_t, COUNT> firsts;
  std::array<float, COUNT> singles, seconds;

  static bool Whole(float v)
  {
    const Word size = Bits(v) & 0x7fffffffu;
    return !size || (size >= SMALLEST && size < 0x7f800000u);
  }
  bool FromRegisters(const CPUState& c)
  {
    bool whole = true;
    for (Word i = 0; i < COUNT; ++i)
    {
      firsts[i] = std::bit_cast<uint64_t>(c.fpr[FIRST + i]);
      singles[i] = static_cast<float>(c.fpr[FIRST + i]);
      seconds[i] = static_cast<float>(c.ps1[FIRST + i]);
      whole &= Whole(singles[i]) && Whole(seconds[i]);
    }
    return whole;
  }
  bool FromFrame(const Byte* slots)
  {
    bool whole = true;
    for (Word i = 0; i < COUNT; ++i)
    {
      const Byte* const at = slots + 0x10 * i;
      firsts[i] = static_cast<uint64_t>(Get(at)) << 32 | Get(at + 4);
      seconds[i] = std::bit_cast<float>(Get(at + 12));
      whole &= Whole(seconds[i]);
    }
    return whole;
  }
  void ToFrame(Byte* slots) const
  {
    for (Word i = 0; i < COUNT; ++i)
    {
      Byte* const at = slots + 0x10 * i;
      Put(at, static_cast<Word>(firsts[i] >> 32));
      Put(at + 4, static_cast<Word>(firsts[i]));
      Put(at + 8, Bits(singles[i]));
      Put(at + 12, Bits(seconds[i]));
    }
  }
  void ToRegisters(CPUState& c) const
  {
    for (Word i = 0; i < COUNT; ++i)
    {
      c.fpr[FIRST + i] = std::bit_cast<double>(firsts[i]);
      c.ps1[FIRST + i] = seconds[i];
    }
  }
};

// One time slice, from the call's start, the loop's top or WORD's edge, with `sum` cycles and `back` guards behind it. False, with
// nothing changed: the module's. Where `walk.stop` is END_EDGE, or EDGE in WEIGHTS, only the turns before it are done, and the
// module goes on from the loop's top (`hands`: the caller sees to that).
template <Kind K>
bool Slice(CPUState& c, Byte* ram, const Place& place, From from, uint64_t sum, uint64_t back, bool hands, Word pointer, Walk& walk)
{
  using S = Shape<K>;
  const bool start = from == From::START, resumes = from == From::EDGE;
  const Word left = K == WEIGHTS || start ? c.gpr[3] : c.ctr;
  if (!left || left > 0x10000 || !Usable(c))
    return false;
  const Word flag = start ? c.gpr[6] >> 8 & 0xff : c.gpr[6];
  const bool adds = K == WEIGHTS && flag;
  walk = Follow<K>(place, from, K == PLAIN ? 33 : K == WORD ? 35 : adds ? 59 : 56, left, sum, back);
  const bool stops = K == WORD && walk.stop == Walk::EDGE, handed = walk.stop == Walk::END_EDGE || (walk.stop == Walk::EDGE && !stops);
  if (!walk.turns || walk.turns > MOST_TURNS || (handed && !hands))
    return false;
  const Word in = c.gpr[5], out = c.gpr[4], in_bytes = (walk.turns + stops) * S::IN, out_bytes = (walk.turns + stops) * S::OUT;
  const Word frame = start ? c.gpr[1] - S::FRAME : c.gpr[1];
  if ((frame & 7) || !InRam(frame, S::FRAME) || !InRam(in, in_bytes) || !Apart(in, in_bytes, frame, S::FRAME) || (c.lr & 3) ||
      (K != WEIGHTS && (!InRam(out, out_bytes) || !Apart(out, out_bytes, frame, S::FRAME) ||
                        (in != out && !Apart(in, in_bytes, out, out_bytes)))))
    return false;

  Saved saved;
  Byte* const slots = At(ram, frame + S::FRAME - 0x10 * Saved::COUNT);
  if (start ? !saved.FromRegisters(c) : walk.stop == Walk::END && !saved.FromFrame(slots))
    return false;
  Matrix matrix;
  std::array<float, 12> m;
  float scale = 0;
  Word matrix_at = 0;
  if (start)
  {
    matrix_at = Get(At(ram, pointer));
    if (!InRam(matrix_at, 48) || !Apart(matrix_at, 48, frame, S::FRAME))
      return false;
    for (Word i = 0; i < 12; ++i)
      m[i] = std::bit_cast<float>(Get(At(ram, matrix_at) + 4 * i));
    if (!Take(m, matrix))
      return false;
    scale = std::bit_cast<float>(Get(At(ram, pointer) + 0x24));
  }
  else if (!TakeRegisters<K>(c, matrix) || (K == WEIGHTS && (!Single(c.fpr[6], scale))))
    return false;
  if constexpr (K == WEIGHTS)
  {
    if (Unusual(scale) || !Weighted(c, matrix, ram, walk.turns, adds, scale, frame))
      return false;
  }
  else if (!Turns<K>(c, matrix, ram, walk.turns, place.turn_edge, resumes, stops))
    return false;

  if (start)
  {
    Put(At(ram, frame), c.gpr[1]);
    c.gpr[1] = frame;
    saved.ToFrame(slots);
    for (Word i = 0; i < 6; ++i)
    {
      c.fpr[S::MATRIX[i]] = m[2 * i];
      c.ps1[S::MATRIX[i]] = m[2 * i + 1];
    }
    if constexpr (K == WEIGHTS)
    {
      c.gpr[6] = flag;
      c.fpr[6] = c.ps1[6] = scale;
    }
    else
    {
      c.gpr[0] = S::IN;
      c.gpr[6] = matrix_at;
      c.ctr = left;
    }
  }
  if constexpr (K != WEIGHTS)
    c.ctr -= walk.turns;
  if (walk.stop == Walk::END)
  {
    saved.ToRegisters(c);
    c.gpr[1] += S::FRAME;
    c.pc = c.lr;
  }
  else if (!handed)
    c.pc = stops ? Edge(place) : place.Top();
  return true;
}

// What a slice may write, for a comparison with the module's own: the frame and up to nine outputs
struct Touched
{
  static constexpr Word MOST = 10;
  Word count = 0, at[MOST], size[MOST];
  std::array<Byte, 0x140 + 9 * 28> bytes;

  void Add(Word address, Word length)
  {
    if (count < MOST && InRam(address, length))
    {
      at[count] = address;
      size[count++] = length;
    }
  }
  template <Kind K> void Of(const CPUState& c, const Byte* ram, bool start)
  {
    using S = Shape<K>;
    count = 0;
    const Word left = std::min<Word>(K == WEIGHTS || start ? c.gpr[3] : c.ctr, MOST_TURNS + 1);
    Add(start ? c.gpr[1] - S::FRAME : c.gpr[1], S::FRAME);
    if (K != WEIGHTS)
      return Add(c.gpr[4], left * S::OUT);
    for (Word i = 0; i < left && InRam(c.gpr[5], left * S::IN); ++i)
      Add(c.gpr[4] + (Get(At(const_cast<Byte*>(ram), c.gpr[5] + i * S::IN + 24)) & 0xffff) * S::OUT, S::OUT);
  }
  void Keep(const Byte* ram)
  {
    Byte* to = bytes.data();
    for (Word i = 0; i < count; to += size[i++])
      std::memcpy(to, ram + (at[i] & 0x01ffffffu), size[i]);
  }
  void Back(Byte* ram) const
  {
    const Byte* from = bytes.data();
    for (Word i = 0; i < count; from += size[i++])
      std::memcpy(ram + (at[i] & 0x01ffffffu), from, size[i]);
  }
  bool Same(const Byte* ram) const
  {
    const Byte* from = bytes.data();
    for (Word i = 0; i < count; from += size[i++])
      if (std::memcmp(ram + (at[i] & 0x01ffffffu), from, size[i]))
        return false;
    return true;
  }
};
}  // namespace vertices
