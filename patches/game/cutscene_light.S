/* A camera cut with new light (ws55). The camera's command shows one picture after it's run, the light at once: a script
 * that gives both in one frame lights the last picture of the old shot with the new one's light. The light's commands
 * only write records; the field hands all of them to the renderer once a frame, after the scripts
 * (fn_801DA0AC). In a frame with a camera command (a pose, or a path, which may stand right behind the pose)
 * and a light command (0x52 ambient, 0x53, or lights by keys, 0x83 to 0x85: a fire's flicker) it doesn't:
 * the renderer keeps the old light for that picture, and gets the new one in the next frame, with the new camera.
 * Never two frames in a row.
 * An actor's shadow takes its direction from the light's record itself: in such a frame it gets the one the
 * renderer still has. */
#define OPCODE (cs_shot + 16)	/* the last camera command's (cs_note); + 0x100 once its frame is over */

	.section .late_bss_ws55, "aw", @nobits
	.balign 4
cs_light:	.space 4	/* its first byte: a light command in this frame; its second: the last frame's light was kept back */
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
