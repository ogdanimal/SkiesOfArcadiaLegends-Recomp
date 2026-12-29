/* ws63: the list of cutscene shots is asked from the program, and a shot can leave somebody out.
 *
 * Beside the original's picture stand people and things that nobody was to see: one runs on the spot, one appears out of
 * nothing, one is put away. A wide picture shows them. A shot framed narrower (cutscene.c) hides them, but takes the wide
 * picture away too. When somebody is never in the original's picture in a shot, not drawing him there is enough.
 *
 * Everybody a script brings on acts through a copy of his, drawn by fn_8015F3B0, which has two calls, both in fn_8015E600
 * (the scene's work of one person in a frame). cs_person stands in for both. Somebody left out is drawn with the opacity
 * the game itself gives to one it has faded out: nothing is sent, and his motion goes on, so the scene keeps its time and
 * the next shot has him in the pose it should.
 *
 * The program (standalone/src/shots.cpp) holds the lists. The five words lie where the console has no hardware. */
#include "cutscene.h"

#pragma clang section text = ".trkcave6_asks"

#define ASK ((volatile u32 *)0xCC007000) /* map, shot, -> frame; number, -> left out */

/* as in cutscene.c */
#define CAMERA_MODE (*(volatile u32 *)0x80311970)
#define CAMERA_EYE (*(volatile u32 *)(0x80311970 + 8))
#define SCRIPT_EYE (0x8030CEA0 + 0x18FC)
#define GAME_MODE (*(volatile u32 *)0x803475CC)
#define MAP_ID (*(volatile int *)0x80311AC4)

#define EVENT_RUNS (*(volatile u32 *)0x80347444)             /* 1 = who isn't in the scene holds his motion */
#define PLAYER (*(const unsigned char *const volatile *)0x80347450) /* the player's actor */

/* An actor and his copy */
#define OPACITY(actor) (*(volatile u32 *)((actor) + 0x1C)) /* a float: 0 = as the model is, -1 = gone */
#define NUMBER(actor) (*(const unsigned short *)((actor) + 0x17A))
#define SCENE(actor) (*(const unsigned char *const *)((actor) + 0x1D8))
#define OWN_WAY(scene) (*(const u32 *)((scene) + 0x260)) /* a way of drawing the script chose; 0 = the normal one */
#define GONE 0xBF800000u

extern float ws_factor(void);
extern int cs_shot_aspect_ws61(int map, u32 key);
extern void fn_8015F3B0(unsigned char *copy, const unsigned char *scene); /* draws a copy, its shadow, what it holds */
extern void fn_80118948(unsigned char *copy);                             /* draws the model alone and moves it on */

/* cutscene.c asks once a frame, and when the camera is set: from then on this is the shot in the picture. */
__attribute__((used)) int cs_shot_asked(int map, u32 key) {
  u32 aspect;
  ASK[0] = (u32)map;
  ASK[1] = key;
  aspect = ASK[2];
  if (aspect == 0)
    return cs_shot_aspect_ws61(map, key);
  return aspect == 0xFFFF ? 0 : (int)aspect;
}

static int cs_left_out(const unsigned char *copy, const unsigned char *scene) {
  const unsigned char *player;
  if (cs_shot.key == 0 || GAME_MODE != 6 || CAMERA_EYE != SCRIPT_EYE || CAMERA_MODE != cs_shot.camera_mode ||
      MAP_ID != cs_shot.map || ws_factor() >= 1.0f)
    return 0;
  player = PLAYER;
  ASK[3] = player != 0 && SCENE(player) == scene ? 0xFFFF : NUMBER(copy);
  return ASK[4] != 0;
}

__attribute__((used)) void cs_person(unsigned char *copy, const unsigned char *scene) {
  u32 opacity, event;
  if (copy == 0 || !cs_left_out(copy, scene)) {
    fn_8015F3B0(copy, scene);
    return;
  }
  opacity = OPACITY(copy);
  OPACITY(copy) = GONE;
  if (OWN_WAY(scene) != 0) {
    fn_8015F3B0(copy, scene);
  } else {
    /* As fn_8015F3B0 does it, without the shadow and what he holds: with something in his hand it would stop before the
     * model, and his motion with it. */
    event = EVENT_RUNS;
    EVENT_RUNS = 0;
    fn_80118948(copy);
    EVENT_RUNS = event;
  }
  OPACITY(copy) = opacity;
}
