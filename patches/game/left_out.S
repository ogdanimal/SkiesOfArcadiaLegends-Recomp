/* ws63: the list of cutscene shots is asked from the program, and a shot can leave somebody out.
 *
 * Beside the original's picture stand people and things that nobody was to see: one runs on the spot, one appears out of
 * nothing, one is put away. A wide picture shows them. A shot framed narrower (cutscene.c) hides them, but takes the wide
 * picture away too. When somebody is never in the original's picture in a shot, not drawing him there is enough.
 *
 * Everybody a script brings on acts through a copy of his, drawn by fn_8015F3B0, which has two calls, both in fn_8015E600
 * (the scene's work of one person in a frame). cs_person stands in for both. Somebody left out is drawn with the opacity
 * the game itself gives to one it has faded out: nothing is sent, and his motion goes on, so the scene keeps its time and
 * the next shot has him in the pose it should.
 *
 * The program (standalone/src/shots.cpp) holds the lists. The five words lie where the console has no hardware:
 * map, shot, -> frame (cs_shot_list in cutscene.c asks that one); number, -> left out.
 *
 * The game's words have names in widescreen.json ("symbols"), so the linker works out their halves on each disc.
 *
 * In assembly, since the room is small: this is what fits behind trees.c. cs_gone_move stands in cutscene.c. */
#define SHOT_KEY (cs_shot + 0)	/* cutscene.h */
#define SHOT_MAP (cs_shot + 4)
#define SHOT_CAMERA (cs_shot + 8)
#define FACTOR (ws_config + 20)	/* widescreen.c; an integer compare will do, as in fullwidth.S */

/* An actor and his copy: */
#define OPACITY 0x1C		/* a float: 0 = as the model is, -1 = gone */
#define NUMBER 0x17A
#define SCENE 0x1D8		/* the scene's data of an actor */
#define OWN_WAY 0x260		/* in there: a way of drawing the script chose; 0 = the normal one */

	.section .trkcave6_asks, "ax"

/* void cs_person(copy, scene): as fn_8015F3B0. When the script's camera shows a shot in a wide picture (cs_zoom's
 * questions), the program is asked. */
	.globl cs_person
	.type cs_person, @function
cs_person:
	cmplwi 3, 0
	beq 1f
	lis 5, cs_shot@ha	/* ws_config's too: both lie below 0x80003000 */
	lwz 6, FACTOR@l(5)
	lis 7, 0x3F80		/* 1.0f */
	cmpw 6, 7
	bge 1f
	lwz 6, SHOT_KEY@l(5)
	cmplwi 6, 0
	beq 1f
	lis 6, game_mode@ha	/* GAME_MODE */
	lwz 6, game_mode@l(6)
	cmpwi 6, 6
	bne 1f
	lis 6, camera_mgr@ha	/* CAMERA_MODE */
	addi 6, 6, camera_mgr@l
	lwz 7, 0(6)
	lwz 8, SHOT_CAMERA@l(5)
	cmplw 7, 8
	bne 1f
	lwz 7, 8(6)		/* CAMERA_EYE */
	lis 8, (script_data + 0x18FC)@ha /* SCRIPT_EYE */
	addi 8, 8, (script_data + 0x18FC)@l
	cmplw 7, 8
	bne 1f
	lis 6, map_id@ha	/* MAP_ID */
	lwz 6, map_id@l(6)
	lwz 7, SHOT_MAP@l(5)
	cmplw 6, 7
	bne 1f
	lhz 0, NUMBER(3)
	lis 5, player_actor@ha	/* the player's actor */
	lwz 5, player_actor@l(5)
	cmplwi 5, 0
	beq 2f
	lwz 5, SCENE(5)
	cmplw 5, 4
	bne 2f
	li 0, -1		/* the player's number in the scripts, 0xFFFF; the program takes the low half */
2:	lis 5, 0xCC00
	ori 5, 5, 0x7000
	stw 0, 12(5)
	lwz 0, 16(5)
	cmplwi 0, 0
	beq 1f
/* Left out */
	stwu 1, -32(1)
	mflr 0
	stw 0, 36(1)
	stw 31, 28(1)
	mr 31, 3
	lwz 5, OPACITY(3)
	stw 5, 8(1)
	lis 0, 0xBF80		/* -1.0f */
	stw 0, OPACITY(3)
	lwz 0, OWN_WAY(4)
	cmplwi 0, 0
	bne 3f
	b cs_gone_move		/* comes back to cs_gone_moved */
3:	bl fn_8015F3B0
	.globl cs_gone_moved
cs_gone_moved:
	lwz 5, 8(1)
	stw 5, OPACITY(31)
	lwz 31, 28(1)
	lwz 0, 36(1)
	mtlr 0
	addi 1, 1, 32
	blr
1:	b fn_8015F3B0
	.size cs_person, . - cs_person
