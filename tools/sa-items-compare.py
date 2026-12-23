#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Compare the Sailors' Island Items test against a stock low-count capture.

Use matching packs, resolution and renderer. Supply the frame directories and
the saved guest frame. The four windows are first item, second item, first
again, then the first weapon. Category focus has no description. See the
v0.95 handoff for the input sequence and scratch inventory.
"""
import argparse
from pathlib import Path
import sys

WINDOWS = ((144, 185), (200, 236), (250, 283), (337, 365))
REGIONS = {'description': (142, 400, 521, 446), 'hp_mp': (161, 85, 313, 106)}


def crops(path):
    with path.open('rb') as stream:
        if [stream.readline().strip() for _ in range(3)] != [b'P6', b'640 480', b'255']:
            raise ValueError(f'{path} requires a 640x480 P6 frame dump at 1x')
        pixels = stream.read()
    if len(pixels) != 640 * 480 * 3:
        raise ValueError(f'Truncated frame {path}')
    return {name: b''.join(pixels[(640*y+x0)*3:(640*y+x1)*3] for y in range(y0, y1))
            for name, (x0, y0, x1, y1) in REGIONS.items()}


def pictures(directory, start, window, replay):
    for file in sorted(directory.glob('frame_*.ppm')):
        number, separator, _ = file.stem[6:].partition('-')
        if bool(separator) == replay and window[0] <= int(number) - start <= window[1]:
            yield file


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('reference', type=Path)
    parser.add_argument('candidate', type=Path)
    parser.add_argument('--start', type=int, default=165787)
    parser.add_argument('--replay', action='store_true', help='require intermediate pictures too')
    args = parser.parse_args()
    expected = []
    failures = total = 0
    for window in WINDOWS:
        files = list(pictures(args.reference, args.start, window, False))
        if not files:
            parser.error(f'missing reference at {window}')
        target = crops(files[0])
        if any(crops(path) != target for path in files[1:]):
            parser.error(f'unstable reference at {window}')
        expected.append(target)
        for replay in ([False, True] if args.replay else [False]):
            files = list(pictures(args.candidate, args.start, window, replay))
            if not files:
                parser.error(f'missing candidate at {window}, replay={replay}')
            errors = dict.fromkeys(REGIONS, 0)
            for path in files:
                actual = crops(path)
                total += 1
                failures += (actual != target)
                for name in REGIONS:
                    errors[name] += (target[name] != actual[name])
            print(window, 'replay' if replay else 'original', len(files), 'mismatches', errors)
    if (expected[0] != expected[2] or len({item['description'] for item in expected}) != 3 or
            len({item['hp_mp'] for item in expected}) != 1):
        parser.error('reference must show three distinct descriptions and stable status text')
    print(f'{failures} of {total} pictures differ')
    return int(bool(failures))


if __name__ == '__main__':
    sys.exit(main())
