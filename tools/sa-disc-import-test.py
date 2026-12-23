#!/usr/bin/env python3
"""Run the three-region Linux launcher against local discs in an isolated profile.

Usage: python3 tools/sa-disc-import-test.py LAUNCHER USA_IMAGE EUROPE_IMAGE JAPAN_IMAGE
Requires room for four extractions. Only test metadata and the three DOL hashes are printed.
"""
import argparse
import hashlib
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("launcher", type=Path)
    parser.add_argument("images", nargs=3, type=Path, metavar="DISC")
    args = parser.parse_args()
    if not sys.platform.startswith("linux"):
        parser.error("This test relies on Linux XDG data directories")
    if not all(path.is_file() for path in [args.launcher, *args.images]):
        parser.error("Provide a built launcher and the three disc images in US, EU, JP order")
    manifests = Path(__file__).resolve().parents[1] / "release"
    regions = {"GEAE8P": "", "GEAP8P": "-eu", "GEAJ8P": "-jp"}
    with tempfile.TemporaryDirectory(dir=manifests.parent / "build") as tmp:
        root = Path(tmp)
        # Copy the executable into a new folder so personal portable markers are never used.
        exe = root / "bin" / args.launcher.name
        patches = exe.parent / "patches"
        patches.mkdir(parents=True)
        shutil.copy2(args.launcher, exe)
        env = dict(os.environ, HOME=str(root), XDG_DATA_HOME=str(root / "data"),
                   XDG_CONFIG_HOME=str(root / "config"), XDG_CACHE_HOME=str(root / "cache"))
        games = root / "data" / "Skies of Arcadia Legends" / "games"

        def extract(image, code=0, words=()):
            result = subprocess.run([exe, "--extract", image.resolve()], env=env, cwd=root,
                                    capture_output=True, text=True, timeout=180)
            if result.returncode != code or not all(w in result.stderr for w in words):
                raise RuntimeError(f"Unexpected import result {result.returncode}: {result.stderr}")

        def check_game(region, expected):
            dol = games / region / "sys" / "main.dol"
            if hashlib.sha256(dol.read_bytes()).hexdigest() != expected:
                raise RuntimeError(f"{region} patched executable differs from manifest")

        expected = {}
        for region, suffix in regions.items():
            manifest = manifests / f"skies-widescreen{suffix}.dolpatch"
            shutil.copy2(manifest, patches)
            expected[region] = next(line.split()[1] for line in manifest.read_text().splitlines()
                                    if line.startswith("output-sha256 "))
        for region, image in zip(regions, args.images):
            extract(image)
            check_game(region, expected[region])
            print(region, expected[region], flush=True)

        bad = root / "invalid.iso"
        for disc_id, words in [(b"GBAD01", ["unsupported disc ID GBAD01", *regions]),
                               (b"GBA\x0101", ["invalid disc ID", *regions]),
                               (None, ["rejected the selected disc image"])]:
            header = bytearray(0x50000)
            if disc_id:
                header[:6] = disc_id
                header[0x1C:0x20] = bytes.fromhex("c2339f3d")
            bad.write_bytes(header)
            extract(bad, 1, words)
            for region in regions:
                check_game(region, expected[region])
        extract(args.images[0])
        check_game("GEAE8P", expected["GEAE8P"])
        print("PASS: three regions, three rejections, existing DOLs preserved and US retry")


if __name__ == "__main__":
    main()
