// SPDX-License-Identifier: GPL-3.0-or-later
// STANDIN, called as a generated function made with DOLRECOMP_LLVM_CALLS=preserve-none, goes on in the C++ function standin_STANDIN
// (sa-parts-test.h). It may lose any register but the stack's.
#define JOIN(a, b) a##b
#define NAME(a, b) JOIN(a, b)
#if defined(__APPLE__)
	.section	__TEXT,__text,regular,pure_instructions
	.globl	NAME(_, STANDIN)
	.p2align	4
NAME(_, STANDIN):
	mov	x0, x20
	mov	x1, x21
	mov	x2, x22
	b	NAME(_standin_, STANDIN)
	.subsections_via_symbols
#elif defined(__aarch64__)
	.text
	.globl	STANDIN
	.p2align	4
	.type	STANDIN,%function
STANDIN:
	mov	x0, x20
	mov	x1, x21
	mov	x2, x22
	b	NAME(standin_, STANDIN)
	.size	STANDIN, .-STANDIN
	.section	".note.GNU-stack","",%progbits
#else
	.text
	.globl	STANDIN
	.p2align	4
	.type	STANDIN,@function
STANDIN:
	movq	%r12, %rdi
	movq	%r13, %rsi
	movq	%r14, %rdx
	jmp	NAME(standin_, STANDIN)
	.size	STANDIN, .-STANDIN
	.section	".note.GNU-stack","",@progbits
#endif
