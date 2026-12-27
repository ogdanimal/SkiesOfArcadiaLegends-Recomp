// SPDX-License-Identifier: GPL-3.0-or-later
// The game's 3x4 matrix product (PSMTXConcat; USA 0x80238b60) with SSE (with or without FMA) or NEON, in every
// module: 5 to 8% of the game's thread everywhere. Beside it a matrix times a vector (PSMTXMultVec) and the copy of a
// matrix (PSMTXCopy). Registers, memory, flags and cycles come out as the recompiled routine leaves them; anything out of
// the ordinary is declined and runs there (affine.S). SKIES_AFFINE=0 turns all three off, SKIES_AFFINE=product the last two.
// tools/sa-affine-test.sh compares them. tools/module-linux.sh gives the disc's addresses: SKIES_AFFINE_ENTRY,
// SKIES_AFFINE_CONSTANT (its 0.0, 1.0), SKIES_VECTOR_ENTRY and SKIES_MATRIX_COPY_ENTRY.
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
#if defined(_WIN32)
#include <intrin.h>
#endif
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

#if !defined(__aarch64__)
bool has_fma()
{
  // As the fused steps of the generated code (GXRuntime's host_fma.c): for tests on a processor that has it
  const char* without = std::getenv("MODERNGEKKO_NO_FMA3");
  if (without && without[0] == '1')
    return false;
#if defined(_WIN32)
  // __builtin_cpu_supports needs a library that isn't linked. SSSE3, FMA, OSXSAVE and AVX, and the system saves the registers
  constexpr int NEEDED = 1 << 9 | 1 << 12 | 1 << 27 | 1 << 28;
  int leaf[4];
  __cpuid(leaf, 1);
  if ((leaf[2] & NEEDED) != NEEDED)
    return false;
  uint32_t low, high;
  __asm__("xgetbv" : "=a"(low), "=d"(high) : "c"(0));
  return (low & 6) == 6;
#else
  return __builtin_cpu_supports("avx") && __builtin_cpu_supports("ssse3") && __builtin_cpu_supports("fma");
#endif
}
#endif

bool enabled()
{
  const char* option = std::getenv("SKIES_AFFINE");
  return !option || option[0] != '0';
}

bool only_product()
{
  const char* option = std::getenv("SKIES_AFFINE");
  return option && !std::strcmp(option, "product");
}

// Four singles. `step` is the module's fused multiply-add: a * one lane of b + c, rounded once; `fused` is a * b + c, of which
// only the first two lanes are used. They set their last argument when they can't tell the result
#if defined(__aarch64__)
using Row = float32x4_t;
// Round to nearest. Flush to zero is on in the game (its non-IEEE mode) and makes no difference: out_of_range keeps
// every step away from denormals
bool plain_rounding() { uint64_t fpcr; __asm__("mrs %0, fpcr" : "=r"(fpcr)); return (fpcr & 0x00c00000u) == 0; }
Row load_row(const Byte* p) { return vreinterpretq_f32_u8(vrev32q_u8(vld1q_u8(p))); }
void store_row(Byte* p, Row row) { vst1q_u8(p, vrev32q_u8(vreinterpretq_u8_f32(row))); }
template <int LANE> Row times(Row a, Row b) { return vmulq_laneq_f32(a, b, LANE); }
template <int LANE> Row step(Row a, Row b, Row c, bool&) { return vfmaq_laneq_f32(c, a, b, LANE); }
Row last_column() { const float v[4] = {0, 0, 0, 1}; return vld1q_f32(v); }
Row low_high(Row low, Row high) { return vcombine_f32(vget_low_f32(low), vget_high_f32(high)); }
Row high_high(Row a, Row b) { return vcombine_f32(vget_high_f32(a), vget_high_f32(b)); }
Row low_low(Row a) { return vcombine_f32(vget_low_f32(a), vget_low_f32(a)); }
Row product(Row a, Row b) { return vmulq_f32(a, b); }
Row fused(Row a, Row b, Row c, bool&) { return vfmaq_f32(c, a, b); }
Row point(Row row) { return vsetq_lane_f32(1, row, 3); }
// Some lane is neither a signed zero nor an ordinary number of magnitude LOW through HIGH (bits; 2^-40 through 2^40)
template <Word LOW = 0x2b800000, Word HIGH = 0x53800000> bool out_of_range(Row row)
{
  const uint32x4_t mag = vandq_u32(vreinterpretq_u32_f32(row), vdupq_n_u32(0x7fffffff));
  const uint32x4_t small = vbicq_u32(vcltq_u32(mag, vdupq_n_u32(LOW)), vceqzq_u32(mag));
  return vmaxvq_u32(vorrq_u32(vcgtq_u32(mag, vdupq_n_u32(HIGH)), small)) != 0;
}
#else
using Row = __m128;
bool plain_rounding() { return (_mm_getcsr() & 0x6000) == 0; }
template <int LANE> inline Row times(Row a, Row b) { return _mm_mul_ps(a, _mm_shuffle_ps(b, b, LANE * 85)); }
inline Row last_column() { return _mm_setr_ps(0, 0, 0, 1); }
inline Row low_high(Row low, Row high) { return _mm_shuffle_ps(low, high, 228); }
inline Row high_high(Row a, Row b) { return _mm_shuffle_ps(a, b, 238); }
inline Row low_low(Row a) { return _mm_movelh_ps(a, a); }
inline Row product(Row a, Row b) { return _mm_mul_ps(a, b); }
inline Row point(Row row)
{
  return _mm_or_ps(_mm_and_ps(row, _mm_castsi128_ps(_mm_setr_epi32(-1, -1, -1, 0))), last_column());
}
// Some lane is neither a signed zero nor an ordinary number of magnitude LOW through HIGH (bits; 2^-40 through 2^40)
template <Word LOW = 0x2b800000, Word HIGH = 0x53800000> inline bool out_of_range(Row row)
{
  const auto mag = _mm_and_si128(_mm_castps_si128(row), _mm_set1_epi32(0x7fffffff));
  const auto large = _mm_cmpgt_epi32(mag, _mm_set1_epi32(HIGH));
  const auto small = _mm_cmpgt_epi32(_mm_set1_epi32(LOW), mag);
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

// The state every routine here needs: paired singles without a scale, rounding to nearest, nothing pending
bool ready(const CPUState& c, const Chain* chain, Word link, Chain most)
{
  return !g_mem_write_journal && !c.host_call && c.ram && c.ram_size == 24u * 1024 * 1024 &&
         (c.hid2 & 0xa0000000u) == 0xa0000000u && (c.msr & 0x2000) && !(c.fpscr & 3) && !c.gqr[0] && !c.reserve_valid &&
         !c.exception && c.lr == link && !(link & 3) && chain[CYCLES] <= most && chain[PENDING] <= most - chain[CYCLES] &&
         plain_rounding();
}

void leave(CPUState& c, Chain* chain, Word link, Word cycles)
{
  c.pc = link;
  c.downcount -= static_cast<int64_t>(cycles + chain[PENDING]);
  chain[PENDING] = 0;
}

// FPSCR's class of the last result
void classify(CPUState& c, float last)
{
  const Word bits = std::bit_cast<Word>(last);
  const Word classification = (bits & 0x7fffffff) ? ((bits >> 31) ? 8 : 4) : ((bits >> 31) ? 18 : 2);
  c.fpscr = (c.fpscr & ~0x1f000u) | (classification << 12);
}

// The half a paired instruction only passes on: rounded to a single, so it must be one already
bool passes(double half)
{
  const float single = static_cast<float>(half);
  const Word mag = std::bit_cast<Word>(single) & 0x7fffffff;
  return single == half && (!mag || (mag >= 0x2b800000 && mag <= 0x53800000));
}

// The three routines, once for each way to do the fused steps
#if defined(__aarch64__)
#define VECTOR_CODE
namespace with_fma
{
#include "affine_routines.h"
}
#else
#define VECTOR_CODE __attribute__((target("avx,fma,ssse3")))
namespace with_fma
{
VECTOR_CODE inline __m128i reverse() { return _mm_setr_epi8(3,2,1,0, 7,6,5,4, 11,10,9,8, 15,14,13,12); }
VECTOR_CODE inline Row load_row(const Byte* p)
{
  return _mm_castsi128_ps(_mm_shuffle_epi8(_mm_loadu_si128(reinterpret_cast<const __m128i*>(p)), reverse()));
}
VECTOR_CODE inline void store_row(Byte* p, Row row)
{
  _mm_storeu_si128(reinterpret_cast<__m128i*>(p), _mm_shuffle_epi8(_mm_castps_si128(row), reverse()));
}
template <int LANE> VECTOR_CODE inline Row step(Row a, Row b, Row c, bool&)
{
  return _mm_fmadd_ps(a, _mm_shuffle_ps(b, b, LANE * 85), c);
}
VECTOR_CODE inline Row fused(Row a, Row b, Row c, bool&) { return _mm_fmadd_ps(a, b, c); }
#include "affine_routines.h"
}  // namespace with_fma
#undef VECTOR_CODE
#define VECTOR_CODE
// For a processor without FMA (older than about 2013, and some cheap newer ones): only what every x86-64 one has
namespace without_fma
{
inline __m128i swapped(__m128i v)
{
  v = _mm_or_si128(_mm_slli_epi16(v, 8), _mm_srli_epi16(v, 8));
  return _mm_shufflehi_epi16(_mm_shufflelo_epi16(v, 0xB1), 0xB1);
}
inline Row load_row(const Byte* p)
{
  return _mm_castsi128_ps(swapped(_mm_loadu_si128(reinterpret_cast<const __m128i*>(p))));
}
inline void store_row(Byte* p, Row row) { _mm_storeu_si128(reinterpret_cast<__m128i*>(p), swapped(_mm_castps_si128(row))); }
// The low two lanes of a * b + c, rounded once. In doubles: the product is exact, the sum rounds to 53 bits and then to
// 24. That is wrong only when the first rounding lands halfway between two singles (the 29 bits a single drops are 1000...)
// and wasn't exact: `unsure`
inline Row fused(Row a, Row b, Row c, bool& unsure)
{
  const __m128d x = _mm_mul_pd(_mm_cvtps_pd(a), _mm_cvtps_pd(b)), y = _mm_cvtps_pd(c), sum = _mm_add_pd(x, y);
  // (compared as 32-bit halves: the upper one always matches, and 0x0f0f leaves it out)
  const __m128i halfway = _mm_cmpeq_epi32(_mm_and_si128(_mm_castpd_si128(sum), _mm_set_epi32(0, 0x1fffffff, 0, 0x1fffffff)),
                                          _mm_set_epi32(0, 0x10000000, 0, 0x10000000));
  if (_mm_movemask_epi8(halfway) & 0x0f0f) [[unlikely]]
  {
    // What the sum lost, exactly (Knuth's two-sum)
    const __m128d part = _mm_sub_pd(sum, x), lost = _mm_add_pd(_mm_sub_pd(x, _mm_sub_pd(sum, part)), _mm_sub_pd(y, part));
    const __m128i inexact = _mm_castpd_si128(_mm_cmpneq_pd(lost, _mm_setzero_pd()));
    unsure |= (_mm_movemask_epi8(_mm_and_si128(halfway, inexact)) & 0x0f0f) != 0;
  }
  return _mm_cvtpd_ps(sum);
}
template <int LANE> inline Row step(Row a, Row b, Row c, bool& unsure)
{
  b = _mm_shuffle_ps(b, b, LANE * 85);
  const Row low = fused(a, b, c, unsure);
  return _mm_movelh_ps(low, fused(_mm_movehl_ps(a, a), b, _mm_movehl_ps(c, c), unsure));
}
#include "affine_routines.h"
}  // namespace without_fma
#endif
#undef VECTOR_CODE
}  // namespace

extern "C" int SkiesTryAffine(CPUState* cpu, uint64_t* chain, uint64_t route)
{
  static const bool use = enabled(), others = use && !only_product();
  const Word entry = uint32_t(route), link = uint32_t(route >> 32);
  if (!use || (entry != ENTRY && (!others || (entry != SKIES_VECTOR_ENTRY && entry != SKIES_MATRIX_COPY_ENTRY))))
    return 0;
#if !defined(__aarch64__)
  static const bool fma = has_fma();
  if (!fma)
    return without_fma::run(*cpu, chain, entry, link);
#endif
  return with_fma::run(*cpu, chain, entry, link);
}
