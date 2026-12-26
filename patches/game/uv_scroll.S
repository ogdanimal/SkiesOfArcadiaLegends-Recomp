/* A model's strips read before its texture coordinates move (ws57, ws58). Four routines of the game change a loaded model's
 * texture coordinates where they lie in memory, some of them between two draws of the same model: a spell's blades each move
 * them on and draw. The strips hold only indices to them, and nothing waits for the graphics side to have fetched the values,
 * so a part of a blade came out with the next blade's reflection.
 * First the memory about to change, then a draw sync token without an interrupt (BP 0x47), with the value the game sends at
 * each picture's start, and the 32 bytes that push it out of the gather pipe, as GXSetDrawSync ends. Our program then has the
 * strips read whose coordinates begin in that memory when the next instruction runs, and waits for nothing else (ws58; ws57
 * waited for everything, 9 ms a picture on a phone's chip). BP 0x7E and 0x7F are no registers of the hardware: begin and end,
 * address / 2. A frontend that doesn't know them waits for the token.
 * \f and \t are free registers. */
	.section .trkcave4_ws57, "ax"
	.macro READ_FIRST b, e, off, f, t
	lis \f, 0xCC01
	li \t, 0x61
	stb \t, -32768(\f)
	rlwinm \t, \b, 31, 8, 31
	oris \t, \t, 0x7E00
	stw \t, -32768(\f)
	li \t, 0x61
	stb \t, -32768(\f)
	addi \t, \e, \off
	rlwinm \t, \t, 31, 8, 31
	oris \t, \t, 0x7F00
	stw \t, -32768(\f)
	li \t, 0x61
	stb \t, -32768(\f)
	lis \t, 0x4700
	ori \t, \t, 0xFEEB
	stw \t, -32768(\f)
	li \t, 0
	.rept 8
	stw \t, -32768(\f)
	.endr
	.endm
	/* A strip chunk: its kind, its length behind this in halfwords, the number of strips, the strips. */

	/* The effects' scroller, for each chunk of a spell's or attack's model: in place of its call, r3 = the chunk */
	.global ws_uv_scroll
	.type ws_uv_scroll, @function
ws_uv_scroll:
	lhz 12, 2(3)
	add 12, 12, 12
	add 12, 12, 3
	READ_FIRST 3, 12, 4, 11, 5
	b fn_80230920
	.size ws_uv_scroll, . - ws_uv_scroll

	/* The field's and world map's moving textures: lha r4, 0(r31), r31 = behind the length, r5 = the length */
	.global ws_uv_field
	.type ws_uv_field, @function
ws_uv_field:
	add 6, 5, 5
	add 6, 6, 31
	READ_FIRST 31, 6, 0, 7, 4
	lha 4, 0(31)
	blr
	.size ws_uv_field, . - ws_uv_field

	/* The picture out of a sheet, the marker over the fighter whose turn it is, then over the target: lha r0, 4(r29),
	 * r29 = the chunk, r3 is used */
	.global ws_uv_frame
	.type ws_uv_frame, @function
ws_uv_frame:
	lhz 5, 2(29)
	add 5, 5, 5
	add 5, 5, 29
	READ_FIRST 29, 5, 4, 4, 0
	lha 0, 4(29)
	blr
	.size ws_uv_frame, . - ws_uv_frame

	/* A battle task that writes the four points of a stage part's first strip: lha r5, 26(r3). Only r5 and r11 are free. */
	.global ws_uv_stage
	.type ws_uv_stage, @function
ws_uv_stage:
	READ_FIRST 3, 3, 48, 11, 5
	lha 5, 26(3)
	blr
	.size ws_uv_stage, . - ws_uv_stage

/* GXSetMisc(1, 8) at the start asks for a strip of eight empty vertices after every change of state, which the console's
 * graphics chip needed. No frontend does, and each one was a draw of its own. 0 = none. */
	.global ws_no_dummies
	.type ws_no_dummies, @function
ws_no_dummies:
	li 4, 0
	b fn_8024DDAC
	.size ws_no_dummies, . - ws_no_dummies
