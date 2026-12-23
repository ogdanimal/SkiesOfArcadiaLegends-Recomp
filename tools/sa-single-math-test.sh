#!/usr/bin/env bash
# ppc_fma / fadds / fsubs / fmuls (and fctiw) against the versions before recompcore-gxruntime-single-fast-path.patch:
# the whole CPU state after random operands (NaN, infinite, denormal, the edges of single), in every rounding and
# IEEE mode. Fails on any difference.   tools/sa-single-math-test.sh [CASES per seed] [SEEDS]
set -euo pipefail
cd "$(dirname "$0")/.."
GX=$PWD/lib/ModernGekko/vendor/dolphin/GXRuntime T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
mkdir -p "$T/GXRuntime/src/core"; cp "$GX/src/core/cpu_interpreter_float.c" "$T/GXRuntime/src/core/"
(cd "$T" && patch -s -R -p1 < "$OLDPWD/patches/recompcore-gxruntime-single-fast-path.patch")
grep -oE '^(void|bool|f64|f32|u32|FPRes|unsigned) [a-z0-9_]+\(' "$T/GXRuntime/src/core/cpu_interpreter_float.c" |
  sed -E 's/.* ([a-z0-9_]+)\(/#define \1 o_\1/' | sort -u > "$T/names.h"
CFG=(-O2 -ffp-contract=off "-I$GX/include" "-I$GX/src/core")
"${CC:-cc}" "${CFG[@]}" -include "$T/names.h" -c "$T/GXRuntime/src/core/cpu_interpreter_float.c" -o "$T/old.o"
"${CC:-cc}" "${CFG[@]}" tools/sa-single-math-test.c "$T/old.o" "$GX"/src/core/{cpu,cpu_exception,cpu_interpreter,cpu_interpreter_table,cpu_interpreter_integer,cpu_interpreter_float}.c -lm -o "$T/test"
for s in $(seq "${2:-4}"); do "$T/test" "$s" "${1:-5000000}" & P+=($!); done
for p in "${P[@]}"; do wait "$p"; done
