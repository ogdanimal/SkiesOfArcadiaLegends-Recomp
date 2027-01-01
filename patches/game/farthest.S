/* Squared distance to the farthest vertex, rounded up by at most 1 in 32768.
 * The sky and cloud color passes need the entire list terminator to equal 255.
 * Round in the caller's scratch float so the model stays read-only (#72).
 * r3 = list, r4 = scratch, f1 = initial distance squared (zero). */
	.section .trkcave6_farthest, "ax"
	.global ws_farthest
	.type ws_farthest, @function
ws_farthest:
1:	lwz 5, 0(3)	/* type (low byte), size in words behind this one (high half) */
	addi 3, 3, 4
	clrlwi. 0, 5, 24
	beq 1b		/* padding */
	cmplwi 0, 255
	beq 3f
	srwi 5, 5, 16
	mr 7, 3
	slwi 8, 5, 2
	add 3, 3, 8
	lhz 6, 0(7)	/* how many vertices */
	cmpwi 6, 0
	beq 1b
	divwu 5, 5, 6	/* words a vertex: size = 1 + count * words; only asked for with two or more */
	slwi 5, 5, 2
	mtctr 6
2:	lfs 2, 4(7)
	lfs 3, 8(7)
	lfs 4, 12(7)
	add 7, 7, 5
	fmuls 3, 3, 3	/* the order of the C before it: never a digit less */
	fmadds 2, 2, 2, 3
	fmadds 2, 4, 4, 2
	fcmpo 0, 2, 1
	ble 4f
	fmr 1, 2
4:	bdnz 2b
	b 1b
3:	stfs 1, 0(4)
	li 0, -1
	stb 0, 3(4)
	lfs 1, 0(4)
	blr
	.size ws_farthest, . - ws_farthest
