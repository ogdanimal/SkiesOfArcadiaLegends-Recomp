/* An effect's sheet whose middle lies behind the camera (issue #19: black floor in the Temple of Pyrynn, me109a, key 7A1287F6).
 *
 * eff_putmodel3 takes the view depth of the sheet's middle for its place among the late draws, and TaskRunAll draws late only
 * what has a place below 0. Behind the camera the depth is above 0: the sheet was drawn at once, before the map. A large one
 * still reaches into the picture, and it writes depth, so whatever lies behind it was missing: 160 units of glow just above
 * the floor left the floor black. Now it counts as just as far in front, and draws late as it does in every other shot.
 *
 * Only for a sheet that writes depth. One that doesn't takes nothing away: the map is drawn over it, so it isn't seen, and
 * drawn late it would show up where the game never showed it. That is so in every ship battle (maps 500 to 599: the task turns
 * depth writing off there) and for sheets with bit 0 of word 5 or 0x4000 in word 6 of their numbers. */
  .section .trkcave4_ws61_behind, "ax"

/* In place of stfs f0, 0x20(r25): f0 = the view depth, r25 = the task, r30 = its object. f0, r0, r3, r4 and cr0 aren't used
 * after it. */
  .globl ws_behind
  .type ws_behind, @function
ws_behind:
  lwz 3, 456(30)
  lwz 3, 16(3)      /* the sheet's numbers */
  lwz 0, 20(3)
  andi. 0, 0, 1
  bne 1f
  lwz 0, 24(3)
  andi. 0, 0, 0x4000
  bne 1f
  lis 4, 0x80311AC4@ha      /* the map (area.c's MAP_ID) */
  lwz 4, 0x80311AC4@l(4)
  addi 4, 4, -500
  cmplwi 4, 100
  blt 1f
  fnabs 0, 0
1: stfs 0, 0x20(25)
  blr
  .size ws_behind, . - ws_behind
