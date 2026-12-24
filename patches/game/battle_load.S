/* The black screen at the start of a battle, shorter.
 *
 * fn_8006DDBC is the task that loads the fighters' data (ma0000.std, mb0540.std, ...) while nothing
 * is on the screen, one file after the other. It runs once a picture and does one step each time
 * (the byte at +0x19): 1 ask for a file, 2 wait for it and take it. The queue behind it (fn_801CBE38)
 * also runs once a picture, after the tasks, and needs one picture to open a file, one to see that it
 * is read and one to hand it over. So each file costs five pictures, however fast it is read.
 *
 * battle_load asks the loader (fn_801C6248) and the queue first, then runs the task, and all of it
 * again in the same picture for as long as the task moves on to another step. It never waits: when
 * the file isn't there yet the step stays the same and the picture goes on, as before. The files are
 * asked for in the same order, one at a time. The queue runs twice: once to see that a file is read,
 * once to hand it over. Only the task that fn_8006DBDC makes (fn_800304DC, the start of a battle). */

    .section .trkcave_ws47, "ax", @progbits
    .globl battle_load_create
    .type battle_load_create, @function
battle_load_create:             /* in place of TaskCreateAfterCurrent(root, fn_8006DDBC) */
    lis     4, battle_load@ha
    addi    4, 4, battle_load@l
    b       TaskCreateAfterCurrent
    .size battle_load_create, . - battle_load_create

    .type battle_load, @function
battle_load:
    stwu    1, -0x10(1)
    mflr    0
    stw     0, 0x14(1)
    stmw    30, 8(1)
    mr      31, 3
1:  bl      fn_801C6248
    bl      fn_801CBE38
    bl      fn_801CBE38
    lbz     30, 0x19(31)
    mr      3, 31
    bl      fn_8006DDBC
    lbz     0, 0x19(31)
    cmpw    0, 30
    bne     1b
    lwz     0, 0x14(1)
    lmw     30, 8(1)
    mtlr    0
    addi    1, 1, 0x10
    blr
    .size battle_load, . - battle_load
