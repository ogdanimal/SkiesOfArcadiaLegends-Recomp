// SPDX-License-Identifier: GPL-3.0-or-later
// The game's matrix routine goes through SkiesTryAffine (affine.cpp) first; what that declines runs in the recompiled
// function, SKIES_AFFINE_PART (func_80238A00_budget on the USA disc). Linked with -Wl,--wrap of it (tools/module-linux.sh,
// tools/android-ws-build.sh). The linkers of Windows and Apple have no --wrap: there tools/module-win.bat and tools/module-macos.sh
// rename the function to __real_ in the object that holds it, and the entry here takes its name.
// The generated functions are LLVM fastcc (cpu, chain, route), on x86-64 and ARM64 the registers of the C convention, and end
// in tail calls, so the fallback is a jump. (clang -O2 made this from LLVM IR; assembly, so gcc alone builds it.)
// SKIES_PRESERVE_NONE (parts.h): the arguments come in registers that the C function keeps, so nothing needs to be put aside.
// The sine and the cosine come through here too, with SKIES_TRY=SkiesTrySine (sine.cpp).
#define JOIN(a, b) a##b
#define NAME(a, b) JOIN(a, b)
#if !defined(SKIES_TRY)
#define SKIES_TRY SkiesTryAffine
#endif
#if defined(_WIN32)
#define WRAP SKIES_AFFINE_PART
#else
#define WRAP NAME(__wrap_, SKIES_AFFINE_PART)
#endif
#define REAL NAME(__real_, SKIES_AFFINE_PART)
#if defined(__APPLE__)
// The names as --wrap leaves them: this is the function for the other objects, its own object has it as __real_
#define ENTRY NAME(_, SKIES_AFFINE_PART)
#define OWN NAME(___real_, SKIES_AFFINE_PART)
	.section	__TEXT,__text,regular,pure_instructions
	.private_extern	ENTRY
	.globl	ENTRY
	.p2align	4
ENTRY:
	.cfi_startproc
#if defined(SKIES_PRESERVE_NONE)
	stp	x29, x30, [sp, #-16]!
	.cfi_def_cfa_offset 16
	.cfi_offset w30, -8
	.cfi_offset w29, -16
	mov	x29, sp
	mov	x0, x20
	mov	x1, x21
	mov	x2, x22
	bl	NAME(_, SKIES_TRY)
	mov	w9, w0
	ldp	x29, x30, [sp], #16
#else
	stp	x29, x30, [sp, #-48]!
	.cfi_def_cfa_offset 48
	.cfi_offset w30, -40
	.cfi_offset w29, -48
	stp	x0, x1, [sp, #16]
	str	x2, [sp, #32]
	mov	x29, sp
	bl	NAME(_, SKIES_TRY)
	mov	w9, w0
	ldp	x0, x1, [sp, #16]
	ldr	x2, [sp, #32]
	ldp	x29, x30, [sp], #48
#endif
	.cfi_def_cfa_offset 0
	.cfi_restore w30
	.cfi_restore w29
	cbz	w9, Ldeclined
	ret
Ldeclined:
	b	OWN
	.cfi_endproc
	.subsections_via_symbols
#elif defined(__aarch64__)
	.text
	.hidden	WRAP
	.globl	WRAP
	.p2align	4
	.type	WRAP,%function
WRAP:
	.cfi_startproc
#if defined(SKIES_PRESERVE_NONE)
	stp	x29, x30, [sp, #-16]!
	.cfi_def_cfa_offset 16
	.cfi_offset w30, -8
	.cfi_offset w29, -16
	mov	x29, sp
	mov	x0, x20
	mov	x1, x21
	mov	x2, x22
	bl	SKIES_TRY
	mov	w9, w0
	ldp	x29, x30, [sp], #16
#else
	stp	x29, x30, [sp, #-48]!
	.cfi_def_cfa_offset 48
	.cfi_offset w30, -40
	.cfi_offset w29, -48
	stp	x0, x1, [sp, #16]
	str	x2, [sp, #32]
	mov	x29, sp
	bl	SKIES_TRY
	mov	w9, w0
	ldp	x0, x1, [sp, #16]
	ldr	x2, [sp, #32]
	ldp	x29, x30, [sp], #48
#endif
	.cfi_def_cfa_offset 0
	.cfi_restore w30
	.cfi_restore w29
	cbz	w9, .Ldeclined
	ret
.Ldeclined:
	b	REAL
	.size	WRAP, .-WRAP
	.cfi_endproc
	.hidden	REAL
	.section	".note.GNU-stack","",%progbits
#elif defined(_WIN32)
	.text
	.globl	WRAP
	.p2align	4
	.def	WRAP
	.scl	2
	.type	32
	.endef
	.seh_proc	WRAP
WRAP:
	subq	$56, %rsp
	.seh_stackalloc	56
	.seh_endprologue
#if defined(SKIES_PRESERVE_NONE)
	movq	%r12, %rcx
	movq	%r13, %rdx
	movq	%r14, %r8
	callq	SKIES_TRY
#else
	movq	%rcx, 32(%rsp)
	movq	%rdx, 40(%rsp)
	movq	%r8, 48(%rsp)
	callq	SKIES_TRY
	movq	32(%rsp), %rcx
	movq	40(%rsp), %rdx
	movq	48(%rsp), %r8
#endif
	testl	%eax, %eax
	je	.Ldeclined
	addq	$56, %rsp
	retq
.Ldeclined:
	addq	$56, %rsp
	jmp	REAL
	.seh_endproc
#else
	.text
	.hidden	WRAP
	.globl	WRAP
	.p2align	4
	.type	WRAP,@function
WRAP:
	.cfi_startproc
#if defined(SKIES_PRESERVE_NONE)
	subq	$8, %rsp
	.cfi_def_cfa_offset 16
	movq	%r12, %rdi
	movq	%r13, %rsi
	movq	%r14, %rdx
	callq	SKIES_TRY@PLT
	addq	$8, %rsp
	.cfi_def_cfa_offset 8
	testl	%eax, %eax
	je	.LBB0_2
	retq
.LBB0_2:
	jmp	REAL
#else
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
	callq	SKIES_TRY@PLT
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
#endif
.Lfunc_end0:
	.size	WRAP, .Lfunc_end0-WRAP
	.cfi_endproc
	.hidden	REAL
	.section	".note.GNU-stack","",@progbits
#endif
