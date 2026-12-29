// SPDX-License-Identifier: GPL-3.0-or-later
// Calls from C++ into the generated functions (the parts, func_XXXXXXXX_budget). As a rule they are LLVM fastcc, for these three
// arguments the registers of the C convention: a plain call. Made with DOLRECOMP_LLVM_CALLS=preserve-none they keep no register
// and take the arguments in others; then the link scripts define SKIES_PRESERVE_NONE and the call goes through calls.S.
#pragma once
#include "moderngekko/cpu_state.h"
#include <cstdint>

namespace parts
{
using Part = void (*)(CPUState*, uint64_t*, uint64_t);
}
#if defined(SKIES_PRESERVE_NONE)
extern "C"
#if !defined(_WIN32)
    __attribute__((visibility("hidden")))
#endif
    void SkiesCallPart(CPUState* cpu, uint64_t* chain, uint64_t route, parts::Part part);
#endif
namespace parts
{
inline void Call(Part part, CPUState* cpu, uint64_t* chain, uint64_t route)
{
#if defined(SKIES_PRESERVE_NONE)
  SkiesCallPart(cpu, chain, route, part);
#else
  part(cpu, chain, route);
#endif
}
}  // namespace parts
