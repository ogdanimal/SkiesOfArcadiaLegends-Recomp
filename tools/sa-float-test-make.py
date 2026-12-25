#!/usr/bin/env python3
# sa-float-test-make.py OUT.dol TABLE.c N: a made-up DOL with N float sequences (each scalar operation alone, then random
# ones with paired operations, loads and stores), one in each 128-instruction part from 0x80003100 (the parts dolrecomp
# cuts), and the C table of their functions. Part of tools/sa-float-test.sh.
import random, struct, sys
out, table, n = sys.argv[1], sys.argv[2], int(sys.argv[3]); r = random.Random(12)
def a(op, d=0, x=0, y=0, c=0, xo=0): return op << 26 | d << 21 | x << 16 | y << 11 | c << 6 | xo << 1
R = lambda: r.randrange(8)
def scalar(k=None, regs=None):
    d, x, y, c = regs or (R(), R(), R(), R())
    k = r.randrange(23) if k is None else k
    if k < 4: return a(59, d, x, y, c, 28 + k)
    if k < 8: return a(63, d, x, y, c, 24 + k)
    if k == 8: return a(59, d, x, y, 0, 21)
    if k == 9: return a(59, d, x, y, 0, 20)
    if k == 10: return a(59, d, x, 0, c, 25)
    if k == 11: return a(63, d, x, y, 0, 21)
    if k == 12: return a(63, d, x, y, 0, 20)
    if k == 13: return a(63, d, x, 0, c, 25)
    if k == 14: return a(63, d, 0, y, 0, 12)          # frsp
    if k == 15: return a(63, d, 0, y, 0, 15)          # fctiwz
    if k == 16: return a(63, d, 0, y, 0, 14)          # fctiw
    if k == 17: return a(63, r.randrange(8) << 2, x, y, 0, 0)
    if k == 18: return a(63, r.randrange(8) << 2, x, y, 1, 0)  # fcmpo (32)
    if k == 19: return a(59, d, x, y, 0, 18)
    if k == 20: return a(63, d, x, y, 0, 18)
    if k == 21: return 63 << 26 | d << 21 | 583 << 1  # mffs
    return 63 << 26 | d << 21 | y << 11 | r.choice([72, 40, 264, 136]) << 1
def paired():
    d, x, y, c = R(), R(), R(), R()
    k = r.randrange(17)
    if k < 4: return a(4, d, x, y, c, 28 + k)
    if k < 6: return a(4, d, x, y, 0, 16 + k)         # 20 sub, 21 add
    if k == 6: return a(4, d, x, 0, c, 25)
    if k < 9: return a(4, d, x, y, 0, 21)             # (not ps_sum: of two NaNs it keeps the one the compiler puts first)
    if k < 11: return a(4, d, x, 0, c, 3 + k)         # muls0, muls1
    if k < 13: return a(4, d, x, y, c, 3 + k)         # madds0, madds1
    if k == 13: return 4 << 26 | (r.randrange(8) << 2) << 21 | x << 16 | y << 11 | r.choice([0, 32, 64, 96]) << 1
    if k == 14: return 4 << 26 | d << 21 | x << 16 | y << 11 | r.choice([528, 560, 592, 624]) << 1
    if k == 15: return 4 << 26 | d << 21 | y << 11 | r.choice([72, 40]) << 1
    return a(63, d, x, y, c, 23)                      # fsel
def memory():
    k, o = r.choice([48, 50, 52, 54, 56, 60, 56, 48]), r.randrange(32) * 8
    if k in (56, 60): return k << 26 | R() << 21 | 3 << 16 | r.randrange(2) << 15 | r.randrange(4) << 12 | o
    return k << 26 | R() << 21 | 3 << 16 | o
parts = []
for i in range(n):
    s = []
    if i < 23 * 7:                                    # each scalar alone, with every way to share registers
        s = [scalar(i % 23, [(4, 1, 2, 3), (1, 1, 2, 3), (2, 1, 2, 3), (3, 1, 2, 3), (4, 1, 1, 3), (4, 1, 2, 1), (1, 1, 1, 1)][i // 23])]
    else:
        for _ in range(r.randrange(2, 5) if i % 2 else r.randrange(5, 30)):
            p = r.random()
            if p < 0.62: s.append(scalar())
            elif p < 0.8: s.append(paired())
            elif p < 0.95: s.append(memory())
            else: s.append(16 << 26 | r.choice([4, 12]) << 21 | r.randrange(32) << 16 | 8)  # skip the next one or not
        s += [scalar(8), scalar(8)]
    assert len(s) < 100
    parts += s + [0x4E800020] * (128 - len(s))
text = struct.pack(f">{len(parts)}I", *parts)
h = bytearray(256)
struct.pack_into(">I", h, 0, 256); struct.pack_into(">I", h, 0x48, 0x80003100); struct.pack_into(">I", h, 0x90, len(text))
struct.pack_into(">III", h, 0xD8, 0x80400000, 0x100, 0x80003100)
open(out, "wb").write(h + text)
names = [f"func_{0x80003100 + 512 * i:08X}" for i in range(n)]
open(table, "w").write('#include "core/cpu.h"\n' + "".join(f"void {x}(CPUState*);\n" for x in names) +
                       "__attribute__((visibility(\"default\"))) void (*const sequences[])(CPUState*) = {" + ", ".join(names) + "};\n")
