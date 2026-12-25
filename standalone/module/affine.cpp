// SPDX-License-Identifier: GPL-3.0-or-later
// The game's 3x4 matrix product (PSMTXConcat; USA 0x80238b60) with SSE + FMA or NEON, in the Linux x86-64 and the Android
// module: 5 to 8% of the game's thread everywhere. Registers, memory, flags and cycles come out as the recompiled routine
// leaves them; anything out of the ordinary is declined and runs there (affine.S). SKIES_AFFINE=0 turns it off.
// tools/sa-affine-test.sh compares the two. tools/module-linux.sh gives the disc's addresses: SKIES_AFFINE_ENTRY and
// SKIES_AFFINE_CONSTANT (its 0.0, 1.0).
#include "chain.h"
#include "moderngekko/cpu_state.h"
#include <bit>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#if defined(__aarch64__)
#include <arm_neon.h>
#else
#include <immintrin.h>
#endif

extern "C" void (*g_mem_write_journal)(uint32_t, uint32_t, void*);
namespace
{
using Word = uint32_t;
using Chain = uint64_t;
using chain::BACK, chain::CYCLES, chain::PENDING;
using Byte = uint8_t;
static_assert(sizeof(CPUState) == 3560);

constexpr Word ENTRY = SKIES_AFFINE_ENTRY, CONSTANT = SKIES_AFFINE_CONSTANT;
// The generated code is split every 512 bytes: 40 of the 51 instructions before the edge on the USA disc, 7 on the
// European; on the Japanese all of them are in one part. A dispatch may end at the edge (256 cycles), so there must be
// room to get past it.
constexpr Word COUNT = 51, BEFORE = ((ENTRY | 511) + 1 - ENTRY) / 4;
constexpr bool SPLIT = BEFORE < COUNT;
constexpr Chain MOST_CYCLES = SPLIT ? chain::MOST_CYCLES - BEFORE : chain::MOST_CYCLES;

bool enabled()
{
  const char* option = std::getenv("SKIES_AFFINE");
  if (option && option[0] == '0')
    return false;
#if defined(__aarch64__)
  return true;
#else
  return __builtin_cpu_supports("avx") && __builtin_cpu_supports("ssse3") && __builtin_cpu_supports("fma");
#endif
}

// Four singles. `Step` is the module's fused multiply-add: a * one lane of b + c, rounded once
#if defined(__aarch64__)
#define VECTOR_CODE
using Row = float32x4_t;
// Round to nearest. Flush to zero is on in the game (its non-IEEE mode) and makes no difference: out_of_range keeps
// every step away from denormals
bool plain_rounding() { uint64_t fpcr; __asm__("mrs %0, fpcr" : "=r"(fpcr)); return (fpcr & 0x00c00000u) == 0; }
Row load_row(const Byte* p) { return vreinterpretq_f32_u8(vrev32q_u8(vld1q_u8(p))); }
void store_row(Byte* p, Row row) { vst1q_u8(p, vrev32q_u8(vreinterpretq_u8_f32(row))); }
template <int LANE> Row times(Row a, Row b) { return vmulq_laneq_f32(a, b, LANE); }
template <int LANE> Row step(Row a, Row b, Row c) { return vfmaq_laneq_f32(c, a, b, LANE); }
Row last_column() { const float v[4] = {0, 0, 0, 1}; return vld1q_f32(v); }
Row low_high(Row low, Row high) { return vcombine_f32(vget_low_f32(low), vget_high_f32(high)); }
Row high_high(Row a, Row b) { return vcombine_f32(vget_high_f32(a), vget_high_f32(b)); }
// Some lane is neither a signed zero nor an ordinary number of magnitude 2^-40 through 2^40
bool out_of_range(Row row)
{
  const uint32x4_t mag = vandq_u32(vreinterpretq_u32_f32(row), vdupq_n_u32(0x7fffffff));
  const uint32x4_t small = vbicq_u32(vcltq_u32(mag, vdupq_n_u32(0x2b800000)), vceqzq_u32(mag));
  return vmaxvq_u32(vorrq_u32(vcgtq_u32(mag, vdupq_n_u32(0x53800000)), small)) != 0;
}
#else
#define VECTOR_CODE __attribute__((target("avx,fma,ssse3")))
using Row = __m128;
bool plain_rounding() { return (_mm_getcsr() & 0x6000) == 0; }
VECTOR_CODE inline __m128i reverse() { return _mm_setr_epi8(3,2,1,0, 7,6,5,4, 11,10,9,8, 15,14,13,12); }
VECTOR_CODE inline Row load_row(const Byte* p)
{
  return _mm_castsi128_ps(_mm_shuffle_epi8(_mm_loadu_si128(reinterpret_cast<const __m128i*>(p)), reverse()));
}
VECTOR_CODE inline void store_row(Byte* p, Row row)
{
  _mm_storeu_si128(reinterpret_cast<__m128i*>(p), _mm_shuffle_epi8(_mm_castps_si128(row), reverse()));
}
template <int LANE> VECTOR_CODE inline Row times(Row a, Row b) { return _mm_mul_ps(a, _mm_shuffle_ps(b, b, LANE * 85)); }
template <int LANE> VECTOR_CODE inline Row step(Row a, Row b, Row c)
{
  return _mm_fmadd_ps(a, _mm_shuffle_ps(b, b, LANE * 85), c);
}
VECTOR_CODE inline Row last_column() { return _mm_setr_ps(0, 0, 0, 1); }
VECTOR_CODE inline Row low_high(Row low, Row high) { return _mm_shuffle_ps(low, high, 228); }
VECTOR_CODE inline Row high_high(Row a, Row b) { return _mm_shuffle_ps(a, b, 238); }
// Some lane is neither a signed zero nor an ordinary number of magnitude 2^-40 through 2^40
VECTOR_CODE inline bool out_of_range(Row row)
{
  const auto mag = _mm_and_si128(_mm_castps_si128(row), _mm_set1_epi32(0x7fffffff));
  const auto large = _mm_cmpgt_epi32(mag, _mm_set1_epi32(0x53800000));
  const auto small = _mm_cmpgt_epi32(_mm_set1_epi32(0x2b800000), mag);
  const auto bad = _mm_or_si128(large, _mm_andnot_si128(_mm_cmpeq_epi32(mag, _mm_setzero_si128()), small));
  return _mm_movemask_epi8(bad) != 0;
}
#endif

bool valid(Word p)
{
  return p >= 0x80003000 && p <= 0x817fffd0 && !(p & 3);
}

void save_double(Byte* addr, double value)
{
  const Chain bits = __builtin_bswap64(std::bit_cast<Chain>(value));
  std::memcpy(addr, &bits, sizeof(bits));
}

void save_row(CPUState& c, unsigned i, Row row)
{
  c.fpr[i] = row[0];
  c.ps1[i] = row[1];
  c.fpr[i + 1] = row[2];
  c.ps1[i + 1] = row[3];
}

// No observable writes until all checks and input loads are complete.
VECTOR_CODE
int concatenate(CPUState& c, Chain* chain, Word link)
{
  const Word a = c.gpr[3], b = c.gpr[4], out = c.gpr[5], sp = c.gpr[1] - 64;
  const auto overlaps_stack = [sp](Word p) { return p < sp + 64 && p + 48 > sp; };
  if (g_mem_write_journal || c.host_call || !c.ram || c.ram_size != 24u * 1024 * 1024 ||
      (c.hid2 & 0xa0000000u) != 0xa0000000u || !(c.msr & 0x2000) || (c.fpscr & 3) ||
      c.gqr[0] || c.reserve_valid || c.exception || c.lr != link || (link & 3) ||
      chain[CYCLES] > MOST_CYCLES || chain[PENDING] > MOST_CYCLES - chain[CYCLES] ||
      (SPLIT && chain[BACK] >= chain::MOST_BACK) ||
      !valid(a) || !valid(b) || !valid(out) || !valid(sp) || sp > 0x817fffc0 ||
      overlaps_stack(a) || overlaps_stack(b) || overlaps_stack(out) || !plain_rounding())
    return 0;
  const auto ptr = [&c](Word p) { return c.ram + (p - 0x80000000); };
  Chain constant;
  std::memcpy(&constant, ptr(CONSTANT), 8);
  if (constant != 0x0000803f00000000ull)
    return 0;

  Row left[3], right[3], result[3];
  bool bad = false;
  for (unsigned i = 0; i != 3; ++i)
  {
    left[i] = load_row(ptr(a) + 16*i);
    right[i] = load_row(ptr(b) + 16*i);
    bad |= out_of_range(left[i]);
    bad |= out_of_range(right[i]);
  }
  if (bad)
    return 0;

  for (unsigned i = 0; i != 3; ++i)
  {
    // The order of the paired-single instructions. Only the second pair gets the last term, for its signed zeros too:
    // the first step must stay a plain multiply, and the first pair without that term
    Row row = times<0>(right[0], left[i]);
    row = step<1>(right[1], left[i], row);
    row = step<2>(right[2], left[i], row);
    result[i] = low_high(row, step<3>(last_column(), left[i], row));
  }

  // Preserve backchain, saved primary values, live secondary lanes and volatile registers.
  const Word backchain = __builtin_bswap32(c.gpr[1]);
  std::memcpy(ptr(sp), &backchain, 4);
  save_double(ptr(sp + 8), c.fpr[14]);
  save_double(ptr(sp + 16), c.fpr[15]);
  save_double(ptr(sp + 40), c.fpr[31]);
  for (unsigned i = 0; i != 3; ++i)
    store_row(ptr(out) + 16*i, result[i]);
  save_row(c, 0, high_high(result[2], left[0]));
  save_row(c, 2, low_high(result[2], left[1]));
  save_row(c, 4, left[2]);
  for (unsigned i = 0; i != 3; ++i)
    save_row(c, 6 + 2*i, right[i]);
  save_row(c, 12, result[0]);
  c.ps1[14] = result[1][1];
  c.ps1[15] = result[1][3];
  c.ps1[31] = 1;
  const Word bits = std::bit_cast<Word>(float{result[2][2]});
  const Word classification = (bits & 0x7fffffff) ? ((bits >> 31) ? 8 : 4) : ((bits >> 31) ? 18 : 2);
  c.fpscr = (c.fpscr & ~0x1f000u) | (classification << 12);
  c.pc = link;
  c.gpr[6] = CONSTANT;
  c.downcount -= static_cast<int64_t>(COUNT + chain[PENDING]);
  chain[PENDING] = 0;
  if (SPLIT)
    ++chain[BACK];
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
