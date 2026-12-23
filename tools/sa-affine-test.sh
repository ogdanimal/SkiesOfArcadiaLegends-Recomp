#!/usr/bin/env bash
# The USA module's faster matrix path against the recompiled routine (tools/sa-affine-test.cpp), linked with the
# objects a tools/module-linux.sh build used. Needs clang (the routine is called with LLVM's fastcc).
#   tools/sa-affine-test.sh [MODULE_BUILD_DIR]    (default build/module-linux)
set -euo pipefail
cd "$(dirname "$0")/.."
B=$(realpath "${1:-build/module-linux}")
T=$(mktemp -d "$PWD/build/affine-test-XXXXXX")
trap 'rm -rf "$T"' EXIT
# The module's objects without the wrapper's own two
python3 -I - "$B" "$T/objects.rsp" <<'P'
import json, shlex, subprocess, sys
build, out = sys.argv[1:]
rules = json.loads(subprocess.check_output(["ninja", "-t", "compdb", "-x"], cwd=build))
link = next(r["command"] for r in rules if r["output"] == "gGEAE8P_recomp.so")
objects = [a for a in shlex.split(link) if a.endswith(".o") and "/affine/" not in a]
assert len(objects) > 5000, len(objects)
open(out, "w").write(shlex.join(objects))
P
clang -x ir -O2 -c - -o "$T/original.o" <<'L'
target triple = "x86_64-pc-linux-gnu"
declare hidden fastcc void @func_80238A00_budget(ptr, ptr, i64)
define void @original(ptr %ctx, ptr %chain, i64 %route) {
  call fastcc void @func_80238A00_budget(ptr %ctx, ptr %chain, i64 %route)
  ret void
}
L
SAN=(-fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer)
"${CXX:-c++}" -std=c++20 -O1 -g "${SAN[@]}" -Ilib/ModernGekko/include -c tools/sa-affine-test.cpp -o "$T/unit.o"
(cd "$B" && "${CXX:-c++}" "${SAN[@]}" -no-pie "$T/unit.o" "$T/original.o" "@$T/objects.rsp" -ldl -lm -o "$T/test")
"$T/test"
