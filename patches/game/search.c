/* ws61: the search for one joint of a model passes over the branches that can't hold it.
 *
 * fn_8009E9D8 looks for joint number n of a model (where a beam starts, where a hand is). It walks the tree in drawing
 * order and builds the matrices and lights of every joint on its way, up to 40% of a picture's work in a ship battle's
 * close-up. A joint's place needs only its own ancestors. So before the search goes into a child or on to a sibling,
 * that branch's joints are counted here: if the wanted one isn't among them, the search's counter and its place in the
 * motion move on by that many joints, as if it had walked them, and the next sibling's turn comes. The joint found, its
 * points, the counter and the motion's place at the end are the same.
 *
 * Both places load r3 (the child, the sibling) and test it for 0 next, so they become calls: the link register is in the
 * search's frame. r28 holds n, r31 the joint. A search that found its joint doesn't come here. */
typedef unsigned int u32;
typedef unsigned short u16;

typedef struct Joint {
  u32 _0[11];
  struct Joint *child, *next; /* 0x2C, 0x30 */
} Joint;

#define COUNT (*(volatile u32 *)0x80346CF8)  /* joints passed so far */
#define PLAIN (*(volatile u32 *)0x80346CFC)  /* not 0: without a motion */
#define MOTION (*(volatile u32 *)0x80316940) /* the motion's place: 8 * STRIDE bytes a joint */
#define STRIDE (*(volatile u16 *)0x8034789C) /* 1 to 4, else the place stays (fn_80006CE0) */

#pragma clang section text = ".trkcave5"

__asm__(".pushsection .trkcave5, \"ax\"\n"
        "  .globl ws_search_child\n"
        "  .type ws_search_child, @function\n"
        "ws_search_child:\n"
        "  lwz 3, 0x2C(31)\n"
        "  mr 4, 28\n"
        "  b ws_search_skip\n"
        "  .size ws_search_child, . - ws_search_child\n"
        "  .globl ws_search_sibling\n"
        "  .type ws_search_sibling, @function\n"
        "ws_search_sibling:\n"
        "  lwz 3, 0x30(31)\n"
        "  mr 4, 28\n"
        "  b ws_search_skip\n"
        "  .size ws_search_sibling, . - ws_search_sibling\n"
        ".popsection\n");

/* The joints of this branch; when there are more than `most`, any number above it (the count stops there). */
static u32 ws_search_joints(const Joint *joint, u32 most) {
  u32 n = 1;
  for (joint = joint->child; joint && n <= most; joint = joint->next)
    n += joint->child ? ws_search_joints(joint, most - n) : 1; /* most have no child: no call for them */
  return n;
}

/* The first of these siblings whose branch holds joint `want`, or 0. */
__attribute__((used)) const Joint *ws_search_skip(const Joint *joint, u32 want) {
  for (; joint; joint = joint->next) {
    const u32 most = want - COUNT, n = ws_search_joints(joint, most); /* (past it: most is huge, all is passed over) */
    if (n > most)
      break;
    COUNT += n;
    if (!PLAIN && STRIDE - 1u < 4)
      MOTION += 8 * STRIDE * n;
  }
  return joint;
}
