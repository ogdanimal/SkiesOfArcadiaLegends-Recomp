/* ws61: more cutscene shots with a frame of their own in widescreen; cutscene_shots.c says how it works. Its area is full, so
 * these stand here, in the fifth one. They are asked first (cutscene.c), then the list there. 8 bytes a shot. */
  .section .trkcave4_ws61_shots, "ax"

  .set CS_BOTTOM, 10000
  .set CS_TOP, 20000
  .macro SHOT map, key, aspect
  .long \key
  .short \map, \aspect
  .endm

/* int cs_shot_aspect_ws61(int map, u32 key) */
  .globl cs_shot_aspect_ws61
  .type cs_shot_aspect_ws61, @function
cs_shot_aspect_ws61:
  lis 6, (ws61_shots - 8)@ha
  addi 6, 6, (ws61_shots - 8)@l
1:
  lwzu 5, 8(6)
  cmplwi 5, 0
  beq cs_shot_aspect_ws49
  cmplw 5, 4
  bne 1b
  lhz 5, 4(6)
  cmpw 5, 3
  bne 1b
  lhz 3, 6(6)
  blr
  .size cs_shot_aspect_ws61, . - cs_shot_aspect_ws61

ws61_shots:
  /* the throne hall (me230a.sct) */
  SHOT 230, 0x94418D86, 1212 + CS_TOP /* Enrique speaks to the Empress: the hall is open at the left from 1.22 on */
  SHOT 230, 0x21392C00, 1212 + CS_TOP /* the same, he steps forward */
  SHOT 230, 0x4C4F6113, 1380 /* Fina: no wall beside the first column at the left */
  SHOT 230, 0xCA2B8BA8, 1380 /* the same, the camera moves; as wide as the shot before */
  /* the ship's bridge, the shutters come down (me017e.sct) */
  SHOT 17, 0xCB7101AB, 1530 /* the window's frame ends at the right, at 1.54 near the bottom */
  /* the throne hall falls apart (me250a.sct) */
  SHOT 250, 0xDE9F7A00, 1212 /* no side wall at the right; the original shows a strip of that too, from 1.16 on */
  .long 0
