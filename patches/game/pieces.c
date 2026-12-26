/* ws59: the screen breaks into pieces at a fight's start: the first one drawn in full, the others with their corners only.
 *
 * fn_80098DA4 draws up to 1,536 pieces a picture, each as an object of its own: 613 bytes, of which the corners are 105,
 * and the same 8 matrix, light and colour loads every time (12,289 a picture). All pieces share them: the game moves the
 * corners itself, so even the matrix is a constant. A piece's polygon list is always material (2513), texture (3408) and
 * one strip (0241), so after the first piece that was really drawn the graphics chip holds all that the next one needs:
 * its sphere is tested, its corners are moved and its strip is sent, as the full way does them. Same draws, same order. */
typedef unsigned int u32;
typedef unsigned short u16;

typedef struct {
  const u32 *vertices;
  const u16 *strips;
  float centre[3], radius;
} Model;

typedef struct {
  u32 flags;
  const Model *model;
} Object;

extern int fn_80287B38(const Object *object);
extern int fn_80287D98(const u32 *vertices, void *out);
extern void fn_802A49F4(const u16 *strip, void *corners, u32 count, u32 zero, float size);
extern int ws_model_outside(const Model *model); /* widescreen.c */

__attribute__((section(".late_bss_ws59"), used)) volatile struct {
  u32 set_up;      /* this picture has a piece drawn in full */
  u32 off;         /* 1: every piece in full, as the game does it (tests) */
  u32 full, short_; /* pieces, counted for tests */
} ws_pieces;

/* In place of fn_80098DA4's li r30, 0 (its piece counter), once a picture. */
__asm__(".pushsection .trkcave4_ws59, \"ax\"\n"
        "  .globl ws_pieces_start\n"
        "  .type ws_pieces_start, @function\n"
        "ws_pieces_start:\n"
        "  li 30, 0\n"
        "  lis 3, ws_pieces@ha\n"
        "  stw 30, ws_pieces@l(3)\n"
        "  blr\n"
        "  .size ws_pieces_start, . - ws_pieces_start\n"
        ".popsection\n");

/* In place of its call of fn_80287B38. */
__attribute__((section(".trkcave4_ws59"))) int ws_piece(const Object *object) {
  const Model *const model = object->model;
  void *corners;

  if (!ws_pieces.set_up || ws_pieces.off == 1) {
    const u32 before = *(volatile u32 *)0x80347EF0; /* rises with each strip that is sent */
    const int result = fn_80287B38(object);
    ws_pieces.set_up = *(volatile u32 *)0x80347EF0 != before;
    ws_pieces.full++;
    return result;
  }
  if (ws_model_outside(model))
    return -1;
  corners = *(void *volatile *)0x80347EFC;
  fn_80287D98(model->vertices, corners);
  fn_802A49F4(model->strips + 11, corners, model->strips[10], 0, 65.0f);
  ws_pieces.short_++;
  return 0;
}
