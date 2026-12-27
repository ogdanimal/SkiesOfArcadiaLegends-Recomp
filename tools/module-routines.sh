# SPDX-License-Identifier: GPL-3.0-or-later
# The routines of the game that have a faster path beside them (standalone/module/affine.cpp, sine.cpp), for GAME_ID: their addresses,
# the parts of the generated code they begin in, and the constants of the matrix product. Differ per disc. Sourced by
# tools/module-linux.sh, tools/module-macos.sh, tools/android-ws-build.sh and tools/sa-affine-test.sh; tools/module-win.bat reads
# the lines by the place of each word.
case ${GAME_ID:-GEAE8P} in
  GEAE8P) ENTRY=80238B60 PART=80238A00 CONSTANT=80346898 MATRIX_COPY=80238B2C VECTOR=802390B4 VECTOR_PART=80239000 SINE=80262840 SINE_PART=80262800 COSINE=802622D8 COSINE_PART=80262200 ;;
  GEAP8P) ENTRY=8023BFE4 PART=8023BE00 CONSTANT=80349FA8 MATRIX_COPY=8023BFB0 VECTOR=8023C538 VECTOR_PART=8023C400 SINE=80264F80 SINE_PART=80264E00 COSINE=80264A18 COSINE_PART=80264A00 ;;
  GEAJ8P) ENTRY=802386E4 PART=80238600 CONSTANT=80346318 MATRIX_COPY=802386B0 VECTOR=80238C38 VECTOR_PART=80238C00 SINE=802622F0 SINE_PART=80262200 COSINE=80261D88 COSINE_PART=80261C00 ;;
  *) echo "no matrix routine known for $GAME_ID" >&2; exit 1 ;;
esac
ROUTINES=(-DSKIES_AFFINE_ENTRY=0x${ENTRY}u -DSKIES_AFFINE_CONSTANT=0x${CONSTANT}u -DSKIES_VECTOR_ENTRY=0x${VECTOR}u
  -DSKIES_MATRIX_COPY_ENTRY=0x${MATRIX_COPY}u -DSKIES_SINE_ENTRY=0x${SINE}u -DSKIES_COSINE_ENTRY=0x${COSINE}u
  -DSKIES_SINE_PART=func_${SINE_PART}_budget -DSKIES_COSINE_PART=func_${COSINE_PART}_budget)
