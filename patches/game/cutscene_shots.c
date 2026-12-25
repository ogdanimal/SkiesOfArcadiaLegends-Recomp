/* The cutscene shots with a frame of their own in widescreen (issue #10); how it works is in cutscene.c. */
#include "cutscene.h"

/* The widest picture aspect (per mille) each listed shot can show; 0 = any. The original's own picture is
 * 1212 (4/3 x 640/704), not 1333: a tenth of the width less. Plus CS_BOTTOM: the
 * shot keeps its bottom edge where the 4:3 picture has it and loses only the top (CS_TOP: the
 * reverse), by moving the screen's centre. An if-chain, not a table: constants would go in the full
 * low-memory gap, and a save state brings back old data. */
/* In the fourth area since ws49 (cave.ld), and in a file of its own: no older code or constant moves. */
#define SHOT(k, aspect) if (key == (k)) return (aspect)
__attribute__((section(".trkcave_ws49_shots"), used)) int cs_shot_aspect_ws49(int map, u32 key) {
  if (cs_shot.test_aspect > 0 && map == cs_shot.test_map && key == cs_shot.test_key)
    return cs_shot.test_aspect;
  if (map == 201) { /* the opening (me201a.sct) */
    SHOT(0xF62BE063, 1550); /* Fina's ship heads for the horizon: the Valuan ship's side waits at 1.6 */
    SHOT(0x90763369, 1360 + CS_BOTTOM); /* up at the Valuan ship's bridge: its decks end at 1.38 */
    SHOT(0xE6946063, 1380); /* Fina's ship by the moon: the Valuan ship waits just past the right at 1.40 */
  }
  if (map == 202) /* the Moon Stone night on the lookout (me202a.sct) */
    SHOT(0xA5940371, 1212 + CS_TOP); /* Aika and Vyse go down out of sight just past the original's right edge */
  if (map == 2) { /* Fina meets Vyse's mother (me002a.sct) */
    SHOT(0x8AC90369, 1720 + CS_BOTTOM); /* the room from above: the sky over the wall at the top */
    SHOT(0x6C4DA063, 1410); /* Fina: the wall ends at the right, a tree outside */
    SHOT(0xE6C26BF1, 1212); /* Aika comes in: the wall ends at the left */
  }
  if (map == 4) { /* Sailors' Island (me004a.sct) */
    SHOT(0x1FDBB706, 1430); /* the ship parts shop: its wall ends at the right, sky */
    SHOT(0xD534C57B, 1300); /* the item shop: the same, from 1.315 */
    SHOT(0x27ADDD87, 1510); /* the weapon shop: its wall ends at the left */
    SHOT(0x47FBD53B, 1212); /* the guild: the merchant who speaks isn't at his table yet */
  }
  if (map == 5) /* Lower Valua, after the inn (me005b.sct) */
    SHOT(0x89AFA137, 1480); /* the platform: Marco, out of the 4:3 picture, runs on the spot at the left from 1.535 */
  if (map == 101) /* Alfonso tells of the Empress (me101c.sct) */
    SHOT(0x884CA063, 1650); /* Vyse stands ready at the right at 1.69 */
  if (map == 106) { /* the Coliseum (me106b.sct) */
    SHOT(0x16BF8450, 1212); /* the crew against the guards: the stands end at the left */
    SHOT(0x25416EAA, 1340 + CS_BOTTOM); /* Vyse takes a bow: the ground ends at the top left */
  }
  if (map == 121) { /* Mount Kazai, before the fight at the bottom (me121d.sct) */
    SHOT(0xD1BBC2AF, 1480); /* over the pool: a sheet of light ends at the left at 1.51 */
    SHOT(0xB7AF7D73, 1480); /* and the camera's way down from there */
  }
  if (map == 230) { /* Fina before the Empress (me230a.sct) */
    SHOT(0xB34AA063, 1333); /* Fina and Galcian from below: no wall at the left */
    SHOT(0xAE9A2C00, 1333);
  }
  if (map == 253) /* Galcian has the gates closed (me253a.sct) */
    SHOT(0xA6C311B4, 1430); /* the wall behind him ends at the left */
  return 0;
}
