#!/usr/bin/env bash
# Link the macOS module (gGEAE8P_recomp.dylib; GAME_ID=GEAP8P for the European one) from an existing DolRecomp LLVM output with the module
# template, configured as moderngekko-port configures it (system C compiler, -O2, no LTO). For outputs
# the port doesn't build itself: CI's codegen (tools/ci-codegen.sh), where the module tables come
# prebuilt so no DOL is needed here.
#   tools/module-macos.sh GENERATED_DIR BUILD_DIR    (MODULE_TABLES_INC=... to use prebuilt tables)
set -euo pipefail
cd "$(dirname "$0")/.."
GEN=$(cd "${1:?usage: tools/module-macos.sh GENERATED_DIR BUILD_DIR}" && pwd)
mkdir -p "${2:?usage: tools/module-macos.sh GENERATED_DIR BUILD_DIR}"; OUT=$(cd "$2" && pwd)
D=$PWD/lib/ModernGekko/vendor/dolphin
TABLES=()
[ -n "${MODULE_TABLES_INC:-}" ] &&
  TABLES=("-DMODULE_TABLES_INC=$(cd "$(dirname "$MODULE_TABLES_INC")" && pwd)/$(basename "$MODULE_TABLES_INC")")
# The matrix routines' faster path (standalone/module/affine.cpp; SKIES_AFFINE=0 turns it off), as tools/module-linux.sh links it.
# Apple's linker has no --wrap. So the functions are renamed to __real_NAME in the object that defines them, which keeps its
# own calls, and affine.S has the old names for all the others. In a copy of the folder, links but for the renamed objects: the
# input stays as it is. A changed code generator fails here, not in the game.
. tools/module-routines.sh
SDK=(-arch arm64 -mmacosx-version-min=13.0)
rm -rf "$OUT/affine"; mkdir -p "$OUT/affine"
# How the generated functions call each other (DOLRECOMP_LLVM_CALLS when they were made; standalone/module/parts.h)
CALLS_O=
if grep -q '^// calls: preserve-none' "$GEN/generated.c"; then
  SDK+=(-DSKIES_PRESERVE_NONE) CALLS_O=" $OUT/affine/calls.o"
  "${CC:-cc}" "${SDK[@]}" -c standalone/module/calls.S -o "$OUT/affine/calls.o"
fi
"${CXX:-c++}" "${SDK[@]}" -std=c++20 -O3 -Wall -Wextra -Werror -fPIC -fvisibility=hidden -fno-exceptions -fno-rtti \
  -fno-threadsafe-statics -ffp-contract=off "${ROUTINES[@]}" \
  -I"$PWD/lib/ModernGekko/include" -c standalone/module/affine.cpp -o "$OUT/affine/affine.o"
"${CXX:-c++}" "${SDK[@]}" -std=c++20 -O3 -Wall -Wextra -Werror -fPIC -fvisibility=hidden -fno-exceptions -fno-rtti \
  -fno-threadsafe-statics -ffp-contract=off "${ROUTINES[@]}" \
  -I"$PWD/lib/ModernGekko/include" -c standalone/module/sine.cpp -o "$OUT/affine/sine.o"
"${CXX:-c++}" "${SDK[@]}" -std=c++20 -O3 -Wall -Wextra -Werror -fPIC -fvisibility=hidden -fno-exceptions -fno-rtti \
  -fno-threadsafe-statics -ffp-contract=off "${ROUTINES[@]}" \
  -I"$PWD/lib/ModernGekko/include" -c standalone/module/vertices.cpp -o "$OUT/affine/vertices.o"
for part in $PART $VECTOR_PART; do
  "${CC:-cc}" "${SDK[@]}" -DSKIES_AFFINE_PART=func_${part}_budget -c standalone/module/affine.S -o "$OUT/affine/entry-$part.o"
done
for part in $SINE_PART $COSINE_PART; do
  "${CC:-cc}" "${SDK[@]}" -DSKIES_AFFINE_PART=func_${part}_budget -DSKIES_TRY=SkiesTrySine -c standalone/module/affine.S \
    -o "$OUT/affine/entry-$part.o"
done
for part in $PLAIN_PART $WORD_PART $WEIGHTS_PART; do
  "${CC:-cc}" "${SDK[@]}" -DSKIES_AFFINE_PART=func_${part}_budget -DSKIES_TRY=SkiesTryVertices -c standalone/module/affine.S \
    -o "$OUT/affine/entry-$part.o"
done
python3 -I - "$GEN" "$OUT/affine/generated" "_func_${PART}_budget" "_func_${VECTOR_PART}_budget" \
  "_func_${SINE_PART}_budget" "_func_${COSINE_PART}_budget" \
  "_func_${PLAIN_PART}_budget" "_func_${WORD_PART}_budget" "_func_${WEIGHTS_PART}_budget" <<'P'
import os, struct, sys
source, target, *names = sys.argv[1:]

def rename(path, symbol):
    """The object with `symbol`, which it must define, as ___real_...; None when it only calls it. The new name goes behind the
    string table, the last thing in an object; relocations name symbols by number, so the object's own calls follow."""
    data = bytearray(open(path, "rb").read())
    magic, _, _, kind, count, _, _, _ = struct.unpack_from("<8I", data)
    assert (magic, kind) == (0xFEEDFACF, 1), f"{path}: not a 64-bit Mach-O object"
    at = 32
    for _ in range(count):
        command, size = struct.unpack_from("<2I", data, at)
        if command == 2:  # LC_SYMTAB
            break
        at += size
    else:
        raise SystemExit(f"{path}: no symbol table")
    symbols, number, strings, length = struct.unpack_from("<4I", data, at + 8)
    assert strings + length == len(data), f"{path}: the string table isn't at the end"
    found = []
    for k in range(symbols, symbols + 16 * number, 16):
        name, info = struct.unpack_from("<IB", data, k)
        if data[strings + name:data.index(0, strings + name)] == symbol and info & 0x0E:  # defined
            found.append(k)
    if not found:
        return None
    assert len(found) == 1, f"{path}: {symbol.decode()} defined {len(found)} times"
    struct.pack_into("<I", data, found[0], length)
    new = b"___real" + symbol + b"\0"
    new += b"\0" * (-(length + len(new)) % 8)
    struct.pack_into("<I", data, at + 20, length + len(new))
    return data + new

defined = {}
for folder, _, files in os.walk(source):
    to = os.path.normpath(os.path.join(target, os.path.relpath(folder, source)))
    os.makedirs(to)
    for file in files:
        path = os.path.join(folder, file)
        new = None
        if file.endswith(".o"):
            content = open(path, "rb").read()
            for name in (n.encode() for n in names):
                if name + b"\0" in content and (renamed := rename(path, name)) is not None:
                    assert new is None and name not in defined, f"{file}: a second definition"
                    new, defined[name] = renamed, file
        if new is None:
            os.symlink(path, os.path.join(to, file))
        else:
            open(os.path.join(to, file), "wb").write(new)
missing = [n for n in names if n.encode() not in defined]
assert not missing, f"no object defines {missing}"
print("renamed:", ", ".join(f"{n.decode()} in {f}" for n, f in defined.items()))
P
GEN=$OUT/affine/generated
TABLES+=("-DCMAKE_SHARED_LINKER_FLAGS=$OUT/affine/entry-$PART.o $OUT/affine/entry-$VECTOR_PART.o $OUT/affine/entry-$SINE_PART.o $OUT/affine/entry-$COSINE_PART.o $OUT/affine/affine.o $OUT/affine/sine.o $OUT/affine/entry-$PLAIN_PART.o $OUT/affine/entry-$WORD_PART.o $OUT/affine/entry-$WEIGHTS_PART.o $OUT/affine/vertices.o$CALLS_O")
# thousands of chunk objects: the link line doesn't fit in ARG_MAX without a response file
export CMAKE_NINJA_FORCE_RESPONSE_FILE=1
cmake -S "$D/module-template" -B "$OUT" -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_OSX_ARCHITECTURES=arm64 -DCMAKE_OSX_DEPLOYMENT_TARGET=13.0 -DGAME_ID=${GAME_ID:-GEAE8P} \
  "-DGENERATED_DIR=$GEN" "-DGXRUNTIME_DIR=$D/GXRuntime" \
  "-DCHASSIS_ABI_DIR=$D/Source/Core/Core/PowerPC/StaticRecomp" ${TABLES[@]+"${TABLES[@]}"}
cmake --build "$OUT"
ls -la "$OUT/g${GAME_ID:-GEAE8P}_recomp.dylib"
