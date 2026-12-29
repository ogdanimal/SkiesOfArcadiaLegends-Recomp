/* ws62: the farthest vertex of a model's list, looked for once.
 *
 * float ws_farthest(u32 *list, u32 *end, float 0): the distance from the origin, squared and rounded up by at most 1 in 32768.
 * The end word of every list on the three discs is 0x000000FF, and the game reads only its low byte. So the number, a float,
 * goes into the word with its last byte set to 0xFF: that rounds it up, and the word is still an end. skin.c takes it from
 * there from then on. */
	.section .trkcave6_farthest, "ax"
	.global ws_farthest
	.type ws_farthest, @function
ws_farthest:
1:	cmplw 3, 4
	beq 3f
	lwz 5, 0(3)	/* type (low byte), size in words behind this one (high half) */
	addi 3, 3, 4
	clrlwi. 0, 5, 24
	beq 1b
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
