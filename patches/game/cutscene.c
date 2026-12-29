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

/* The list (cutscene_shots.c) was here, in ".trkcave_late", from ws32 to ws48. As many bytes stay, so no code after it
 * moves: a save state brings back addresses. Since ws63 (left_out.S) they hold:
 *
 * int cs_shot_list(int map, u32 key): the program is asked first, then the list here. The program's 0 = it has no line,
 * 0xFFFF = any width. This is asked once a frame and when the camera is set, so from now on this is the shot in the picture.
 *
 * cs_gone_move: the piece of cs_person that moves somebody on who isn't drawn. The model alone, as fn_8015F3B0 does it but
 * without the shadow and what he holds: with something in his hand it would stop before the model, and his motion with it.
 * The word event_runs (1 = an event holds everybody's motion) is 0 meanwhile, as there. */
__asm__(".section .trkcave_late,\"ax\",@progbits\n"
        "cs_shot_list:\n"
        "  lis 5, 0xCC00\n"
        "  ori 5, 5, 0x7000\n"
        "  stw 3, 0(5)\n"
        "  stw 4, 4(5)\n"
        "  lwz 6, 8(5)\n"
        "  cmplwi 6, 0\n"
        "  beq cs_shot_aspect_ws61\n"
        "  cmplwi 6, 0xFFFF\n"
        "  li 3, 0\n"
        "  beqlr\n"
        "  mr 3, 6\n"
        "  blr\n"
        "  .globl cs_gone_move\n"
        "cs_gone_move:\n"
        "  lis 5, event_runs@ha\n"
        "  lwz 0, event_runs@l(5)\n"
        "  stw 0, 12(1)\n"
        "  li 0, 0\n"
        "  stw 0, event_runs@l(5)\n"
        "  bl fn_80118948\n"
        "  lis 5, event_runs@ha\n"
        "  lwz 0, 12(1)\n"
        "  stw 0, event_runs@l(5)\n"
        "  b cs_gone_moved\n"
        "  .space 60\n  .text\n");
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
