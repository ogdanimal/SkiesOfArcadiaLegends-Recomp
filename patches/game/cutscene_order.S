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
 * The code and the list are in the fifth code area (cave.ld), with nothing that runs often next to them. */

/* A row: the block's hash (h = (h + word) * 0x2B5D from 0), the word its Sleep 1 starts at, then how many moves
 * (+ 0x80: below), then per move two word counts, a and b: the b words after the next a go in front of them, and the
 * next move starts after those b. The last move ends the block. After it: the camera command's key as cutscene.c
 * notes it, and the scripts it's in.
 * + 0x80 (Europe): the languages part in the block. An If (7 words) is the last of the last move's a, and the
 * distance to its other branch is its last word; there the moved commands run again, a frame later.
 * + 0x40 (BACK): a block found from the cut's own camera command, for cuts whose actors change before it. The second
 * number is then how many words in front of that command the block starts (224 to 255: 32 to 1 behind it), the hash is
 * over the block's words only, and it needn't start with a Sleep.
 * A move with a = 0 is a mark: the command there gets the bit 1 << 15 in its opcode, and the next move starts b words on. Every
 * command but the scripts' prefix (13) holds the script for a frame unless the prefix stands in front of it; where
 * two of a cut's commands hold, moving can't help, and a block has no room for a prefix. cs_order_op takes the mark
 * for one, so the old shot loses the pictures that were wrong. Only for PutA (0x1F), SetExpression (0x1E), and FadeIn and
 * FadeOut (0x76, 0x77) with a list of actors, and the lens (0x31, 0x7C): their handlers don't look at the opcode.
 * A mark on a timer (0x81) makes its count 0: the command behind it runs in this frame, after the others. */
	.section .trkcave4_rodata, "a"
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
	ROW 0x82B1D4E1, 72, 1, 32, 4	/* 47048063 me127b */
	ROW 0x40FEB0B7, 19, 1, 32, 4	/* 1C0A8063 me127b */
	ROW 0xF1C3CB15, 8, 0x41, 7, 46	/* 540CDD94 me033a */
	ROW 0x5088631A, 23, 0x41, 23, 19	/* F671A063 me019a */
	ROW 0xADCD0201, 71, 0x42, 0, 8, 0, 82	/* 441EF422 me126d: FadeOut, FadeIn */
	ROW 0x21383035, -19 & 255, 0x41, 0, 40	/* 5B1DFA0B me106b: PutA */
	ROW 0xB19B0074, 196, 0x42, 0, 221, 0, 40	/* 82E5803B me201a: FadeOut, lens */
	ROW 0xCBE3C9D4, 4, 0x41, 0, 12	/* 43CCF199 me250a: lens */
	ROW 0xC065646B, 59, 0x41, 0, 33	/* 3D0C8063 me127b: the fog's timer */
	ROW 0xD301527E, 143, 0x42, 0, 11, 23, 44	/* FFBAD992 me201a: the light (ws57; the FadeIn's mark changes nothing) */
	ROW 0x6E75D139, 209, 0x42, 0, 23, 0, 20	/* AFD5F0C2 me201a: FadeOut, FadeIn (ws59) */
	ROW 0x128B355F, 147, 0x42, 0, 142, 5, 24	/* 909CE49C me200a: FadeOut, the old haze */
	ROW 0x23853A07, 75, 0x42, 0, 70, 5, 23	/* D3FC1270 me250a: lens, the light */
	ROW 0x6EB8DAC4, 99, 0x42, 95, 4, 0, 95	/* 081A2F9D me099a me099l */
	ROW 0xDCF34D1A, 52, 0x41, 24, 6	/* AE916B93 me215a: an effect goes off */
	ROW 0x04E5F166, 65, 0x42, 0, 60, 5, 19	/* 3E102E4D me250a: an effect goes on */
	ROW 0x63229C48, 24, 0x43, 0, 19, 5, 24, 5, 18	/* A261C34B me200a: the old haze goes off */
	ROW 0x407A0028, 4, 0x41, 4, 35	/* EE01BFC7 me028a: back to the saved camera */
	ROW 0x4028DF77, 96, 0x49, 0, 5, 59, 26, 58, 1, 64, 19, 58, 6, 69, 1, 53, 5, 5, 48, 16, 0	/* 15EEA063 me250a: three effects go off */
	.byte 0, 0, 0, 0, 0, 0
	.balign 4

	.section .trkcave4_text, "ax"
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
	lbz 6, 5(4)		/* 0: the table's end */
	cmplwi 6, 0
	beq cs_order_next
	mr 12, 3		/* the hash's first word */
	rlwinm 0, 6, 0, 25, 25
	cmplwi 1, 0, 0
	beq 1, 5f
	cmplwi 5, 224
	blt 7f
	addi 5, 5, -256		/* behind it */
7:	neg 5, 5
	slwi 12, 5, 2
	add 12, 3, 12
5:	slwi 5, 5, 2
	add 5, 3, 5		/* the Sleep (BACK: the block's first command) */
	clrlslwi 6, 6, 26, 1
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
	lwz 0, 4(5)		/* both kinds start with a command and a number: rules out most before the hash */
	xoris 0, 0, 0x0400
	cmplwi 0, 0
	bne 2b
	bne 1, 6f
	lwz 0, 0(5)
	cmplwi 0, 0x10
	bne 2b
6:	li 11, 0
	mr 10, 12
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

/* r3 the camera command, r4 the row, r5 the Sleep, r7 and r8 the row's moves and their end, r9 the block's end. A move
 * turns the a words at r5 behind the b after them. */
	.type cs_order_move, @function
cs_order_move:
	lbz 10, 0(7)
	lbz 11, 1(7)
	add 12, 10, 11
	slwi 12, 12, 2
	add 12, 12, 5
	addi 12, 12, -4		/* the last of the a + b words */
	slwi 11, 11, 2
	cmplwi 10, 0
	bne 3f
	lwz 0, 0(5)
	cmplwi 0, 0x81
	bne 5f
	stw 10, 8(5)		/* 0, as a float too */
	b 4f
5:	ori 0, 0, 1 << 15
	stw 0, 0(5)
	b 4f
3:	mtctr 10
1:	lwz 0, 0(5)		/* a times: the first word to the end */
	mr 6, 5
2:	lwzu 10, 4(6)
	stw 10, -4(6)
	cmplw 6, 12
	blt 2b
	stw 0, 0(12)
	bdnz 1b
4:	add 5, 5, 11
	addi 7, 7, 2
	cmplw 7, 8
	blt cs_order_move
	lbz 0, 5(4)
	andi. 0, 0, 0x80
	beqlr
	lwz 0, -4(9)		/* an If before the moved words: nearer to its other branch */
	subf 0, 11, 0
	stw 0, -4(9)
	blr
	.size cs_order_move, . - cs_order_move

/* In place of the script thread's lwz 5, 0(4), the next command's opcode; r7 is 1 after a prefix. r0, cr0 and the link
 * register are free there. */
	.global cs_order_op
	.type cs_order_op, @function
cs_order_op:
	lwz 5, 0(4)
	andi. 0, 5, 1 << 15
	beqlr
	rlwinm 5, 5, 0, 17, 15
	li 7, 1
	blr
	.size cs_order_op, . - cs_order_op
