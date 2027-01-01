/* Layout of the patch code: the low-memory gap between the exception vectors and the DOL
 * (0x80001800-0x80003000, where Gecko's code handler would live). Dolphin uses a few words of it
 * even with cheats off (Core/HLE/HLE.cpp: a stub at 0x80001800-0x8000180C, an HLE hook at
 * 0x800018A8, a trampoline at 0x80002FFC), so the patch starts at 0x80001900 and ends at
 * 0x80002F00. Enabling Gecko codes in Dolphin installs the code handler over this range.
 * tools/gamepatch.py adds .text (code and constants) as a DOL text section and .data (config,
 * state, zeroed bss) as a DOL data section. */
SECTIONS
{
  . = 0x80001900;
  /* Constants go with the code: a savestate made with another build carries that build's data
   * section, but recompcore-restore-boot-dol.patch puts this build's code sections back. */
  .text : {
    *(.text .text.*)
    /* (ws56: the area is full; turn.c's and wide56.c's numbers are in the fifth one) */
    *(EXCLUDE_FILE(*turn.c.o *wide56.c.o *skin.c.o *pieces.c.o *trees.c.o) .rodata EXCLUDE_FILE(*turn.c.o *wide56.c.o *skin.c.o *pieces.c.o *trees.c.o) .rodata.* .sdata2 .sdata2.*)
  }
  ASSERT(. <= 0x80002A00, "patch code doesn't fit below 0x80002A00")
  . = 0x80002A00;
  .data : {
    KEEP(*(.ws_config))
    KEEP(*(.trace2d))
    *(.data .data.* .sdata .sdata.*)
    *(.bss .bss.* .sbss .sbss.* COMMON)
    /* Variables added to a later build (__attribute__((section(".late_bss")))), after all the
     * others, so a save state made with an earlier build still has every older variable where this
     * build looks for it, and 0 in the new ones. */
    KEEP(*(.late_bss))
    /* Then each later build's own, in build order, for the same reason (ws28: qol_normal_speed,
     * which the frontend reads at its address; ws29: cutscene.c's cs_shot). */
    KEEP(*(.late_bss_ws28))
    KEEP(*(.late_bss_ws29))
    /* ws36: widescreen.c's ws_banner_slot. */
    KEEP(*(.late_bss_ws36))
    /* ws38: widescreen.c's ws_banner_saved. */
    KEEP(*(.late_bss_ws38))
    /* ws41: widescreen.c's ws_label_edge. */
    KEEP(*(.late_bss_ws41))
    /* ws55: cutscene_light.S's cs_light. */
    KEEP(*(.late_bss_ws55))
    /* ws56: turn.c's last view and sides. */
    KEEP(*(.late_bss_ws56))
    /* ws59: skin.c's. */
    KEEP(*(.late_bss_ws59))
    /* idle.S's switch and counters, at a fixed address for tests (ws66; free before, so 0 in an older build's save state). */
    . = 0x80002E40;
    KEEP(*(.late_bss_ws66))
    ASSERT(. <= 0x80002E60, "patch data runs into ws_trees at 0x80002E60")
    /* trees.c's switches and counters, at a fixed address for tests (ws62; free before, so 0 in an older build's save
     * state). */
    . = 0x80002E60;
    KEEP(*(.late_bss_ws62))
    /* widescreen.c's HUD width, then qol.c's and camera.c's input blocks, at fixed addresses
     * the frontend writes (Core/SkiesSettings.cpp, VideoCommon/SkiesMenu.cpp). */
    ASSERT(. <= 0x80002E78, "patch data runs into ws_turn at 0x80002E78")
    /* turn.c's ws_turn, which the frontend writes (ws56; free before, so 0 in an older build's save state). */
    . = 0x80002E78;
    KEEP(*(.ws_turn))
    /* task_call.S's ws_task (ws55; free before, so 0 in an older build's save state). */
    . = 0x80002E84;
    KEEP(*(.ws_task))
    /* widescreen.c's ws_part and ws_edge (ws52; free before, so 0 in an older build's save state). */
    . = 0x80002E88;
    KEEP(*(.ws_part))
    . = 0x80002E98;
    KEEP(*(.ws_edge))
    . = 0x80002E9C;
    KEEP(*(.ws_hud))
    . = 0x80002EA0;
    KEEP(*(.qol_input))
    . = 0x80002EC0;
    KEEP(*(.cam_input))
    /* widescreen.c's letterbox bars (ws37; free before, after the end of cam_input). */
    . = 0x80002EE8;
    KEEP(*(.ws_bars))
    /* widescreen.c's ship battle HUD layout (ws35; free before). */
    . = 0x80002EEC;
    KEEP(*(.ws_ship_hud))
    /* autoload.c's load_request, which the frontend writes at boot. */
    . = 0x80002EF0;
    KEEP(*(.load_request))
  }
  ASSERT(. <= 0x80002F00, "patch data doesn't fit below 0x80002F00")
  /* A second code area, in place of MetroTRK's message handlers (fn_802548E8-fn_80256FC4, 10 KB):
   * they're reached only through MetroTRK's dispatch table (lbl_802FBCF0, read by
   * TRKDispatchMessage), and MetroTRK only starts with a debugger (__start checks 0x800030E8 for 2
   * or 3; retail and Dolphin have 0). Since ws29 it goes on over the next MetroTRK functions
   * (fn_80257074-fn_80257A20, 2.6 KB), which only InitMetroTRK reaches (nothing outside MetroTRK
   * calls or points at them); it stops at TRK_flush_cache (0x80257AF8), which the game calls. Put code here with section ".trkcave" (e.g. a file-wide
   * #pragma clang section text=".trkcave"); tools/gamepatch.py writes it over the DOL's text in
   * place. It's code only: its data and constants still go above. Last, so the ELF file stays
   * in address order. Code added after ws30 goes in ".trkcave_late", placed after all of it, so
   * the older code keeps its addresses: game data holds pointers to some of it (the cutscene
   * stubs in the script VM's handler table), and a save state made with an older build brings
   * those back. Since ws32 the stubs (cutscene.S's ".trkcave_stubs") are pinned where ws29-ws31
   * had them, 0x26F4 into the area on every disc, after the code of the sources before them, so
   * code before them can shrink. */
  /* ws66: an eighth code area, 0x80253380-0x80253560 (0x1E0 bytes), right before the sixth: the rest of MetroTRK's main loop and
   * the start of its event queue (TRKNubMainLoop from 0x34 on, TRKDestructEvent, TRKConstructEvent, TRKPostEvent). Only
   * MetroTRK's own code reaches them, which runs only with a debugger (checked on the three discs: no other branch, no pointer,
   * no other address made in code). */
  .trkcave7 0x80253380 : {
    /* idle.S */
    *(.trkcave7)
  }
  ASSERT(. <= 0x80253560, "code doesn't fit in the eighth area (0x80253380-0x80253560)")
  /* ws61: a sixth code area, 0x80253560-0x802537EC (0x28C bytes): MetroTRK's event queue, welcome, end and start
   * (TRKGetNextEvent through TRKInitializeNub), right before the fourth. Only TRKNubMainLoop and TRK_main call them
   * (checked on the three discs: no other branch, no pointer). An area of its own, so the fourth one's code stays where
   * it is, with its speed profile. */
  .trkcave5 0x80253560 : {
    *(.trkcave5)
    /* cutscene_light.S: behind it, so search.c stays where it is */
    *(.trkcave5_light)
    /* late_tasks.S */
    *(.trkcave5_tasks)
    /* behind.S, ws61 */
    *(.trkcave4_ws61_behind)
    /* again.S, ws64 */
    *(.trkcave5_again)
    /* cutscene_light.S, ws68: 16 of the last 28 bytes */
    *(.trkcave5_light51)
  }
  ASSERT(. <= 0x802537EC, "code doesn't fit in the sixth area (0x80253560-0x802537EC)")
  /* ws49: a fourth code area, 0x802537EC-0x80254228 (0xA3C bytes): MetroTRK's buffer, packet and memory-access helpers
   * (sixteen functions), which only the message handlers under the next two areas called. Nothing left in the
   * game calls, branches to or points at them (checked on the three discs, tools/gamepatch.py TRK_CAVE3). */
  .trkcave3 0x802537EC : {
    *(.trkcave_ws49)
    /* unpack.c, ws50 */
    *(.unpack)
    /* widescreen.c, ws52 */
    *(.trkcave_ws52)
    /* cutscene_shots.c: last, the list grows */
    *(.trkcave_ws49_shots)
    /* shards.S, ws60 */
    *(.trkcave3_ws60)
  }
  ASSERT(. <= 0x80254228, "ws49 / ws50 code doesn't fit in the fourth area (0x802537EC-0x80254228)")
  /* ws41: a third code area just before it, 0x80254228-0x802548E8 (0x6C0 bytes): MetroTRK's nub, event queue,
   * serial handler and dispatcher (fn_80254228 through TRKInitializeDispatcher), which only InitMetroTRK / TRK_main
   * reach (checked: no other caller or pointer, tools/gamepatch.py TRK_CAVE2). Code of ws41 and later goes in
   * ".trkcave_ws41"; the first area is full. */
  .trkcave2 0x80254228 : {
    *(.trkcave_ws41)
    /* ws44's (qol.c: qol_hit_contact). */
    *(.trkcave_ws44)
    /* ws45's (shatter.c). */
    *(.trkcave_ws45)
    /* ws46's (texture_list.S). */
    *(.trkcave_ws46)
    /* ws48's (fullwidth.S: ws_sprite_800A1BA4); the first area has 52 bytes left. */
    *(.trkcave_ws48)
  }
  ASSERT(. <= 0x802548E8, "ws41 code doesn't fit in the third area (0x80254228-0x802548E8)")
  .trkcave 0x802548E8 : {
    *widescreen.c.o(.trkcave .trkcave.*) *fullwidth.S.o(.trkcave .trkcave.*)
    *camera.c.o(.trkcave .trkcave.*) *qol.c.o(.trkcave .trkcave.*) *qol.S.o(.trkcave .trkcave.*)
    *autoload.c.o(.trkcave .trkcave.*) *dcmusic.c.o(.trkcave .trkcave.*)
    *cutscene.c.o(.trkcave .trkcave.*)
    /* Since ws38, new code also fills the bytes left free before the stubs (0x44 in ws36; ws38's
     * ws_banner_pull_in), since with ws39 and ws40 the area's end is full. */
    *(.trkcave_gap)
    ASSERT(. <= ADDR(.trkcave) + 0x26F4, "MetroTRK-area code runs into the pinned cutscene stubs")
    . = ADDR(.trkcave) + 0x26F4;
    *(.trkcave_stubs)
    *(.trkcave .trkcave.*)
    *(.trkcave_late)
    /* ws36's code after all of that, for the same reason. */
    *(.trkcave_ws36)
    /* Then ws37's. */
    *(.trkcave_ws37)
    /* Then ws38's. */
    *(.trkcave_ws38)
    *(.trkcave_ws38_rodata)
    /* ws39's (qol.c, issue #36), after ws37's and ws38's. */
    *(.trkcave_ws39)
    /* ws40's qol_ship_hit_ws40 is gone (ws41 replaces it, in the third area); its section stays listed. */
    *(.trkcave_ws40)
    /* ws47's (battle_load.S). */
    *(.trkcave_ws47)
    /* sheet.S, ws68: the last 52 bytes, all of them */
    *(.trkcave_sheet)
  }
  ASSERT(. <= 0x80257AF8, "patch code doesn't fit in the MetroTRK area (0x802548E8-0x80257AF8)")
  /DISCARD/ : { *(.comment) *(.eh_frame) *(.note*) }
  /* ws54 / ws55: a fifth code area, 0x80257C00-0x80259480 (0x1880 bytes): MetroTRK's exception handlers, context swap and
   * target requests, up to TRKAccessFile (which the C library's console code calls and which stays). Only MetroTRK's own
   * code and the vectors it installs reach them (checked on the three discs, tools/gamepatch.py TRK_CAVE4). The bytes from
   * 0x80257AF8 on are TRK_flush_cache and a fill routine: left alone. */
  .trkcave4 0x80257C00 : {
    *(.trkcave4_text .trkcave4_text.*)
    *(.trkcave4_rodata .trkcave4_rodata.*)
    *turn.c.o(.rodata .rodata.*) *wide56.c.o(.rodata .rodata.*) *skin.c.o(.rodata .rodata.*)
    *pieces.c.o(.rodata .rodata.*)
    /* uv_scroll.S, ws57 */
    *(.trkcave4_ws57)
    /* The shorter bounds test must not move ws_skin_untested, the pieces routines
     * or the empty strip list that older states can still point to (#72). */
    *(.trkcave4_ws59_bounds)
    *(.trkcave4_sky_check)
    ASSERT(. <= ADDR(.trkcave4) + 0x160C, "bounds test overlaps ws_skin_untested")
    . = ADDR(.trkcave4) + 0x160C;
    *(.trkcave4_ws59)
    *(.trkcave4_ws59_rodata)
    *(.trkcave4_sky_entries)
    /* shots.S: last, the list grows. Where ws61 had it: skin.c has become shorter (ws62), and this code keeps its speed
     * profile. */
    ASSERT(. <= ADDR(.trkcave4) + 0x1814, "code runs into the old empty list before shots.S")
    /* skin.c's empty list of strips stood here until ws60. The game's table of stored lists in an older build's save state can
     * still point at it: an empty list stays here (ws68). */
    . = ADDR(.trkcave4) + 0x1814;
    LONG(0x00FF00FF)
    *(.trkcave4_ws61_shots)
  }
  ASSERT(. <= 0x80259480, "code doesn't fit in the fifth area (0x80257C00-0x80259480)")
  /* ws62: a seventh code area, 0x80262C00-0x80263350 (0x750 bytes): the driver of the debugger's serial cable (DBWrite
   * through the transfer routine). Only InitMetroTRKCommTable holds its addresses, for MetroTRK, which runs only with a
   * debugger (checked on the three discs: no other branch, no pointer, no other address made in code). It begins and ends
   * so that no 0x200 piece of it holds code of the game's on any disc: the sine next to it keeps its speed profile. */
  .trkcave6 0x80262C00 : {
    /* farthest.S */
    *(.trkcave6_farthest)
    /* trees.c */
    *(.trkcave6_trees)
    *(.trkcave6_trees_rodata)
    *trees.c.o(.rodata .rodata.*)
    /* left_out.S, ws63: where it was, whatever trees.c's length (ws66) */
    ASSERT(. <= ADDR(.trkcave6) + 0x618, "code runs into left_out.S")
    . = ADDR(.trkcave6) + 0x618;
    *(.trkcave6_asks)
    /* sheet.S, ws68: 40 of the last 44 bytes */
    *(.trkcave6_tube)
  }
  ASSERT(. <= 0x80263350, "code doesn't fit in the seventh area (0x80262C00-0x80263350)")
}
