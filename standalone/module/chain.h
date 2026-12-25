// SPDX-License-Identifier: GPL-3.0-or-later
// The generated functions' second argument, 64-bit words (DolRecomp's FunctionEmitter::chainType): room for the way out
// of a native call chain (5 words on x86-64, 64 elsewhere), then the counters of the time slice. The loops of the
// generated code go on at their top while the first two are within the limits.
#pragma once

#include <cstdint>

namespace chain
{
#if defined(__x86_64__)
constexpr int CYCLES = 5;
#else
constexpr int CYCLES = 64;
#endif
constexpr int BACK = CYCLES + 1;     // times at the top of a loop
constexpr int PENDING = CYCLES + 2;  // cycles not yet taken off the downcount
constexpr int WORDS = CYCLES + 3;
constexpr uint64_t MOST_CYCLES = 255, MOST_BACK = 2047;
}  // namespace chain
