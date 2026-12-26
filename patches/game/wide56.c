/* ws56: the last effects that were laid out for a 4:3 picture (found by reading every 2D drawing call, 2026-12-25). The
 * jumps to these are in fullwidth.S; in the original 4:3 picture they go straight to the game's code. */
typedef unsigned int u32;
extern float ws_factor(void); /* the 4:3 part of the picture's width */
extern volatile float ws_edge;
extern float ws_sides[4];
extern void njProjectScreen(void *matrix, const float *point, float *screen);
extern void fn_800A1BA4(float *work, int triangle, u32 order, int flag, float depth);
extern void ws_squeezed_800A1BA4(float *work, int triangle, u32 order, int flag, float depth);
extern void fn_8011D7BC(const float *piece, u32 texture);
extern double fn_802629B0(double y, double x);

#pragma clang section text = ".trkcave4_text" rodata = ".trkcave4_rodata"

/* fn_800A9D24's sprite picture outside ship battles, when it isn't a layer of light (ws_ray_800A1BA4): eleven on the
 * discs reach one side of the picture only, or slide in from outside. They had their 4:3 size, right for them, but
 * were cut at the 4:3 picture's edge, a hard line. Now without the cut (ws52's rule for ship battles), and one that
 * stands still and reached the edge goes on to the wide picture's (a250al02eff2 12367, a flat colour). work: the corners
 * at +0xC, x, y and colour each, in the HUD's units; parameters +0xAC: whether it moves. */
void ws_side_picture(float *work, int triangle, u32 order, int flag, const u32 *parameters, float depth) {
  const int corners = triangle ? 3 : 4;
  float saved[4], low = 1e9f, high = -1e9f, wide;
  int i;
  for (i = 0; i < corners; i++) {
    const float x = saved[i] = work[3 + 3 * i];
    if (x < low)
      low = x;
    if (x > high)
      high = x;
  }
  if ((low <= 1.0f) == (high >= 639.0f)) {
    fn_800A1BA4(work, triangle, order, flag, depth); /* the whole width, or a picture in the middle */
    return;
  }
  wide = 320.0f / ws_factor();
  if (parameters[0xAC / 4] == 0)
    for (i = 0; i < corners; i++) {
      if (saved[i] >= 639.0f && saved[i] < 320.0f + wide)
        work[3 + 3 * i] = 320.0f + wide;
      else if (saved[i] <= 1.0f && saved[i] > 320.0f - wide)
        work[3 + 3 * i] = 320.0f - wide;
    }
  ws_squeezed_800A1BA4(work, triangle, order, flag, depth);
  for (i = 0; i < corners; i++)
    work[3 + 3 * i] = saved[i];
}

/* A piece of the lens flare (three maps): its corners lie around the piece's middle on the screen, as far in x as in y,
 * and go back into 3D from there. In a wide picture a unit of x is wider, so the rings became ovals. The copy that
 * fn_8011D7BC puts into its list gets narrower around its middle; the game's own piece stays as it is. */
void ws_flare_piece_wide(const float *piece, u32 texture) {
  const u32 count = *(const u32 *)0x80346EBC;
  float *copy, middle;
  int i;
  fn_8011D7BC(piece, texture);
  if (*(const u32 *)0x80346EBC == count)
    return; /* the list is full */
  copy = (float *)(*(const u32 *)0x80346EB8 + count * 0x64);
  middle = 0.25f * (copy[0] + copy[6] + copy[12] + copy[18]);
  for (i = 0; i < 24; i += 6)
    copy[i] = middle + (copy[i] - middle) * ws_factor();
}

/* The angle of a piece that points at the picture's middle, from the same units. */
double ws_flare_angle_wide(double y, double x) { return fn_802629B0(y, x / ws_factor()); }

/* Sparks and smoke are left out one by one when they are outside the picture (the result is only used for that): later
 * while the camera turns in the 60 fps mode, as the models (turn.c). */
void ws_project_edge(void *matrix, const float *point, float *screen) {
  njProjectScreen(matrix, point, screen);
  if (ws_edge == 2.0f) {
    const float x = screen[0] - 320.0f, y = screen[1] - 240.0f;
    screen[0] = 320.0f + x / ws_sides[x > 0.0f ? 0 : 1];
    screen[1] = 240.0f + y / ws_sides[y < 0.0f ? 2 : 3];
  }
}
