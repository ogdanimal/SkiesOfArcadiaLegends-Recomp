#!/usr/bin/env bash
# The module's faster matrix path and memcpy against the recompiled routines (tools/sa-affine-test.cpp, sa-copy-test.cpp), linked with the
# objects a tools/module-linux.sh build used. Needs clang (they are called with LLVM's fastcc).
#   tools/sa-affine-test.sh [MODULE_BUILD_DIR]    (default build/module-linux; GAME_ID=GEAP8P for the European one)
# On Android: NDK=... and the module's build folder of tools/android-ws-build.sh (build/android/module-NAME-GEAE8P). Runs on
# the device adb finds (ADB="adb -s SERIAL"), in /data/local/tmp, and takes the program away again.
# On macOS: the build folder of tools/module-macos.sh, whose two renamed objects have the routines as __real_NAME.
set -euo pipefail
cd "$(dirname "$0")/.."
: "${GAME_ID:=GEAE8P}"
. tools/module-routines.sh
B=$(cd "${1:-build/module-linux}" && pwd)
T=$(mktemp -d "$PWD/build/affine-test-XXXXXX")
trap 'rm -rf "$T"' EXIT
# The module's objects without the replacements' own
python3 -I - "$B" "$T/objects.rsp" "$GAME_ID" <<'P'
import json, shlex, subprocess, sys
build, out, game = sys.argv[1:]
rules = json.loads(subprocess.check_output(["ninja", "-t", "compdb", "-x"], cwd=build))
link = next(r["command"] for r in rules if r["output"] in (f"g{game}_recomp.so", f"g{game}_recomp.dylib"))
mac = ".dylib" in link
# On macOS our entries stay in: the module's other objects call them
objects = [a for a in shlex.split(link) if a.endswith(".o") and ("affine/" not in a or mac and not a.endswith("affine/affine.o"))]
assert len(objects) > 5000, len(objects)
open(out, "w").write(shlex.join(objects))
P
CLANG=clang TRIPLE=x86_64-pc-linux-gnu REAL=
if [ -n "${NDK:-}" ]; then
  CLANG=$(ls "$NDK"/toolchains/llvm/prebuilt/*/bin/clang | head -1) TRIPLE=aarch64-unknown-linux-android24
fi
if [ -z "${NDK:-}" ] && [ "$(uname -s)" = Darwin ]; then TRIPLE=arm64-apple-macosx13.0 REAL=__real_; fi
# (--target: a clang made for another system, as the NDK's on macOS, would put its own in the place of the triple below)
sed "s/func_VECTOR_PART/${REAL}func_$VECTOR_PART/; s/func_PART/${REAL}func_$PART/; s/TRIPLE/$TRIPLE/" <<'L' | "$CLANG" --target=$TRIPLE -Wno-override-module -x ir -O2 -c - -o "$T/original.o"
target triple = "TRIPLE"
declare hidden fastcc void @func_PART_budget(ptr, ptr, i64)
declare hidden fastcc void @func_VECTOR_PART_budget(ptr, ptr, i64)
declare hidden fastcc void @func_80005500_budget(ptr, ptr, i64)
define void @original(ptr %ctx, ptr %chain, i64 %route) {
  call fastcc void @func_PART_budget(ptr %ctx, ptr %chain, i64 %route)
  ret void
}
define void @original_vector(ptr %ctx, ptr %chain, i64 %route) {
  call fastcc void @func_VECTOR_PART_budget(ptr %ctx, ptr %chain, i64 %route)
  ret void
}
define void @original_copy(ptr %ctx, ptr %chain, i64 %route) {
  call fastcc void @func_80005500_budget(ptr %ctx, ptr %chain, i64 %route)
  ret void
}
L
if [ -n "${NDK:-}" ]; then
  FLAGS=(--target=aarch64-linux-android24 -std=c++20 -O2 -ffp-contract=off "${ROUTINES[@]}" -Ilib/ModernGekko/include)
  "$CLANG++" "${FLAGS[@]}" -c tools/sa-affine-test.cpp -o "$T/unit.o"
  "$CLANG++" "${FLAGS[@]}" -c tools/sa-copy-test.cpp -o "$T/copy.o"
  (cd "$B" && "$CLANG++" --target=aarch64-linux-android24 -flto=thin -static-libstdc++ "$T/unit.o" "$T/copy.o" "$T/original.o" \
    "@$T/objects.rsp" -ldl -lm -o "$T/test")
  read -ra ADB <<< "${ADB:-adb}"
  "${ADB[@]}" push "$T/test" /data/local/tmp/sa-affine-test > /dev/null
  status=0
  "${ADB[@]}" shell "chmod 755 /data/local/tmp/sa-affine-test && /data/local/tmp/sa-affine-test" || status=$?
  "${ADB[@]}" shell rm /data/local/tmp/sa-affine-test
  exit $status
fi
SAN=("${ROUTINES[@]}" -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer)
"${CXX:-c++}" -std=c++20 -O1 -g "${SAN[@]}" -Ilib/ModernGekko/include -c tools/sa-affine-test.cpp -o "$T/unit.o" &
"${CXX:-c++}" -std=c++20 -O1 -g "${SAN[@]}" -Ilib/ModernGekko/include -c tools/sa-copy-test.cpp -o "$T/copy.o"
wait $!
NO_PIE=(-no-pie); [ "$(uname -s)" != Darwin ] || NO_PIE=()
(cd "$B" && "${CXX:-c++}" "${SAN[@]}" ${NO_PIE[@]+"${NO_PIE[@]}"} "$T/unit.o" "$T/copy.o" "$T/original.o" "@$T/objects.rsp" -ldl -lm -o "$T/test")
"$T/test"
