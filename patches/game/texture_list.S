/* Finding a loaded texture by its name without a stop (the start of a ship battle).
 *
 * fn_80227810 loads a model's textures. For each it walks the list of all loaded textures from the
 * start and has fn_801E1098 compare the names letter by letter, turning every letter of both to
 * lower case. A ship battle's models ask thousands of times, in a list of up to 294: 420 ms of the
 * console's own time while the picture is black.
 *
 * Almost all names are eight letters, and the last four tell them apart (f0000024, ts002015). The
 * list's names are lower case already (fn_80227810 and fn_80227AF0 see to it when they add one). So
 * letters 5 to 8 are looked at first, all four at once, and only a texture that has them goes to
 * the game's own comparison, which decides as before. A shorter name has every texture compared.
 *
 * The call replaced is the comparison in the walk: r3 is the list's first texture (its name first,
 * the next one at +0x30), r4 the name. It walks the whole list and moves the walk's own place, r24:
 * to the texture found (returns 0), or to the last one (returns 1, and the game's loop ends).
 * fn_801E1098 changes only r0, r3 to r7 and cr0, so the rest is kept in r8 to r10 and cr7. */

    .section .trkcave_ws46, "ax", @progbits
    .globl texture_named
    .type texture_named, @function
texture_named:
    mflr    8
    mr      10, 4
    li      6, 0
1:  lbzx    5, 10, 6
    cmpwi   7, 5, 0
    beq     7, 3f               /* shorter than eight letters: cr7 "equal" */
    addi    7, 5, -0x41
    cmplwi  7, 25
    bgt     2f
    addi    5, 5, 0x20
2:  rlwimi  5, 9, 8, 0, 23      /* the last four letters so far */
    mr      9, 5
    addi    6, 6, 1
    cmpwi   6, 8
    blt     1b
3:  mr      24, 3
    beq     7, 4f
    lwz     0, 4(24)
    cmpw    0, 9
    bne     5f
4:  mr      3, 24
    mr      4, 10
    bl      fn_801E1098
    cmpwi   3, 0
    beq     6f
5:  lwz     3, 0x30(24)
    cmpwi   3, 0
    bne     3b
    li      3, 1
6:  mtlr    8
    blr
    .size texture_named, . - texture_named
