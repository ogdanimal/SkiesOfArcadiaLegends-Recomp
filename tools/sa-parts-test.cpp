// SPDX-License-Identifier: GPL-3.0-or-later
// The recompiled routines for the tests of tools/sa-affine-test.sh, which names the parts of the generated code (ORIGINAL_...).
#include "sa-parts-test.h"
#define ORIGINAL(name, part) \
  extern "C" __attribute__((visibility("hidden"))) void part(CPUState*, uint64_t*, uint64_t); \
  extern "C" void name(CPUState* cpu, uint64_t* chain, uint64_t route) { parts::Call(part, cpu, chain, route); }
ORIGINAL(original, ORIGINAL_MATRIX)
ORIGINAL(original_vector, ORIGINAL_VECTOR)
ORIGINAL(original_sine, ORIGINAL_SINE)
ORIGINAL(original_cosine, ORIGINAL_COSINE)
ORIGINAL(original_rest, ORIGINAL_REST)
ORIGINAL(original_copy, ORIGINAL_COPY)
