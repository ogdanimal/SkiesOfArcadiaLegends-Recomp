// SPDX-License-Identifier: GPL-3.0-or-later
// The game's 3x4 matrix product (PSMTXConcat; USA 0x80238b60) with SSE, in the Linux x86-64 module only: SKIES_AFFINE=1, which
// the Steam Deck tuning sets (standalone/src/deck_profile.cpp). Registers, memory, flags and cycles come out as the
// recompiled routine leaves them; anything out of the ordinary is declined and runs there (affine.S).
// tools/sa-affine-test.sh compares the two. tools/module-linux.sh gives the disc's addresses: SKIES_AFFINE_ENTRY and
// SKIES_AFFINE_CONSTANT (its 0.0, 1.0).
#include "moderngekko/cpu_state.h"
#include <bit>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <immintrin.h>

extern "C" void (*g_mem_write_journal)(uint32_t, uint32_t, void*);
namespace
{
using Word = uint32_t;
using Chain = uint64_t;
using Byte = uint8_t;
static_assert(sizeof(CPUState) == 3560);

constexpr Word ENTRY = SKIES_AFFINE_ENTRY, CONSTANT = SKIES_AFFINE_CONSTANT;
// The generated code is split every 512 bytes: 40 of the 51 instructions before the edge on the USA disc, 7 on the
// European; on the Japanese all of them are in one part. A dispatch may end at the edge (256 cycles), so there must be
// room to get past it.
constexpr Word COUNT = 51, BEFORE = ((ENTRY | 511) + 1 - ENTRY) / 4;
constexpr bool SPLIT = BEFORE < COUNT;
constexpr Chain MOST_CYCLES = SPLIT ? 255 - BEFORE : 255;

bool enabled()
{
  const char* option = std::getenv("SKIES_AFFINE");
  return option && std::strcmp(option, "1") == 0 && __builtin_cpu_supports("avx") &&
         __builtin_cpu_supports("ssse3") && __builtin_cpu_supports("fma");
}

bool valid(Word p)
{
  return p >= 0x80003000 && p <= 0x817fffd0 && !(p & 3);
}

void save_double(Byte* addr, double value)
{
  const Chain bits = __builtin_bswap64(std::bit_cast<Chain>(value));
  std::memcpy(addr, &bits, sizeof(bits));
}

void save_row(CPUState& c, unsigned i, __m128 row)
{
  c.fpr[i] = row[0];
  c.ps1[i] = row[1];
  c.fpr[i + 1] = row[2];
  c.ps1[i + 1] = row[3];
}

// No observable writes until all checks and input loads are complete.
__attribute__((target("avx,fma,ssse3")))
int concatenate(CPUState& c, Chain* chain, Word link)
{
  const Word a = c.gpr[3], b = c.gpr[4], out = c.gpr[5], sp = c.gpr[1] - 64;
  const auto overlaps_stack = [sp](Word p) { return p < sp + 64 && p + 48 > sp; };
  if (g_mem_write_journal || c.host_call || !c.ram || c.ram_size != 24u * 1024 * 1024 ||
      (c.hid2 & 0xa0000000u) != 0xa0000000u || !(c.msr & 0x2000) || (c.fpscr & 3) ||
      c.gqr[0] || c.reserve_valid || c.exception || c.lr != link || (link & 3) ||
      chain[5] > MOST_CYCLES || chain[7] > MOST_CYCLES - chain[5] || (SPLIT && chain[6] >= 2047) ||
      !valid(a) || !valid(b) || !valid(out) || !valid(sp) || sp > 0x817fffc0 ||
      overlaps_stack(a) || overlaps_stack(b) || overlaps_stack(out) || (_mm_getcsr() & 0x6000))
    return 0;
  const auto ptr = [&c](Word p) { return c.ram + (p - 0x80000000); };
  Chain constant;
  std::memcpy(&constant, ptr(CONSTANT), 8);
  if (constant != 0x0000803f00000000ull)
    return 0;

  const __m128i reverse = _mm_setr_epi8(3,2,1,0, 7,6,5,4, 11,10,9,8, 15,14,13,12);
  __m128 left[3], right[3], result[3];
  __m128i invalid = _mm_setzero_si128();
  for (unsigned i = 0; i != 3; ++i)
  {
    left[i] = _mm_castsi128_ps(_mm_shuffle_epi8(
        _mm_loadu_si128(reinterpret_cast<const __m128i*>(ptr(a) + 16*i)), reverse));
    right[i] = _mm_castsi128_ps(_mm_shuffle_epi8(
        _mm_loadu_si128(reinterpret_cast<const __m128i*>(ptr(b) + 16*i)), reverse));
    // Restrict to signed zero and ordinary finite operands of magnitude 2^-40 through 2^40.
    for (int side = 0; side < 2; ++side)
    {
      const auto value = _mm_castps_si128(side ? right[i] : left[i]);
      const auto mag = _mm_and_si128(value, _mm_set1_epi32(0x7fffffff));
      const auto large = _mm_cmpgt_epi32(mag, _mm_set1_epi32(0x53800000));
      const auto small = _mm_cmpgt_epi32(_mm_set1_epi32(0x2b800000), mag);
      const auto zero = _mm_cmpeq_epi32(mag, _mm_setzero_si128());
      invalid = _mm_or_si128(invalid, _mm_or_si128(large, _mm_andnot_si128(zero, small)));
    }
  }
  if (!_mm_testz_si128(invalid, invalid))
    return 0;

  for (unsigned i = 0; i != 3; ++i)
  {
    // Preserve the order of the paired-single instructions. Only the second pair
    // receives the final homogeneous term, including its signed-zero behavior.
    auto row = _mm_mul_ps(right[0], _mm_shuffle_ps(left[i], left[i], 0));
    row = _mm_fmadd_ps(right[1], _mm_shuffle_ps(left[i], left[i], 85), row);
    row = _mm_fmadd_ps(right[2], _mm_shuffle_ps(left[i], left[i], 170), row);
    auto last = _mm_fmadd_ps(_mm_setr_ps(0, 0, 0, 1), _mm_shuffle_ps(left[i], left[i], 255), row);
    result[i] = _mm_blend_ps(row, last, 12);
  }

  // Preserve backchain, saved primary values, live secondary lanes and volatile registers.
  const Word backchain = __builtin_bswap32(c.gpr[1]);
  std::memcpy(ptr(sp), &backchain, 4);
  save_double(ptr(sp + 8), c.fpr[14]);
  save_double(ptr(sp + 16), c.fpr[15]);
  save_double(ptr(sp + 40), c.fpr[31]);
  for (unsigned i = 0; i != 3; ++i)
    _mm_storeu_si128(reinterpret_cast<__m128i*>(ptr(out) + 16*i),
                     _mm_shuffle_epi8(_mm_castps_si128(result[i]), reverse));
  save_row(c, 0, _mm_shuffle_ps(result[2], left[0], 238));
  save_row(c, 2, _mm_shuffle_ps(result[2], left[1], 228));
  save_row(c, 4, left[2]);
  for (unsigned i = 0; i != 3; ++i)
    save_row(c, 6 + 2*i, right[i]);
  save_row(c, 12, result[0]);
  c.ps1[14] = result[1][1];
  c.ps1[15] = result[1][3];
  c.ps1[31] = 1;
  const Word bits = std::bit_cast<Word>(result[2][2]);
  const Word classification = (bits & 0x7fffffff) ? ((bits >> 31) ? 8 : 4) : ((bits >> 31) ? 18 : 2);
  c.fpscr = (c.fpscr & ~0x1f000u) | (classification << 12);
  c.pc = link;
  c.gpr[6] = CONSTANT;
  c.downcount -= static_cast<int64_t>(COUNT + chain[7]);
  chain[7] = 0;
  if (SPLIT)
    ++chain[6];
  return 1;
}
}  // namespace

extern "C" int SkiesTryAffine(CPUState* cpu, uint64_t* chain, uint64_t route)
{
  static const bool use = enabled();
  if (!use || uint32_t(route) != ENTRY)
    return 0;
  return concatenate(*cpu, chain, uint32_t(route >> 32));
}
