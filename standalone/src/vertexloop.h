// The model vertices' loop (USA 802A227C): 6 floats in (position, normal), times the current matrix, 6 floats out. The
// game's largest function after PSMTXConcat: 5 to 6% of its thread in a town, about 1,000 host instructions a vertex.
// The module hands control back at the loop's top every 256 cycles, eight vertices, and most vertices are in calls of
// more than that. Whole dispatches are done here at once, as in copyloop.h: the same registers, memory and cycles, never
// past the next event. So is a call's last one: the vertices left, the saved registers and the return, where the module's
// dispatch ends too. The start of a call stays the module's, with the vertices that fit in its slice.
//
// The same single operations in the same order; the fused step in doubles, whose product is exact, so only an inexact sum
// that lies half-way between two singles could round differently: the module does those. So it does any number above 2^40,
// and any so small that a step could come near the denormals. What counts there is a vertex's number times its column of
// the matrix (the rest of a quarter turn, 2^-44 or so, is common): each such product that isn't zero must be 2^-80 or
// more. Then every product, and every sum of them, is a multiple of 2^-126, the smallest number that is not a denormal.
// SKIES_VERTEX_LOOP=0 turns it off, =verify compares each dispatch with the module's own.
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "host.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cstdlib>
#include <cstring>

#if defined(__aarch64__) || defined(_M_ARM64)
#include <arm_neon.h>
#define SKIES_VERTEX_NEON 1
#else
#include <emmintrin.h>
#endif

namespace host::vertexloop
{
constexpr u32 STRIDE = 24, TURNS = 8, TURN_CYCLES = 33;  // from the loop's top back to it: 8 vertices, 264 cycles
constexpr u32 END_CYCLES = 38, FRAME = 0x130;             // the routine's end, and its stack frame
constexpr std::array<u32, 3> PLACES = {0x802A227C, 0x802A4C4C, 0x802A1D2C};
constexpr u64 CODE = 0x115099e3e5875e49ull;  // FNV-1a over the loop's 32 instructions, the same on the three discs
inline u32 top = 0;                          // the loop's address on this disc; 0: not here, or off
inline int mode = 0;                         // 0 off, 1 on, 2 verify
inline u64 goes = 0, dispatches = 0, ends = 0, checked = 0, errors = 0;

inline void Setup()
{
  const char* env = std::getenv("SKIES_VERTEX_LOOP");
  mode = env && env[0] == '0' ? 0 : env && !std::strcmp(env, "verify") ? 2 : 1;
  top = 0;
  for (const u32 place : PLACES)
  {
    u64 hash = 0xcbf29ce484222325ull;
    for (u32 i = 0; i < 32; ++i)
      hash = (hash ^ Read32(place + i * 4)) * 0x100000001b3ull;
    if (hash == CODE && mode)
      top = place;
  }
}

#ifdef SKIES_VERTEX_NEON
using Four = float32x4_t;
inline Four Set(float a, float b, float c, float d) { const float v[4] = {a, b, c, d}; return vld1q_f32(v); }
inline Four Load(const u8* p) { return vreinterpretq_f32_u8(vrev32q_u8(vld1q_u8(p))); }
inline void Store(u8* p, Four v) { vst1q_u8(p, vrev32q_u8(vreinterpretq_u8_f32(v))); }
inline void Out(float* p, Four v) { vst1q_f32(p, v); }
template <int LANE> Four Lane(Four v) { return vdupq_laneq_f32(v, LANE); }
inline Four Times(Four a, Four b) { return vmulq_f32(a, b); }
inline Four Plus(Four a, Four b) { return vaddq_f32(a, b); }
inline Four Fused(Four a, Four b, Four c, bool&) { return vfmaq_f32(c, a, b); }
using Sizes = uint32x4_t;
inline Sizes SetSizes(u32 a, u32 b, u32 c, u32 d) { const u32 v[4] = {a, b, c, d}; return vld1q_u32(v); }
// Some lane is neither a zero nor of a magnitude from `least` (as bits) to 2^40
inline bool Unusual(Four v, Sizes least)
{
  const uint32x4_t size = vandq_u32(vreinterpretq_u32_f32(v), vdupq_n_u32(0x7fffffff));
  const uint32x4_t small = vbicq_u32(vcltq_u32(size, least), vceqzq_u32(size));
  return vmaxvq_u32(vorrq_u32(vcgtq_u32(size, vdupq_n_u32(0x53800000)), small)) != 0;
}
inline bool PlainRounding() { u64 v; __asm__("mrs %0, fpcr" : "=r"(v)); return (v & 0x00c00000u) == 0; }
#else
using Four = __m128;
inline Four Set(float a, float b, float c, float d) { return _mm_setr_ps(a, b, c, d); }
inline __m128i Swapped(__m128i v)
{
  v = _mm_or_si128(_mm_slli_epi16(v, 8), _mm_srli_epi16(v, 8));
  return _mm_shufflehi_epi16(_mm_shufflelo_epi16(v, 0xB1), 0xB1);
}
inline Four Load(const u8* p) { return _mm_castsi128_ps(Swapped(_mm_loadu_si128(reinterpret_cast<const __m128i*>(p)))); }
inline void Store(u8* p, Four v) { _mm_storeu_si128(reinterpret_cast<__m128i*>(p), Swapped(_mm_castps_si128(v))); }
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
using Sizes = __m128i;
inline Sizes SetSizes(u32 a, u32 b, u32 c, u32 d)
{
  return _mm_setr_epi32(static_cast<int>(a), static_cast<int>(b), static_cast<int>(c), static_cast<int>(d));
}
inline bool Unusual(Four v, Sizes least)
{
  const __m128i size = _mm_and_si128(_mm_castps_si128(v), _mm_set1_epi32(0x7fffffff));
  const __m128i large = _mm_cmpgt_epi32(size, _mm_set1_epi32(0x53800000));
  const __m128i small = _mm_andnot_si128(_mm_cmpeq_epi32(size, _mm_setzero_si128()),
                                         _mm_cmpgt_epi32(least, size));
  return _mm_movemask_epi8(_mm_or_si128(large, small)) != 0;
}
inline bool PlainRounding() { return (_mm_getcsr() & 0x6000) == 0; }
#endif

struct Matrix
{
  std::array<Four, 4> columns;  // of three rows; the fourth lane is 0
  Sizes point, direction;       // the least magnitudes for a vertex's x y z nx and z nx ny nz, as bits
};
constexpr u32 SMALLEST = 0x00800000, LEAST_PLACE = (127 - 103) << 23;  // the smallest normal number; 2^-103

// The least magnitude, as bits, of what may be multiplied with these three: 2^-80 over the smallest of them that isn't 0
inline u32 LeastBeside(float a, float b, float c)
{
  u32 smallest = 0x7fffffffu;
  for (const float v : {a, b, c})
    if (const u32 size = std::bit_cast<u32>(v) & 0x7fffffffu)
      smallest = std::min(smallest, size);
  const u32 exponent = smallest >> 23;  // 1 to 167, as Take checks; 255: all are 0, and so is every product
  return exponent > 167 ? SMALLEST : (2 * 127 - 80 - exponent) << 23;
}

// The matrix in its registers (f6 to f9, f31, f30), as the routine left it there
inline bool Take(const CPUState& c, Matrix& out)
{
  std::array<float, 12> m;
  constexpr std::array<u32, 6> REGISTERS = {6, 7, 8, 9, 31, 30};
  for (u32 i = 0; i < 6; ++i)
  {
    const f64 first = c.fpr[REGISTERS[i]], second = c.ps1[REGISTERS[i]];
    m[2 * i] = static_cast<float>(first);
    m[2 * i + 1] = static_cast<float>(second);
    if (!(m[2 * i] == first) || !(m[2 * i + 1] == second))
      return false;
  }
  for (u32 i = 0; i < 4; ++i)
  {
    out.columns[i] = Set(m[i], m[4 + i], m[8 + i], 0);
    const u32 least = i == 3 ? LEAST_PLACE : SMALLEST;
    if (Unusual(out.columns[i], SetSizes(least, least, least, least)))
      return false;
  }
  const u32 x = LeastBeside(m[0], m[4], m[8]), y = LeastBeside(m[1], m[5], m[9]), z = LeastBeside(m[2], m[6], m[10]);
  out.point = SetSizes(x, y, z, x);
  out.direction = SetSizes(z, x, y, z);
  return true;
}

inline bool Usable(const CPUState& c)
{
  const u32 out = c.gpr[4], in = c.gpr[5], left = c.ctr;
  if (!left || left > 0x10000 || (c.fpscr & 3) || (c.hid2 & 0xa0000000u) != 0xa0000000u || !(c.msr & 0x2000) ||
      c.gqr[0] || c.reserve_valid || ((in | out) & 3) || !PlainRounding())
    return false;
  const u32 bytes = left * STRIDE;
  const auto plain = [bytes](u32 at) { return at >= 0x80003000u && at <= 0x81800000u - 16 && bytes <= 0x81800000u - 16 - at; };
  return plain(in) && plain(out) && (in == out || (in < out ? out - in : in - out) >= bytes);
}

// `turns` vertices, 1 to 8. False, with nothing changed: the module's.
inline bool Turns(CPUState& c, const Matrix& matrix, u8* ram, u32 turns)
{
  const auto& [x, y, z, w] = matrix.columns;
  const u8* in = ram + (c.gpr[5] & 0x01ffffffu);
  std::array<u8, TURNS * STRIDE + 4> made;
  // The last vertex's steps stay in f0 to f5 and f10 to f15, a register for each of the three rows
  Four x_part{}, y_part{}, place{}, place_half{}, sum{}, y_half{}, normal{}, normal_half{};
  bool declined = false;
  for (u32 i = 0; i < turns; ++i, in += STRIDE)
  {
    const Four point = Load(in), direction = Load(in + 8);  // x y z nx, z nx ny nz
    declined |= Unusual(point, matrix.point) || Unusual(direction, matrix.direction);
    x_part = Times(x, Lane<0>(point));
    y_part = Times(y, Lane<1>(point));
    place_half = Plus(w, y_part);  // (the fused step with 1.0)
    place = Plus(Fused(z, Lane<2>(point), x_part, declined), place_half);
    y_half = Times(y, Lane<2>(direction));
    sum = Plus(Times(x, Lane<1>(direction)), y_half);
    normal = Fused(z, Lane<3>(direction), sum, declined);
    normal_half = Plus(w, y_half);
    Store(made.data() + i * STRIDE, place);
    Store(made.data() + i * STRIDE + 12, normal);  // (its fourth lane is in the next one's place)
  }
  if (declined)
    return false;
  const auto keep = [&c](u32 reg, Four first, Four second) {
    float a[4], b[4];
    Out(a, first);
    Out(b, second);
    for (u32 row = 0; row < 3; ++row)
    {
      c.fpr[reg + row] = a[row];
      c.ps1[reg + row] = b[row];
    }
  };
  keep(0, x_part, y_part);
  keep(3, place, place_half);
  keep(10, sum, y_half);
  keep(13, normal, normal_half);
  float last[4];
  Out(last, Load(in - 16));
  c.fpr[28] = last[3];
  c.ps1[28] = 1.0;
  c.fpr[29] = last[1];
  c.ps1[29] = last[2];
  const u32 bits = std::bit_cast<u32>(static_cast<float>(c.fpr[15]));
  const u32 kind = (bits & 0x7fffffffu) ? (bits >> 31 ? 0x08u : 0x04u) : (bits >> 31 ? 0x12u : 0x02u);
  c.fpscr = (c.fpscr & ~0x1f000u) | kind << 12;
  std::memcpy(ram + (c.gpr[4] & 0x01ffffffu), made.data(), turns * STRIDE);
  c.gpr[4] += turns * STRIDE;
  c.gpr[5] += turns * STRIDE;
  c.ctr -= turns;
  return true;
}

// The routine's end: f31 down to f14 from its stack frame, the first halves as the doubles they were, the second ones as
// singles; and the return, where the dispatch ends.
struct Saved
{
  static constexpr u32 FIRST = 14, COUNT = 18;
  std::array<f64, COUNT> firsts, seconds;

  bool Read(const CPUState& c, u32 written, u32 bytes)
  {
    const u32 frame = c.gpr[1];
    if ((frame & 7) || frame < 0x80003000u || frame > 0x81800000u - FRAME - 16 || (c.lr & 3) ||
        (written < frame + FRAME && frame < written + bytes))
      return false;
    for (u32 i = 0; i < COUNT; ++i)
    {
      const u32 at = frame + 0x10 + 0x10 * i, bits = Read32(at + 12), size = bits & 0x7fffffffu;
      if (size && (size < 0x00800000u || size >= 0x7f800000u))
        return false;
      firsts[i] = std::bit_cast<f64>(static_cast<u64>(Read32(at)) << 32 | Read32(at + 4));
      seconds[i] = std::bit_cast<f32>(bits);
    }
    return true;
  }
  void Return(CPUState& c) const
  {
    for (u32 i = 0; i < COUNT; ++i)
    {
      c.fpr[FIRST + i] = firsts[i];
      c.ps1[FIRST + i] = seconds[i];
    }
    c.gpr[1] += FRAME;
    c.pc = c.lr;
  }
};

// One dispatch: its cycles, or 0 with nothing changed: the module's
inline u32 Once(CPUState& c, const Matrix& matrix, u8* ram)
{
  const u32 left = c.ctr;
  if (left > TURNS)
    return Turns(c, matrix, ram, TURNS) ? TURNS * TURN_CYCLES : 0;
  // (Japan's end has a slice end inside, which is reached after 8 vertices)
  Saved saved;
  if ((left == TURNS && top == PLACES[2]) || !saved.Read(c, c.gpr[4], left * STRIDE) || !Turns(c, matrix, ram, left))
    return 0;
  saved.Return(c);
  return left * TURN_CYCLES + END_CYCLES;
}
}  // namespace host::vertexloop
