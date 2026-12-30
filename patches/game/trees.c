/* ws62: a thing that stands wholly outside the picture is asked for once, not part by part.
 *
 * The game asks for each part of a thing by itself whether it is in the picture, and only after it has worked out the
 * part's matrix (move, up to three turns, size). On the world map the things of nine squares are walked like this in every
 * picture, those with see-through strips twice, and most of them are too far away or behind the eye.
 *
 * Here a thing without a motion is asked for as a whole first: one ball around its origin that holds the balls of all its
 * parts. The game's test asks for one side of the picture after the other, each with a formula in a straight line. So if the
 * big ball is beyond a side, each part's ball is beyond the same one and would have been left out too: nothing that is drawn
 * changes. The parts are counted as if they had been asked (ws_part), since the 60 fps mode knows a part by its number.
 *
 * ws_tree stands in for the calls of fn_80288DE4, the walk, in the four functions that draw a tree and in the storm's
 * (widescreen.json). Nothing is kept from one picture to the next: a thing's parts may move. */
typedef unsigned int u32;

typedef struct {
  const void *vertices, *strips;
  float centre[3], radius;
} Model;

typedef struct Node {
  u32 flags;
  const Model *model;
  float move[3];
  int turn[3];
  float size[3];
  const struct Node *child, *next;
} Node;

/* In a node's flags: */
#define NO_MOVE 1u
#define NO_SIZE 4u
#define HIDDEN 8u
#define NO_CHILD 0x10u
/* 0x100: the game leaves out the children of a part that is outside; the others turn a part in another way. */
#define OTHER 0x1F00u

extern int fn_80288DE4(const Node *tree, int (*draw)(const Model *));
extern int ws_model_outside(const void *model); /* widescreen.c */
extern struct {
  u32 task, count, part;
  const void *model;
} ws_part;                    /* the same */
extern volatile float ws_edge; /* the same */

/* At 0x80002E60, all 0 in a save state of an older build.
 * off: 0 and 1 = every part is asked, as the game does it (0 was "on" in ws62 to ws65: on a phone it gave less than 2 % of the
 * cycles on the world map). 3 = on. 2 = for tests: each thing is judged, but drawn all the same, and wrong
 * counts those judged to be outside that sent a strip or that have another number of parts than counted here (it has to
 * stay 0).
 * farthest_off: 0 and 1 = skin.c looks for a list's farthest vertex anew each time. 3 = once (0 meant that before ws66). */
__attribute__((section(".late_bss_ws62"), used)) volatile struct {
  u32 off, left_out, asked, wrong, farthest_off;
} ws_trees;

#pragma clang section text = ".trkcave6_trees" rodata = ".trkcave6_trees_rodata"

typedef struct {
  float middle, ball; /* the farthest middle of a part from the thing's origin, the largest ball by itself */
  u32 parts;
  const Model *last;
} Reach;

static float ws_size(float v) {
  return v < 0.0f ? -v : v;
}

static float ws_most(const float *v) {
  const float a = ws_size(v[0]), b = ws_size(v[1]), c = ws_size(v[2]);
  const float most = a > b ? a : b;
  return most > c ? most : c;
}

/* Never shorter than the way is, at most 16 % longer. */
static float ws_way(const float *v) {
  return 0.5f * (ws_most(v) + ws_size(v[0]) + ws_size(v[1]) + ws_size(v[2]));
}

/* 0: this thing can't be judged as a whole. Turns don't change how far away a part is. */
static int ws_reach(const Node *node, float at, float size, Reach *reach) {
  for (; node != 0; node = node->next) {
    const u32 flags = node->flags;
    const Model *const model = node->model;
    const float here = (flags & NO_MOVE) ? at : at + size * ws_way(node->move);
    const float inner = (flags & NO_SIZE) ? size : size * ws_most(node->size);

    if (flags & OTHER)
      return 0;
    if (model != 0 && !(flags & HIDDEN)) {
      if (model->radius > 0.0f) {
        const float middle = here + inner * ws_way(model->centre);
        if (middle > reach->middle)
          reach->middle = middle;
        if (model->radius > reach->ball) /* the test takes it as it is, however large the part is drawn */
          reach->ball = model->radius;
        reach->parts++;
        reach->last = model;
      } else if (model->vertices != 0 || model->strips != 0) {
        return 0; /* a skin or a part without a ball: skin.c's */
      }
    }
    if (node->child != 0 && !(flags & NO_CHILD) && !ws_reach(node->child, here, inner, reach))
      return 0;
  }
  return 1;
}

int ws_tree(const Node *tree, int (*draw)(const Model *)) {
  const u32 off = ws_trees.off;
  Reach reach;

  reach.middle = 0.0f;
  reach.ball = 0.0f;
  reach.parts = 0;
  reach.last = 0;
  /* only while the draw state asks for the game's test */
  if (off >= 2 && (*(volatile u32 *)0x80347EEC & 0x100) && ws_reach(tree, 0.0f, 1.0f, &reach) && reach.parts > 1) {
    const float *const m = *(const float *const *)0x80347EB4; /* the thing's matrix, object to view */
    const u32 task = ws_part.task, count = ws_part.count, part = ws_part.part;
    const void *const model = ws_part.model;
    float stretch = 0.0f;
    Model whole;
    u32 counted;
    int i, outside;

    /* never less than the matrix stretches a length, squared (as in skin.c) */
    for (i = 0; i < 3; i++) {
      const int j = i == 2 ? 0 : i + 1, k = i == 0 ? 2 : i - 1;
      const float ii = m[i] * m[i] + m[4 + i] * m[4 + i] + m[8 + i] * m[8 + i];
      const float ij = m[i] * m[j] + m[4 + i] * m[4 + j] + m[8 + i] * m[8 + j];
      const float ik = m[i] * m[k] + m[4 + i] * m[4 + k] + m[8 + i] * m[8 + k];
      const float sum = ii + ws_size(ij) + ws_size(ik);
      if (sum > stretch)
        stretch = sum;
    }
    whole.vertices = 0;
    whole.strips = 0;
    whole.centre[0] = 0.0f;
    whole.centre[1] = 0.0f;
    whole.centre[2] = 0.0f;
    /* half of 1 + s is never less than the root of s */
    whole.radius = 1.002f * (0.5f * (1.0f + stretch) * reach.middle + reach.ball) + 0.1f;
    ws_trees.asked++;
    outside = ws_model_outside(&whole); /* it counted one: now as many as the thing has */
    counted = *(volatile u32 *)&ws_edge != 0 ? ws_part.count + reach.parts - 1 : count; /* 0: nobody counts */
    if (outside && off == 3) {
      if (*(volatile u32 *)&ws_edge != 0) {
        ws_part.count = counted;
        ws_part.part = counted | 0x80000000u;
        ws_part.model = reach.last;
      }
      ws_trees.left_out++;
      return 0;
    }
    /* as if nobody had asked */
    ws_part.task = task;
    ws_part.count = count;
    ws_part.part = part;
    ws_part.model = model;
    if (outside) {
      const u32 sent = *(volatile u32 *)0x80347EF0; /* rises with each strip that is sent */
      const int result = fn_80288DE4(tree, draw);
      ws_trees.left_out++;
      if (*(volatile u32 *)0x80347EF0 != sent || ws_part.count != counted)
        ws_trees.wrong++;
      return result;
    }
  }
  return fn_80288DE4(tree, draw);
}
