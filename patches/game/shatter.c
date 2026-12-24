/* Breaking a model into pieces without a stop (Pirates' Wrath).
 *
 * The battle effects MOVE MODEL and PUTMODEL EX can shatter a model: fn_80048654 cuts its triangle
 * strips into single triangles, three corners each, and asks fn_80048B08 for every corner's
 * position. That one walked the model's vertex list from the start each time. In Pirates' Wrath (S-move 0x26)
 * that's 3492 corners from a list of up to 340 vertices, about 561,000 steps in one frame:
 * 33 ms of the console's own time, and the picture stood still for about 70 ms.
 *
 * All vertices of a list are the same size, so the wanted one is one multiplication away. The
 * result is the game's, also for its odd cases: an index that isn't in the list gives 0 and the
 * last vertex's position, an empty list gives 0 and leaves the position alone. */

typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned int u32;

/* Words in one vertex, by chunk type (0x20-0x37) */
#define VERTEX_WORDS ((const u8 *)0x802DF030)

/* object: +4 the model, whose +0 is the vertex chunk: u16 size, type (low byte), count, first index, then the vertices */
__attribute__((section(".trkcave_ws45"))) int model_vertex(const u32 *object, float *position, short index) {
  const u32 *model = (const u32 *)object[1];
  const u16 *chunk;
  const float *vertex;
  u32 type;
  int count, found;

  if (model == 0 || (chunk = (const u16 *)model[0]) == 0)
    return 0;
  type = chunk[1] & 0xFF;
  count = (short)chunk[2];
  if (type < 0x20 || type > 0x37 || count <= 0)
    return 0;
  found = index >= 0 && index < count;
  vertex = (const float *)(chunk + 4) + VERTEX_WORDS[type - 0x20] * (found ? index : count - 1);
  position[0] = vertex[0];
  position[1] = vertex[1];
  position[2] = vertex[2];
  return found;
}
