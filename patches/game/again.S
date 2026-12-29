/* ws64: a piece of a set is drawn a second time in a cutscene shot.
 *
 * A set ends a little beside the original's picture; a wide one shows the end. Often the set's own piece, moved or mirrored,
 * goes on where it stops. mdlObjDrawChunk's work of one object is this one call (set pieces without a motion). After it the
 * program is asked whether the piece comes once more (standalone/src/twins.cpp): it then changes the object's place, size and
 * parts in memory itself, and puts them back at the next question. So the copy is lit, clipped and numbered by the game
 * like any other object, and a new line needs no new game file.
 *
 * Asked at 0xCC007014 (the object) and 0xCC007018 (1 = once more), where the console has no hardware.
 *
 * void ws_again(0, object): as fn_801E676C. Its only caller keeps the object in r31. */
	.section .trkcave5_again, "ax"
	.globl ws_again
	.type ws_again, @function
ws_again:
	mflr 0
	stwu 1, -16(1)
	stw 0, 20(1)
1:	li 3, 0
	mr 4, 31
	bl fn_801E676C
	lis 5, 0xCC00
	stw 31, 0x7014(5)
	lwz 0, 0x7018(5)
	cmplwi 0, 0
	bne 1b
	lwz 0, 20(1)
	mtlr 0
	addi 1, 1, 16
	blr
	.size ws_again, . - ws_again
