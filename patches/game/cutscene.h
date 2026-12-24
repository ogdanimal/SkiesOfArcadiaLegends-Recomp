/* For cutscene.c and cutscene_shots.c. No game addresses in here: tools/gamepatch.py translates only the sources for
 * the other discs. */
typedef unsigned int u32;

struct cs_shot {
  u32 key;          /* FNV-1a of the last camera command's words; 0 = none */
  int map;          /* MAP_ID when it ran */
  u32 camera_mode;  /* CAMERA_MODE after it ran */
  u32 offset;       /* its offset from the script's code (for finding it in a script dump) */
  u32 opcode;
  float zoom;       /* the zoom the screen has now (1 = none) */
  int anchor;       /* the listed shot's CS_BOTTOM / CS_TOP, 0 = centred */
  float shift;      /* what cs_apply added to the screen's centre y */
  float screen[3];  /* the game's last screen: centre x, y and distance (0: none yet) */
  u32 test_key;     /* a shot to frame without a rebuild (with test_map and test_aspect) */
  int test_map;
  int test_aspect;  /* per mille */
};
extern struct cs_shot cs_shot;

/* Added to a listed aspect: which edge of the picture stays where the 4:3 picture has it */
#define CS_BOTTOM 10000
#define CS_TOP 20000
