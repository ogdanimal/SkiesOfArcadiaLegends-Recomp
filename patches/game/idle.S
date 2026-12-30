/* ws66: a model that would draw nothing in this walk isn't worked on.
 *
 * The game walks most things twice: once for the see-through strips (recorded, drawn later) and once for the solid ones.
 * Nine of ten models on the disc have strips of one kind only. In the other walk the game still moves all their corners and
 * sets their textures and materials, and then steps over every strip.
 *
 * ws_model_idle stands in for the picture test in the eight functions that draw a model (widescreen.json). It asks
 * ws_model_outside first, so the parts are counted and the skins kept in order as ever. Then it looks through the strip list,
 * up to the first strip this walk draws. None there: the model is left out. Nothing is remembered, so a list the game has
 * changed, another map or a loaded state can't make the answer old. ws_part doesn't say "left out": the model stands in the
 * picture, its strips are drawn in the other walk.
 *
 * Always drawn as before: a model without any strip (its corners may be for the next one), one that stores or draws a stored
 * list (skins), everything while both kinds are drawn at once, and everything while all strips are made see-through.
 *
 * The words, all 0 in a save state of an older build:
 *   +0   0 = on, 1 = off, as the game does it; 2 = for tests: judged, but drawn all the same
 *   +4   models left out (2: judged to draw nothing)
 *   +8   models looked at
 *   +12  2: judged to draw nothing, but strips were sent. It has to stay 0
 *   +16  2: the number of corners sent when the last one was judged, + 1 */
#define ASKED_MODE 2

	.section .late_bss_ws66, "aw", @nobits
	.globl ws_idle
ws_idle:
	.space 20

	.section .trkcave7, "ax"
	.globl ws_model_idle
	.type ws_model_idle, @function
ws_model_idle:
	stwu 1, -16(1)
	mflr 0
	stw 31, 12(1)
	stw 0, 20(1)
	mr 31, 3
	lis 4, ws_idle@ha
	lwz 5, ws_idle@l(4)
	cmplwi 5, ASKED_MODE
	bne 1f
	addi 4, 4, ws_idle@l	/* tests: did the one judged before send anything? */
	lwz 6, 16(4)
	cmplwi 6, 0
	beq 1f
	li 0, 0
	stw 0, 16(4)
	lis 5, strips_sent@ha
	lwz 5, strips_sent@l(5)
	cmplw 5, 6
	blt 1f
	lwz 5, 12(4)
	addi 5, 5, 1
	stw 5, 12(4)
1:	mr 3, 31
	bl ws_model_outside
	cmpwi 3, 0		/* from here on r3 is 0: drawn */
	bne 9f
	lis 9, ws_idle@ha
	addi 9, 9, ws_idle@l
	lwz 10, 0(9)
	cmplwi 10, 1
	beq 9f
	lis 4, walk_kind@ha	/* 1: all strips; 2: the solid ones; 3 to 6: the see-through ones */
	lwz 4, walk_kind@l(4)
	addi 4, 4, -2
	cmplwi 4, 4
	bgt 9f
	lwz 5, 4(31)		/* the strip list */
	cmplwi 5, 0
	beq 9f
	lis 6, all_see_through@ha
	lwz 6, all_see_through@l(6)
	cmplwi 6, 0
	bne 9f
	lwz 6, 8(9)
	addi 6, 6, 1
	stw 6, 8(9)
	cntlzw 4, 4		/* all bits set in the walk of the solid ones, else 0 */
	srwi 4, 4, 5
	neg 4, 4
	li 7, -1		/* a strip's flags, as the draw state changes them */
	li 8, 0
	lis 6, draw_state@ha
	lwz 6, draw_state@l(6)
	andi. 6, 6, 0x800
	beq 2f
	lis 7, strip_and@ha
	lwz 7, strip_and@l(7)
	lis 8, strip_or@ha
	lwz 8, strip_or@l(8)
2:	li 11, 0		/* a strip was there */
3:	lhz 6, 0(5)		/* a piece of the list: its kind in the low byte, flags above */
	clrlwi 12, 6, 24
	cmplwi 12, 0x40
	bge 5f
	cmplwi 12, 0x10
	bge 6f
	cmplwi 12, 8
	bge 4f
	addi 5, 5, 2
	addi 12, 12, -4		/* 4, 5: stored lists */
	cmplwi 12, 1
	bgt 3b
	b 9f
4:	lhz 6, 4(5)		/* a texture; the game steps over 16 bytes when the piece behind it has one of these bits */
	addi 5, 5, 4
	andi. 6, 6, 0x18
	beq 3b
	addi 5, 5, 16
	b 3b
5:	cmplwi 12, 0xFF
	beq 7f
	and 6, 6, 7
	or 6, 6, 8
	xor 6, 6, 4
	andi. 6, 6, 0x800	/* see-through */
	bne 9f			/* this walk draws it */
	li 11, 1
6:	lhz 6, 2(5)		/* its length in halfwords */
	slwi 6, 6, 1
	add 5, 5, 6
	addi 5, 5, 4
	b 3b
7:	cmplwi 11, 0
	beq 9f
	lwz 6, 4(9)
	addi 6, 6, 1
	stw 6, 4(9)
	cmplwi 10, ASKED_MODE
	beq 8f
	li 3, 1
	b 9f
8:	lis 6, strips_sent@ha
	lwz 6, strips_sent@l(6)
	addi 6, 6, 1
	stw 6, 16(9)
9:	lwz 0, 20(1)
	lwz 31, 12(1)
	mtlr 0
	addi 1, 1, 16
	blr
	.size ws_model_idle, . - ws_model_idle

/* The storm's strips and the silhouettes' have a drawing of their own, and it asks for the picture not every time. Both call this
 * right before they send strips, so that these aren't put down to the model judged last. */
	.globl ws_model_other
	.type ws_model_other, @function
ws_model_other:
	lis 4, ws_idle@ha
	li 0, 0
	stw 0, (ws_idle + 16)@l(4)
	b strips_begin
	.size ws_model_other, . - ws_model_other
