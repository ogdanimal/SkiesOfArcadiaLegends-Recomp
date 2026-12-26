/* ws60: a model that breaks (Pirates' Wrath): the first shard drawn in full, the others with their corners only.
 *
 * fn_80047A68 draws up to 888 shards a picture, each as an object of its own: about 4,100 instructions and 409 bytes, of
 * which only the matrix and the corners differ from shard to shard. After one shard drawn in full the graphics chip holds
 * all that the next one needs, as long as the texture stays: then only its matrix and its corners are sent, straight
 * from the list, without the heap block between. The loop stays the game's: it writes the strength, pushes, moves, turns
 * and pops. Same draws, same order.
 *
 * r28, which the loop uses for the heap block alone, holds the last shard drawn in full (0: none in this call). */
  .section .trkcave3_ws60, "ax"

/* In place of li r30, 0 before the loop. */
  .globl ws_shards_start
  .type ws_shards_start, @function
ws_shards_start:
  li 30, 0
  li 28, 0
  blr
  .size ws_shards_start, . - ws_shards_start

/* In place of the loop's two light refreshes: both work from the matrix before the shard's own, the same for all. */
  .globl ws_shard_light1
  .type ws_shard_light1, @function
ws_shard_light1:
  cmpwi 28, 0
  bnelr
  b fn_80286EE8
  .size ws_shard_light1, . - ws_shard_light1

  .globl ws_shard_light2
  .type ws_shard_light2, @function
ws_shard_light2:
  cmpwi 28, 0
  bnelr
  b fn_8028B498
  .size ws_shard_light2, . - ws_shard_light2

/* In place of the two calls that free the heap block: after a shard with texture coordinates, and after one without. */
  .globl ws_shard_full
  .type ws_shard_full, @function
ws_shard_full:
  mr 28, 31
  b fn_801E17E0
  .size ws_shard_full, . - ws_shard_full

  .globl ws_shard_plain
  .type ws_shard_plain, @function
ws_shard_plain:
  li 28, 0
  b fn_801E17E0
  .size ws_shard_plain, . - ws_shard_plain

/* In place of lwz r0, 8(r31), once the shard is moved and turned. cr0: eq, it has no texture coordinates (the game's own
 * branch follows); lt, draw it in full; gt, drawn here (the word after the call branches to the pop).
 * The loop's scratch words at 8(r1) to 31(r1) are free here. */
  .globl ws_shard
  .type ws_shard, @function
ws_shard:
  lwz 11, 8(31)
  cmpwi 11, 0
  beqlr
  cmpwi 28, 0
  beq 1f
  lwz 3, 16(28)
  lwz 4, 16(31)
  cmpw 3, 4
  beq 2f
1:
  li 0, -1
  cmpwi 0, 0
  blr
2:
  mflr 0
  stw 0, 24(1)
  lis 3, 0x80347EB4@ha
  lwz 3, 0x80347EB4@l(3)
  li 4, 3
  bl fn_80252100          /* GXLoadPosMtxImm */
  li 3, 0x98
  li 4, 0
  lwz 5, 12(31)
  bl fn_8024E478          /* GXBegin */
  lwz 0, 12(31)
  mtctr 0
  lwz 9, 0(31)
  lwz 10, 4(31)
  lwz 11, 8(31)
  lis 8, 0xCC01
  lis 3, 0x803486A8@ha
  lfd 1, 0x803486A8@l(3)  /* 0x4330000080000000 */
  lis 3, 0x803486C4@ha
  lfs 2, 0x803486C4@l(3)  /* 1 / 255 */
  lis 0, 0x4330
  stw 0, 8(1)
3:
  lwz 3, 0(9)
  lwz 4, 4(9)
  lwz 5, 8(9)
  addi 9, 9, 12
  lwz 6, 0(10)
  addi 10, 10, 4
  rotlwi 6, 6, 8
  stw 3, -32768(8)
  stw 4, -32768(8)
  stw 5, -32768(8)
  stw 6, -32768(8)
  lha 3, 0(11)
  lha 4, 2(11)
  addi 11, 11, 4
  xoris 3, 3, 32768
  stw 3, 12(1)
  lfd 0, 8(1)
  fsubs 0, 0, 1
  fmuls 0, 2, 0
  stfs 0, -32768(8)
  xoris 4, 4, 32768
  stw 4, 12(1)
  lfd 0, 8(1)
  fsubs 0, 0, 1
  fmuls 0, 2, 0
  stfs 0, -32768(8)
  bdnz 3b
  mfmsr 3                 /* interrupts off and on once a shard, as the heap calls of the way in full do: a due */
  rlwinm 4, 3, 0, 17, 15  /* one gets in here, and the recompiled code comes back to its scheduler (in Europe the */
  mtmsr 4                 /* loop ran on for 43,000 cycles, and the screen's refreshes came late) */
  mtmsr 3
  lwz 0, 24(1)
  mtlr 0
  li 0, 1
  cmpwi 0, 0
  blr
  .size ws_shard, . - ws_shard
