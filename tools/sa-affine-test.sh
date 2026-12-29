#!/usr/bin/env bash
# The module's faster matrix path, sine, vertex routines and memcpy against the recompiled ones (tools/sa-affine-test.cpp, sa-sine-test.cpp,
# sa-vertices-test.cpp, sa-copy-test.cpp), linked with the
# objects a tools/module-linux.sh build used.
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
objects = [a for a in shlex.split(link) if a.endswith(".o") and ("affine/" not in a or mac and not a.endswith(("affine/affine.o", "affine/sine.o", "affine/vertices.o")))]
assert len(objects) > 5000, len(objects)
open(out, "w").write(shlex.join(objects))
P
REAL=
if [ -n "${NDK:-}" ]; then
  CLANG=$(ls "$NDK"/toolchains/llvm/prebuilt/*/bin/clang | head -1)
fi
if [ -z "${NDK:-}" ] && [ "$(uname -s)" = Darwin ]; then REAL=__real_; fi
# The part with the sine's return: on the European disc not the one it begins in, and one of its callers lies there
SINE_END=$(printf %08X $(((0x$SINE + 0xd4) & ~0x1ff))) REST=${REAL}func_$SINE_PART
if [ "$SINE_END" != "$SINE_PART" ]; then
  REST=func_$SINE_END
fi
# How the module's functions are called (DOLRECOMP_LLVM_CALLS when they were made; standalone/module/parts.h)
CALLS=() CALLS_O=()
if grep -q '^// calls: preserve-none' "$(sed -n 's/^GENERATED_DIR:[A-Z]*=//p' "$B/CMakeCache.txt")/generated.c"; then CALLS=(-DSKIES_PRESERVE_NONE); fi
PARTS=(-DORIGINAL_MATRIX=${REAL}func_${PART}_budget -DORIGINAL_VECTOR=${REAL}func_${VECTOR_PART}_budget
  -DORIGINAL_SINE=${REAL}func_${SINE_PART}_budget -DORIGINAL_COSINE=${REAL}func_${COSINE_PART}_budget
  -DORIGINAL_REST=${REST}_budget -DORIGINAL_COPY=func_80005500_budget)
parts() {  # parts COMPILER [FLAGS...]: the C++ compiler; the module's functions, and those that stand in for one
  "$@" -std=c++20 -O2 -fPIC ${CALLS[@]+"${CALLS[@]}"} "${PARTS[@]}" -Ilib/ModernGekko/include -c tools/sa-parts-test.cpp -o "$T/original.o"
  [ -n "${CALLS[*]-}" ] || return 0
  "$@" -x assembler-with-cpp -DSKIES_COPY -c standalone/module/calls.S -o "$T/calls.o"; CALLS_O+=("$T/calls.o")
  local names=(__real_func_80005500_budget) name
  [ -n "$REAL" ] || for name in $SINE_PART $COSINE_PART $PLAIN_PART $WORD_PART $WEIGHTS_PART; do names+=("__real_func_${name}_budget"); done
  for name in "${names[@]}"; do
    "$@" -x assembler-with-cpp -DSTANDIN=$name -c tools/sa-parts-test.S -o "$T/$name.o"; CALLS_O+=("$T/$name.o")
  done
}
if [ -n "${NDK:-}" ]; then
  parts "$CLANG++" --target=aarch64-linux-android24
  FLAGS=(--target=aarch64-linux-android24 -std=c++20 -O2 -ffp-contract=off "${ROUTINES[@]}" ${CALLS[@]+"${CALLS[@]}"} -Ilib/ModernGekko/include)
  "$CLANG++" "${FLAGS[@]}" -c tools/sa-affine-test.cpp -o "$T/unit.o"
  "$CLANG++" "${FLAGS[@]}" -c tools/sa-copy-test.cpp -o "$T/copy.o"
  "$CLANG++" "${FLAGS[@]}" -c tools/sa-sine-test.cpp -o "$T/sine.o"
  "$CLANG++" "${FLAGS[@]}" -c tools/sa-vertices-test.cpp -o "$T/vertices.o"
  (cd "$B" && "$CLANG++" --target=aarch64-linux-android24 -flto=thin -static-libstdc++ "$T/unit.o" "$T/copy.o" "$T/sine.o" "$T/vertices.o" "$T/original.o" ${CALLS_O[@]+"${CALLS_O[@]}"} \
    "@$T/objects.rsp" -ldl -lm -o "$T/test")
  read -ra ADB <<< "${ADB:-adb}"
  "${ADB[@]}" push "$T/test" /data/local/tmp/sa-affine-test > /dev/null
  status=0
  "${ADB[@]}" shell "chmod 755 /data/local/tmp/sa-affine-test && /data/local/tmp/sa-affine-test" || status=$?
  "${ADB[@]}" shell rm /data/local/tmp/sa-affine-test
  exit $status
fi
parts "${CXX:-c++}"
SAN=("${ROUTINES[@]}" ${CALLS[@]+"${CALLS[@]}"} -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer)
"${CXX:-c++}" -std=c++20 -O1 -g "${SAN[@]}" -Ilib/ModernGekko/include -c tools/sa-affine-test.cpp -o "$T/unit.o" &
"${CXX:-c++}" -std=c++20 -O1 -g "${SAN[@]}" -Ilib/ModernGekko/include -c tools/sa-copy-test.cpp -o "$T/copy.o"
wait $!
"${CXX:-c++}" -std=c++20 -O1 -g "${SAN[@]}" -Ilib/ModernGekko/include -c tools/sa-sine-test.cpp -o "$T/sine.o"
"${CXX:-c++}" -std=c++20 -O1 -g "${SAN[@]}" -ffp-contract=off -Ilib/ModernGekko/include -c tools/sa-vertices-test.cpp -o "$T/vertices.o"
NO_PIE=(-no-pie); [ "$(uname -s)" != Darwin ] || NO_PIE=()
(cd "$B" && "${CXX:-c++}" "${SAN[@]}" ${NO_PIE[@]+"${NO_PIE[@]}"} "$T/unit.o" "$T/copy.o" "$T/sine.o" "$T/vertices.o" "$T/original.o" ${CALLS_O[@]+"${CALLS_O[@]}"} "@$T/objects.rsp" -ldl -lm -o "$T/test")
"$T/test"
# Again as on a processor without FMA: the steps of the recompiled routines and the way the faster ones take
if [ "$(uname -m)" = x86_64 ]; then MODERNGEKKO_NO_FMA3=1 "$T/test"; fi
