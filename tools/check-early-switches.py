#!/usr/bin/env python3
"""Lists switches a file reads before main(): on Android env.txt sets them only in main(), so there they do nothing.

  check-early-switches.py FOLDER...     (the patched sources; ends with 1 if there are any)

A variable outside of every function that takes its value from getenv, on its line or in a lambda called at once. Read it in
a function (a local static) or through aurora::FirstUse. A helper that calls getenv for such a variable is not seen.
"""
import pathlib
import re
import sys

START = re.compile(r"^(?!\s|//|#|\}|using |namespace |return |typedef )[^;(]*?\b(\w+)\s*=\s*")
found = 0
for folder in sys.argv[1:]:
    for path in sorted(pathlib.Path(folder).rglob("*")):
        if path.suffix not in (".cpp", ".cc", ".c", ".h", ".hpp", ".mm", ".inc"):
            continue
        lines = path.read_text("utf-8", "replace").split("\n")
        i = 0
        while i < len(lines):
            m = START.match(lines[i])
            if not m:
                i += 1
                continue
            text, first = lines[i][m.end():], i
            if re.match(r"\[[^\]]*\].*\{\s*$", text):  # a lambda, up to its end in the first column
                while i + 1 < len(lines) and not lines[i].startswith("}"):
                    i += 1
                    text += "\n" + lines[i]
                if not re.search(r"\}\s*\(\)", text):
                    text = ""  # not called here
            for name in re.findall(r'getenv\(\s*"(\w+)"', text):
                print(f"{path}:{first + 1}: {name} ({m[1]})")
                found += 1
            i += 1
print(f"{found} read before main()")
sys.exit(1 if found else 0)
