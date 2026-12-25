#!/usr/bin/env bash
# Link the Linux module (gGEAE8P_recomp.so; GAME_ID=GEAP8P for the European one) from an existing DolRecomp LLVM output with the module
# template, configured as moderngekko-port configures it (system C compiler, -O2, no LTO). For outputs
# the port doesn't build itself: CI's codegen (tools/ci-codegen.sh), where the module tables come
# prebuilt so no DOL is needed here.
#   tools/module-linux.sh GENERATED_DIR BUILD_DIR    (MODULE_TABLES_INC=... to use prebuilt tables)
set -euo pipefail
cd "$(dirname "$0")/.."
GEN=$(realpath "${1:?usage: tools/module-linux.sh GENERATED_DIR BUILD_DIR}")
OUT=$(realpath -m "${2:?usage: tools/module-linux.sh GENERATED_DIR BUILD_DIR}")
D=$PWD/lib/ModernGekko/vendor/dolphin
TABLES=()
[ -n "${MODULE_TABLES_INC:-}" ] && TABLES=("-DMODULE_TABLES_INC=$(realpath "$MODULE_TABLES_INC")")
# The module's matrix routine and memcpy have a faster path beside them (standalone/module/affine.cpp, copy.cpp), the first on
# unless SKIES_AFFINE=0, the other with SKIES_COPY=1. The link needs the routines' symbols, so a changed code generator fails here,
# not in the game. The matrix routine's address, the part of the generated code it begins in, and its constants differ
# per disc; memcpy is at the same place on all three.
if [ "$(uname -m)" = x86_64 ]; then
  case ${GAME_ID:-GEAE8P} in
    GEAE8P) ENTRY=80238B60 PART=80238A00 CONSTANT=80346898 ;;
    GEAP8P) ENTRY=8023BFE4 PART=8023BE00 CONSTANT=80349FA8 ;;
    GEAJ8P) ENTRY=802386E4 PART=80238600 CONSTANT=80346318 ;;
    *) echo "no matrix routine known for $GAME_ID" >&2; exit 1 ;;
  esac
  mkdir -p "$OUT/affine"
  for part in affine copy; do
    "${CXX:-c++}" -std=c++20 -O3 -Wall -Wextra -Werror -fPIC -fvisibility=hidden -fno-exceptions -fno-rtti \
      -fno-threadsafe-statics -ffp-contract=off -DSKIES_AFFINE_ENTRY=0x${ENTRY}u -DSKIES_AFFINE_CONSTANT=0x${CONSTANT}u \
      -I"$PWD/lib/ModernGekko/include" -c standalone/module/$part.cpp -o "$OUT/affine/$part.o"
  done
  "${CC:-cc}" -DSKIES_AFFINE_PART=func_${PART}_budget -c standalone/module/affine.S -o "$OUT/affine/entry.o"
  TABLES+=("-DCMAKE_SHARED_LINKER_FLAGS=-Wl,--wrap=func_${PART}_budget -Wl,--wrap=func_80005500_budget -Wl,--wrap=func_80005500 -Wl,-z,defs $OUT/affine/entry.o $OUT/affine/affine.o $OUT/affine/copy.o")
fi
# thousands of chunk objects: the link line doesn't fit in ARG_MAX without a response file
export CMAKE_NINJA_FORCE_RESPONSE_FILE=1
cmake -S "$D/module-template" -B "$OUT" -G Ninja -DCMAKE_BUILD_TYPE=Release -DGAME_ID=${GAME_ID:-GEAE8P} \
  "-DGENERATED_DIR=$GEN" "-DGXRUNTIME_DIR=$D/GXRuntime" \
  "-DCHASSIS_ABI_DIR=$D/Source/Core/Core/PowerPC/StaticRecomp" "${TABLES[@]}"
cmake --build "$OUT"
ls -la "$OUT/g${GAME_ID:-GEAE8P}_recomp.so"
