// SPDX-License-Identifier: GPL-3.0-or-later
// For generated functions made with DOLRECOMP_LLVM_CALLS=preserve-none (parts.h). Their arguments (cpu, chain, route) are in r12, r13,
// r14 on x86-64 and x20, x21, x22 on ARM64 (LLVM 20 and 21), and they keep no register but the stack's (and x29).
// SkiesCallPart(cpu, chain, route, part): calls one from C++ and keeps what the C convention keeps.
// With SKIES_COPY (Linux x86-64): the memcpy's part goes through SkiesCopyRoute (copy.cpp), which gives the route to go on with.
#if defined(__APPLE__) || defined(__aarch64__)
#if defined(__APPLE__)
	.section	__TEXT,__text,regular,pure_instructions
	.private_extern	_SkiesCallPart
	.globl	_SkiesCallPart
	.p2align	4
_SkiesCallPart:
#else
	.text
	.hidden	SkiesCallPart
	.globl	SkiesCallPart
	.p2align	4
	.type	SkiesCallPart,%function
SkiesCallPart:
#endif
	.cfi_startproc
	stp	x29, x30, [sp, #-160]!
	.cfi_def_cfa_offset 160
	.cfi_offset w30, -152
	.cfi_offset w29, -160
	stp	x19, x20, [sp, #16]
	.cfi_offset w20, -136
	.cfi_offset w19, -144
	stp	x21, x22, [sp, #32]
	.cfi_offset w22, -120
	.cfi_offset w21, -128
	stp	x23, x24, [sp, #48]
	.cfi_offset w24, -104
	.cfi_offset w23, -112
	stp	x25, x26, [sp, #64]
	.cfi_offset w26, -88
	.cfi_offset w25, -96
	stp	x27, x28, [sp, #80]
	.cfi_offset w28, -72
	.cfi_offset w27, -80
	stp	d8, d9, [sp, #96]
	.cfi_offset b9, -56
	.cfi_offset b8, -64
	stp	d10, d11, [sp, #112]
	.cfi_offset b11, -40
	.cfi_offset b10, -48
	stp	d12, d13, [sp, #128]
	.cfi_offset b13, -24
	.cfi_offset b12, -32
	stp	d14, d15, [sp, #144]
	.cfi_offset b15, -8
	.cfi_offset b14, -16
	mov	x29, sp
	mov	x20, x0
	mov	x21, x1
	mov	x22, x2
	blr	x3
	ldp	d14, d15, [sp, #144]
	ldp	d12, d13, [sp, #128]
	ldp	d10, d11, [sp, #112]
	ldp	d8, d9, [sp, #96]
	ldp	x27, x28, [sp, #80]
	ldp	x25, x26, [sp, #64]
	ldp	x23, x24, [sp, #48]
	ldp	x21, x22, [sp, #32]
	ldp	x19, x20, [sp, #16]
	ldp	x29, x30, [sp], #160
	ret
	.cfi_endproc
#if defined(__APPLE__)
	.subsections_via_symbols
#else
	.size	SkiesCallPart, .-SkiesCallPart
	.section	".note.GNU-stack","",%progbits
#endif
#elif defined(_WIN32)
	.text
	.globl	SkiesCallPart
	.p2align	4
	.def	SkiesCallPart
	.scl	2
	.type	32
	.endef
	.seh_proc	SkiesCallPart
SkiesCallPart:
	pushq	%rbx
	.seh_pushreg	%rbx
	pushq	%rbp
	.seh_pushreg	%rbp
	pushq	%rdi
	.seh_pushreg	%rdi
	pushq	%rsi
	.seh_pushreg	%rsi
	pushq	%r12
	.seh_pushreg	%r12
	pushq	%r13
	.seh_pushreg	%r13
	pushq	%r14
	.seh_pushreg	%r14
	pushq	%r15
	.seh_pushreg	%r15
	subq	$200, %rsp
	.seh_stackalloc	200
	movaps	%xmm6, 32(%rsp)
	.seh_savexmm	%xmm6, 32
	movaps	%xmm7, 48(%rsp)
	.seh_savexmm	%xmm7, 48
	movaps	%xmm8, 64(%rsp)
	.seh_savexmm	%xmm8, 64
	movaps	%xmm9, 80(%rsp)
	.seh_savexmm	%xmm9, 80
	movaps	%xmm10, 96(%rsp)
	.seh_savexmm	%xmm10, 96
	movaps	%xmm11, 112(%rsp)
	.seh_savexmm	%xmm11, 112
	movaps	%xmm12, 128(%rsp)
	.seh_savexmm	%xmm12, 128
	movaps	%xmm13, 144(%rsp)
	.seh_savexmm	%xmm13, 144
	movaps	%xmm14, 160(%rsp)
	.seh_savexmm	%xmm14, 160
	movaps	%xmm15, 176(%rsp)
	.seh_savexmm	%xmm15, 176
	.seh_endprologue
	movq	%rcx, %r12
	movq	%rdx, %r13
	movq	%r8, %r14
	callq	*%r9
	movaps	32(%rsp), %xmm6
	movaps	48(%rsp), %xmm7
	movaps	64(%rsp), %xmm8
	movaps	80(%rsp), %xmm9
	movaps	96(%rsp), %xmm10
	movaps	112(%rsp), %xmm11
	movaps	128(%rsp), %xmm12
	movaps	144(%rsp), %xmm13
	movaps	160(%rsp), %xmm14
	movaps	176(%rsp), %xmm15
	addq	$200, %rsp
	popq	%r15
	popq	%r14
	popq	%r13
	popq	%r12
	popq	%rsi
	popq	%rdi
	popq	%rbp
	popq	%rbx
	retq
	.seh_endproc
#else
	.text
	.hidden	SkiesCallPart
	.globl	SkiesCallPart
	.p2align	4
	.type	SkiesCallPart,@function
SkiesCallPart:
	.cfi_startproc
	pushq	%rbp
	.cfi_def_cfa_offset 16
	.cfi_offset %rbp, -16
	pushq	%rbx
	.cfi_def_cfa_offset 24
	.cfi_offset %rbx, -24
	pushq	%r12
	.cfi_def_cfa_offset 32
	.cfi_offset %r12, -32
	pushq	%r13
	.cfi_def_cfa_offset 40
	.cfi_offset %r13, -40
	pushq	%r14
	.cfi_def_cfa_offset 48
	.cfi_offset %r14, -48
	pushq	%r15
	.cfi_def_cfa_offset 56
	.cfi_offset %r15, -56
	subq	$8, %rsp
	.cfi_def_cfa_offset 64
	movq	%rdi, %r12
	movq	%rsi, %r13
	movq	%rdx, %r14
	callq	*%rcx
	addq	$8, %rsp
	.cfi_def_cfa_offset 56
	popq	%r15
	.cfi_def_cfa_offset 48
	popq	%r14
	.cfi_def_cfa_offset 40
	popq	%r13
	.cfi_def_cfa_offset 32
	popq	%r12
	.cfi_def_cfa_offset 24
	popq	%rbx
	.cfi_def_cfa_offset 16
	popq	%rbp
	.cfi_def_cfa_offset 8
	retq
	.cfi_endproc
	.size	SkiesCallPart, .-SkiesCallPart
#if defined(SKIES_COPY)
	.hidden	__wrap_func_80005500_budget
	.globl	__wrap_func_80005500_budget
	.p2align	4
	.type	__wrap_func_80005500_budget,@function
__wrap_func_80005500_budget:
	.cfi_startproc
	subq	$8, %rsp
	.cfi_def_cfa_offset 16
	movq	%r12, %rdi
	movq	%r13, %rsi
	movq	%r14, %rdx
	callq	SkiesCopyRoute
	movq	%rax, %r14
	addq	$8, %rsp
	.cfi_def_cfa_offset 8
	jmp	__real_func_80005500_budget
	.cfi_endproc
	.size	__wrap_func_80005500_budget, .-__wrap_func_80005500_budget
	.hidden	SkiesCopyRoute
	.hidden	__real_func_80005500_budget
#endif
	.section	".note.GNU-stack","",@progbits
#endif
