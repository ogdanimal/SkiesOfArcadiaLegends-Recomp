// SPDX-License-Identifier: GPL-3.0-or-later
// The game's matrix routine goes through SkiesTryAffine (affine.cpp) first; what that declines runs in the recompiled
// function, SKIES_AFFINE_PART (func_80238A00_budget on the USA disc). Linked with -Wl,--wrap of it (tools/module-linux.sh).
// The generated functions are LLVM fastcc (cpu, chain, route), on x86-64 the registers of the C convention, and end
// in tail calls, so the fallback is a jump. (clang -O2 made this from LLVM IR; assembly, so gcc alone builds it.)
#define JOIN(a, b) a##b
#define NAME(a, b) JOIN(a, b)
#define WRAP NAME(__wrap_, SKIES_AFFINE_PART)
#define REAL NAME(__real_, SKIES_AFFINE_PART)
	.text
	.hidden	WRAP
	.globl	WRAP
	.p2align	4
	.type	WRAP,@function
WRAP:
	.cfi_startproc
	pushq	%r15
	.cfi_def_cfa_offset 16
	pushq	%r14
	.cfi_def_cfa_offset 24
	pushq	%rbx
	.cfi_def_cfa_offset 32
	.cfi_offset %rbx, -32
	.cfi_offset %r14, -24
	.cfi_offset %r15, -16
	movq	%rdx, %rbx
	movq	%rsi, %r14
	movq	%rdi, %r15
	callq	SkiesTryAffine@PLT
	testl	%eax, %eax
	je	.LBB0_2
	popq	%rbx
	.cfi_def_cfa_offset 24
	popq	%r14
	.cfi_def_cfa_offset 16
	popq	%r15
	.cfi_def_cfa_offset 8
	retq
.LBB0_2:
	.cfi_def_cfa_offset 32
	movq	%r15, %rdi
	movq	%r14, %rsi
	movq	%rbx, %rdx
	popq	%rbx
	.cfi_def_cfa_offset 24
	popq	%r14
	.cfi_def_cfa_offset 16
	popq	%r15
	.cfi_def_cfa_offset 8
	jmp	REAL
.Lfunc_end0:
	.size	WRAP, .Lfunc_end0-WRAP
	.cfi_endproc
	.hidden	REAL
	.section	".note.GNU-stack","",@progbits
