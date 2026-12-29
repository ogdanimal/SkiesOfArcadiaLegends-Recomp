#!/usr/bin/env bash
# A speed profile that doesn't fit must stop the generator (patches/dolrecomp-profile-guard.patch): a made-up program, a
# profile made from it, then one with a wrong hash and one without a function. Also a second time, when all else comes
# from the generator's cache. Nothing of the game. Linux, LLVM 20.
#   tools/sa-profile-guard-test.sh [DOLRECOMP]     (default lib/ModernGekko/build/dolrecomp)
set -euo pipefail
cd "$(dirname "$0")/.."
GENERATOR=$(realpath "${1:-lib/ModernGekko/build/dolrecomp}") LLVM=${LLVM:-/usr/lib/llvm-20/bin} D=$PWD/lib/ModernGekko/vendor/dolphin
mkdir -p build
T=$(mktemp -d "$PWD/build/profile-guard-test-XXXXXX")
trap 'rm -rf "${T:?}"' EXIT
unset DOLRECOMP_LOST_PROFILES DOLRECOMP_LLVM_RESUME
export DOLRECOMP_LLVM_CACHE=$T/cache DOLRECOMP_LLVM_TARGET=x86_64-pc-linux-gnu
bad() { echo "BAD: $*"; tail -n 8 "$T/log" 2>/dev/null || true; exit 1; }
gen() {  # gen OUT [args...]; the log in $T/log
  local out=$1; shift; rm -rf "${T:?}/$out"
  "$GENERATOR" -j"${JOBS:-4}" --backend=llvm --state-in-memory "$@" --cpu gekko --gamecube "$T/t.dol" "$T/$out" > "$T/log" 2>&1
}
says() { grep -qx "// speed profile: $1" "$T/$2/generated/generated.c" || bad "generated.c doesn't say: $1"; }
lost() { [ "$(grep -c "^$1: lost its speed profile: " "$T/log" || true)" = "$2" ] || bad "not $2 functions named ($1)"; }

python3 -I tools/sa-float-test-make.py "$T/t.dol" "$T/table.c" 40
gen plain || bad "without a profile"; says none plain
gen train --profile-generate "$T/raw" || bad "with counters"; says "being made" train
# Nothing has to run: loaded and left again, it writes every function's hash, with zeros
echo '#include <dlfcn.h>
int main(int c, char **v) { return c < 2 || !dlopen(v[1], RTLD_LAZY); }' > "$T/main.c"
"$LLVM/clang" -o "$T/main" "$T/main.c" -ldl
"$LLVM/clang" -fprofile-generate -shared -Wl,-Bsymbolic -fPIC -O1 -ffp-contract=off -w -I"$D/GXRuntime/include" -I"$D/GXRuntime/src/core" \
  -o "$T/train.so" "$T"/train/generated/chunks/*.o "$T/table.c" "$D"/GXRuntime/src/core/cpu*.c "$D/module-template/host_fma.c" -lm
LLVM_PROFILE_FILE=$T/t.profraw "$T/main" "$T/train.so"
"$LLVM/llvm-profdata" merge -o "$T/good.profdata" "$T/t.profraw"
"$LLVM/llvm-profdata" merge -text -o "$T/good.txt" "$T/t.profraw"
python3 -I - "$T" <<'P'
import re, sys
d = sys.argv[1]; t = open(d + '/good.txt').read()
f = re.findall(r'(?m)^(func_[0-9A-F]{8}_budget)\n# Func Hash:\n(\d+)$', t); assert len(f) > 30, len(f)
name, number = f[7]; old = f'{name}\n# Func Hash:\n{number}\n'; assert t.count(old) == 1
open(d + '/wrong.txt', 'w').write(t.replace(old, f'{name}\n# Func Hash:\n{int(number) + 1}\n'))
parts = re.split(r'(?m)^(?=\S+\n# Func Hash:$)', t); open(d + '/less.txt', 'w').write(''.join(p for p in parts if not p.startswith(f[9][0] + '\n')))
open(d + '/names', 'w').write(f'{name}\n{f[9][0]}\n')
P
for k in wrong less; do "$LLVM/llvm-profdata" merge -o "$T/$k.profdata" "$T/$k.txt"; done
{ read -r WRONG; read -r GONE; } < "$T/names"

gen good --profile-use "$T/good.profdata" || bad "a profile that fits was refused"; says "every function" good; lost error 0
for again in first second; do
  gen wrong --profile-use "$T/wrong.profdata" && bad "a wrong hash passed ($again time)"
  lost error 1; grep -q "^error: lost its speed profile: $WRONG: " "$T/log" || bad "$WRONG isn't named"
done
grep -q "Reusing cached" "$T/log" || bad "the cache wasn't used the second time: this test proves less than it says"
gen less --profile-use "$T/less.profdata" && bad "a function that isn't in the profile passed"
lost error 1; grep -q "^error: lost its speed profile: $GONE: not in the profile" "$T/log" || bad "$GONE isn't named"
DOLRECOMP_LOST_PROFILES=allow gen allowed --profile-use "$T/wrong.profdata" || bad "the switch doesn't let it pass"
lost warning 1; says "1 functions without" allowed
gen wrong --profile-use "$T/wrong.profdata" && bad "after a build that was allowed, the cache hides it"
lost error 1
echo "GOOD: a profile that fits passes; a wrong hash and a missing function stop it, also from the cache"
