/* Cutscene framing in widescreen (issue #10) for Skies of Arcadia Legends (GEAE8P, USA Rev 0).
 *
 * Built into the DOL with widescreen.c by tools/gamepatch.py (spec: widescreen.json). The cutscenes
 * are scripted field scenes, and some shots stand on set pieces built only as wide as the 4:3
 * camera sees (the opening's look up at the Valuan ship's bridge: its side decks end in mid-air
 * past the 4:3 edges). widescreen.c widens every shot; a shot listed in cs_shot_aspect instead
 * shows no more than the picture aspect it lists, by a longer screen distance (a zoom), so the 16:9
 * picture keeps the sides that exist and loses some of the top and bottom.
 *
 * Which shot is up: the script VM (handler table lbl_802F7940, 12 bytes per opcode, the handler
 * third; a context's PC at +0x1C points at the opcode word, and the handler moves it past the
 * instruction) runs the camera commands through the stubs in cutscene.S (redirect_pointers, and
 * cs_frame every frame, because a save state brings back the table of the build it was made with). After a
 * command, the shot is the map and an FNV-1a hash of the command's words, with the camera mode
 * (lbl_80311970 +0) it left; the shot ends when another camera command runs, the map changes, or
 * the camera leaves that mode or the scripts' eye (the field camera after a cutscene). Command words, unlike their
 * place in the script, are the same wherever the script moves.
 *
 * The zoom: the camera manager sets Ninja's screen every frame, through njSetScreen (distance and
 * centre) or njSetPerspective (fn_802992F8: the distance from the lens angle, fn_8028BAEC); both go
 * through cs_set_*, which keep the game's distance and centre and set the screen again with the
 * distance times the zoom (njSetScreen reads only those). Hor+ widening shows tan(half width) in proportion to the picture aspect, so a
 * shot allowed aspect A in a picture of aspect D > A takes the distance times D / A.
 *
 * Finding a shot's hash: play to it and read cs_shot (patches.txt has its address): key, map,
 * the command's offset in the script and its opcode. Poking key, map and an aspect (per mille)
 * into cs_shot.test_* frames that shot without a rebuild. */

#include "cutscene.h"

#define TRK_CAVE __attribute__((section(".trkcave")))

/* lbl_802F7940: the script VM's handlers, 12 bytes per opcode (flags, argument info, handler). */
#define SCRIPT_HANDLERS ((volatile u32 *)0x802F7940)
#define SCRIPT_BASE (*(volatile u32 *)0x8030CEA0) /* lbl_8030CEA0 +0: the loaded script's code */
#define CAMERA_MODE (*(volatile u32 *)0x80311970) /* lbl_80311970 +0: the camera manager's mode */
/* +8: the eye the manager uses. The field camera leaves the mode as the scripts do, but not this. */
#define CAMERA_EYE (*(volatile u32 *)(0x80311970 + 8))
#define SCRIPT_EYE (0x8030CEA0 + 0x18FC)
#define GAME_MODE (*(volatile u32 *)0x803475CC)   /* 6 = field (towns, dungeons, cutscenes) */
#define MAP_ID (*(volatile int *)0x80311AC4)

extern void njSetScreen(const float *screen);
extern void njSetPerspective(int angle);
#define NJ_SCREEN ((volatile float *)0x80345878) /* lbl_80345878: centre at [2] / [3], distance [6] */
extern float ws_factor(void);


/* After every older build's data, so their states hold zeros here (cave.ld). */
__attribute__((section(".late_bss_ws29"), used)) struct cs_shot cs_shot;

/* The list (cutscene_shots.c) was here, in ".trkcave_late", from ws32 to ws48. A jump and as many bytes stay, so no
 * code after it moves: a save state brings back addresses. */
__asm__(".section .trkcave_late,\"ax\",@progbits\n"
        "cs_shot_list:\n  b cs_shot_aspect_ws49\n"
        /* ws54: cutscene_order.S's moves, in those bytes. r3 the camera command, r4 the row, r5 the Sleep, r7 and r8 the
         * row's moves and their end, r9 the block's end. A move turns the a words at r5 behind the b after them. */
        "  .global cs_order_move\n"
        "cs_order_move:\n"
        "  lbz 10, 0(7)\n  lbz 11, 1(7)\n"
        "  add 12, 10, 11\n  slwi 12, 12, 2\n  add 12, 12, 5\n  addi 12, 12, -4\n" /* the last of the a + b words */
        "  slwi 11, 11, 2\n  mtctr 10\n"
        "1:  lwz 0, 0(5)\n  mr 6, 5\n" /* a times: the first word to the end */
        "2:  lwzu 10, 4(6)\n  stw 10, -4(6)\n  cmplw 6, 12\n  blt 2b\n"
        "  stw 0, 0(12)\n  bdnz 1b\n"
        "  add 5, 5, 11\n  addi 7, 7, 2\n  cmplw 7, 8\n  blt cs_order_move\n"
        "  lbz 0, 5(4)\n  andi. 0, 0, 0x80\n  beqlr\n" /* an If before the moved words: nearer to its other branch */
        "  lwz 0, -4(9)\n  subf 0, 11, 0\n  stw 0, -4(9)\n  blr\n"
        "  .space 148 - (. - cs_shot_list)\n  .text\n");
int cs_shot_list(int map, u32 key);
static inline int cs_shot_aspect(int map, u32 key) {
  const int aspect = cs_shot_list(map, key);
  if (aspect < 0) /* never; with this, cs_zoom stays byte for byte as it was */
    __builtin_unreachable();
  return aspect;
}

TRK_CAVE static float cs_zoom(void) {
  const float factor = ws_factor();
  int aspect;
  float zoom;
  if (cs_shot.key == 0 || factor >= 1.0f || GAME_MODE != 6 || MAP_ID != cs_shot.map ||
      CAMERA_MODE != cs_shot.camera_mode || CAMERA_EYE != SCRIPT_EYE)
    return 1.0f;
  aspect = cs_shot_aspect(cs_shot.map, cs_shot.key);
  cs_shot.anchor = aspect / CS_BOTTOM * CS_BOTTOM;
  aspect -= cs_shot.anchor;
  if (aspect <= 0)
    return 1.0f;
  /* The picture's aspect over the allowed one: widescreen.c's GAME_DISPLAY_ASPECT / factor, over
   * aspect / 1000. */
  zoom = (4.0f / 3.0f * 640.0f / 704.0f * 1000.0f) / (factor * aspect);
  return zoom > 1.0f ? zoom : 1.0f;
}

/* Sets the game's last screen again with the zoom the shot has now. */
TRK_CAVE static void cs_apply(void) {
  float screen[8];
  cs_shot.zoom = cs_zoom();
  screen[2] = cs_shot.screen[0];
  screen[3] = cs_shot.screen[1];
  screen[6] = cs_shot.screen[2] * cs_shot.zoom;
  /* The edge kept stays as far below (or above) the centre, in the scene, as before the zoom. */
  cs_shot.shift = 0.0f;
  if (cs_shot.anchor == CS_BOTTOM)
    cs_shot.shift = -cs_shot.screen[1] * (cs_shot.zoom - 1.0f);
  else if (cs_shot.anchor == CS_TOP)
    cs_shot.shift = cs_shot.screen[1] * (cs_shot.zoom - 1.0f);
  screen[3] += cs_shot.shift;
  njSetScreen(screen);
}

TRK_CAVE void cs_set_screen(const float *screen) {
  cs_shot.screen[0] = screen[2];
  cs_shot.screen[1] = screen[3];
  cs_shot.screen[2] = screen[6];
  cs_apply();
}

/* njSetPerspective leaves the centre as it is: the game's, plus the shift cs_apply made. */
TRK_CAVE void cs_set_perspective(int angle) {
  njSetPerspective(angle);
  cs_shot.screen[0] = NJ_SCREEN[2];
  cs_shot.screen[1] = NJ_SCREEN[3] - cs_shot.shift;
  cs_shot.screen[2] = NJ_SCREEN[6];
  cs_shot.zoom = 1.0f;
  if (cs_zoom() != 1.0f || cs_shot.shift != 0.0f)
    cs_apply();
}

/* After a camera command (cutscene.S): the shot it starts, if it moved the PC past itself. */
TRK_CAVE void cs_note(const unsigned char *context, u32 pc) {
  const u32 end = *(const volatile u32 *)(context + 0x1C);
  const u32 *word;
  u32 hash = 2166136261u;
  if (end <= pc || end - pc > 0x100)
    return;
  if (*(const u32 *)pc == 0x7D) /* "stop": the camera stays where it is until the next command, so does the shot */
    return;
  for (word = (const u32 *)pc; (u32)word < end; word++) {
    hash ^= *word;
    hash *= 16777619u;
  }
  cs_shot.key = hash ? hash : 1;
  cs_shot.map = MAP_ID;
  cs_shot.camera_mode = CAMERA_MODE;
  cs_shot.offset = pc - SCRIPT_BASE;
  cs_shot.opcode = *(const u32 *)pc;
  /* The zoom waits for cs_frame: the scripts run after the camera manager, so this frame still shows the shot
   * before. Until ws50 it was set here, one picture early. */
}

/* cutscene.S: 16 bytes per stub, the first instruction li r11, opcode. */
extern const unsigned short cs_stubs[], cs_stubs_end[];

/* Once a frame, from ws_frame_end. */
TRK_CAVE void cs_frame(void) {
  const unsigned short *stub;
  for (stub = cs_stubs; stub < cs_stubs_end; stub += 8)
    if (SCRIPT_HANDLERS[stub[1] * 3 + 2] != (u32)stub)
      SCRIPT_HANDLERS[stub[1] * 3 + 2] = (u32)stub;
  if (cs_shot.screen[2] > 0.0f && GAME_MODE == 6 && cs_zoom() != cs_shot.zoom)
    cs_apply();
}
