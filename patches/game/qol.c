/* Quality-of-life options for Skies of Arcadia Legends (GEAE8P, USA Rev 0): random encounter rate,
 * EXP / gold / magic EXP from battles, and battle and field speed.
 *
 * Built into the DOL with widescreen.c by tools/gamepatch.py (spec: widescreen.json). The research:
 * ../SkiesOfArcadiaLegends-Decomp/docs/qol_cheats.md. Every hook takes over a whole call:
 *
 * Encounters  fn_800C1C24 (the field's per-frame encounter check) rolls fn_8025ECC4 (rand, 0..32767)
 *             at 0x800C207C into a number in [0, 100) and starts a battle if it's below the chance.
 *             qol_encounter_rand returns the rand whose roll is roll * 100 / percent: the same as
 *             the chance times percent / 100. Off also clears the frames-since-battle counter
 *             (lbl_80346D28), so the chance stays 0. Hold B: while controller 1's B is held (the
 *             game's PADStatus buffer, *(r13 - 0x70E4) = lbl_8034763C, which it fills with PADRead
 *             every frame), the same as Off: cleartonic's "hold B" romhack, which the frontend
 *             undoes on import (it loads 0 for the counter in this function, through a cave).
 * Rewards     the ground battle results (fn_8006F4B0) read EXP, gold and magic EXP from the battle
 *             data (lbl_80347390: +0x30, +0x34, +0x01) right after counting the members with
 *             fn_80078610 (0x8006F5B8); ship battles (fn_80144E60, called at 0x8015C6B4) read EXP
 *             and gold from theirs (lbl_8034727C: +0x18, +0x1C). The data is scaled once per
 *             battle just before, so the results screen shows the numbers awarded.
 * Invincible  the party's battle records (lbl_80309DE4[0..3]: HP +0x14, max +0x18, MP +0xFE, max
 *             +0xFF) are refilled every frame in battle, and so is the Spirit gauge (battle data
 *             +0x8 / +0xA, max +0x6), so magic and S-moves cost nothing; damage to the party is
 *             zeroed in fn_8002DC14 (the damage function: HP -= action +0x8), and a hit that would
 *             have knocked a member out isn't played as one (qol_hit_contact, ws44: the battle
 *             waited for good for the knock-out that never came). Instant-death effects still
 *             work: they set HP to 0 themselves. Ship battles: the ship's HP (lbl_8034727C +0x20 -> +0x18, max +0x14),
 *             the Spirit gauge (lbl_803063F0 +0x8, max +0x6) and the crew's MP (crew entries at
 *             lbl_803063F0 +0x1C6, and the party records) are refilled every frame, and the
 *             enemy's damage is zeroed in fn_8014419C (applies a phase's HP changes, then ends the
 *             battle if the ship is at 0; called at 0x80144E3C). Turning it off leaves everything
 *             as it is.
 * Speed       fn_801DC420 (end of frame) holds a frame to two retraces: a loop on
 *             VIGetRetraceCount (0x801DC498) until one has passed since the frame began (main's
 *             mark lbl_8034768C), then VIWaitForRetrace (0x801DC4D8). In battle (game mode 7, or a ship battle: field mode
 *             6 on a map from 500 to 599) at 2x the loop is skipped; 3x and 4x also skip some of
 *             the VIWaitForRetrace calls (the game draws more frames than are shown). The loop is
 *             skipped by moving the mark back before fn_801DC420 runs (qol_frame, from ws_frame_end),
 *             not by hooking its call: the game spends much of a frame polling there, and a savestate
 *             made inside patch code returns into whatever a later build put at that address.
 *             With QOL_SPEED_FIELD (ws26) the same goes for the field (game mode 6: towns, dungeons,
 *             the world map and the cutscenes, which all run there), at a speed in quarters (1.25x,
 *             1.5x...: a device that can't hold 2x there gets what it can); the frontend sets it
 *             with the field speed outside battle and leaves it off in battle, so an earlier build,
 *             which reads the whole word as the battle speed, only ever sees the battle speed in
 *             battle. Each frame takes 2, 1 or 0 retraces (qol_frame), so that on average it takes
 *             2 / speed: 1x is 2, 1.5x is 1, 1, 2, and 3x is 0, 1, 1.
 *             A spell or a special attack (the party's S-moves, the enemies' specials) plays at
 *             normal speed (ws27, issue #7): its sound is one pre-mixed stream the action waits for,
 *             so at speed the animation ended long before the sound. It's running while a unit's
 *             action task (lbl_80309700[unit]) is the party's spell / S-move action (fn_80085064,
 *             command types 1 and 2), an item's (ws68: fn_80084A08), Blue Rogues' or Prophecy's own (ws65: the two between the item's
 *             and the spells'; Prophecy's stream is 29 s long) or the enemies' spell / special action (fn_80087074, types 1
 *             and 0xC); attacks and the rest keep the speed. Ship battles too (ws28): a turn
 *             plays its phases on a timeline of frames (lbl_803472E0), each phase's record
 *             (lbl_803472A4) giving the frames where the side acting first and the side acting
 *             second play their actions (lbl_80306E38, in that order); magic, a crew member's
 *             special, a ship item (ws68: kits, waxes, bombs), an enemy's special attack or the party's S-Cannon plays at normal speed. qol_normal_speed tells the frontend, which keeps frame interpolation on then.
 *
 * qol_input sits at a fixed address (cave.ld) and is written by the frontend every poll
 * (VideoCommon/SkiesMenu.cpp); with no frontend its magic stays 0 and the game is unchanged. */

typedef unsigned int u32;
typedef signed char s8;

#define TRK_CAVE __attribute__((section(".trkcave")))

extern int fn_8025ECC4(void);      /* rand */
extern int fn_80078610(int slot);  /* nonzero if the party slot is filled */
extern u32 fn_80144E60(u32, u32, u32, u32, u32, u32, u32, u32); /* ship battle results */
extern u32 VIGetRetraceCount(void);
extern void fn_8002DC14(unsigned char *action, int target); /* battle damage */
extern void fn_8002ECA4(unsigned char *attacker, int target); /* battle: a hit reaches its target */
extern void *fn_80021658(int unit); /* a battle unit's model task */
extern void fn_8014419C(int phase, int side); /* ship battle: a phase's HP changes */
extern void fn_80159F28(int side); /* ship battle playback: one hit on a side's HP gauge (ws40) */
extern void fn_801453D0(void); /* ship battle: allocates its data into lbl_8034727C */
extern void fn_80084A08(void *task); /* an item; then Blue Rogues, Prophecy and the spell / S-move action */
#define QOL_SPECIALS_SPAN 0x65C   /* from the first of the four to the last, on every disc */
extern void fn_80087074(void *task); /* the enemies' spell / special action */

#define QOL_MAGIC 0x514F4C43 /* 'QOLC' */

struct qol_input {
  u32 magic;         /* 'QOLC' once the frontend has written it */
  int encounters;    /* percent of the game's encounter chance (0 = none) */
  int exp;           /* percent of the EXP each battle gives */
  int gold;          /* percent of the gold */
  int magic_exp;     /* percent of the magic EXP */
  int battle_speed;  /* 1 = normal, 2..4 = that many times faster in battle (| QOL_SPEED_FIELD) */
  int invincible;    /* party HP / MP / Spirit kept full and no damage, in battle */
  int hold_b;        /* no random battle while controller 1's B is held (was padding until ws25) */
};

__attribute__((section(".qol_input"), used)) struct qol_input qol_input;

/* In qol_input.battle_speed: the speed holds in the field too, and the low byte is in quarters
 * (6 = 1.5x) instead of whole steps. */
#define QOL_SPEED_FIELD 0x100
#define QOL_QUARTERS                                                                              \
  ((qol_input.battle_speed & QOL_SPEED_FIELD) ? (qol_input.battle_speed & 0xFF)                    \
                                              : (qol_input.battle_speed & 0xFF) * 4)

/* The battle data last scaled (cleared once the game leaves battle), so a battle is scaled once. */
/* In one struct so they keep the order (and addresses) earlier builds had: the compiler orders
 * separate statics by first use, and a save state made with an earlier build must read each one
 * where that build kept it. */
static struct {
  int speed_phase; /* qol_frame's retrace budget, in retraces times quarters */
  u32 scaled_ground;
  u32 scaled_ship;
} qol_marks;
#define qol_speed_phase qol_marks.speed_phase
#define qol_scaled_ground qol_marks.scaled_ground
#define qol_scaled_ship qol_marks.scaled_ship
/* Nonzero from the ship battle data's allocation (fn_801453D0) until the results free it
 * (fn_80144E60). The game never clears lbl_8034727C after freeing, so from the second ship battle
 * on the pointer is set, but stale, from the map's load until the new allocation: Invincible
 * wrote through it into reused heap (ws17). In .late_bss (cave.ld), after every variable earlier
 * builds had: a state made with one reads 0 here, so the options wait for the battle's next phase
 * (qol_ship_phase). */
__attribute__((section(".late_bss"))) static int qol_ship_live;
/* The retraces this frame takes at speed: 2 (as the game), 1 (the polling loop skipped) or 0
 * (VIWaitForRetrace skipped too). Set by qol_frame, read by qol_skip_wait later in the frame. */
__attribute__((section(".late_bss"))) static int qol_frame_retraces;
/* 1 while a battle at speed plays at normal speed for a spell or special attack (ws28): the
 * frontend reads it (VideoCommon/SkiesMenu.cpp) and keeps frame interpolation on. In its own
 * section after .late_bss (cave.ld), so the variables ws27 had there keep their addresses. */
__attribute__((section(".late_bss_ws28"), used)) int qol_normal_speed;

#define GAME_MODE (*(volatile u32 *)0x803475CC) /* 6 = field / world map, 7 = battle */
extern int fn_8022A854(int *state); /* the resident files into ARAM: one step, 1 when done */
#define RESIDENT_LOAD (*(int *)0x80347828) /* fn_8022A854's state, 5 when loaded (autoload.c) */
#define RESIDENT_TABLE ((const volatile unsigned char *)0x803165C8) /* 0x204 bytes */
#define RESIDENT_SUM (*(volatile u32 *)0x80346860) /* the table's byte sum */
/* fn_8000A118's state: 0-3 load the battle (its units and data are allocated in 3, by
 * fn_80077428), 4-7 run it, 8-9 tear it down, 11-12 go back to 3. The game never clears the unit
 * pointers or the data pointer, so outside 4-7 they can still be the last battle's freed blocks. */
#define BATTLE_STATE (*(volatile u32 *)0x8034737C)
/* lbl_802DBB10, the battle action handlers' table: entry 0 is the damage function, which
 * widescreen.json's redirect_pointers points at qol_damage. It's data, so a save state brings back
 * the entry of the build it was made with (code sections are restored on load, data isn't), and
 * from ws17 on qol_damage moved: the old address then lands inside another function, and every hit
 * jumped there (ws18: "Invalid write to 0x0000001e" on the first attack). qol_frame puts it back. */
#define ACTION_HANDLERS ((void (*volatile *)(unsigned char *, int))0x802DBB10)
#define FRAMES_SINCE_BATTLE (*(volatile int *)0x80346D28)
/* The game's controller state this frame (PADStatus[4], 12 bytes each; the game swaps it with a
 * second buffer every frame): controller 1's buttons are the first halfword. */
#define PAD_STATUS (*(const volatile unsigned short *volatile *)0x8034763C)
#define PAD_BUTTON_B 0x0200
#define FRAME_START_RETRACE (*(volatile u32 *)0x8034768C) /* main's mark for fn_801DC420's loop */
#define GROUND_BATTLE_DATA (*(unsigned char *volatile *)0x80347390)
#define SHIP_BATTLE_DATA (*(unsigned char *volatile *)0x8034727C)
#define BATTLE_UNITS ((unsigned char *volatile *)0x80309DE4) /* [0..3]: the party */
/* lbl_80309700: each battle unit's action task (12; the task's first word is the function it runs) */
#define ACTION_TASKS ((void *volatile *)0x80309700)
/* A ship battle turn plays out on a timeline: lbl_803472E0 is its frame (a float), lbl_803472DC
 * 1.0 while it plays (0 at the command input), lbl_803472A4 the phase playing's record (+0x4
 * length, +0x8 first frame; the side acting first plays from +0xC to +0x14, the second from +0x14
 * to the end). lbl_80306E38: the two sides' actions this phase in that order (fn_8015C1E4 puts
 * the enemy's first when it acts first), 0x90 each (+0 count, s16; from +0x10, 0x10 each: +0 kind,
 * +1 side (0 the party, 1 the enemy), +5 weapon slot, +8 id). */
#define SHIP_TURN_FRAME (*(volatile float *)0x803472E0)
#define SHIP_TURN_PLAYING (*(volatile float *)0x803472DC)
#define SHIP_PHASE_RECORD (*(const unsigned char *volatile *)0x803472A4)
#define SHIP_ACTIONS ((const volatile unsigned char *)0x80306E38)
/* Action kinds (fn_80159D48 names them): 1 a ship item, 4 a cannon, 5 magic, 7 a crew member's special, 8 an
 * enemy's action (ids 3-7 its special attacks: Hull Ram, Red Ray, Fist of Grendel, Boulder Throw,
 * Stomp; 0-2 and 8 are messages and Flee). */
#define SHIP_KIND_ITEM 1
#define SHIP_KIND_CANNON 4
#define SHIP_KIND_MAGIC 5
#define SHIP_KIND_CREW 7
#define SHIP_KIND_ENEMY 8
/* The kinds always at normal speed as one word, whose bit 32 - kind asks: two instructions, as the two comparisons it
 * replaces (the code behind keeps its place). A kind is below 9, or -1 (none). */
#define SHIP_KINDS_NORMAL ((1u << (32 - SHIP_KIND_ITEM)) | (1u << (32 - SHIP_KIND_MAGIC)) | (1u << (32 - SHIP_KIND_CREW)))
/* The party's weapons in a ship battle: SHIP_PARTY + 0x298, 0x22 each, item id +0x12. The
 * S-Cannons: Harpoon Cannon and MoonStone Cannon. */
#define SHIP_WEAPON_ID(slot) (*(const volatile unsigned short *)(SHIP_PARTY + 0x298 + (slot) * 0x22 + 0x12))
#define HARPOON_CANNON 0x1AE
#define MOONSTONE_CANNON 0x1AF
#define MAP_ID (*(volatile int *)0x80311AC4)
#define SHIP_PARTY ((unsigned char *)0x803063F0) /* the party's side of a ship battle */
#define PARTY_RECORDS ((unsigned char *)0x8030B7F4) /* 0x5C each; MP +0xD, max +0xE */
#define PARTY_SLOTS ((signed char *)0x8030BB1C) /* lbl_8030B7F4 + 0x328: record index or -1 */

TRK_CAVE static int qol_on(void) { return qol_input.magic == QOL_MAGIC; }

/* A word-aligned address inside the 24 MB of main RAM: what a live battle data pointer is. */
TRK_CAVE static int qol_ram(const void *p) {
  const u32 a = (u32)p;
  return a >= 0x80000000 && a < 0x81800000 && (a & 3) == 0;
}

TRK_CAVE static int qol_scale(int value, int percent) {
  if (percent == 100 || value <= 0)
    return value;
  /* In two parts so it can't overflow (and needs no 64-bit division). */
  const int scaled = value / 100 * percent + value % 100 * percent / 100;
  if (percent > 0 && scaled == 0)
    return 1;
  return scaled > 99999999 ? 99999999 : scaled;
}

TRK_CAVE int qol_encounter_rand(void) {
  const int r = fn_8025ECC4();
  if (RESIDENT_LOAD != 5)
    return 16383; /* no battle until qol_resident has the resident files in */
  if (!qol_on())
    return r;
  const int hold_b = qol_input.hold_b && qol_ram((const void *)PAD_STATUS) &&
                     (PAD_STATUS[0] & PAD_BUTTON_B) != 0;
  if (qol_input.encounters == 100 && !hold_b)
    return r;
  if (qol_input.encounters <= 0 || hold_b) {
    FRAMES_SINCE_BATTLE = 0;
    return 16383; /* the highest roll, 99.997 */
  }
  /* The game's roll: 100 * r / 32768 - 50, wrapped into [0, 100). */
  float roll = (float)r * (100.0f / 32768.0f) - 50.0f;
  if (roll < 0.0f)
    roll += 100.0f;
  float target = roll * 100.0f / (float)qol_input.encounters;
  if (target > 99.99f)
    target = 99.99f;
  const float raw = target >= 50.0f ? target - 50.0f : target + 50.0f;
  return (int)(raw * (32768.0f / 100.0f) + 0.5f) & 0x7FFF;
}

/* 0x8006F5B8: the first call of the member count loop, right before the rewards are read. */
TRK_CAVE int qol_ground_member(int slot) {
  unsigned char *data = GROUND_BATTLE_DATA;
  if (slot == 0 && qol_on() && qol_ram(data) && qol_scaled_ground != (u32)data) {
    qol_scaled_ground = (u32)data;
    int *exp = (int *)(data + 0x30), *gold = (int *)(data + 0x34);
    *exp = qol_scale(*exp, qol_input.exp);
    *gold = qol_scale(*gold, qol_input.gold);
    const int magic = qol_scale(*(s8 *)(data + 0x01), qol_input.magic_exp);
    *(s8 *)(data + 0x01) = (s8)(magic > 127 ? 127 : magic);
  }
  return fn_80078610(slot);
}

/* 0x8015C6DC: fn_8015C6C8 allocating a ship battle's data. */
TRK_CAVE void qol_ship_alloc(void) {
  fn_801453D0();
  qol_ship_live = 1;
  qol_scaled_ship = 0;
}

/* 0x8015C6B4: ship battle results, which free the battle data at their end. fn_8012A26C makes this
 * call whenever the player leaves a field map numbered 500 or above, not only after a ship battle,
 * and the game never clears lbl_8034727C: only a battle whose data was allocated (qol_ship_live) is
 * scaled. (ws18 and before scaled through whatever the pointer held: a device wrote to 0x1A / 0x1E
 * leaving a dungeon with EXP / gold above 100%.) */
TRK_CAVE u32 qol_ship_results(u32 a, u32 b, u32 c, u32 d, u32 e, u32 f, u32 g, u32 h) {
  unsigned char *data = SHIP_BATTLE_DATA;
  if (qol_on() && qol_ship_live && qol_ram(data) && qol_scaled_ship != (u32)data) {
    qol_scaled_ship = (u32)data;
    int *exp = (int *)(data + 0x18), *gold = (int *)(data + 0x1C);
    *exp = qol_scale(*exp, qol_input.exp);
    *gold = qol_scale(*gold, qol_input.gold);
  }
  const u32 result = fn_80144E60(a, b, c, d, e, f, g, h);
  qol_ship_live = 0;
  return result;
}

/* A ship battle runs inside field mode 6, on a map from 500 to 599 (fn_8012A26C's test), with its
 * data allocated and not yet freed. */
TRK_CAVE static int qol_ship_battle(void) {
  const int map = MAP_ID;
  return GAME_MODE == 6 && map >= 500 && map <= 599 && qol_ship_live && SHIP_BATTLE_DATA;
}

TRK_CAVE static int qol_in_battle(void) { return GAME_MODE == 7 || qol_ship_battle(); }

TRK_CAVE static int qol_invincible(void) {
  return qol_on() && qol_input.invincible && qol_in_battle();
}

/* Every frame in a ship battle: the ship's HP, the Spirit gauge and the crew's MP full. */
TRK_CAVE static void qol_refill_ship(void) {
  if (!qol_ram(SHIP_BATTLE_DATA))
    return;
  unsigned char *ship = *(unsigned char **)(SHIP_BATTLE_DATA + 0x20);
  if (qol_ram(ship) && *(int *)(ship + 0x18) > 0)
    *(int *)(ship + 0x18) = *(int *)(ship + 0x14);
  *(short *)(SHIP_PARTY + 0x8) = *(short *)(SHIP_PARTY + 0x6);
  for (int i = 0; i < 4; i++) {
    unsigned char *crew = SHIP_PARTY + 0x1C6 + i * 0x1C; /* MP +0xE, max +0xD */
    if ((signed char)crew[0xB] >= 0)
      crew[0xE] = crew[0xD];
    const int slot = PARTY_SLOTS[i];
    if (slot >= 0 && slot < 6) {
      unsigned char *record = PARTY_RECORDS + slot * 0x5C;
      record[0xD] = record[0xE];
    }
  }
}

/* Every frame in battle: the party's HP and MP (members still standing) and the Spirit gauge full. */
TRK_CAVE static void qol_refill(void) {
  if (GAME_MODE != 7) {
    qol_refill_ship();
    return;
  }
  /* (ws18 and before refilled from the battle's first frame: from the second battle on, that wrote
   * HP and the Spirit gauge into the previous battle's freed blocks while the new one loaded.) */
  if (BATTLE_STATE < 4 || BATTLE_STATE > 7)
    return;
  for (int i = 0; i < 4; i++) {
    unsigned char *unit = BATTLE_UNITS[i];
    if (!qol_ram(unit) || *(int *)(unit + 0x14) <= 0)
      continue;
    *(int *)(unit + 0x14) = *(int *)(unit + 0x18);
    unit[0xFE] = unit[0xFF];
  }
  unsigned char *data = GROUND_BATTLE_DATA;
  if (qol_ram(data)) {
    const short spirit_max = *(short *)(data + 0x6);
    *(short *)(data + 0x8) = spirit_max;
    *(short *)(data + 0xA) = spirit_max;
  }
}

/* Every call of fn_8002DC14: no damage to the party while invincible. */
TRK_CAVE void qol_damage(unsigned char *action, int target) {
  if (qol_invincible() && (short)target >= 0 && (short)target < 4) {
    const int damage = *(int *)(action + 0x8);
    *(int *)(action + 0x8) = 0;
    fn_8002DC14(action, target);
    *(int *)(action + 0x8) = damage;
    return;
  }
  fn_8002DC14(action, target);
}

/* 0x80144E3C: a ship battle phase's HP changes; side 1 is the enemy's, whose damage to the ship
 * (battle data + phase * 0x90 + 0x130) is zeroed while invincible. */
TRK_CAVE void qol_ship_phase(int phase, int side) {
  /* Only a running battle plays out phases, so its data is live: this also picks up a battle a
   * save state from an earlier build (no flag yet) was made in, from its first phase on. */
  qol_ship_live = 1;
  if (side != 0 && qol_invincible() && qol_ram(SHIP_BATTLE_DATA) && phase >= 0 && phase < 8) {
    int *damage = (int *)(SHIP_BATTLE_DATA + phase * 0x90 + 0x130);
    const int saved = *damage;
    *damage = 0;
    fn_8014419C(phase, side);
    *damage = saved;
    return;
  }
  fn_8014419C(phase, side);
}

/* A ground or deck battle running a spell or a special attack, whose sound is a stream it waits for. */
TRK_CAVE static int qol_special_action(void) {
  /* Its caller has asked for GAME_MODE 7. The two nops keep the length of ws64's code, which the patch code behind it
   * needs: a save state brings addresses back (build65.sh compares). */
  __asm__ volatile("nop\n\tnop");
  if (BATTLE_STATE < 4 || BATTLE_STATE > 7)
    return 0;
  for (int i = 0; i < 12; i++) {
    void *const task = ACTION_TASKS[i];
    if (!qol_ram(task))
      continue;
    void *const run = *(void *volatile *)task;
    if ((u32)run - (u32)fn_80084A08 <= QOL_SPECIALS_SPAN || run == (void *)fn_80087074)
      return 1;
  }
  return 0;
}

/* A ship battle playing magic, a crew special, a ship item, a special attack or the S-Cannon. */
TRK_CAVE static int qol_ship_special(void) {
  const unsigned char *const phase = SHIP_PHASE_RECORD;
  if (!qol_ship_battle() || SHIP_TURN_PLAYING != 1.0f || !qol_ram(phase))
    return 0;
  const int frame = (int)SHIP_TURN_FRAME;
  const int first = *(const int *)(phase + 0xC), second = *(const int *)(phase + 0x14);
  const int end = *(const int *)(phase + 0x8) + *(const int *)(phase + 0x4);
  const int turn = frame >= first && frame < second ? 0 : frame >= second && frame < end ? 1 : -1;
  if (turn < 0)
    return 0;
  const volatile unsigned char *const actions = SHIP_ACTIONS + turn * 0x90;
  const int count = *(const volatile short *)actions;
  for (int i = 0; i < count && i < 8; i++) {
    const volatile unsigned char *const action = actions + 0x10 + i * 0x10;
    const int kind = (s8)action[0], id = *(const volatile short *)(action + 8);
    if ((__builtin_rotateleft32(SHIP_KINDS_NORMAL, (u32)kind & 31) & 1) != 0 ||
        (kind == SHIP_KIND_ENEMY && id >= 3 && id <= 7))
      return 1;
    if (kind == SHIP_KIND_CANNON && action[1] == 0) {
      const int slot = (s8)action[5];
      const int weapon = slot >= 0 && slot < 5 ? SHIP_WEAPON_ID(slot) : 0;
      if (weapon == HARPOON_CANNON || weapon == MOONSTONE_CANNON)
        return 1;
    }
  }
  return 0;
}

/* In battle at speed, a spell or special attack playing (at normal speed). */
TRK_CAVE static int qol_normal_speed_now(void) {
  if (!qol_on() || QOL_QUARTERS <= 4 || !qol_in_battle())
    return 0;
  return GAME_MODE == 7 ? qol_special_action() : qol_ship_special();
}

TRK_CAVE static int qol_fast(void) {
  if (!qol_on() || QOL_QUARTERS <= 4)
    return 0;
  if (qol_in_battle())
    return !qol_normal_speed_now();
  return (qol_input.battle_speed & QOL_SPEED_FIELD) && GAME_MODE == 6;
}

/* Once a frame, from ws_frame_end just before fn_801DC420 (end of frame): out of battle the
 * per-battle marks are cleared; in battle Invincible refills; at speed the wait loop's mark is moved
 * back so the loop ends at once. */
TRK_CAVE void qol_damage(unsigned char *action, int target);
void dcm_frame(void); /* dcmusic.c: the Dreamcast music option switched mid-song */

/* A save state made after a Continue from a card save in ws20-ws22 (auto-saves too) has the resident
 * files' table empty (autoload.c), and its first battle read 0x00000004. In the field, load them the
 * way the second logo does: a step a frame (the reads finish on another thread, so a loop here never
 * ends), with no random encounters until they're in (qol_encounter_rand). Only the loader writes the
 * table, so a wrong sum means it never ran. */
TRK_CAVE static void qol_resident(void) {
  if (RESIDENT_LOAD == 5) {
    u32 sum = 0;
    for (int i = 0; i < 0x204; i++)
      sum += RESIDENT_TABLE[i];
    if (sum == RESIDENT_SUM)
      return;
    RESIDENT_LOAD = 0;
  }
  fn_8022A854(&RESIDENT_LOAD);
}

TRK_CAVE void qol_frame(void) {
  if (GAME_MODE == 6)
    qol_resident();
  if (ACTION_HANDLERS[0] != qol_damage)
    ACTION_HANDLERS[0] = qol_damage;
  if (GAME_MODE != 7)
    qol_scaled_ground = 0;
  /* A ship battle that ends without its results (game over, reset) leaves the flag set. */
  if (GAME_MODE == 6 && (MAP_ID < 500 || MAP_ID > 599))
    qol_ship_live = 0;
  if (qol_invincible())
    qol_refill();
  qol_normal_speed = qol_normal_speed_now();
  if (qol_fast()) {
    /* Each frame earns 2 retraces at 1x (8 in quarters) and takes as many whole ones as it can
     * afford at this speed, at most the game's 2. */
    const int quarters = QOL_QUARTERS;
    qol_speed_phase += 8;
    qol_frame_retraces = qol_speed_phase >= 2 * quarters ? 2 : qol_speed_phase >= quarters ? 1 : 0;
    qol_speed_phase -= qol_frame_retraces * quarters;
    if (qol_frame_retraces < 2)
      FRAME_START_RETRACE = VIGetRetraceCount() - 2;
  } else {
    qol_speed_phase = 0;
    qol_frame_retraces = 2;
  }
  dcm_frame();
}

/* 0x801DC4D8 (qol_wait_retrace in qol.S, which tail-calls VIWaitForRetrace so the game never waits
 * inside patch code): skipped in a frame qol_frame gave no retrace. Returns nonzero to skip it. */
TRK_CAVE int qol_skip_wait(void) { return qol_fast() && qol_frame_retraces == 0; }

/* ws39 (issue #36): the phase hook at 0x80144E3C, ahead of qol_ship_phase (left in place). With Invincible on, a
 * ship already at 0 HP is refilled first: BtlShipApplyPhase ends the battle whenever the party's ship is at 0 after
 * any phase, the party's own included, and qol_refill_ship only refills a ship above 0. A ship that starts a battle
 * at 0 (a save record left at 0 by the sinking ws40 prevents, which "I never give up" rebuilt the ship from) lost
 * at its first turn although nothing hit it. */
__attribute__((section(".trkcave_ws39"))) void qol_ship_phase_ws39(int phase, int side) {
  if (qol_on() && qol_input.invincible && qol_ram(SHIP_BATTLE_DATA)) {
    unsigned char *ship = *(unsigned char **)(SHIP_BATTLE_DATA + 0x20);
    if (qol_ram(ship) && *(int *)(ship + 0x18) <= 0 && *(int *)(ship + 0x14) > 0)
      *(int *)(ship + 0x18) = *(int *)(ship + 0x14);
  }
  qol_ship_phase(phase, side);
}

/* ws42 (issue #36, the bar; replaces ws41's qol_ship_hit_ws41): ws41 kept the ship alive and the panel shown, but the
 * panel's bar still drained: fn_80159F28 stores the hit as the panel's target (+0x34 = +0x28 + delta,
 * ShipHudPanelSetDelta) and ShipHudPanelUpdate then animates the bar's own float (+0x20, drawn as
 * +0x1E4 = +0x20 / max) down to it; the end value stays until the panel is rebuilt (the next turn). Now the hit is
 * played with the smallest damage (1) against a full counter, which keeps fn_80159F28's early return away (the panel
 * shows: name, bar) and never sinks the ship, and straight afterwards, before the panel task has seen it, the
 * panel is put back as if nothing happened: before and target = max, the bar's float = max, fraction 1.0, no delta
 * (+0x14) and no animation state (+0x18), so the bar neither moves nor drops. The record's damage and the counter
 * (the gauge's max, +0xC) are restored, so the ship ends every turn at full HP and nothing shows the hit but the
 * panel itself. Without a usable panel (slot 0 null, or its max +0x2C 0; theoretical: the HUD setup builds one per
 * gauge, so the party's is always slot 0 with +0x2C = the gauge's max) the hit is played with ws41's clamp. */
extern unsigned char *fn_80129D40(u32 id); /* ship HUD: the gauge entry of a ship id (0xFFFF: the party's) */
/* The IEEE bits of a positive int, by hand: the patch code has no constants of its own to load a conversion's magic from. */
__attribute__((section(".trkcave_ws41"))) static u32 qol_float_bits(int value) {
  int bit = 0;
  while ((value >> (bit + 1)) != 0)
    bit++;
  return ((u32)(127 + bit) << 23) | (((u32)value << (23 - bit)) & 0x7FFFFF);
}
__attribute__((section(".trkcave_ws41"))) void qol_ship_hit_ws42(int side) {
  if (side != 0 && qol_invincible()) {
    unsigned char *record = (unsigned char *)SHIP_ACTIONS;
    if ((s8)record[0x11] != side)
      record += 0x90;
    int *damage = (int *)(record + 0xC);
    const int saved = *damage;
    unsigned char *gauge = fn_80129D40(*(u32 *)0x803472B0);
    unsigned char *panel = *(unsigned char **)0x80306DB8; /* the party ship's HUD panel (slot 0) */
    if (qol_ram(gauge) && qol_ram(panel) && *(int *)(gauge + 0xC) > 1 && *(int *)(panel + 0x2C) > 0) {
      const int max = *(int *)(gauge + 0xC);
      const int pmax = *(int *)(panel + 0x2C);
      *(int *)(gauge + 8) = max;
      if (saved > 0)
        *damage = 1;
      fn_80159F28(side);
      *damage = saved;
      *(int *)(gauge + 8) = max;
      *(int *)(panel + 0x28) = pmax;
      *(int *)(panel + 0x34) = pmax;
      *(u32 *)(panel + 0x20) = qol_float_bits(pmax);
      *(u32 *)(panel + 0x1E4) = 0x3F800000; /* 1.0f */
      *(int *)(panel + 0x14) = 0;
      *(int *)(panel + 0x18) = 0;
      return;
    }
    /* No usable panel (not built, or its max is 0): ws41's clamp, so the counter still cannot empty. */
    if (qol_ram(gauge)) {
      int *counter = (int *)(gauge + 8);
      const int saved_counter = *counter;
      const int gmax = *(int *)(gauge + 0xC);
      if (gmax > 0)
        *counter = gmax; /* a counter already at 0 (a ship that began the battle at 0 HP, ws39) would sink it anyway */
      if (saved >= *counter)
        *damage = *counter > 1 ? *counter - 1 : 0;
      fn_80159F28(side);
      *damage = saved;
      *counter = gmax > 0 ? gmax : saved_counter;
      return;
    }
  }
  fn_80159F28(side);
}

/* ws44: a hit that would knock a member out, with Invincible on, froze the battle for good. When a hit reaches its
 * target, fn_8002ECA4 reads the HP, applies the damage (qol_damage, once for all the hits of one action) and compares
 * the two: a hit that takes all the HP marks the target's model (+0x50, 0x40000000). A marked model plays the
 * knock-out and holds the battle (lbl_80347378, a bit for each unit) until the fall is over, but a member who took no
 * damage never falls, and the next turn never came. So the mark goes again if the member is still standing. The
 * instant-death results (5, 6 and 0x44 at +0x3C, three s16) keep theirs: those effects set HP to 0 themselves. */
__attribute__((section(".trkcave_ws44"))) void qol_hit_contact(unsigned char *attacker, int target) {
  const int member = (s8)target;
  fn_8002ECA4(attacker, target);
  if (member < 0 || member > 3 || !qol_invincible())
    return;
  const unsigned char *unit = BATTLE_UNITS[member];
  unsigned char *task = fn_80021658(member);
  if (!qol_ram(unit) || *(const int *)(unit + 0x14) <= 0 || !qol_ram(task))
    return;
  unsigned char *model = *(unsigned char **)(*(unsigned char **)(task + 0x24) + 0x4C);
  if ((s8)model[0] != member)
    return;
  for (int i = 0; i < 3; i++) {
    const int result = *(short *)(model + 0x3C + 2 * i);
    if (result == 5 || result == 6 || result == 0x44)
      return;
  }
  *(u32 *)(model + 0x50) &= ~0x40000000u;
}
