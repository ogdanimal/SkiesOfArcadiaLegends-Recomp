#!/usr/bin/env python3
"""Exercise the Linux Ninja standalone host, using its SDL and settings in an isolated profile."""
from pathlib import Path
import shlex
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
build = root / 'build/standalone'


def run(*args):
    subprocess.run(args, cwd=build, check=True)


run('ninja', '-j6', 'skies-standalone')
commands = subprocess.check_output(['ninja', '-t', 'commands', 'skies-standalone'],
                                   text=True, cwd=build).splitlines()
compile_args = next(shlex.split(c) for c in commands if c.endswith('/src/input.cpp')
                    and 'skies-standalone.dir/src/input.cpp.o' in c)
audio = next(shlex.split(c) for c in commands if c.endswith('/backends/aurora/aurora_audio.cpp'))
link = shlex.split(commands[-1])
assert link[:2] == [':', '&&'] and link[-2:] == ['&&', ':']
link = [a for a in link[2:-2] if not a.startswith('-Wl,--dependency-file=')]
assert link[link.index('-o') + 1] == 'skies-standalone'
with tempfile.TemporaryDirectory(dir=build) as tmp:
    out = Path(tmp)
    run(*compile_args[:compile_args.index('-MD')], '-UNDEBUG', '-c',
        root / 'tools/sa-stability-test.cpp', '-o', out / 'test.o')
    run(*audio[:audio.index('-MD')], '-UNDEBUG', '-c',
        root / 'tools/sa-audio-queue-test.cpp', '-o', out / 'queue.o')
    link.insert(1, str(out / 'queue.o'))
    old = next(arg for arg in link if arg.endswith('skies-standalone.dir/src/main.cpp.o'))
    run('objcopy', '--redefine-sym', 'main=skies_game_main', old, out / 'game.o')
    link[link.index(old)] = out / 'game.o'
    link[link.index(compile_args[compile_args.index('-o') + 1])] = out / 'test.o'
    link[link.index('-o') + 1] = out / 'test'
    run(*link, '-Wl,--wrap=_ZN4host10DiscHeaderEv', '-Wl,--wrap=_ZN4host16VideoSurfaceSizeEPjS0_')
    run(out / 'test', out / 'user')
