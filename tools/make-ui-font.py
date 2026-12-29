#!/usr/bin/env python3
"""The launcher's and the in-game menu's own letters, DejaVu Sans cut down, as a C++ source.

tools/make-ui-font.py DejaVuSans.ttf DejaVuSans-Bold.ttf > lib/ModernGekko/tools/ui_font.cpp

tools/make-ui-font.py -l BIZUDGothic-Regular.ttf BIZUDMincho-Regular.ttf MPLUS1Code[wght].ttf Yomogi-Regular.ttf
    > standalone/src/letter_font.cpp

The second form: the fonts of the sharp letters (standalone/src/sharp_text.cpp), Windows' Western letters only.
Kept: the outlines and widths of the letters below. Left out: every other letter, the hinting and the tables
that ImGui's reader (stb_truetype) doesn't use. Needs nothing but Python. With -t DIR the two cut fonts are written there too.
"""
import struct
import sys

LATIN = [*range(0x20, 0x7F), *range(0xA0, 0x180), 0x218, 0x219, 0x21A, 0x21B,
         *range(0x2010, 0x2016), *range(0x2018, 0x201F), 0x2020, 0x2022, 0x2026, 0x2030, 0x2039, 0x203A, 0x20AC, 0x2122,
         *range(0x2190, 0x2194), 0x2212, 0x25CF, 0xFFFD]
# Names of folders and controllers may have these; the bold one only draws titles
MORE = [*range(0x370, 0x400), *range(0x400, 0x460), 0x490, 0x491]


def tables(data):
    out = {}
    for i in range(struct.unpack('>H', data[4:6])[0]):
        tag, _, offset, length = struct.unpack('>4sIII', data[12 + 16 * i:28 + 16 * i])
        out[tag.decode()] = data[offset:offset + length]
    return out


def glyph_of(cmap):
    """Character -> glyph, from the format 4 or 12 table"""
    best = {}
    for i in range(struct.unpack('>H', cmap[2:4])[0]):
        at = struct.unpack('>I', cmap[8 + 8 * i:12 + 8 * i])[0]
        kind = struct.unpack('>H', cmap[at:at + 2])[0]
        got = {}
        if kind == 12:
            for g in range(struct.unpack('>I', cmap[at + 12:at + 16])[0]):
                first, last, glyph = struct.unpack('>III', cmap[at + 16 + 12 * g:at + 28 + 12 * g])
                got.update({c: glyph + c - first for c in range(first, last + 1)})
        elif kind == 4:
            n = struct.unpack('>H', cmap[at + 6:at + 8])[0] // 2
            row = lambda o, f: struct.unpack(f'>{n}{f}', cmap[at + o:at + o + 2 * n])
            ends, starts, deltas = row(14, 'H'), row(16 + 2 * n, 'H'), row(16 + 4 * n, 'H')
            offsets_at = at + 16 + 6 * n
            offsets = row(16 + 6 * n, 'H')
            for k in range(n):
                for c in range(starts[k], min(ends[k], 0xFFFE) + 1):
                    if offsets[k] == 0:
                        g = (c + deltas[k]) & 0xFFFF
                    else:
                        p = offsets_at + 2 * k + offsets[k] + 2 * (c - starts[k])
                        g = struct.unpack('>H', cmap[p:p + 2])[0]
                        g = (g + deltas[k]) & 0xFFFF if g else 0
                    if g:
                        got[c] = g
        if len(got) > len(best):
            best = got
    return best


def parts(glyph):
    """(offset of the number, number) of each glyph a composite one is made of, and where its instructions begin"""
    found, at = [], 10
    while True:
        flags, number = struct.unpack('>HH', glyph[at:at + 4])
        found.append((at, flags, number))
        at += 4 + (4 if flags & 1 else 2) + (2 if flags & 8 else 4 if flags & 0x40 else 8 if flags & 0x80 else 0)
        if not flags & 0x20:
            return found, at


def cut(data, letters):
    t = tables(data)
    long_offsets = struct.unpack('>h', t['head'][50:52])[0]
    count = struct.unpack('>H', t['maxp'][4:6])[0]
    loca = struct.unpack(f'>{count + 1}I', t['loca'][:4 * count + 4]) if long_offsets else \
        [2 * v for v in struct.unpack(f'>{count + 1}H', t['loca'][:2 * count + 2])]
    glyph = lambda g: t['glyf'][loca[g]:loca[g + 1]]
    cmap = glyph_of(t['cmap'])
    letters = [c for c in sorted(set(letters)) if c in cmap]
    order = [0]
    for c in letters:
        if cmap[c] not in order:
            order.append(cmap[c])
    for g in order:  # grows while it runs
        if len(glyph(g)) and struct.unpack('>h', glyph(g)[:2])[0] < 0:
            order += [n for _, _, n in parts(glyph(g))[0] if n not in order]
    new = {g: i for i, g in enumerate(order)}
    glyf, offsets = b'', [0]
    for g in order:
        d = bytearray(glyph(g))
        if d:
            contours = struct.unpack('>h', d[:2])[0]
            if contours < 0:
                found, end = parts(d)
                for at, flags, n in found:
                    struct.pack_into('>HH', d, at, flags & ~0x100, new[n])  # no instructions
                d = d[:end]
            else:
                at = 10 + 2 * contours
                skip = struct.unpack('>H', d[at:at + 2])[0]
                d = d[:at] + b'\0\0' + d[at + 2 + skip:]
        glyf += bytes(d) + b'\0' * (-len(d) % 4)
        offsets.append(len(glyf))
    wide = struct.unpack('>H', t['hhea'][34:36])[0]

    def metric(g):
        advance = t['hmtx'][4 * min(g, wide - 1):][:2]
        return advance + (t['hmtx'][4 * g + 2:4 * g + 4] if g < wide else t['hmtx'][4 * wide + 2 * (g - wide):][:2])

    runs = []
    for c in letters:
        delta = (new[cmap[c]] - c) & 0xFFFF
        if runs and runs[-1][1] == c - 1 and runs[-1][2] == delta:
            runs[-1][1] = c
        else:
            runs.append([c, c, delta])
    runs.append([0xFFFF, 0xFFFF, 1])
    n = len(runs)
    power = 1 << (n.bit_length() - 1)
    body = struct.pack('>HHHH', 2 * n, 2 * power, power.bit_length() - 1, 2 * (n - power))
    body += b''.join(struct.pack('>H', r[1]) for r in runs) + b'\0\0'
    body += b''.join(struct.pack('>H', r[0]) for r in runs) + b''.join(struct.pack('>H', r[2]) for r in runs) + b'\0\0' * n
    head = bytearray(t['head'])
    struct.pack_into('>I', head, 8, 0)
    struct.pack_into('>h', head, 50, 1)
    out = {
        'cmap': struct.pack('>HHHHI', 0, 1, 3, 1, 12) + struct.pack('>HHH', 4, 6 + len(body), 0) + body,
        'glyf': glyf,
        'head': bytes(head),
        'hhea': t['hhea'][:34] + struct.pack('>H', len(order)),
        'hmtx': b''.join(metric(g) for g in order),
        'loca': struct.pack(f'>{len(offsets)}I', *offsets),
        'maxp': t['maxp'][:4] + struct.pack('>H', len(order)) + t['maxp'][6:],
        'name': t['name'],  # the copyright notices
    }
    n = len(out)
    power = 1 << (n.bit_length() - 1)
    font = struct.pack('>IHHHH', 0x00010000, n, 16 * power, power.bit_length() - 1, 16 * (n - power))
    at, rest = 12 + 16 * n, b''
    for tag, d in sorted(out.items()):
        padded = d + b'\0' * (-len(d) % 4)
        total = sum(struct.unpack(f'>{len(padded) // 4}I', padded)) & 0xFFFFFFFF
        font += struct.pack('>4sIII', tag.encode(), total, at + len(rest), len(d))
        rest += padded
    return font + rest, len(letters)


# Every sign that sharp_text.cpp's Sign() can ask for
WESTERN = [*range(0x21, 0x7F), *range(0xA1, 0x100), 0x152, 0x153, 0x160, 0x161, 0x178, 0x192, 0x2C6, 0x2DC, 0x2013, 0x2014, 0x2018, 0x2019,
           0x201A, 0x201C, 0x201D, 0x201E, 0x2020, 0x2021, 0x2022, 0x2026, 0x2030, 0x2039, 0x203A, 0x2122]


def letter_fonts(paths):
    print('''// The fonts of the sharp letters, cut down to Western letters by tools/make-ui-font.py -l: don't edit.
// BIZ UDGothic: Copyright 2022 The BIZ UDGothic Project Authors (https://github.com/googlefonts/morisawa-biz-ud-mincho)
// BIZ UDMincho: Copyright 2022 The BIZ UDMincho Project Authors (https://github.com/googlefonts/morisawa-biz-ud-mincho)
// M PLUS 1 Code: Copyright 2021 The M+ FONTS Project Authors (https://github.com/coz-m/MPLUS_FONTS)
// Yomogi: Copyright 2020 The Yomogi Project Authors (https://github.com/satsuyako/YomogiFont)
// SIL Open Font License 1.1: release/licenses/*-OFL.txt.
#include "letter_font.h"

namespace host
{
// (words of a little-endian processor, as every one this runs on is)''')
    names = ('CLEAN', 'BOOK', 'ROUND', 'HANDWRITTEN')
    for name, path in zip(names, paths):
        whole = open(path, 'rb').read()
        data, kept = cut(whole, WESTERN)
        cmap = glyph_of(tables(whole)['cmap'])
        print(f'{name}: {kept} letters, {len(data)} bytes; not in the font: {" ".join(hex(c) for c in WESTERN if c not in cmap) or "none"}', file=sys.stderr)
        words = struct.unpack(f'<{len(data) // 4}I', data)
        print(f'static const std::uint32_t {name}[] = {{')
        for i in range(0, len(words), 10):
            print('  ' + ','.join(f'0x{w:x}' for w in words[i:i + 10]) + ',')
        print('};')
    print(f'''const unsigned char* LetterFont(int font)
{{
  static const std::uint32_t* const FONTS[] = {{{", ".join(names)}}};
  return font >= 1 && font <= 4 ? reinterpret_cast<const unsigned char*>(FONTS[font - 1]) : nullptr;
}}
}}  // namespace host''')


def main():
    args = sys.argv[1:]
    if args[:1] == ['-l'] and len(args) == 5:
        return letter_fonts(args[1:])
    folder = None
    if args[:1] == ['-t']:
        folder, args = args[1], args[2:]
    if len(args) != 2:
        sys.exit(__doc__)
    print('''// DejaVu Sans 2.37, regular and bold, cut down by tools/make-ui-font.py: don't edit.
// Copyright (c) 2003 by Bitstream, Inc. All Rights Reserved. Bitstream Vera is a trademark of Bitstream, Inc.
// Copyright (c) 2006 by Tavmjong Bah. All Rights Reserved. DejaVu changes are in public domain.
// The licence is in release/licenses/DejaVu-LICENSE.txt.
#include "ui_font.hpp"

#include <cstdint>

namespace moderngekko::frontend {
namespace {
// (words of a little-endian processor, as every one this runs on is)''')
    for name, path, letters in (('REGULAR', args[0], LATIN + MORE), ('BOLD', args[1], LATIN)):
        data, kept = cut(open(path, 'rb').read(), letters)
        print(f'{name}: {kept} letters, {len(data)} bytes', file=sys.stderr)
        if folder:
            open(f'{folder}/{name}.ttf', 'wb').write(data)
        words = struct.unpack(f'<{len(data) // 4}I', data)
        print(f'const std::uint32_t {name}[] = {{')
        for i in range(0, len(words), 10):
            print('  ' + ','.join(f'0x{w:x}' for w in words[i:i + 10]) + ',')
        print('};')
    print('''}  // namespace

EmbeddedFont UiFont(bool bold) {
  return bold ? EmbeddedFont{BOLD, sizeof(BOLD)} : EmbeddedFont{REGULAR, sizeof(REGULAR)};
}
}  // namespace moderngekko::frontend''')


main()
