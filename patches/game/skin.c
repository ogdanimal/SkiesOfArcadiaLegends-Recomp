/* ws59: the strips of people who stand outside the picture are left out.
 *
 * The game leaves out a model whose sphere is outside the picture (fn_80288C68), and with it a person's head and hands.
 * A skin has no sphere and was always drawn: in a town about half of the people stand outside the picture, and their
 * skins were up to a third of the scene's strips.
 *
 * A skin is spread over its tree: a node's strip list begins with chunk type 4, which only stores the list's address in a
 * slot (lbl_803458A8), the bones after it write their vertices, and the last bone's list is chunk type 5, which draws
 * the stored list. Every vertex is a mix of points that each lie in one bone's sphere, so when all bones are beyond the
 * same side of the picture (or behind the eye), all of the skin is. Then the slot gets an empty list, right before it is
 * drawn. The bones, their matrices, the vertices and the callbacks run as ever: what a hand holds needs them.
 *
 * The eight functions that draw a model called the game's test only for models with a radius and while the draw state asks
 * for it (bit 0x100 of lbl_80347EEC). Both branches are taken out (widescreen.json), and ws_model_outside asks here.
 *
 * For people in the field (towns, dungeons, cutscenes) the game takes that bit away (lbl_80347530 = 1), so their heads and
 * hands were always drawn as well: the spheres stored for them are too small, 2,763 of 8,232 parts have a vertex outside
 * theirs. Here such a part is judged by its vertices. */
typedef unsigned int u32;
typedef unsigned short u16;

typedef struct {
  u32 *vertices; /* chunks: type (low byte), size in words (high half); count (high half), first; the vertices */
  const u16 *strips;   /* chunks, up to 0x00FF */
  float centre[3], radius;
} Model;

#define ALL 0x1F /* right, left, upper, lower, behind */
/* A person who walks in was just outside in the picture before; the 60 fps mode's in-between needs that skin. */
#define MARGIN 5.0f

/* 0 in a save state of an older build: nothing is left out until the next picture. off = 1: the switch, for tests. */
__attribute__((section(".late_bss_ws59"), used)) volatile struct {
  u32 beyond;      /* the sides all bones of this skin so far are beyond */
  u32 drawn;       /* a stored list was drawn: the skin ends when no slot is open any more */
  u32 parts_out;   /* heads, hands and so on, counted for tests */
  u32 off;
  u32 left_out, seen; /* skins, the same */
} ws_skin;

extern volatile float ws_edge; /* widescreen.c */
extern float ws_sides[4];      /* turn.c */
extern float ws_step;          /* the same */

/* farthest.S: looks for a list's farthest vertex and keeps the distance in the list's end word */
extern float ws_farthest(u32 *list, u32 *end, float zero);
/* trees.c; the last word: 3 = look for it once; else anew each time (ws66) */
extern volatile struct {
  u32 off, left_out, asked, wrong, farthest_off;
} ws_trees;
/* A shape motion writes a model's vertices anew into this buffer in every picture, and copies the end word of the model's
 * own list behind them: a distance kept there isn't theirs. */
#define SHAPE_BUFFER (*(u32 *volatile *)0x80347FB8)

#pragma clang section text = ".trkcave4_ws59" rodata = ".trkcave4_ws59_rodata"

__attribute__((aligned(4))) static const u16 ws_no_strips[2] = {0x00FF, 0x00FF};

/* The sides that all of this node's vertices are beyond, by a sphere around its origin that holds them: the game's form
 * (fn_80288C68), the sides as ws_model_outside has them. */
static u32 ws_node_beyond(u32 *const list) {
  const float *const m = *(const float *const *)0x80347EB4; /* the node's matrix, object to view */
  const float *const block = (const float *)0x80345850;
  const u32 edge = *(volatile u32 *)&ws_edge;
  const float deep = -m[11], margin = MARGIN + ws_step;
  float past[5], slope[5], reach, stretch = 0.0f;
  u32 beyond = 0;
  int i;

  /* the origin first: most nodes are inside, and need no more */
  for (i = 0; i < 5; i++) {
    if (i == 4) {
      past[i] = -deep;
      slope[i] = 1.0f;
    } else {
      const float sign = i & 1 ? -1.0f : 1.0f;
      const float scale = i < 2 ? block[10] : -block[11], at = i < 2 ? m[3] : -m[7];
      float side = sign * block[2 + i];
      if (edge != 0)
        side *= edge == 0x40000000 ? ws_sides[i] : ws_edge;
      if (!(scale > 0.0f) || !(side > 0.0f))
        continue;
      past[i] = sign * scale * at - side * deep;
      slope[i] = scale + side;
    }
    past[i] -= margin * slope[i];
    if (past[i] > 0.0f)
      beyond |= 1u << i;
  }
  if (beyond == 0)
    return 0;

  {
    u32 *end = list;
    while ((*end & 0xFF) != 0xFF)
      end += (*end & 0xFF) == 0 ? 1 : (*end >> 16) + 1;
    if (list == SHAPE_BUFFER)
      *end = 0xFF;
    reach = (*end >> 16) != 0 && ws_trees.farthest_off == 3 ? *(const float *)end : ws_farthest(list, end, 0.0f);
  }
  /* never less than the matrix stretches a length, squared */
  for (i = 0; i < 3; i++) {
    const int j = i == 2 ? 0 : i + 1, k = i == 0 ? 2 : i - 1;
    const float ii = m[i] * m[i] + m[4 + i] * m[4 + i] + m[8 + i] * m[8 + i];
    const float ij = m[i] * m[j] + m[4 + i] * m[4 + j] + m[8 + i] * m[8 + j];
    const float ik = m[i] * m[k] + m[4 + i] * m[4 + k] + m[8 + i] * m[8 + k];
    const float sum = ii + (ij < 0.0f ? -ij : ij) + (ik < 0.0f ? -ik : ik);
    if (sum > stretch)
      stretch = sum;
  }
  reach *= 1.001f * stretch;
  for (i = 0; i < 5; i++)
    if ((beyond & (1u << i)) && !(past[i] * past[i] > reach * slope[i] * slope[i]))
      beyond &= ~(1u << i);
  return beyond;
}

/* The next node begins a skin. Also once a picture (turn.c), should a slot ever stay open. */
void ws_skin_new(void) {
  ws_skin.drawn = 0;
  ws_skin.beyond = ALL;
}

/* A model without a radius is about to be drawn: a bone, or the node that stores or draws a skin's strips. */
void ws_skin_node(const Model *model) {
  const u16 *strips;
  u32 beyond, draws = 0, others = 0;

  if (ws_skin.off == 1)
    return;
  if (ws_skin.drawn && *(volatile u32 *)0x80347F24 == 0)
    ws_skin_new();
  beyond = ws_skin.beyond;
  if (beyond != 0 && model->vertices != 0)
    ws_skin.beyond = beyond &= ws_node_beyond(model->vertices);
  strips = model->strips;
  if (strips == 0)
    return;
  while (*strips != 0x00FF) {
    const u32 type = *strips & 0xFF;
    if (type == 5)
      draws++;
    else if (type != 0)
      others++;
    if (type == 4)
      break; /* the rest is the stored list */
    strips += type < 8 ? 1 : type < 0x10 ? 2 : 2 + strips[1];
  }
  if (draws == 0)
    return;
  ws_skin.drawn = 1;
  ws_skin.seen += draws;
  if (others != 0 || beyond == 0)
    return;
  for (strips = model->strips; *strips != 0x00FF; strips++)
    if ((*strips & 0xFF) == 5)
      ((const u16 **)0x803458A8)[*strips >> 8] = ws_no_strips;
  ws_skin.left_out += draws;
}

/* The draw state doesn't ask for the game's test. People in the field: judged here, 1 = leave this part out. All else (the
 * shattering screen, effects, a fighter's weapon) is drawn as ever, and nothing of a skin in it is left out. */
int ws_skin_untested(const Model *model) {
  const u32 state = *(volatile u32 *)0x80347EEC;
  if (!(state & 0x200) || *(volatile u32 *)0x80347530 != 1) {
    ws_skin.beyond = 0;
    ws_skin.drawn = 1;
    return 0;
  }
  if (!(model->radius > 0.0f)) {
    ws_skin_node(model);
    return 0;
  }
  if (ws_skin.off == 1 || model->vertices == 0 || ws_node_beyond(model->vertices) == 0)
    return 0;
  ws_skin.parts_out++;
  return 1;
}
