#!/usr/bin/env bash
# The generator's shorter float code (patches/dolrecomp-usual-floats.patch) against its longer one
# (DOLRECOMP_LLVM_FLOAT=reference): random float sequences and values, the whole CPU state compared after each.
#   tools/sa-float-test.sh [DOLRECOMP] [ROUNDS]     (default lib/ModernGekko/build/dolrecomp, 4000)
# DOLRECOMP_LLVM_CPU=x86-64-v3 for that target. On Android: NDK=...; runs on the device adb finds (ADB="adb -s SERIAL"), in
# /data/local/tmp, and takes its files away again. On a Mac without NDK: the Mac itself.
set -euo pipefail
cd "$(dirname "$0")/.."
GENERATOR=$(realpath "${1:-lib/ModernGekko/build/dolrecomp}") ROUNDS=${2:-4000} N=600
D=$PWD/lib/ModernGekko/vendor/dolphin
mkdir -p build
T=$(mktemp -d "$PWD/build/float-test-XXXXXX")
trap 'rm -rf "$T"' EXIT
CC=${CC:-cc} CXX=${CXX:-c++} FLAGS=() SHARED=(-shared -Wl,-Bsymbolic) TRIPLE=x86_64-pc-linux-gnu
if [ -n "${NDK:-}" ]; then
  BIN=$(dirname "$(ls "$NDK"/toolchains/llvm/prebuilt/*/bin/clang | head -1)")
  CC=$BIN/clang CXX=$BIN/clang++ FLAGS=(--target=aarch64-linux-android24) TRIPLE=aarch64-unknown-linux-android24
  export DOLRECOMP_LLVM_CPU=${DOLRECOMP_LLVM_CPU:-cortex-a77}
elif [ "$(uname)" = Darwin ]; then
  TRIPLE=$(uname -m)-apple-macosx13.0 SHARED=(-dynamiclib)
elif [ "$(uname -m)" = aarch64 ]; then
  TRIPLE=aarch64-unknown-linux-gnu
fi
python3 -I tools/sa-float-test-make.py "$T/t.dol" "$T/table.c" $N
for mode in reference usual; do
  DOLRECOMP_LLVM_FLOAT=$mode DOLRECOMP_LLVM_CACHE=$T/cache-$mode DOLRECOMP_LLVM_TARGET=${DOLRECOMP_LLVM_TARGET:-$TRIPLE} \
    "$GENERATOR" -j"${JOBS:-4}" --backend=llvm --state-in-memory --cpu gekko --gamecube "$T/t.dol" "$T/$mode" > "$T/$mode.log" 2>&1 ||
    { tail -n 20 "$T/$mode.log"; exit 1; }
  "$CC" "${FLAGS[@]+"${FLAGS[@]}"}" "${SHARED[@]}" -fPIC -O2 -ffp-contract=off -w -I"$D/GXRuntime/include" -I"$D/GXRuntime/src/core" \
    -o "$T/$mode.so" "$T/$mode"/generated/chunks/*.o "$T/table.c" "$D"/GXRuntime/src/core/cpu*.c "$D/module-template/host_fma.c" -lm
done
if cmp -s "$T/reference.so" "$T/usual.so"; then echo "both programs are the same: this generator has no DOLRECOMP_LLVM_FLOAT"; exit 1; fi
LIBS=(-ldl) && [ "$TRIPLE" = "${TRIPLE#aarch64-unknown-linux-android}" ] || LIBS=(-ldl -static-libstdc++)
"$CXX" "${FLAGS[@]+"${FLAGS[@]}"}" -std=c++17 -O2 -I"$D/GXRuntime/include" -o "$T/test" tools/sa-float-test.cpp "${LIBS[@]}"
if [ -n "${NDK:-}" ]; then
  read -ra ADB <<< "${ADB:-adb}"
  R=/data/local/tmp/sa-float-test
  "${ADB[@]}" shell mkdir -p $R
  "${ADB[@]}" push "$T/test" "$T/reference.so" "$T/usual.so" $R > /dev/null
  status=0
  "${ADB[@]}" shell "chmod 755 $R/test && $R/test $R/reference.so $R/usual.so $N $ROUNDS" || status=$?
  "${ADB[@]}" shell "rm $R/test $R/reference.so $R/usual.so && rmdir $R"
  exit $status
fi
"$T/test" "$T/reference.so" "$T/usual.so" $N "$ROUNDS"
