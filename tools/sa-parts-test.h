// SPDX-License-Identifier: GPL-3.0-or-later
// Parts of tools/sa-affine-test.sh. The recompiled routines, called from C++ (sa-parts-test.cpp), and the names for functions of a
// test that stand in for one: made with DOLRECOMP_LLVM_CALLS=preserve-none the module's code calls them another way than C++
// (standalone/module/parts.h), so the C++ function gets a name of its own and sa-parts-test.S the entry.
#pragma once
#include "../standalone/module/parts.h"
#define STANDIN_NAME(name) standin_##name
#if defined(SKIES_PRESERVE_NONE)
#define STANDIN(name) STANDIN_NAME(name)
#else
#define STANDIN(name) name
#endif
