// SPDX-License-Identifier: GPL-3.0-or-later
// The first time slice of a call of the game's three vertex routines (vertices.h), in every module: half of all vertices, and with
// the slices after it (standalone/src/vertexloop.h, in the program) about 4% of the game's thread. Registers, memory,
// cycles, guards and the slice's end come out as the recompiled routine leaves them; anything out of the ordinary is declined and runs there
// (affine.S, with SKIES_TRY=SkiesTryVertices). SKIES_VERTEX_LOOP=0 turns it off with the program's part; =verify runs the routine at
// each call too and compares all of it. The host logs the counters ([vertices], cpu.cpp). tools/sa-affine-test.sh compares the two.
#include "vertices.h"
#include "chain.h"
#include "parts.h"
#include <cstdlib>

extern "C" void (*g_mem_write_journal)(uint32_t, uint32_t, void*);

// The parts of the generated code with the three loops' tops, and with the entries. Called through parts.h. These names go through SkiesTryVertices again where a part has an entry too: it declines a loop's top
#define JOIN(a, b) a##b
#define NAME(a, b) JOIN(a, b)
#if defined(_WIN32)
#define EXPORTED __declspec(dllexport)
#define INTERNAL
#else
#define EXPORTED __attribute__((visibility("default")))
#define INTERNAL __attribute__((visibility("hidden")))
#endif
#define PART(name) extern "C" INTERNAL void name(CPUState*, uint64_t*, uint64_t)
PART(SKIES_PLAIN_TOP_PART);
PART(SKIES_WORD_TOP_PART);
PART(SKIES_WEIGHTS_TOP_PART);
PART(NAME(__real_, SKIES_PLAIN_PART));
PART(NAME(__real_, SKIES_WORD_PART));
PART(NAME(__real_, SKIES_WEIGHTS_PART));

// What the host logs: mode, calls, the whole call at once, to a slice's end, to a slice's end the module finds, left; differ,
// and the first difference: 1 state, 2 chain, 4 memory, added up; its entry, its count
extern "C"
{
EXPORTED uint64_t skies_vertices_counters[10] = {};
}

namespace
{
using namespace vertices;
using chain::CYCLES, chain::BACK, chain::PENDING;
static_assert(sizeof(CPUState) == 3560);

enum { MODE, CALLS, WHOLE, ENDED, HANDED, LEFT, DIFFER, FIRST_KIND, FIRST_ENTRY, FIRST_COUNT };
enum { OFF, ON, VERIFY };
uint64_t* const count = skies_vertices_counters;

constexpr Word ENTRY = SKIES_PLAIN_ENTRY;
constexpr int DISC = ENTRY == PLACES[0][PLAIN].entry ? 0 : ENTRY == PLACES[1][PLAIN].entry ? 1 : 2;
constexpr const Place (&PLACE)[KINDS] = PLACES[DISC];
static_assert(PLACE[PLAIN].entry == ENTRY && PLACE[WORD].entry == SKIES_WORD_ENTRY && PLACE[WEIGHTS].entry == SKIES_WEIGHTS_ENTRY);
// The current matrix's address, and 0x24 bytes on the weights' scale
constexpr Word POINTER = DISC == 0 ? 0x80347eb4 : DISC == 1 ? 0x8034b594 : 0x80347934;

template <Kind K> bool Start(CPUState& c, uint64_t* chain, uint64_t route)
{
  const Word link = static_cast<Word>(route >> 32);
  const uint64_t before = chain[CYCLES] + chain[PENDING];
  Walk walk;
  if (c.lr != link || chain[CYCLES] > MOST_CYCLES || chain[PENDING] > MOST_CYCLES || chain[BACK] > MOST_BACK ||
      !Slice<K>(c, c.ram, PLACE[K], From::START, before, chain[BACK], true, POINTER, walk))
    return false;
  chain[BACK] += walk.guards;
  chain[PENDING] += walk.cycles;
  if (walk.stop == Walk::END_EDGE || (K == WEIGHTS && walk.stop == Walk::EDGE))
  {
    ++count[HANDED];
    chain[BACK] -= !PLACE[K].turn_edge;  // (such a loop's top counts when it is entered: see Follow)
    parts::Call(K == PLAIN ? SKIES_PLAIN_TOP_PART : K == WORD ? SKIES_WORD_TOP_PART : SKIES_WEIGHTS_TOP_PART, &c, chain,
                uint64_t{link} << 32 | PLACE[K].Top());
    return true;
  }
  if (walk.stop == Walk::EDGE)
  {
    ++chain[BACK];
    chain[PENDING] += PLACE[K].turn_edge;
  }
  c.downcount -= static_cast<int64_t>(chain[PENDING]);
  if (walk.stop == Walk::END)
    ++count[WHOLE];
  else
  {
    ++count[ENDED];
    chain[CYCLES] += chain[PENDING];
  }
  chain[PENDING] = 0;
  return true;
}

template <Kind K> bool Verify(CPUState& c, uint64_t* chain, uint64_t route)
{
  static CPUState old, made;
  static Touched before, after;
  uint64_t old_chain[chain::WORDS], made_chain[chain::WORDS];
  std::memcpy(&old, &c, sizeof(c));
  std::memcpy(old_chain, chain, sizeof(old_chain));
  const Word vertices = c.gpr[3];
  before.Of<K>(c, c.ram, true);
  before.Keep(c.ram);
  if (!Start<K>(c, chain, route))
    return false;
  std::memcpy(&made, &c, sizeof(c));
  std::memcpy(made_chain, chain, sizeof(made_chain));
  after = before;
  after.Keep(c.ram);
  before.Back(c.ram);
  std::memcpy(&c, &old, sizeof(c));
  std::memcpy(chain, old_chain, sizeof(old_chain));
  parts::Call(K == PLAIN ? NAME(__real_, SKIES_PLAIN_PART) : K == WORD ? NAME(__real_, SKIES_WORD_PART) : NAME(__real_, SKIES_WEIGHTS_PART),
              &c, chain, route);
  const uint64_t kind = (std::memcmp(&made, &c, sizeof(c)) ? 1 : 0) + (std::memcmp(made_chain, chain, sizeof(made_chain)) ? 2 : 0) +
                        (after.Same(c.ram) ? 0 : 4);
  if (kind && !count[DIFFER]++)
  {
    count[FIRST_KIND] = kind;
    count[FIRST_ENTRY] = PLACE[K].entry;
    count[FIRST_COUNT] = vertices;
  }
  return true;
}
}  // namespace

extern "C" INTERNAL int SkiesTryVertices(CPUState* cpu, uint64_t* chain, uint64_t route)
{
  const Word entry = static_cast<Word>(route);
  if (entry != PLACE[PLAIN].entry && entry != PLACE[WORD].entry && entry != PLACE[WEIGHTS].entry)
    return 0;
  static const int mode = [] {
    const char* option = std::getenv("SKIES_VERTEX_LOOP");
    return static_cast<int>(count[MODE] = option && option[0] == '0' ? OFF : option && !std::strcmp(option, "verify") ? VERIFY : ON);
  }();
  if (mode == OFF)
    return 0;
  ++count[CALLS];
  CPUState& c = *cpu;
  bool done = false;
  if (!g_mem_write_journal && !c.host_call && c.ram && c.ram_size == 24u * 1024 * 1024 && !c.exception)
    done = entry == PLACE[PLAIN].entry  ? (mode == ON ? Start<PLAIN> : Verify<PLAIN>)(c, chain, route)
           : entry == PLACE[WORD].entry ? (mode == ON ? Start<WORD> : Verify<WORD>)(c, chain, route)
                                        : (mode == ON ? Start<WEIGHTS> : Verify<WEIGHTS>)(c, chain, route);
  count[LEFT] += !done;
  return done;
}
