/* Field areas: scenery kept where a map's own lists drop it (issue #21, Sailors' Island; ws67: Rixis).
 *
 * A field map's things (the map file's table: map[0] entries of 0x68 bytes at map[1], +4 id, +0x34 the stamp) are only drawn
 * on the floors that list them: when the party steps onto another floor (fn_800D2CC4), the area state counts up and
 * fn_800D29B4 writes the count into every thing the new floor's list names. A thing whose stamp isn't the current count is
 * hidden. Distance, camera and picture width play no part.
 *
 * On a few floors the list leaves out big scenery that stands in plain view and that the floors around do list. It
 * vanishes on the first step there and comes back on the last. fn_800D2CC4's call for the new floor's list (0x800D2E0C)
 * comes here: the game marks its list, then the things of the table below get the stamp too. Widescreen only: 4:3 stays the
 * game's own picture. Nothing is loaded for it, the whole map is in memory.
 *
 * void ws_area_list(u32 stamp, u32 *map, const int *list) */
#define area_state 0x80305BE8	/* +0x30: the current floor's entry in the map's table */
#define map_id 0x80311AC4	/* the map's number, +4 its letter */

	.section .trkcave_ws36, "ax"
	.globl ws_area_list
	.type ws_area_list, @function
ws_area_list:
	stwu 1, -32(1)
	mflr 0
	stw 0, 36(1)
	stw 31, 28(1)
	stw 30, 24(1)
	mr 31, 3
	mr 30, 4
	bl fn_800D29B4
	bl ws_factor
	stfs 1, 8(1)
	lwz 5, 8(1)	/* above 0 and below 1.0, as bits */
	addi 5, 5, -1
	lis 6, 0x3F80
	addi 6, 6, -1
	cmplw 5, 6
	bge 9f
	cmplwi 30, 0
	beq 9f
	lis 5, (area_state + 0x30)@ha
	lwz 5, (area_state + 0x30)@l(5)
	cmplwi 5, 0
	beq 9f
	lwz 8, 4(5)	/* the floor */
	lis 5, map_id@ha
	addi 5, 5, map_id@l
	lwz 7, 0(5)
	lbz 5, 4(5)
	slwi 7, 7, 8
	or 7, 7, 5
	lis 5, ws_area_table@ha
	addi 5, 5, (ws_area_table - 8)@l
1:	lwzu 6, 8(5)	/* the next row: map and floor */
	cmplwi 6, 0
	beq 9f
	srwi 9, 6, 16
	cmplw 9, 7
	bne 1b
	clrlwi 9, 6, 16
	cmplw 9, 8
	bne 1b
	lhz 9, 4(5)	/* the first thing */
	lhz 10, 6(5)	/* how many numbers after it */
	lwz 11, 0(30)
	lwz 12, 4(30)
2:	cmplwi 11, 0
	beq 1b
	lwz 6, 4(12)
	subf 6, 9, 6
	cmplw 6, 10
	bgt 3f
	stw 31, 0x34(12)
3:	addi 12, 12, 0x68
	addi 11, 11, -1
	b 2b
9:	lwz 31, 28(1)
	lwz 30, 24(1)
	lwz 0, 36(1)
	addi 1, 1, 32
	mtlr 0
	blr

/* map number and letter, floor, first thing, how many numbers after it; a 0 ends the table */
#define ROW(number, letter, floor, first, more) .2byte (number) << 8 | (letter), floor, first, more
	.globl ws_area_table
ws_area_table:
	ROW(4, 0x61, 901, 2504, 2)	/* a004a, the bridge to the lighthouse: two clouds of rocks, the broken tower */
	ROW(112, 0x62, 21, 103, 0)	/* a112b, Rixis, the ledge behind the floating stone: the rock round the ruins */
	ROW(112, 0x62, 21, 153, 0)
	.4byte 0
	/* The place the C version had (0x14C bytes): no code behind it moves. What is left takes more rows. */
	.space 0x14C - (. - ws_area_list)
