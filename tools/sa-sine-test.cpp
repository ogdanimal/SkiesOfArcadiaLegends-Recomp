// SPDX-License-Identifier: GPL-3.0-or-later
// The module's sine and cosine from a table (standalone/module/sine.cpp) against the recompiled routines: 400,000 calls, most of
// them with an angle seen before, at every fill of the time slice. The whole CPU state, the call chain and the stack are compared.
// Then the same with SKIES_SINE=verify's way, which must find nothing, and must find a wrong entry. tools/sa-affine-test.sh builds it;
// its main calls SineTest.
#undef NDEBUG
#include "../standalone/module/sine.cpp"
#include "sa-parts-test.h"
#include <array>
#include <cassert>
#include <cmath>
#include <cstdio>
#include <random>
#include <vector>

// On macOS the module's own objects have these names already
extern "C" void original_sine(CPUState*, uint64_t*, uint64_t);
extern "C" void original_cosine(CPUState*, uint64_t*, uint64_t);
extern "C" void original_rest(CPUState*, uint64_t*, uint64_t);  // the part with the sine's return
#if !defined(__APPLE__)
extern "C" void STANDIN(REAL_SINE)(CPUState* c, uint64_t* chain, uint64_t route) { original_sine(c, chain, route); }
extern "C" void STANDIN(REAL_COSINE)(CPUState* c, uint64_t* chain, uint64_t route) { original_cosine(c, chain, route); }
#endif

namespace
{
// The routines' constants: where they begin and r2, and the table of k pi/2's upper words, per disc
struct Place { Word sine, constants, base, quarters; };
constexpr Place PLACES[] = {{0x80262840, 0x8034cb20, 0x80350000, 0x802da6e0},
                            {0x80264f80, 0x80350730, 0x80353720, 0x802d77c8},
                            {0x802622f0, 0x8034c530, 0x8034fa80, 0x802da218}};
constexpr Place PLACE = SINE == PLACES[0].sine ? PLACES[0] : SINE == PLACES[1].sine ? PLACES[1] : PLACES[2];
static_assert(PLACE.sine == SINE);
constexpr double CONSTANTS[] = {0, 1.5707963267341256, 6.0771005065061922e-11, 6.077100506303966e-11, 2.0222662487959506e-21, 0.5,
  0.63661977236758138, 2.0222662487111665e-21, 8.4784276603688996e-32, 16777216, 4503601774854144, 1, 0.041666666666666602,
  -0.001388888888887411, 2.4801587289476729e-05, -2.7557314351390663e-07, 2.0875723212981748e-09, -1.1359647557788195e-11, 0.5, 0.28125,
  0, 0, 0, 0, 0, 0, 0, 0, 0.0083333333333224895, -0.00019841269829857949, 2.7557313707070068e-06, -2.5050760253406863e-08,
  1.5896909952115501e-10, -0.16666666666666632, 0.5};
// Where the game's calls come back to, all of them (the disc's bl): the routine's return can go on in its caller, which one place
// alone didn't show (Europe, 0x80265160)
constexpr int DISC = SINE == PLACES[0].sine ? 0 : SINE == PLACES[1].sine ? 1 : 2;
constexpr Word SINE_LINKS[3][13] = {
    {0x801238bc, 0x801ea014, 0x801ea528, 0x801ea55c, 0x801ea608, 0x801eac14, 0x801ead1c, 0x801ec79c, 0x80212b28,
     0x80212b60, 0x80212bdc, 0x80262a20, 0x80291964},
    {0x80123f20, 0x801ebb80, 0x801ec094, 0x801ec0c8, 0x801ec174, 0x801ec780, 0x801ec888, 0x801ee304, 0x8021539c,
     0x802153d4, 0x80215450, 0x80265160, 0x80294150},
    {0x8012389c, 0x801e9ee8, 0x801ea3fc, 0x801ea430, 0x801ea4dc, 0x801eaae8, 0x801eabf0, 0x801ec670, 0x802128a0,
     0x802128d8, 0x80212954, 0x802624d0, 0x80291414}};
constexpr Word COSINE_LINKS[3][9] = {
    {0x801238a4, 0x801ea03c, 0x801ea5ac, 0x801ea63c, 0x80212afc, 0x80212b84, 0x80212bb4, 0x80262a44, 0x802916ec},
    {0x80123f08, 0x801ebba8, 0x801ec118, 0x801ec1a8, 0x80215370, 0x802153f8, 0x80215428, 0x80265184, 0x80293ed8},
    {0x80123884, 0x801e9f10, 0x801ea480, 0x801ea510, 0x80212874, 0x802128fc, 0x8021292c, 0x802624f4, 0x8029119c}};
constexpr size_t SPAN = 0x400;  // of the stack, compared

struct Case { CPUState c; Chain chain[chain::WORDS]; std::array<uint8_t, SPAN> stack; };
Case s_start, s_want, s_got;

void Take(Case& to, const CPUState& c, const Chain* chain, const uint8_t* stack)
{
  std::memcpy(&to.c, &c, sizeof(c));
  std::memcpy(to.chain, chain, sizeof(to.chain));
  std::memcpy(to.stack.data(), stack, SPAN);
}
bool Same(const Case& a, const Case& b)
{
  return !std::memcmp(&a.c, &b.c, sizeof(a.c)) && !std::memcmp(a.chain, b.chain, sizeof(a.chain)) && a.stack == b.stack;
}
}  // namespace

int SineTest()
{
  std::vector<uint8_t> memory(RAM_SIZE);
  static CPUState c;
  c.ram = memory.data();
  c.ram_size = RAM_SIZE;
  for (size_t i = 0; i < std::size(CONSTANTS); ++i)
    Put(c, PLACE.constants + 8 * static_cast<Word>(i), std::bit_cast<Chain>(CONSTANTS[i]));
  for (Word i = 0; i < 32; ++i)
    Put(c, PLACE.quarters + 4 * i, static_cast<Word>(std::bit_cast<Chain>((i + 1) * 1.5707963267948966) >> 32));
  std::mt19937 rng(7331);
  const auto angle = [&rng]() -> double {
    const float turn = static_cast<float>(static_cast<int>(rng())) / 2147483648.0f;  // -1 to 1
    switch (rng() % 16)
    {
    case 0: return turn * 1e-3f;
    case 1: return turn * 500;
    case 2: return turn * 800000;
    case 3: return static_cast<float>(static_cast<int>(rng() % 129) - 64) * 1.5707964f;  // near the axes
    case 4: return (static_cast<int>(rng() % 129) - 64) * 1.5707963267948966;            // nearer: more of pi/2 is needed
    case 5: return turn * 1.5707963267948966;                                            // not a single
    case 6: return static_cast<float>(static_cast<int>(rng() % 721) - 360) * 0.017453292f;
    case 7: { const double odd[] = {0, -0.0, 1e-9, 1e-300, 1e7, -3e9, INFINITY, NAN}; return odd[rng() % 8]; }
    default: return turn * 6.2831855f;
    }
  };
  std::vector<double> known(600);
  for (double& v : known)
    v = angle();
  uint8_t* const stack = At(c, 0x80400000);
  const Word sp = 0x80400000 + SPAN - 0x40;
  static int (*const run)(CPUState*, uint64_t*, uint64_t) = SkiesTrySine;
  unsigned ended = 0;
  for (int i = 0; i < 400000; ++i)
  {
    if (rng() % 64 == 0)
      known[rng() % known.size()] = angle();
    const Word entry = rng() % 2 ? SINE : COSINE;
    const Word link = entry == SINE ? SINE_LINKS[DISC][rng() % std::size(SINE_LINKS[DISC])]
                                    : COSINE_LINKS[DISC][rng() % std::size(COSINE_LINKS[DISC])];
    for (int k = 0; k < 32; ++k)
    {
      c.gpr[k] = static_cast<Word>(rng());
      c.fpr[k] = static_cast<double>(rng());
      c.ps1[k] = static_cast<double>(rng());
    }
    c.gpr[1] = sp;
    c.gpr[2] = PLACE.base;
    c.fpr[1] = known[rng() % known.size()];
    c.cr = static_cast<Word>(rng());
    c.xer = static_cast<Word>(rng()) & CARRY;
    c.fpscr = 0xa0000004u | (rng() & NOT_ASKED) | (rng() % 4 ? 0x02000000u : 0) | (rng() % 8 ? 0 : 0x04000000u);
    c.msr = 0xa032;
    c.hid2 = 0xe0000000u;
    c.lr = link;
    c.pc = link - 4;
    c.downcount = -static_cast<int64_t>(rng() % 5000);
    Chain chain[chain::WORDS] = {};
    chain[CYCLES] = rng() % 3 ? 0 : rng() % 256;
    chain[PENDING] = rng() % (rng() % 2 ? 60 : 256);
    chain[BACK] = rng() % 16 ? rng() % 100 : 2030 + rng() % 20;
    for (size_t k = 0; k < SPAN; ++k)
      stack[k] = static_cast<uint8_t>(rng());
    // (a caller that goes on returns to the address in its own frame: no code there)
    for (Word k = 0; k < 0x40; k += 4)
      Put(c, sp + k, Word{0x80000104});
    const Chain route = Chain{link} << 32 | entry;
    Take(s_start, c, chain, stack);
    (entry == SINE ? original_sine : original_cosine)(&c, chain, route);
    Take(s_want, c, chain, stack);
    ended += c.pc != link;
    std::memcpy(&c, &s_start.c, sizeof(c));
    std::memcpy(chain, s_start.chain, sizeof(chain));
    std::memcpy(stack, s_start.stack.data(), SPAN);
    // (the second half in the mode that checks itself)
    const bool verify = i >= 200000;
    const bool done = run(&c, chain, route);
    // The routine went on in its caller: so does the caller here, as its own code does when a call comes back to it
    const bool goes_on = GoesOnInCaller(entry, link);
    if (done && goes_on && c.pc == link)
      original_rest(&c, chain, Chain{link} << 32 | link);
    Take(s_got, c, chain, stack);
    if (!Same(s_got, done ? s_want : s_start))
    {
      std::printf("sine: case %d differs: %s of %a (%016llx), back to %08x, %s, slice %llu + %llu, steps %llu\n", i, entry == SINE ? "sine" : "cosine",
                  s_start.c.fpr[1], static_cast<unsigned long long>(std::bit_cast<Chain>(s_start.c.fpr[1])), link, done ? "done" : "left",
                  static_cast<unsigned long long>(s_start.chain[CYCLES]), static_cast<unsigned long long>(s_start.chain[PENDING]),
                  static_cast<unsigned long long>(s_start.chain[BACK]));
      const auto* got = reinterpret_cast<const uint8_t*>(&s_got.c);
      const auto* want = reinterpret_cast<const uint8_t*>(&(done ? s_want : s_start).c);
      for (size_t k = 0; k < sizeof(c); ++k)
        if (got[k] != want[k])
          std::printf(" state byte %zu: %02x, routine %02x\n", k, got[k], want[k]);
      for (size_t k = 0; k < SPAN; ++k)
        if (s_got.stack[k] != (done ? s_want : s_start).stack[k])
          std::printf(" stack r1%+d: %02x, routine %02x\n", static_cast<int>(k) - static_cast<int>(SPAN - 0x40), s_got.stack[k],
                      (done ? s_want : s_start).stack[k]);
      for (int k = 0; k < chain::WORDS; ++k)
        if (s_got.chain[k] != (done ? s_want : s_start).chain[k])
          std::printf(" chain %d: %llu, routine %llu\n", k, static_cast<unsigned long long>(s_got.chain[k]),
                      static_cast<unsigned long long>((done ? s_want : s_start).chain[k]));
      return 1;
    }
    if (done && verify)
      for (auto& set : s_table)
      {
        // This call's entry, if it stayed: the way SKIES_SINE=verify goes, then with one bit wrong
        Entry* e = &set[0];
        for (; e != set + 2 && (e->angle != std::bit_cast<Chain>(s_start.c.fpr[1]) || e->entry != entry ||
                                e->fpscr != (s_start.c.fpscr & ~NOT_ASKED)); ++e);
        if (e == set + 2 || !Fits(*e, s_start.chain))
          continue;
        for (const bool wrong : {false, true})
        {
          std::memcpy(&c, &s_start.c, sizeof(c));
          std::memcpy(chain, s_start.chain, sizeof(chain));
          std::memcpy(stack, s_start.stack.data(), SPAN);
          Entry changed = *e;
          if (wrong)
            i % 3 == 0 ? void(++changed.cycles) : i % 3 == 1 ? void(changed.f[i % 8] += 1) : void(++changed.r4);
          const Chain before = count[DIFFER];
          Verify(c, chain, entry, changed);
          if (goes_on && c.pc == link)
            original_rest(&c, chain, Chain{link} << 32 | link);
          Take(s_got, c, chain, stack);
          if (!Same(s_got, s_want) || (count[DIFFER] != before) != wrong)
          {
            std::printf("sine: case %d: verify says %llu with%s a wrong entry\n", i, static_cast<unsigned long long>(count[DIFFER] - before),
                        wrong ? "" : "out");
            return 1;
          }
        }
        i += 97;  // (it costs much more)
        break;
      }
  }
  std::printf("sine: all the same: %llu calls, %llu from the table, %llu kept, %llu late in a slice, %llu left; %u ended a slice\n",
              static_cast<unsigned long long>(count[CALLS]), static_cast<unsigned long long>(count[HITS]),
              static_cast<unsigned long long>(count[KEPT]), static_cast<unsigned long long>(count[LATE]),
              static_cast<unsigned long long>(count[LEFT]), ended);
  return count[HITS] > count[CALLS] / 5 && ended ? 0 : 1;
}
