// SPDX-License-Identifier: GPL-3.0-or-later
// The matrix routine of the USA game (0x80238a00) goes through SkiesTryAffine (affine-us.cpp) first; what that
// declines runs in the recompiled function. Linked with -Wl,--wrap=func_80238A00_budget (tools/module-linux.sh).
// The generated functions are LLVM fastcc (cpu, chain, route), on x86-64 the registers of the C convention, and end
// in tail calls, so the fallback is a jump. (clang -O2 made this from LLVM IR; assembly, so gcc alone builds it.)
	.text
	.hidden	__wrap_func_80238A00_budget
	.globl	__wrap_func_80238A00_budget
	.p2align	4
	.type	__wrap_func_80238A00_budget,@function
__wrap_func_80238A00_budget:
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
	jmp	__real_func_80238A00_budget
.Lfunc_end0:
	.size	__wrap_func_80238A00_budget, .Lfunc_end0-__wrap_func_80238A00_budget
	.cfi_endproc
	.hidden	__real_func_80238A00_budget
	.section	".note.GNU-stack","",@progbits
