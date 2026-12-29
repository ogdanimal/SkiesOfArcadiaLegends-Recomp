// SPDX-License-Identifier: GPL-3.0-or-later
// The three vertex routines' native time slices (standalone/module/vertices.cpp, vertices.h) against the recompiled ones: made-up
// calls with every fill of the time slice, back to each place of the game that calls them, then slice by slice to the return as the
// program does them (standalone/src/vertexloop.h). The whole CPU state, the call chain, the frame and the vertices are compared.
// The second half goes SKIES_VERTEX_LOOP=verify's way, which must find nothing, and must find a routine that does something else.
// tools/sa-affine-test.sh builds it; the main of sa-affine-test.cpp calls VerticesTest.
#undef NDEBUG
#include "../standalone/module/vertices.cpp"
#include "sa-parts-test.h"
#include <cassert>
#include <cstdio>
#include <random>
#include <vector>

namespace { bool s_planted = false; }
// On macOS the module's own objects have these names already
#if !defined(__APPLE__)
PART(SKIES_PLAIN_PART);
PART(SKIES_WORD_PART);
PART(SKIES_WEIGHTS_PART);
#define ORIGINAL(part) \
  extern "C" void STANDIN(NAME(__real_, part))(CPUState* c, uint64_t* chain, uint64_t route) \
  { \
    parts::Call(part, c, chain, route); \
    if (s_planted) /* (what SKIES_VERTEX_LOOP=verify has to see) */ \
      c->xer ^= 1u << 29; \
  }
ORIGINAL(SKIES_PLAIN_PART)
ORIGINAL(SKIES_WORD_PART)
ORIGINAL(SKIES_WEIGHTS_PART)
#endif

namespace
{
// Where the game's calls come back to, all of them (the disc's bl), and the constant of the weights' conversion
constexpr Word LINKS[3][KINDS][5] = {
    {{0x8028749c, 0x80287e34, 0x802892c4, 0x8028ac28}, {0x80231118, 0x802874b4, 0x80287e4c, 0x802892dc, 0x8028ac40},
     {0x802874d0, 0x80287e68, 0x802892f8, 0x8028ac5c}},
    {{0x80289c88, 0x8028a620, 0x8028bab0, 0x8028d414}, {0x802343b8, 0x80289ca0, 0x8028a638, 0x8028bac8, 0x8028d42c},
     {0x80289cbc, 0x8028a654, 0x8028bae4, 0x8028d448}},
    {{0x80286f4c, 0x802878e4, 0x80288d74, 0x8028a6d8}, {0x80230c9c, 0x80286f64, 0x802878fc, 0x80288d8c, 0x8028a6f0},
     {0x80286f80, 0x80287918, 0x80288da8, 0x8028a70c}}};
constexpr Word TWO_52 = DISC == 0 ? 0x8034d3b8 : DISC == 1 ? 0x80350fc8 : 0x8034cdc8;
constexpr Word SMALL_DATA = DISC == 0 ? 0x8034e720 : DISC == 1 ? 0x80351de0 : 0x8034e1a0;
constexpr Word SMALL_DATA2 = DISC == 0 ? 0x80350000 : DISC == 1 ? 0x80353720 : 0x8034fa80;
constexpr Word MATRIX_AT = 0x81000000, IN_AT = 0x81000100, OUT_AT = 0x80900000, STACK = 0x807f0000;
constexpr Word MOST_VERTICES = 24, VERTEX = 28;

struct Case
{
  CPUState c;
  uint64_t chain[chain::WORDS];
  std::array<Byte, 0x200> stack;
  std::array<Byte, (MOST_VERTICES + 4) * VERTEX> in, out;
};
Case s_start, s_want, s_got;
std::mt19937 s_random(233);

Word Number(bool tame)
{
  const Word sign = s_random() << 31, digits = s_random() & 0x7fffff;
  const int size = tame ? static_cast<int>(s_random() % 24) - 12 : static_cast<int>(s_random() % 160) - 120;
  switch (s_random() % (tame ? 40 : 12))
  {
  case 0: return sign;
  case 1: return sign | static_cast<Word>(size + 127) << 23 | (digits & 0x700000) | (s_random() & 1);  // sums half-way between two singles
  case 2: return tame ? sign | 0x3f800000 : sign | (digits & 0xff);
  default: return sign | static_cast<Word>(size + 127) << 23 | digits;
  }
}
void Take(Case& to, const CPUState& c, const uint64_t* chain, Byte* ram, Word frame)
{
  std::memcpy(&to.c, &c, sizeof(c));
  std::memcpy(to.chain, chain, sizeof(to.chain));
  std::memcpy(to.stack.data(), At(ram, frame), to.stack.size());
  std::memcpy(to.in.data(), At(ram, IN_AT), to.in.size());
  std::memcpy(to.out.data(), At(ram, OUT_AT), to.out.size());
}
void Back(const Case& from, CPUState& c, uint64_t* chain, Byte* ram, Word frame)
{
  std::memcpy(&c, &from.c, sizeof(c));
  std::memcpy(chain, from.chain, sizeof(from.chain));
  std::memcpy(At(ram, frame), from.stack.data(), from.stack.size());
  std::memcpy(At(ram, IN_AT), from.in.data(), from.in.size());
  std::memcpy(At(ram, OUT_AT), from.out.data(), from.out.size());
}
bool Same(const Case& a, const Case& b)
{
  return !std::memcmp(&a.c, &b.c, sizeof(a.c)) && !std::memcmp(a.chain, b.chain, sizeof(a.chain)) && a.stack == b.stack && a.in == b.in &&
         a.out == b.out;
}
int Differs(const char* what, int i, Word kind)
{
  std::printf("vertices: case %d: %s of routine %u differs, %u vertices, from %08x to %08x, routine %08x\n", i, what, kind, s_start.c.gpr[3],
              s_start.c.pc, s_got.c.pc, s_want.c.pc);
  const auto* got = reinterpret_cast<const Byte*>(&s_got.c);
  const auto* want = reinterpret_cast<const Byte*>(&s_want.c);
  for (size_t k = 0; k < sizeof(CPUState); ++k)
    if (got[k] != want[k])
      std::printf(" state byte %zu: %02x, routine %02x\n", k, got[k], want[k]);
  for (int k = 0; k < chain::WORDS; ++k)
    if (s_got.chain[k] != s_want.chain[k])
      std::printf(" chain %d: %llu, routine %llu\n", k, static_cast<unsigned long long>(s_got.chain[k]),
                  static_cast<unsigned long long>(s_want.chain[k]));
  std::printf(" the frame %s, the vertices %s\n", s_got.stack == s_want.stack ? "same" : "differs", s_got.out == s_want.out ? "same" : "differ");
  return 1;
}
template <Kind K> bool Inside(CPUState& c, Byte* ram, From from, Walk& walk)
{
  return Slice<K>(c, ram, PLACE[K], from, 0, 0, false, 0, walk);
}
}  // namespace

int VerticesTest()
{
  std::vector<Byte> memory(24u * 1024 * 1024);
  Byte* const ram = memory.data();
  static CPUState c;
  c.ram = ram;
  c.ram_size = static_cast<uint32_t>(memory.size());
  Put(At(ram, TWO_52), 0x43300000);
  Put(At(ram, POINTER), MATRIX_AT);
  // (not the pointers themselves: inlined, a compiler could tell them apart)
  using Part = void (*)(CPUState*, uint64_t*, uint64_t);
  static const Part entries[KINDS] = {NAME(__real_, SKIES_PLAIN_PART), NAME(__real_, SKIES_WORD_PART), NAME(__real_, SKIES_WEIGHTS_PART)};
  static const Part loops[KINDS] = {SKIES_PLAIN_TOP_PART, SKIES_WORD_TOP_PART, SKIES_WEIGHTS_TOP_PART};
  // WORD's edge lies in the part after its top's in the module: that one begins a slice only in the program's test
  uint64_t slices = 0, slices_left = 0, edges = 0;
  const auto random = [](Word most) { return static_cast<Word>(s_random() % most); };
  constexpr int CASES = 300000;
  for (int i = 0; i < CASES; ++i)
  {
    const Word kind = random(KINDS), vertices = 1 + random(random(4) ? 10 : MOST_VERTICES);
    const bool tame = random(8) != 0;
    for (int k = 0; k < 32; ++k)
    {
      c.gpr[k] = static_cast<Word>(s_random());
      c.fpr[k] = std::bit_cast<float>(Number(true));
      c.ps1[k] = std::bit_cast<float>(Number(true));
    }
    if (random(8) == 0)
      c.fpr[14 + random(18)] = 1.0 / 3 * s_random();  // not a single
    for (Word k = 0; k < 12; ++k)
      Put(At(ram, MATRIX_AT) + 4 * k, Number(tame));
    Put(At(ram, POINTER) + 0x24, std::bit_cast<Word>(random(4) ? 1.0f / 255 : 1.0f / 65535));
    const Word stride = kind == PLAIN ? 24 : 28;
    for (Word k = 0; k < (MOST_VERTICES + 4) * VERTEX; k += 4)
      Put(At(ram, IN_AT) + k, Number(tame)), Put(At(ram, OUT_AT) + k, Number(tame));
    for (Word k = 0; k < vertices && kind != PLAIN; ++k)
      Put(At(ram, IN_AT) + k * stride + 24, static_cast<Word>(s_random()) << 16 | random(MOST_VERTICES));
    const Word sp = STACK - 8 * random(64), frame = sp - 0x180;
    c.gpr[1] = sp;
    c.gpr[2] = SMALL_DATA2;
    c.gpr[13] = SMALL_DATA;
    c.gpr[3] = vertices;
    c.gpr[4] = kind != WEIGHTS && random(8) == 0 ? IN_AT : OUT_AT;
    c.gpr[5] = IN_AT;
    c.gpr[6] = (c.gpr[6] & 0xffff00ffu) | (random(2) ? 0x100 : 0);
    c.cr = static_cast<Word>(s_random());
    c.xer = static_cast<Word>(s_random()) & 0xa0000000u;
    c.fpscr = 0xa0000004u | (static_cast<Word>(s_random()) & 0x7f000);
    c.msr = 0xb032;
    c.hid2 = 0xe0000000u;
    c.ctr = static_cast<Word>(s_random());
    c.lr = LINKS[DISC][kind][random(kind == WORD ? 5 : 4)];
    c.pc = PLACE[kind].entry;
    c.downcount = -static_cast<int64_t>(random(5000));
    uint64_t chain[chain::WORDS] = {};
    chain[CYCLES] = random(3) ? 0 : random(256);
    chain[PENDING] = random(random(4) ? 60 : 256);
    chain[BACK] = random(16) ? random(100) : 2030 + random(20);

    const Word link = c.lr;
    const uint64_t route = uint64_t{link} << 32 | PLACE[kind].entry;
    Take(s_start, c, chain, ram, frame);
    parts::Call(entries[kind], &c, chain, route);
    Take(s_want, c, chain, ram, frame);
    Back(s_start, c, chain, ram, frame);
    const bool verify = i >= CASES / 2;
    ++count[CALLS];
    const uint64_t differ = count[DIFFER];
    const auto run = [&](bool checks) {
      return kind == PLAIN  ? (checks ? Verify<PLAIN> : Start<PLAIN>)(c, chain, route)
             : kind == WORD ? (checks ? Verify<WORD> : Start<WORD>)(c, chain, route)
                            : (checks ? Verify<WEIGHTS> : Start<WEIGHTS>)(c, chain, route);
    };
    const bool done = run(verify);
    count[LEFT] += !done;
    Take(s_got, c, chain, ram, frame);
    if (!Same(s_got, done ? s_want : s_start))
      return Differs(done ? "the start" : "a declined start", i, kind);
    if (count[DIFFER] != differ)
      return std::printf("vertices: case %d: verify finds a difference where none is\n", i), 1;
#if !defined(__APPLE__)
    if (verify && done && i % 16 == 0)
    {
      Back(s_start, c, chain, ram, frame);
      s_planted = true;
      run(true);
      s_planted = false;
      if (count[DIFFER] != differ + 1)
        return std::printf("vertices: case %d: verify doesn't see a routine that does something else\n", i), 1;
      count[DIFFER] = differ;
    }
#endif
    // From there on to the return, a slice at a time
    Back(s_want, c, chain, ram, frame);
    while (c.pc != link)
    {
      const bool edge = c.pc != PLACE[kind].Top();
      if (edge && (kind != WORD || c.pc != Edge(PLACE[WORD])))
        break;  // (a slice that ended elsewhere in the routine: the module's)
      Walk walk;
      c.downcount = 0;
      std::memset(chain, 0, sizeof(chain));
      Take(s_start, c, chain, ram, frame);
      const From from = edge ? From::EDGE : From::TOP;
      const bool made = kind == PLAIN ? Inside<PLAIN>(c, ram, from, walk) : kind == WORD ? Inside<WORD>(c, ram, from, walk)
                                                                                         : Inside<WEIGHTS>(c, ram, from, walk);
      if (made)
        c.downcount -= walk.cycles + (walk.stop == Walk::EDGE ? PLACE[WORD].turn_edge : 0);
      Take(s_got, c, chain, ram, frame);
      ++slices;
      slices_left += !made;
      edges += edge;
      if (edge)
        break;  // (its part has no name here)
      Back(s_start, c, chain, ram, frame);
      parts::Call(loops[kind], &c, chain, uint64_t{c.pc} << 32 | c.pc);
      std::memset(chain, 0, sizeof(chain));
      Take(s_want, c, chain, ram, frame);
      if (!Same(s_got, made ? s_want : s_start))
        return Differs(made ? "a slice" : "a declined slice", i, kind);
    }
  }
  std::printf("vertices: all the same: %llu calls, %llu whole, %llu to a slice's end, %llu handed on, %llu left; %llu slices after them, %llu left, "
              "%llu at the edge\n", static_cast<unsigned long long>(count[CALLS]), static_cast<unsigned long long>(count[WHOLE]),
              static_cast<unsigned long long>(count[ENDED]), static_cast<unsigned long long>(count[HANDED]),
              static_cast<unsigned long long>(count[LEFT]), static_cast<unsigned long long>(slices),
              static_cast<unsigned long long>(slices_left), static_cast<unsigned long long>(edges));
  return count[LEFT] < count[CALLS] * 3 / 4 && slices_left < slices / 2 ? 0 : 1;
}
