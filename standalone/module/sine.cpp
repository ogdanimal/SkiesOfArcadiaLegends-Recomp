// SPDX-License-Identifier: GPL-3.0-or-later
// The game's sine and cosine (fdlibm's, in doubles; USA 0x80262840, 0x802622d8) from a table of the angles seen lately: 85 to 96% of
// the calls ask for one again, and each costs 70 to 200 instructions. An angle not in the table runs in the recompiled
// routine, and what it left is kept: registers, flags, stack, cycles. So the table holds nothing of our own, and it is asked by value:
// the angle's 64 bits, the function, the FPU's mode and the base of the constants. SKIES_SINE=0 turns it off;
// SKIES_SINE=verify runs the routine at each hit too and compares all of it. The host logs the counters ([sine], cpu.cpp).
// Linked as the matrix routines are (affine.S); tools/sa-affine-test.sh compares the two.
#include "chain.h"
#include "moderngekko/cpu_state.h"
#include <algorithm>
#include <bit>
#include <cstdint>
#include <cstdlib>
#include <cstring>

// The recompiled functions' parts with the two routines. LLVM fastcc, for these arguments the C convention (as in affine.S)
#define JOIN(a, b) a##b
#define NAME(a, b) JOIN(a, b)
#define REAL_SINE NAME(__real_, SKIES_SINE_PART)
#define REAL_COSINE NAME(__real_, SKIES_COSINE_PART)
#if defined(_WIN32)
#define EXPORTED __declspec(dllexport)
#define INTERNAL
#else
#define EXPORTED __attribute__((visibility("default")))
#define INTERNAL __attribute__((visibility("hidden")))
#endif
extern "C" void (*g_mem_write_journal)(uint32_t, uint32_t, void*);
extern "C" INTERNAL void REAL_SINE(CPUState*, uint64_t*, uint64_t);
extern "C" INTERNAL void REAL_COSINE(CPUState*, uint64_t*, uint64_t);

// What the host logs. The last three are of the first difference: 1 state, 2 chain, 4 stack, added up; the angle; the entry
extern "C"
{
EXPORTED uint64_t skies_sine_counters[10] = {};
}

namespace
{
using Word = uint32_t;
using Chain = uint64_t;
using chain::BACK, chain::CYCLES, chain::PENDING, chain::MOST_BACK, chain::MOST_CYCLES;
static_assert(sizeof(CPUState) == 3560);

enum { MODE, CALLS, HITS, KEPT, LATE, LEFT, DIFFER, FIRST_KIND, FIRST_ANGLE, FIRST_ENTRY };
enum { OFF, ON, VERIFY };
Chain* const count = skies_sine_counters;

constexpr Word SINE = SKIES_SINE_ENTRY, COSINE = SKIES_COSINE_ENTRY;
// Their last instruction, the return, is on the European disc not in the part of the generated code the sine begins in
constexpr Word SINE_RETURN = SINE + 0xd4, COSINE_RETURN = COSINE + 0xd0, PART = 0x200;
constexpr Word RAM = 0x80000000, RAM_SIZE = 24 * 1024 * 1024;
constexpr Word CARRY = 0x20000000, OVERFLOWN = 0x80000000;
// FPSCR's bits that don't matter at the start: the class of the last result, and FI and FR, which the first fmul clears
constexpr Word NOT_ASKED = 0x7f000;

// The three ways of an angle (its upper word without the sign) before the last step, which is a polynomial
constexpr Word TINY = 0x3e400000;   // below 2^-27, with zero: not kept, they take another way
constexpr Word SMALL = 0x3fe921fb;  // through pi/4: the polynomial alone
constexpr Word ONE_OFF = 0x4002d97c;   // under 3 pi/4: one pi/2 taken off
constexpr Word MOST = 0x413921fb;    // through 2^19 pi/2: many of them. Above that not kept (the game has none)
constexpr Word SPLIT_COSINE = 0x3fd33333;  // the cosine's polynomial from 0.3 on writes one more number

// A return to a place in its own part of the generated code is a jump there: the routine and the rest of its caller run as one, and
// what comes back is a later moment than the call's end (Europe: the call from 0x8026515c). A table's answer comes back at the call's
// end, and there the caller goes on by itself
bool GoesOnInCaller(Word entry, Word link)
{
  return link / PART == (entry == SINE ? SINE_RETURN : COSINE_RETURN) / PART;
}

struct Entry
{
  Chain angle;  // 0: empty
  Word fpscr, constants, entry;
  Word fpscr_after, r3, r4, cr;
  uint16_t cycles;
  uint8_t back, clears_carry;
  uint8_t most_sum, most_cycles;  // the fullest time slice it was seen to fit in
  double f[8];
  Chain rest[2], offset, part;  // the stack: see Leave
};
constexpr int SETS = 1024;
Entry s_table[SETS][2];
uint8_t s_recent[SETS];

Word Upper(Chain angle) { return static_cast<Word>(angle >> 32) & 0x7fffffff; }
uint8_t* At(const CPUState& c, Word address) { return c.ram + (address - RAM); }
void Put(const CPUState& c, Word address, Word v)
{
  v = __builtin_bswap32(v);
  std::memcpy(At(c, address), &v, 4);
}
void Put(const CPUState& c, Word address, Chain v)
{
  v = __builtin_bswap64(v);
  std::memcpy(At(c, address), &v, 8);
}
Chain Get(const CPUState& c, Word address)
{
  Chain v;
  std::memcpy(&v, At(c, address), 8);
  return __builtin_bswap64(v);
}

bool PlainRounding()
{
#if defined(__aarch64__)
  uint64_t v;
  __asm__("mrs %0, fpcr" : "=r"(v));
  return (v & 0x00c00000u) == 0;
#else
  uint32_t v;
  __asm__("stmxcsr %0" : "=m"(v));
  return (v & 0x6000) == 0;
#endif
}

// The recompiled routine, to the call's end. Where it would go on in its caller it gets another address to come back to, at which there
// is no code. It keeps the address only in its caller's frame (before any place where a time slice can end), and at the end in lr and r0
void Real(CPUState& c, Chain* chain, Word entry)
{
  constexpr Word NOWHERE = RAM;
  const Word link = c.lr, sp = c.gpr[1];
  const bool goes_on = GoesOnInCaller(entry, link);
  if (goes_on)
    c.lr = NOWHERE;
  (entry == SINE ? REAL_SINE : REAL_COSINE)(&c, chain, Chain{c.lr} << 32 | entry);
  if (!goes_on)
    return;
  Put(c, sp + 4, link);
  if (c.pc == NOWHERE)
    c.pc = c.lr = c.gpr[0] = link;
}

// Which polynomial it was, by r3: the sine's leaves 0 or 1 there, the cosine's the upper word of a number
bool SplitCosine(const Entry& e)
{
  return e.r3 > 1 && Upper(std::bit_cast<Chain>(e.f[6])) >= SPLIT_COSINE;
}

// Everything the routine leaves, but for the time slice's counters
void Leave(CPUState& c, const Entry& e)
{
  const Word sp = c.gpr[1], link = c.lr, upper = Upper(e.angle);
  const Chain last = std::bit_cast<Chain>(e.f[6]);  // the polynomial's argument
  // Its own frame and the polynomial's
  Put(c, sp + 4, link);
  Put(c, sp - 0x20, sp);
  Put(c, sp - 0x18, e.angle);
  if (upper > SMALL)
  {
    // The frame of the function that takes pi/2 off. The polynomial's lies over its end
    Put(c, sp - 0x1c, e.entry == SINE ? SINE + 0x54 : COSINE + 0x50);
    Put(c, sp - 0x10, last);
    Put(c, sp - 0x08, e.offset);
    Put(c, sp - 0x80, sp - 0x20);
    Put(c, sp - 0x78, e.angle);
    if (upper < ONE_OFF)
      Put(c, sp - 0x70, e.rest[0]);
    else
    {
      Put(c, sp - 0x50, e.rest[0]);
      Put(c, sp - 0x48, e.rest[1]);
    }
    Put(c, sp - 0x28, c.gpr[30]);
    Put(c, sp - 0x24, c.gpr[31]);
    c.gpr[6] = upper;
  }
  Put(c, sp - 0x40, sp - 0x20);
  Put(c, sp - 0x38, last);
  if (SplitCosine(e))
    Put(c, sp - 0x30, e.part);
  c.gpr[0] = link;
  c.gpr[3] = e.r3;
  c.gpr[4] = e.r4;
  std::copy(e.f, e.f + 8, c.fpr);
  c.cr = (c.cr & 0x0fffffffu) | e.cr;
  if (e.clears_carry)
    c.xer &= ~CARRY;
  c.fpscr = e.fpscr_after;
  c.pc = link;
}

// The recompiled routine, and what it left goes into `e`. Sometimes the time slice ends in it: then nothing is kept
void Keep(CPUState& c, Chain* chain, Word entry, Entry& e, bool known)
{
  const Word sp = c.gpr[1], link = c.lr, xer = c.xer, fpscr = c.fpscr;
  const Chain angle = std::bit_cast<Chain>(c.fpr[1]), cycles = chain[CYCLES], pending = chain[PENDING], back = chain[BACK];
  const int64_t downcount = c.downcount;
  // Some ways clear the carry, none sets or reads it: set, it shows which
  c.xer |= CARRY;
  Real(c, chain, entry);
  const bool cleared = !(c.xer & CARRY);
  c.xer = (c.xer & ~CARRY) | (cleared ? 0 : xer & CARRY);
  if (c.pc != link || c.lr != link || c.gpr[1] != sp || c.exception || chain[CYCLES] != cycles || chain[PENDING])
    return;
  const int64_t took = downcount - c.downcount - static_cast<int64_t>(pending);
  if (took <= 0 || took > 0xffff || chain[BACK] - back > 0xff || Upper(Get(c, sp - 0x38)) < TINY)
    return;
  const auto sum = static_cast<uint8_t>(cycles + pending);
  e.most_sum = known ? std::max(e.most_sum, sum) : sum;
  e.most_cycles = known ? std::max(e.most_cycles, static_cast<uint8_t>(cycles)) : static_cast<uint8_t>(cycles);
  if (known)
    return;
  ++count[KEPT];
  e.angle = angle;
  e.fpscr = fpscr & ~NOT_ASKED;
  e.constants = c.gpr[2];
  e.entry = entry;
  e.fpscr_after = c.fpscr;
  e.r3 = c.gpr[3];
  e.r4 = c.gpr[4];
  e.cr = c.cr & 0xf0000000u;
  e.cycles = static_cast<uint16_t>(took);
  e.back = static_cast<uint8_t>(chain[BACK] - back);
  e.clears_carry = cleared;
  std::copy(c.fpr, c.fpr + 8, e.f);
  const Word upper = Upper(angle);
  if (upper > SMALL)
  {
    e.offset = Get(c, sp - 0x08);
    e.rest[0] = Get(c, upper < ONE_OFF ? sp - 0x70 : sp - 0x50);
    e.rest[1] = Get(c, sp - 0x48);
  }
  e.part = Get(c, sp - 0x30);
}

// The routine asks at each call it makes whether the slice is used up (256 cycles since the last return, 2,048 steps).
// It comes through where it did with no less left, or when all its cycles together are still within the slice
bool Fits(const Entry& e, const Chain* chain)
{
  const Chain sum = chain[CYCLES] + chain[PENDING];
  return (sum + e.cycles <= MOST_CYCLES || (sum <= e.most_sum && chain[CYCLES] <= e.most_cycles)) &&
         chain[BACK] + e.back <= MOST_BACK;
}

void Hit(CPUState& c, Chain* chain, const Entry& e)
{
  Leave(c, e);
  c.downcount -= static_cast<int64_t>(e.cycles + chain[PENDING]);
  chain[PENDING] = 0;
  chain[BACK] += e.back;
}

// The table's answer, then the routine's from the same start, which stays
void Verify(CPUState& c, Chain* chain, Word entry, const Entry& e)
{
  constexpr Word BELOW = 0xc0, SPAN = 0x100;
  static CPUState before, table;
  static uint8_t stack[SPAN], table_stack[SPAN];
  Chain counters[chain::WORDS], table_counters[chain::WORDS];
  uint8_t* const at = At(c, c.gpr[1] - BELOW);
  std::memcpy(&before, &c, sizeof(c));
  std::memcpy(counters, chain, sizeof(counters));
  std::memcpy(stack, at, SPAN);
  Hit(c, chain, e);
  std::memcpy(&table, &c, sizeof(c));
  std::memcpy(table_counters, chain, sizeof(counters));
  std::memcpy(table_stack, at, SPAN);
  std::memcpy(&c, &before, sizeof(c));
  std::memcpy(chain, counters, sizeof(counters));
  std::memcpy(at, stack, SPAN);
  Real(c, chain, entry);
  const int kind = (std::memcmp(&table, &c, sizeof(c)) ? 1 : 0) | (std::memcmp(table_counters, chain, sizeof(counters)) ? 2 : 0) |
                   (std::memcmp(table_stack, at, SPAN) ? 4 : 0);
  if (kind && !count[DIFFER]++)
  {
    count[FIRST_KIND] = kind;
    count[FIRST_ANGLE] = e.angle;
    count[FIRST_ENTRY] = entry;
  }
}

int Mode()
{
  const char* option = std::getenv("SKIES_SINE");
  return !option ? ON : option[0] == '0' ? OFF : !std::strcmp(option, "verify") ? VERIFY : ON;
}
}  // namespace

extern "C" INTERNAL int SkiesTrySine(CPUState* cpu, uint64_t* chain, uint64_t route)
{
  static const int mode = Mode();
  CPUState& c = *cpu;
  const Word entry = static_cast<Word>(route), link = static_cast<Word>(route >> 32);
  if ((entry != SINE && entry != COSINE) || mode == OFF)
    return 0;
  count[MODE] = mode;
  ++count[CALLS];
  const Chain angle = std::bit_cast<Chain>(c.fpr[1]);
  const Word upper = Upper(angle), sp = c.gpr[1];
  if (upper < TINY || upper > MOST || g_mem_write_journal || c.host_call || !c.ram || c.ram_size != RAM_SIZE ||
      !(c.msr & 0x2000) || (c.fpscr & 3) || (c.xer & OVERFLOWN) || c.reserve_valid || c.exception || c.lr != link || (link & 3) ||
      (sp & 7) || sp < RAM + 0x3100 || sp > RAM + RAM_SIZE - 0x40 || chain[CYCLES] > MOST_CYCLES ||
      chain[PENDING] > MOST_CYCLES - chain[CYCLES] || chain[BACK] > MOST_BACK || !PlainRounding())
  {
    ++count[LEFT];
    return 0;
  }
  // (nearly every angle was a single: its low 29 bits are 0)
  const Chain mixed = ((angle >> 29) ^ angle ^ (entry == SINE ? 0 : Chain{1} << 40)) * 0x9e3779b97f4a7c15ull;
  const unsigned set = static_cast<unsigned>(mixed >> 54);
  static_assert(SETS == 1 << 10);
  for (unsigned way = 0; way != 2; ++way)
  {
    Entry& e = s_table[set][way];
    if (e.angle != angle || e.entry != entry || e.fpscr != (c.fpscr & ~NOT_ASKED) || e.constants != c.gpr[2])
      continue;
    s_recent[set] = static_cast<uint8_t>(way);
    if (!Fits(e, chain))
    {
      ++count[LATE];
      Keep(c, chain, entry, e, true);
      return 1;
    }
    ++count[HITS];
    if (mode == VERIFY)
      Verify(c, chain, entry, e);
    else
      Hit(c, chain, e);
    return 1;
  }
  const unsigned way = s_recent[set] ^ 1u;
  s_recent[set] = static_cast<uint8_t>(way);
  Keep(c, chain, entry, s_table[set][way], false);
  return 1;
}
