/* ws64: a piece of a set is drawn a second time in a cutscene shot.
 *
 * A set ends a little beside the original's picture; a wide one shows the end. Often the set's own piece, moved or mirrored,
 * goes on where it stops. The classes set pieces have (house, ground, wall and others) all draw through this one call in
 * mdlObjDrawLoopByArea. After it the program is asked whether the piece comes once more (standalone/src/twins.cpp): it then
 * changes the object's place, size and parts in memory itself, and puts them back at the next question. So the copy is lit,
 * clipped and numbered by the game like any other object, and a new line needs no new game file.
 *
 * Asked at 0xCC007014 (the object) and 0xCC007018 (1 = once more), where the console has no hardware.
 *
 * void ws_again(object, first texture, textures, end): as fn_801E583C. Its only caller has the four in r28 to r31. */
	.section .trkcave5_again, "ax"
	.globl ws_again
	.type ws_again, @function
ws_again:
	mflr 0
	stwu 1, -16(1)
	stw 0, 20(1)
1:	mr 3, 28
	mr 4, 29
	mr 5, 30
	mr 6, 31
	bl fn_801E583C
	lis 5, 0xCC00
	stw 28, 0x7014(5)
	lwz 0, 0x7018(5)
	cmplwi 0, 0
	bne 1b
	lwz 0, 20(1)
	mtlr 0
	addi 1, 1, 16
	blr
	.size ws_again, . - ws_again
