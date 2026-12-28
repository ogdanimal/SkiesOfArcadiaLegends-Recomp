#!/usr/bin/env python3
"""Rumble on made-up controllers, with the Linux Ninja standalone host's own objects, in a temporary profile.

tools/sa-rumble-test.py [--old]    --old: the code before the rumble patches (it must fail)
"""
from pathlib import Path
import os
import shlex
import subprocess
import sys
import tempfile

root = Path(__file__).resolve().parents[1]
build = root / 'build/standalone'
old = ['-DSKIES_RUMBLE_OLD'] if '--old' in sys.argv[1:] else []


def run(*args, **kw):
    return subprocess.run(args, cwd=build, **kw)


run('ninja', '-j6', 'skies-standalone', check=True)
commands = subprocess.check_output(['ninja', '-t', 'commands', 'skies-standalone'], text=True, cwd=build).splitlines()
video = next(shlex.split(c) for c in commands if 'skies-standalone.dir/src/video.cpp.o' in c and c.endswith('/src/video.cpp'))
link = shlex.split(commands[-1])
assert link[:2] == [':', '&&'] and link[-2:] == ['&&', ':']
link = [a for a in link[2:-2] if not a.startswith('-Wl,--dependency-file=')]
assert link[link.index('-o') + 1] == 'skies-standalone'
with tempfile.TemporaryDirectory(dir=build) as tmp:
    out = Path(tmp)
    run(*video[:video.index('-MD')], *old, '-c', root / 'tools/sa-rumble-test.cpp', '-o', out / 'test.o', check=True)
    main = next(a for a in link if a.endswith('skies-standalone.dir/src/main.cpp.o'))
    run('objcopy', '--redefine-sym', 'main=skies_game_main', main, out / 'game.o', check=True)
    link[link.index(main)] = out / 'game.o'
    link[link.index(video[video.index('-o') + 1])] = out / 'test.o'
    link[link.index('-o') + 1] = out / 'test'
    run(*link, '-Wl,--wrap=dol_aurora_shutdown', '-Wl,--wrap=_ZN4host10DiscHeaderEv', check=True)
    env = {k: v for k, v in os.environ.items() if not k.startswith('SKIES_') and k not in ('DISPLAY', 'WAYLAND_DISPLAY')}
    failed = run(out / 'test', out / 'user', 'game', env=env).returncode
    failed |= run(out / 'test', out / 'user2', 'script', env=env | {'SKIES_PRESS': '9999:A'}).returncode
sys.exit(1 if failed else 0)
