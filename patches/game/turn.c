/* ws56: what the last picture had at its edge is drawn in a fast turn too, for the frontend's 60 fps mode.
 *
 * A picture halfway between two views shows a bit of what only the first one had at its edge (widescreen.c,
 * ws_model_outside). The frontend can only say how fast the camera turned until the picture before: a fight's camera
 * goes from standing still to 40 degrees a picture at once, and a wall was missing in the first in-between. So the
 * patch looks itself, right after the game has built a picture's view and before anything is drawn with it: the corners
 * of the in-between furthest from this picture, seen from this picture's view, say how much wider each side has to be.
 *
 * The view is the bottom of Ninja's matrix stack, 3 rows of 4, looking along -z. lbl_80345850: +8 to +0x14 the
 * view's right, left, upper and lower side at depth 1, +0x28 and +0x2C the x and the y scale they're multiplied with
 * (the y one is negative). */
typedef unsigned int u32;

/* The frontend's part, at a fixed address: share = how far back the furthest in-between lies (0: no in-betweens),
 * picture = the number of the picture, one more at the end of each. able tells the frontend that this code is there. */
__attribute__((section(".ws_turn"), used)) volatile struct {
  float share;
  u32 picture;
  u32 able;
} ws_turn;

__attribute__((section(".late_bss_ws56"), used)) static struct {
  u32 picture; /* the number of the picture this view belongs to */
  float view[12];
} ws_last;
/* How much wider the right, left, upper and lower side are for the test, while ws_edge is WS_TURNED. */
__attribute__((section(".late_bss_ws56"), used)) float ws_sides[4];

/* ws59: how much further away a model may stand for the test, because the eye itself moved: a wall beside it comes into the
 * in-between even without a turn (a fast shot in a small room, at 60 fps). 0 at another shot. */
__attribute__((section(".late_bss_ws59"), used)) float ws_step;

extern volatile float ws_edge; /* widescreen.c */
#define WS_TURNED 2.0f
#define WIDEST 4.0f

#pragma clang section text = ".trkcave4_text" rodata = ".trkcave4_rodata"

extern void ws_skin_new(void); /* skin.c */

static void ws_view_built(void) {
  const float *const view = *(const float *const *)0x80347EB0;
  const float *const block = (const float *)0x80345850;
  const float share = ws_turn.share;
  const u32 picture = ws_turn.picture;
  float q[3][3], cosine;
  int a, b, i;

  ws_turn.able = 1;
  ws_skin_new();
  ws_step = 0.0f;
  if (share > 0.0f && ws_edge > 0.0f && ws_last.picture + 1 == picture && block[10] > 0.0f && block[11] < 0.0f) {
    /* from the last view's directions to this one's */
    for (a = 0; a < 3; a++)
      for (b = 0; b < 3; b++)
        q[a][b] = view[a * 4] * ws_last.view[b * 4] + view[a * 4 + 1] * ws_last.view[b * 4 + 1] +
                  view[a * 4 + 2] * ws_last.view[b * 4 + 2];
    cosine = 0.5f * (q[0][0] + q[1][1] + q[2][2] - 1.0f);
    if (cosine > 0.5f) {
      /* the eye's way, at most: the longest of the three plus half the others; 1.16: the sphere test's own slack */
      float most = 0.0f, sum = 0.0f;
      for (a = 0; a < 3; a++) {
        float d = view[a * 4 + 3] - q[a][0] * ws_last.view[3] - q[a][1] * ws_last.view[7] - q[a][2] * ws_last.view[11];
        if (d < 0.0f)
          d = -d;
        sum += d;
        if (d > most)
          most = d;
      }
      sum = 0.5f * (most + sum);
      if (sum > 0.5f && sum < 150.0f) {
        ws_step = 1.16f * share * sum;
        if (cosine >= 0.9999985f) {
          for (i = 0; i < 4; i++)
            ws_sides[i] = ws_edge;
          ws_edge = WS_TURNED;
        }
      }
    }
    /* from 0.1 degrees on; over 60 it's another shot */
    if (cosine < 0.9999985f && cosine > 0.5f) {
      float side[4];
      for (i = 0; i < 4; i++)
        side[i] = 1.0f;
      for (i = 0; i < 4; i++) {
        const int across = i & 1, up = 2 + (i >> 1);
        const float x = block[2 + across] / block[10], y = block[2 + up] / block[11];
        /* the corner's direction, its share of the way back (a straight way: never less than the turn itself) */
        const float cx = x + share * (q[0][0] * x + q[0][1] * y - q[0][2] - x);
        const float cy = y + share * (q[1][0] * x + q[1][1] * y - q[1][2] - y);
        float deep = 1.0f - share * (q[2][0] * x + q[2][1] * y - q[2][2] + 1.0f);
        float wide;
        if (deep < 0.2f)
          deep = 0.2f;
        for (a = 0; a < 4; a++) {
          const float at = a < 2 ? cx * block[10] : cy * block[11];
          wide = block[2 + a] != 0.0f ? 1.02f * at / (deep * block[2 + a]) : 1.0f;
          if (wide > side[a])
            side[a] = wide > WIDEST ? WIDEST : wide;
        }
      }
      for (i = 0; i < 4; i++)
        ws_sides[i] = side[i];
      ws_edge = WS_TURNED;
    }
  }
  for (i = 0; i < 12; i++)
    ws_last.view[i] = view[i];
  ws_last.picture = picture;
}

/* In place of the only call of fn_8022D384 (the camera manager: towns, dungeons, cutscenes, ship battles, the world map) and
 * of the fight's call of fn_8022B960, both of which build the view. */
extern u32 fn_8022D384(u32 a, u32 b, u32 c);
extern u32 fn_8022B960(u32 a, u32 b, u32 c);

u32 ws_view_field(u32 a, u32 b, u32 c) {
  const u32 r = fn_8022D384(a, b, c);
  ws_view_built();
  return r;
}

u32 ws_view_fight(u32 a, u32 b, u32 c) {
  const u32 r = fn_8022B960(a, b, c);
  ws_view_built();
  return r;
}
