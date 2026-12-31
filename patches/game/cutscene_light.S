/* A camera cut with new light (ws55). The camera's command shows one picture after it's run, the light at once: a script
 * that gives both in one frame lights the last picture of the old shot with the new one's light. The light's commands
 * only write records; the field hands all of them to the renderer once a frame, after the scripts
 * (fn_801DA0AC). In a frame with a camera command (a pose, or a path, which may stand right behind the pose)
 * and a light command (0x51 main, 0x52 ambient, 0x53, or lights by keys, 0x83 to 0x85: a fire's flicker) it doesn't:
 * the renderer keeps the old light for that picture, and gets the new one in the next frame, with the new camera.
 * Never two frames in a row.
 * An actor's shadow takes its direction from the light's record itself: in such a frame it gets the one the
 * renderer still has. */
#define OPCODE (cs_shot + 16)	/* the last camera command's (cs_note); + 0x100 once its frame is over */

	.section .late_bss_ws55, "aw", @nobits
	.balign 4
cs_light:	.space 4	/* its first byte: a light command in this frame; its second: the last frame's light was kept back;
				 * (ws56) its third: a camera command in the last frame; its fourth: this frame's step of the fog is done */
cs_light_way:	.space 12	/* the light's direction, as the renderer got it last */

	.section .trkcave4_text, "ax"
/* In place of the commands' calls of the setters: note it. r3 to r10 and the floats are the setter's. */
	.macro LIGHT op, setter
	.global cs_light_\op
	.type cs_light_\op, @function
cs_light_\op:
	lis 11, cs_light@ha
	li 0, 1
	stb 0, cs_light@l(11)
	b \setter
	.size cs_light_\op, . - cs_light_\op
	.endm
	LIGHT 52, fn_801D995C
	LIGHT 53, fn_801D9864
	LIGHT 85, fn_801D9728	/* a point light */

/* In place of the field's call of fn_801DA0AC */
	.global cs_light_out
	.type cs_light_out, @function
cs_light_out:
	lis 11, OPCODE@ha	/* cs_light's too: both lie below 0x80003000 */
	lwz 9, OPCODE@l(11)
	ori 0, 9, 0x100
	stw 0, OPCODE@l(11)
	lhz 10, cs_light@l(11)
	li 0, 0
	sth 0, cs_light@l(11)
	andi. 9, 9, 0x100
	bne 1f			/* no camera command in this frame */
	cmplwi 10, 0x100
	bne 1f
	li 0, 1
	stb 0, cs_light@l+1(11)
	blr
1:	lis 9, light_way@ha
	addi 9, 9, light_way@l
	lwz 0, 0(9)
	stw 0, cs_light_way@l(11)
	lwz 0, 4(9)
	stw 0, cs_light_way@l+4(11)
	lwz 0, 8(9)
	stw 0, cs_light_way@l+8(11)
	b fn_801DA0AC
	.size cs_light_out, . - cs_light_out

/* In place of the shadow's addi r25, r3, 0x80 (r25 = the light's direction): the renderer's while it's kept back */
	.global cs_light_shadow
	.type cs_light_shadow, @function
cs_light_shadow:
	addi 25, 3, 0x80
	lis 11, cs_light@ha
	lbz 0, cs_light@l+1(11)
	cmpwi 0, 0
	beqlr
	addi 25, 11, cs_light_way@l
	blr
	.size cs_light_shadow, . - cs_light_shadow

/* ws61, called instead of it: as long as the renderer never got a light (cs_light_way is 0, 0, 0: a cut in the very first
 * picture with one), the record's. In the sixth area, so the code behind the old one, which runs all the time, stays
 * where its speed profile has it. r0, r11 and r25 only, as before. */
	.section .trkcave5_light, "ax"
	.global cs_light_shadow_first
	.type cs_light_shadow_first, @function
cs_light_shadow_first:
	addi 25, 3, 0x80
	lis 11, cs_light@ha
	lbz 0, cs_light@l+1(11)
	cmpwi 0, 0
	beqlr
	lwz 0, cs_light_way@l(11)
	cmpwi 0, 0
	bne 1f
	lwz 0, cs_light_way@l+4(11)
	cmpwi 0, 0
	bne 1f
	lwz 0, cs_light_way@l+8(11)
	cmpwi 0, 0
	beqlr
1:	addi 25, 11, cs_light_way@l
	blr
	.size cs_light_shadow_first, . - cs_light_shadow_first

/* ws68: the command 0x51 too, which sets the main light at once. Three shots give it in the camera's frame without any of
 * the others (75217C00 on map 17 a, 081756D8 and 8C7079CC on map 250 a); everywhere else one of the others stands beside it
 * and holds all lights back. Behind the older code, which keeps its place. */
	.section .trkcave5_light51, "ax"
	LIGHT 51, fn_801D9A0C
	.section .trkcave4_text, "ax"

/* The fog at a camera cut (ws56). Scripts give the new shot's fog a frame after its camera. Fog and camera both show
 * a picture after their command (the field blends the fog and hands it on after the tasks have drawn), so the
 * new shot's first picture had the old one's fog, or none. In the frame after a camera command, the fog's step is made here,
 * after the scripts and before the tasks, and not again after them: a slow blend ends when it did.
 * In place of the field's call of fn_801DA0AC; goes on to cs_light_out. */
	.global cs_cut_out
	.type cs_cut_out, @function
cs_cut_out:
	lis 11, OPCODE@ha
	lwz 9, OPCODE@l(11)
	lbz 10, cs_light@l+2(11)
	rlwinm 9, 9, 24, 31, 31		/* 0x100: no camera command in this frame */
	xori 9, 9, 1
	stb 9, cs_light@l+2(11)
	cmpwi 10, 0
	beq cs_light_out
	mflr 0
	stwu 1, -16(1)
	stw 0, 20(1)
	bl fn_800D2688			/* the blend, one step, into the wanted fog */
	lwz 0, 20(1)
	mtlr 0
	addi 1, 1, 16
	lis 11, cs_light@ha
	li 0, 1
	stb 0, cs_light@l+3(11)
	/* and what fn_800D2E60 does with it: the wanted fog (+ 0x80) handed on (+ 0xC0) */
	lis 9, fog_block@ha
	addi 9, 9, fog_block@l
	lbz 0, 0x80(9)
	cmpwi 0, 1
	bne cs_light_out
	lbz 10, 0x81(9)
	extsb. 0, 10
	lis 11, fog_enabled@ha
	stw 0, fog_enabled@l(11)
	beq cs_light_out
	stb 10, 0xC1(9)
	lwz 0, 0x90(9)			/* the colour */
	stw 0, 0xD0(9)
	lwz 0, 0x98(9)			/* start, end and their amounts */
	stw 0, 0xD8(9)
	lwz 0, 0x9C(9)
	stw 0, 0xDC(9)
	lwz 0, 0xA0(9)
	stw 0, 0xE0(9)
	lwz 0, 0xA4(9)
	stw 0, 0xE4(9)
	b cs_light_out
	.size cs_cut_out, . - cs_cut_out

/* In place of fn_800D2E60's call of fn_800D2688 */
	.global cs_fog_step
	.type cs_fog_step, @function
cs_fog_step:
	lis 11, cs_light@ha
	lbz 0, cs_light@l+3(11)
	cmpwi 0, 0
	li 0, 0
	stb 0, cs_light@l+3(11)
	bnelr
	b fn_800D2688
	.size cs_fog_step, . - cs_fog_step
