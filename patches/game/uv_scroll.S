/* The strips drawn so far read before their texture coordinates move (ws57). Four routines of the game change a loaded
 * model's texture coordinates where they lie in memory, some of them between two draws of the same model: a spell's blades
 * each move them on and draw. The strips hold only indices to them, and nothing waits for the graphics side to have fetched
 * the values, so a part of a blade came out with the next blade's reflection.
 * First a draw sync token without an interrupt (BP 0x47), with the value the game sends at each picture's start, and the 32
 * bytes that push it out of the gather pipe, as GXSetDrawSync ends: a frontend has everything before a token read when the
 * next instruction runs. The arguments stay as they are. */
	.section .trkcave4_ws57, "ax"
	.macro READ_FIRST name, target
	.global \name
	.type \name, @function
\name:
	lis 12, 0xCC01
	li 0, 0x61
	stb 0, -32768(12)
	lis 0, 0x4700
	ori 0, 0, 0xFEEB
	stw 0, -32768(12)
	li 0, 0
	.rept 8
	stw 0, -32768(12)
	.endr
	b \target
	.size \name, . - \name
	.endm
	/* The effects' scroller: a spell's or attack's models */
	READ_FIRST ws_uv_scroll, fn_8023080C
	/* The field's and world map's moving textures, called right before the object's draw */
	READ_FIRST ws_uv_field, fn_801E89D0
	/* The picture out of a sheet: the marker over the fighter whose turn it is, then over the target */
	READ_FIRST ws_uv_frame, fn_801E85BC
	/* A battle task that writes a stage part's first strip */
	READ_FIRST ws_uv_stage, fn_8000DB88

/* GXSetMisc(1, 8) at the start asks for a strip of eight empty vertices after every change of state, which the console's
 * graphics chip needed. No frontend does, and each one was a draw of its own. 0 = none. */
	.global ws_no_dummies
	.type ws_no_dummies, @function
ws_no_dummies:
	li 4, 0
	b fn_8024DDAC
	.size ws_no_dummies, . - ws_no_dummies
