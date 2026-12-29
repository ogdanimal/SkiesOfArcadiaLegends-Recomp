/* The Moon Crystal's glow over the floor of the Temple of Pyrynn (issue #19: black floor in me109a, key 7A1287F6).
 *
 * eff_putmodel3 takes the view depth of the sheet's middle for its place among the late draws, and TaskRunAll draws late only
 * what has a place below 0. Behind the camera the depth is above 0: the sheet was drawn at once, before the floor. A large one
 * still reaches into the picture, and it writes depth, so whatever lies behind it was missing: 160 units of glow just above
 * the floor left the floor black. Now it counts as just as far in front, and draws late as it does in every other shot.
 *
 * Only this one sheet: object 16013 on map 109. Elsewhere the game's order stays, the scenes were made with it. Tried for
 * every sheet that writes depth (2026-12-28), it took a burst of light out of me028c (key 40E9340E) for half a second and a
 * glow out of me250a (1F16A063) for one picture. */
  .section .trkcave4_ws61_behind, "ax"

/* In place of stfs f0, 0x20(r25): f0 = the view depth, r25 = the task, r30 = its object. f0, r0, r3, r4 and cr0 aren't used
 * after it. */
  .globl ws_behind
  .type ws_behind, @function
ws_behind:
  lhz 0, 378(30)    /* the object's number */
  cmplwi 0, 16013
  bne 1f
  lis 4, 0x80311AC4@ha      /* the map (area.c's MAP_ID) */
  lwz 4, 0x80311AC4@l(4)
  cmpwi 4, 109
  bne 1f
  fnabs 0, 0
1: stfs 0, 0x20(25)
  blr
  .size ws_behind, . - ws_behind
