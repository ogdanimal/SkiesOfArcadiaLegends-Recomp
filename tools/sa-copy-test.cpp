// SPDX-License-Identifier: GPL-3.0-or-later
// The module's faster memcpy (standalone/module/copy.cpp) against the recompiled routine: random copies (up, down,
// overlapping, across the end of memory, through the uncached mirror), entered at the start or mid-copy, slice by slice;
// the whole CPU state, the call chain and all the memory around compared after each. Part of tools/sa-affine-test.sh.
#undef NDEBUG
#include "../standalone/module/copy.cpp"
#include "sa-parts-test.h"
#include <cassert>
#include <cstdio>
#include <random>
#include <vector>

extern "C" void original_copy(CPUState*, uint64_t*, uint64_t);
extern "C" void STANDIN(__real_func_80005500_budget)(CPUState* c, uint64_t* chain, uint64_t route)
{
  original_copy(c, chain, route);
}

int CopyTest()
{
  std::vector<uint8_t> memory[2];
  std::mt19937 rng(80005520);
  for (auto& m : memory)
    m.resize(RAM_SIZE);
  for (size_t i = 0; i < RAM_SIZE; ++i)
    memory[0][i] = memory[1][i] = static_cast<uint8_t>(rng());
  unsigned slices = 0, faster = 0, cases = 0;
  for (; cases < 200000; ++cases)
  {
    CPUState c{};
    for (auto& r : c.gpr)
      r = rng();
    const uint32_t size = cases % 3 ? rng() % 80 : rng() % 1500;
    const uint32_t base = cases % 11 == 0 ? RAM + RAM_SIZE - 1600 : cases % 13 == 0 ? RAM + 1600 : RAM + 0x100000 + rng() % 4096;
    const uint32_t near = base + rng() % (cases % 2 ? 100 : 3000) - (cases % 2 ? 50 : 1500);
    // (what goes past the end of memory reads as whatever the slow path gives; keep those to the reads and writes in it)
    c.gpr[3] = std::min(base, RAM + RAM_SIZE - size);
    c.gpr[4] = std::min(near, RAM + RAM_SIZE - size);
    if (cases % 17 == 0)
      c.gpr[4] |= 0x40000000;
    if (cases % 19 == 0)
      c.gpr[3] |= 0x40000000;
    c.gpr[5] = size;
    c.cr = rng();
    c.xer = rng() & 0xe000007f;
    c.lr = 0x80292c5c;
    c.pc = ENTRY;
    c.msr = 0xa032;
    c.hid2 = 0xe0000000;
    c.ram_size = RAM_SIZE;
    c.downcount = static_cast<int64_t>(rng() % 5000) - 100;
    c.reserve_valid = cases % 101 == 0;
    if (cases % 5 == 0 && size)  // mid-copy
    {
      const bool up = rng() & 1;
      c.pc = up ? UP : DOWN;
      c.gpr[6] = up ? c.gpr[3] - 1 : c.gpr[3] + size;
      c.gpr[4] = up ? c.gpr[4] - 1 : c.gpr[4] + size;
    }
    CPUState d;
    std::memcpy(&d, &c, sizeof(c));
    uint64_t x[WORDS] = {}, y[WORDS] = {};
    if (cases % 2)
    {
      x[CYCLES] = y[CYCLES] = rng() % 300;
      x[BACK] = y[BACK] = cases % 7 ? rng() % 20 : 2000 + rng() % 60;
      x[PENDING] = y[PENDING] = rng() % 100;
    }
    for (int slice = 0; slice == 0 || (c.pc != c.lr && slice < 100); ++slice)
    {
      const uint64_t route = uint64_t(c.lr) << 32 | c.pc;
      c.ram = memory[0].data();
      original_copy(&c, x, route);
      d.ram = memory[1].data();
      const uint32_t left = d.gpr[5];
      const uint64_t next = Copy(d, y, route);
      faster += d.gpr[5] != left;
      parts::Call(__real_func_80005500_budget, &d, y, next);
      d.ram = c.ram;
      ++slices;
      if (std::memcmp(&c, &d, sizeof(c)) || std::memcmp(x, y, sizeof(x)))
      {
        std::fprintf(stderr, "copy case %u, slice %d at %x: state differs\n", cases, slice, uint32_t(route));
        for (size_t i = 0; i < sizeof(c) / 4; ++i)
          if (uint32_t p = reinterpret_cast<uint32_t*>(&c)[i], q = reinterpret_cast<uint32_t*>(&d)[i]; p != q)
            std::fprintf(stderr, "  +%zx: %x, not %x\n", i * 4, p, q);
        for (int i = 0; i < WORDS; ++i)
          if (x[i] != y[i])
            std::fprintf(stderr, "  chain %d: %d, not %d\n", i, int(x[i]), int(y[i]));
        return 1;
      }
      std::memset(x, 0, sizeof(x));
      std::memset(y, 0, sizeof(y));
    }
    assert(c.pc == c.lr);
    const uint32_t low = std::min(c.gpr[3] & 0xbfffffff, base) - RAM, from = low > 8192 ? low - 8192 : 0;
    const uint32_t bytes = std::min(24576u, RAM_SIZE - from);
    if (std::memcmp(memory[0].data() + from, memory[1].data() + from, bytes))
    {
      std::fprintf(stderr, "copy case %u: memory differs\n", cases);
      return 1;
    }
  }
  const bool same = memory[0] == memory[1];
  // How many bytes the replacement did itself
  CPUState c{};
  c.ram = memory[0].data();
  c.ram_size = RAM_SIZE;
  c.gpr[3] = RAM + 0x1000;
  c.gpr[4] = RAM + 0x9000;
  c.gpr[5] = 1000;
  uint64_t chain[WORDS] = {};
  const uint64_t next = Copy(c, chain, ENTRY);
  std::printf("memcpy: %u copies, %u slices the same (%u of them faster), memory %s; %u bytes at once\n", cases, slices, faster,
              same ? "the same" : "DIFFERENT", 1000 - c.gpr[5]);
  assert(uint32_t(next) == UP && 1000 - c.gpr[5] == 62);
  c.host_call = reinterpret_cast<decltype(c.host_call)>(&c);
  chain[BACK] = chain[PENDING] = 0;
  assert(Copy(c, chain, ENTRY) == ENTRY);
  return same && faster > 100000 ? 0 : 1;
}
