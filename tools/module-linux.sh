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
# The module's matrix routines, sine and memcpy have a faster path beside them (standalone/module/affine.cpp, sine.cpp, copy.cpp), and so has a
# vertex routine's start (vertices.cpp); all but memcpy on unless SKIES_AFFINE=0, SKIES_SINE=0, SKIES_VERTEX_LOOP=0, the other with SKIES_COPY=1. The link needs the routines' symbols, so a changed code generator fails here,
# not in the game. The matrix routines' addresses differ per disc (tools/module-routines.sh); memcpy is at the same place on all three.
if [ "$(uname -m)" = x86_64 ]; then
  . tools/module-routines.sh
  mkdir -p "$OUT/affine"
  # How the generated functions call each other (DOLRECOMP_LLVM_CALLS when they were made; standalone/module/parts.h)
  CALLS=() CALLS_O=
  if grep -q '^// calls: preserve-none' "$GEN/generated.c"; then
    CALLS=(-DSKIES_PRESERVE_NONE) CALLS_O=" $OUT/affine/calls.o"
    "${CC:-cc}" -DSKIES_COPY -c standalone/module/calls.S -o "$OUT/affine/calls.o"
  fi
  for part in affine sine copy vertices; do
    "${CXX:-c++}" -std=c++20 -O3 -Wall -Wextra -Werror -fPIC -fvisibility=hidden -fno-exceptions -fno-rtti \
      -fno-threadsafe-statics -ffp-contract=off "${ROUTINES[@]}" "${CALLS[@]}" \
      -I"$PWD/lib/ModernGekko/include" -c standalone/module/$part.cpp -o "$OUT/affine/$part.o"
  done
  for part in $PART $VECTOR_PART; do
    "${CC:-cc}" "${CALLS[@]}" -DSKIES_AFFINE_PART=func_${part}_budget -c standalone/module/affine.S -o "$OUT/affine/entry-$part.o"
  done
  for part in $SINE_PART $COSINE_PART; do
    "${CC:-cc}" "${CALLS[@]}" -DSKIES_AFFINE_PART=func_${part}_budget -DSKIES_TRY=SkiesTrySine -c standalone/module/affine.S -o "$OUT/affine/entry-$part.o"
  done
  VERTICES=
  for part in $PLAIN_PART $WORD_PART $WEIGHTS_PART; do
    "${CC:-cc}" "${CALLS[@]}" -DSKIES_AFFINE_PART=func_${part}_budget -DSKIES_TRY=SkiesTryVertices -c standalone/module/affine.S -o "$OUT/affine/entry-$part.o"
    VERTICES+=" -Wl,--wrap=func_${part}_budget $OUT/affine/entry-$part.o"
  done
  TABLES+=("-DCMAKE_SHARED_LINKER_FLAGS=-Wl,--wrap=func_${PART}_budget -Wl,--wrap=func_${VECTOR_PART}_budget -Wl,--wrap=func_${SINE_PART}_budget -Wl,--wrap=func_${COSINE_PART}_budget -Wl,--wrap=func_80005500_budget -Wl,--wrap=func_80005500 -Wl,-z,defs $OUT/affine/entry-$PART.o $OUT/affine/entry-$VECTOR_PART.o $OUT/affine/entry-$SINE_PART.o $OUT/affine/entry-$COSINE_PART.o $OUT/affine/affine.o $OUT/affine/sine.o $OUT/affine/copy.o$VERTICES $OUT/affine/vertices.o$CALLS_O")
fi
# thousands of chunk objects: the link line doesn't fit in ARG_MAX without a response file
export CMAKE_NINJA_FORCE_RESPONSE_FILE=1
cmake -S "$D/module-template" -B "$OUT" -G Ninja -DCMAKE_BUILD_TYPE=Release -DGAME_ID=${GAME_ID:-GEAE8P} \
  "-DGENERATED_DIR=$GEN" "-DGXRUNTIME_DIR=$D/GXRuntime" \
  "-DCHASSIS_ABI_DIR=$D/Source/Core/Core/PowerPC/StaticRecomp" "${TABLES[@]}"
cmake --build "$OUT"
ls -la "$OUT/g${GAME_ID:-GEAE8P}_recomp.so"
