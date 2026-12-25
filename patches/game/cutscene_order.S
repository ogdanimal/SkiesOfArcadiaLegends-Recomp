/* One-picture flashes at camera cuts in the cutscenes, taken out (ws54), for Skies of Arcadia Legends (GEAE8P,
 * USA Rev 0).
 *
 * Built into the DOL with widescreen.c by tools/gamepatch.py (spec: widescreen.json). In a frame of the field the
 * camera manager runs first, then the scripts, then the drawing. So a script's camera pose shows one picture after
 * its command, and so do a lens change, the fog, and what an actor is told: its place, size, turn, pose, and to show
 * or hide (most actors read their requests after they're drawn; some at once). Some cuts say "camera, Sleep 1, then the actors": for one
 * picture the new camera shows the scene of the shot before. In the opening that's a dark wall, a black picture,
 * clouds with no ship. The original game has it.
 *
 * For the cuts listed here the late commands move in front of the Sleep 1, into the camera's frame. The light
 * (opcodes 0x52 and 0x53) shows in its own frame and stays behind it. Every command stays, and the scene keeps its
 * length: only the order of the words changes, in the script's copy as it's loaded. A block is found by its words, so
 * nothing else in a script is touched. Only cuts are listed whose pictures, one by one, showed the gain and nothing else
 * changed: at me107a's B522384F, say, the car moves at once, and came a picture too early.
 *
 * Assembly because the area is small; the moves themselves (cs_order_move) are in cutscene.c, in the space the old
 * shot list left. */

/* A row: the block's hash (h = (h + word) * 0x2B5D from 0), the word its Sleep 1 starts at, then how many moves
 * (+ 0x80: below), then per move two word counts, a and b: the b words after the next a go in front of them, and the
 * next move starts after those b. The last move ends the block. After it: the camera command's key as cutscene.c
 * notes it, and the scripts it's in.
 * + 0x80 (Europe): the languages part in the block. An If (7 words) is the last of the last move's a, and the
 * distance to its other branch is its last word; there the moved commands run again, a frame later. */
	.section .trkcave_ws54_rodata, "a"
	.macro ROW hash, sleep, moves:vararg
	.byte (\hash) >> 24 & 255, (\hash) >> 16 & 255, (\hash) >> 8 & 255, (\hash) & 255, \sleep, \moves
	.endm
cs_order:
#ifndef GAME_GEAP8P
	ROW 0x85498B02, 30, 1, 4, 5	/* C2C670C2 me028c */
	ROW 0xCABBF6D4, 19, 1, 4, 8	/* 314EA063 me028e */
	ROW 0xF5555312, 19, 1, 4, 46	/* 8CBCA9A1 me123b */
	ROW 0xA864FDF8, 37, 1, 4, 28	/* A379F5BF me123b */
	ROW 0x72240886, 19, 1, 4, 28	/* E87D684E me123b */
	ROW 0x09B29185, 19, 1, 4, 28	/* 6ADDE97D me123c */
	ROW 0xBAF820EC, 37, 1, 4, 28	/* 012A34F0 me123c */
	ROW 0xE4E99CDA, 75, 1, 49, 77	/* 84BE4369 me201a */
	ROW 0x72BB886A, 19, 4, 4, 29, 41, 90, 71, 47, 4, 67	/* 90763369 me201a */
	ROW 0x67A3E48E, 30, 2, 4, 67, 49, 8	/* C161F0C2 me201a */
	ROW 0x35CAB474, 27, 2, 4, 63, 41, 72	/* F7403369 me201a */
	ROW 0x89368F37, 28, 1, 4, 167	/* 70B78BD7 me201a */
	ROW 0x8177E912, 22, 1, 4, 58	/* EFD5F0C2 me201a */
	ROW 0x60A14AA2, 27, 1, 4, 28	/* 3ADA2063 me244a me297a */
	ROW 0xC5553F0E, 19, 1, 34, 8	/* C1259781 me244a me297a */
	ROW 0x58F4C3F8, 19, 1, 4, 29	/* 7F0B49E3 me247a */
#else
	ROW 0x98FD1656, 30, 0x81, 11, 5	/* C2C670C2 me028c */
	ROW 0x8FBC1C6C, 19, 0x81, 11, 8	/* 314EA063 me028e */
	ROW 0xF5555312, 19, 1, 4, 46	/* 8CBCA9A1 me123b */
	ROW 0xA864FDF8, 37, 1, 4, 28	/* A379F5BF me123b */
	ROW 0x72240886, 19, 1, 4, 28	/* E87D684E me123b */
	ROW 0x09B29185, 19, 1, 4, 28	/* 6ADDE97D me123c */
	ROW 0xBAF820EC, 37, 1, 4, 28	/* 012A34F0 me123c */
	ROW 0xE4E99CDA, 75, 1, 49, 77	/* 84BE4369 me201a */
	ROW 0x72BB886A, 19, 4, 4, 29, 41, 90, 71, 47, 4, 67	/* 90763369 me201a */
	ROW 0x67A3E48E, 30, 2, 4, 67, 49, 8	/* C161F0C2 me201a */
	ROW 0x35CAB474, 27, 2, 4, 63, 41, 72	/* F7403369 me201a */
	ROW 0x89368F37, 28, 1, 4, 167	/* 70B78BD7 me201a */
	ROW 0x8177E912, 22, 1, 4, 58	/* EFD5F0C2 me201a */
	ROW 0x60A14AA2, 27, 1, 4, 28	/* 3ADA2063 me244a me297a */
	ROW 0xC5553F0E, 19, 1, 34, 8	/* C1259781 me244a me297a */
	ROW 0x58F4C3F8, 19, 1, 4, 29	/* 7F0B49E3 me247a */
#endif
	.byte 0, 0, 0, 0, 0
	.balign 4

	.section .trkcave_ws54, "ax"
/* void cs_script_copy(dst, src, bytes), in place of the script loader's memcpy (which leaves its result) */
	.global cs_script_copy
	.type cs_script_copy, @function
cs_script_copy:
	stwu 1, -16(1)
	mflr 0
	stw 0, 20(1)
	stw 31, 12(1)
	clrrwi 31, 5, 2
	add 31, 31, 3		/* the script's end */
	bl pal_script_copy	/* returns dst */
	addi 3, 3, -4
cs_order_next:
	lwzu 0, 4(3)
	cmplw 3, 31
	bge 9f
	cmplwi 0, 0x32		/* camera pose */
	beq 1f
	cmplwi 0, 0x34		/* camera position and look-at */
	bne cs_order_next
1:	lis 8, cs_order@ha
	addi 8, 8, cs_order@l
2:	mr 4, 8			/* a row */
	lbz 5, 4(4)
	slwi. 5, 5, 2
	beq cs_order_next
	add 5, 3, 5		/* the Sleep */
	lbz 6, 5(4)
	clrlslwi 6, 6, 25, 1
	addi 7, 4, 6		/* the moves */
	add 8, 7, 6		/* the next row */
	lbz 9, -2(8)		/* the block's end: past the last a and every b */
	slwi 9, 9, 2
	add 9, 9, 5
	mr 10, 7
3:	lbz 0, 1(10)
	slwi 0, 0, 2
	add 9, 9, 0
	addi 10, 10, 2
	cmplw 10, 8
	blt 3b
	lwz 0, 0(5)
	cmplwi 0, 0x10
	bne 2b
	li 11, 0
	mr 10, 3
4:	lwz 0, 0(10)
	addi 10, 10, 4
	add 11, 11, 0
	mulli 11, 11, 0x2B5D
	cmplw 10, 9
	blt 4b
	lwz 0, 0(4)
	cmplw 0, 11
	bne 2b
	bl cs_order_move
	b cs_order_next
9:	lwz 0, 20(1)
	lwz 31, 12(1)
	mtlr 0
	addi 1, 1, 16
	blr
	.size cs_script_copy, . - cs_script_copy
