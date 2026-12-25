// SPDX-License-Identifier: GPL-3.0-or-later
// sa-float-test REFERENCE.so SHORTER.so N ROUNDS: the same float sequences and values through the longer and the shorter
// code of the generator; the whole CPU state and the memory compared after each. Part of tools/sa-float-test.sh.
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <dlfcn.h>
extern "C" {
#include "core/cpu.h"
}
static u64 s = 0x6A09E667F3BCC909ull;
static u64 rnd() { s ^= s << 13; s ^= s >> 7; s ^= s << 17; return s; }
static const u64 V[] = {0, 0x8000000000000000ull, 0x7FF8000000001234ull, 0xFFF8000000005678ull, 0x7FF0000000000001ull, 0x7FF4000000000000ull,
  0x7FF0000000000000ull, 0xFFF0000000000000ull, 1, 0x000FFFFFFFFFFFFFull, 0x47EFFFFFE0000000ull, 0x47EFFFFFEFFFFFFFull, 0x47EFFFFFF0000000ull,
  0x47F0000000000000ull, 0x3820000000000000ull, 0x381FFFFFFFFFFFFFull, 0x3818000000000000ull, 0x3810000000000000ull, 0x380FFFFFFFFFFFFFull,
  0x37D0000000000000ull, 0x3690000000000000ull, 0x3FF0000010000000ull, 0x3FF0000030000000ull, 0x3FF0000010000001ull, 0x3FF000000FFFFFFFull,
  0x3E70000000400000ull, 0x3FF0000008000000ull, 0x3FF0000004000000ull, 0x3FF0000007FFFFFFull, 0x3FFFFFFFFFFFFFFFull, 0x7FEFFFFFFFFFFFFFull,
  0x3FB999999999999Aull, 0x4008000000000000ull, 0x3C00000000000000ull, 0x3C10000000000000ull, 0x3FF0000000000001ull, 0xBFF0000010000001ull,
  0x3FF0000000400000ull, 0xBFF0000000800000ull, 0x3FF0000000000000ull, 0xBFF0000000000000ull, 0x3E70000000000000ull, 0x3E70000000000040ull,
  0x3E6FFFFFFFFFFF80ull, 0x3FF8000000000000ull, 0x3FF0000000004000ull, 0x4004000000000000ull, 0x3FE0000000000000ull, 0xBFE0000000000000ull,
  0x41DFFFFFFFC00000ull, 0x41DFFFFFFFE00000ull, 0x41E0000000000000ull, 0xC1E0000000000000ull, 0xC1E0000000100000ull, 0xC1E0000000200000ull,
  0x401C000000000000ull, 0x7E37E43C8800759Cull, 0x0010000000000000ull, 0x3800000000000000ull, 0x36A0000000000000ull};
// Values that only tell together (a, b, c: f1, f2, f3 of the single operations): fused against separate steps, ties of a
// fused double at a single's half-way, a 25-bit multiplier that carries, sums rounded twice
static const u64 TOGETHER[][3] = {
  {0x3FF0000000000001ull, 0xBFF0000010000001ull, 0x3FF0000010000000ull}, {0x3FF0000000400000ull, 0xBFF0000000800000ull, 0x3FF0000000400000ull},
  {0x3FF0000000000000ull, 0x3E70000000000000ull, 0x3FF0000000000000ull}, {0x3FF0000000000000ull, 0x3E70000000000040ull, 0x3FF0000000000000ull},
  {0x3FF0000000000000ull, 0x3E6FFFFFFFFFFF80ull, 0x3FF0000000000000ull}, {0x3FF0000000000000ull, 0x3E70000000400000ull, 0x3FF0000000000000ull},
  {0x3FB999999999999Aull, 0x3FF0000000000000ull, 0x4008000000000000ull}, {0x3FF0000000000000ull, 0xBFF0000000000000ull, 0x3FF0000000000000ull},
  {0x3FF8000000000000ull, 0x3FF0000000000000ull, 0x3FFFFFFFFFFFFFFFull}, {0x3FF8000000000000ull, 0x3FF0000000000000ull, 0x7FEFFFFFFFFFFFFFull},
  {0x3FF8000000000000ull, 0x3FF0000000000000ull, 0x7FF0000000000001ull}, {0x3C00000000000000ull, 0, 0x3C10000000000000ull},
  {0x3C00000000000000ull, 0, 0x3C00000000000000ull}, {0x3BF0000000000000ull, 0, 0x3C00000000000000ull},
  {0x0010000000000000ull, 0, 0x3FE0000000000000ull}, {0x7FE0000000000000ull, 0x7FE0000000000000ull, 0x4000000000000000ull},
  {0x7FF0000000000000ull, 0x7FF0000000000000ull, 0}, {0x3FF0000010000000ull, 0x3FF0000010000000ull, 0x3FF0000008000000ull}};
static u64 value(int kind) {
  switch (kind ? rnd() % 8 : 5 + rnd() % 3) {
  case 0: return rnd();
  case 1: case 2: return V[rnd() % (sizeof V / 8)] ^ (rnd() % 4 ? 0 : 1ull << 63);
  case 3: { u64 e = 1023 - 160 + rnd() % 320; return (rnd() & 0x800FFFFFFFFFFFFFull) | e << 52; }
  case 4: return (rnd() & 0x800FFFFFFFFFFFFFull) | (rnd() % 2 ? 0x381ull : 0x47Eull) << 52;
  case 5: { double d = (double)(int)(rnd() % 4001 - 2000) / 8; u64 b; memcpy(&b, &d, 8); return b; }
  default: { u64 e = 1023 - 12 + rnd() % 24; u64 b = (rnd() & 0x800FFFFFFFFFFFFFull) | e << 52; return rnd() % 4 ? b & ~0x1FFFFFFFull : b; }
  }
}
typedef void (*Fn)(CPUState*);
int main(int c, char** v) {
  int n = atoi(v[3]), rounds = atoi(v[4]);
  void* lib[2]; void (*mode[2])(CPUState*);
  for (int i = 0; i < 2; i++) {
    lib[i] = dlopen(v[1 + i], RTLD_NOW | RTLD_LOCAL);
    if (!lib[i]) { puts(dlerror()); return 2; }
    mode[i] = (void (*)(CPUState*))dlsym(lib[i], "ppc_fpscr_control_updated");
  }
  static CPUState in, st[2]; static u8 ram[2][0x20000]; unsigned long done = 0, bad = 0, nan = 0, changed = 0;
  for (int t = 0; t < n; t++) {
    u32 pc = 0x80003100u + 512u * t; char name[32]; snprintf(name, sizeof name, "func_%08X", pc);
    Fn f[2] = {((Fn*)dlsym(lib[0], "sequences"))[t], ((Fn*)dlsym(lib[1], "sequences"))[t]};
    for (int r = 0; r < rounds; r++) {
      memset(&in, 0, sizeof in); int kind = r % 3;
      for (int i = 0; i < 32; i++) {
        u64 a = value(kind), b = rnd() % 3 ? a : value(kind); memcpy(&in.fpr[i], &a, 8); memcpy(&in.ps1[i], &b, 8);
        in.gpr[i] = (u32)rnd();
      }
      if (t < 23 * 7 && r % 2)
        for (int i = 0, k = rnd() % (sizeof TOGETHER / 24), sign = rnd() % 2; i < 3; i++) {
          u64 a = TOGETHER[k][i] ^ (sign && i < 2 ? 1ull << 63 : 0); memcpy(&in.fpr[1 + i], &a, 8);
        }
      in.gpr[3] = 0x80010000u; in.msr = 1u << 13; in.hid2 = 0xA0000000u; in.pc = pc; in.lr = 0x81234560u; in.cr = (u32)rnd(); in.xer = (u32)rnd() & 0xE000007Fu;
      in.fpscr = ((u32)rnd() & 0x0207F000u) | (rnd() % 4 ? 0 : (u32)rnd() & 3u) | (rnd() % 4 ? 4u : 0u) | (rnd() % 3 ? 0 : 0x80u) | (rnd() % 2 ? 0x80000000u : 0) | (rnd() % 4 ? 0 : (u32)rnd() & 0x01F80700u);
      in.gqr[1] = 0x00070007u; in.gqr[2] = 0x3D043D04u; in.gqr[3] = 0x08060806u; in.downcount = 1 << 20; in.cycle_budget = 1 << 20; in.ram_size = sizeof ram[0];
      for (int i = 0; i < 512; i++) {
        u64 a = value(kind); if (i & 1) { double d; float s1; memcpy(&d, &a, 8); s1 = (float)d; u32 b; memcpy(&b, &s1, 4); a = (u64)b << 32 | b; }
        a = __builtin_bswap64(a); memcpy(ram[0] + 0x10000 + 8 * i, &a, 8);
      }
      memcpy(ram[1] + 0x10000, ram[0] + 0x10000, 4096);
      for (int i = 0; i < 2; i++) {
        st[i] = in; st[i].ram = ram[i]; mode[i](&st[i]); f[i](&st[i]);
        CPUState plain = {}; mode[i](&plain); st[i].ram = nullptr;
      }
      done++; nan += (st[0].fpscr & 0x01F80700u) != 0; changed += memcmp(st[0].fpr, in.fpr, sizeof in.fpr) || st[0].cr != in.cr;
      if (memcmp(&st[0], &st[1], sizeof in) || memcmp(ram[0] + 0x10000, ram[1] + 0x10000, 4096)) {
        if (bad++ < 12) {
          printf("differs: test %d round %d pc %08x/%08x fpscr in %08x old %08x new %08x cr %08x/%08x cycles %ld/%ld\n", t, r, st[0].pc, st[1].pc, in.fpscr, st[0].fpscr, st[1].fpscr, st[0].cr, st[1].cr, (long)st[0].downcount, (long)st[1].downcount);
          for (int i = 0; i < 8; i++) if (memcmp(&st[0].fpr[i], &st[1].fpr[i], 8) || memcmp(&st[0].ps1[i], &st[1].ps1[i], 8)) {
            u64 b[6]; memcpy(b, &in.fpr[i], 8); memcpy(b + 1, &in.ps1[i], 8); memcpy(b + 2, &st[0].fpr[i], 8); memcpy(b + 3, &st[0].ps1[i], 8); memcpy(b + 4, &st[1].fpr[i], 8); memcpy(b + 5, &st[1].ps1[i], 8);
            printf("  f%d in %016llx %016llx old %016llx %016llx new %016llx %016llx\n", i, (long long)b[0], (long long)b[1], (long long)b[2], (long long)b[3], (long long)b[4], (long long)b[5]);
          }
        }
      }
    }
  }
  printf("%lu runs of %d sequences, %lu changed something, %lu with an invalid operation, %lu differ\n", done, n, changed, nan, bad);
  return bad != 0;
}
