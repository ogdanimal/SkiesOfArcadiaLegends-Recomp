// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <string_view>

// What the Steam Deck tuning (deck_profile.cpp) knows of each disc: the same functions, variables and files of the game
// stand elsewhere on the three. The addresses were matched function by function; an instruction word before a wait (its
// call) differs with the distance. Rev 0 of each, as the module.
namespace host
{
struct TuningDisc
{
  std::string_view id;
  // The game's mode (6 = field, 7 = battle), map number, battle phase, and the pointer to the pads read last
  std::uint32_t mode, map, phase, pad_now;
  // Loops that ask the drive for a file until it is there: a model's or place's next part
  std::uint32_t load_wait[2];
  // music_wait.h: the battle's entry, then the two on the return; and the call before each
  std::uint32_t music_wait[3], music_call[3];
  // dsp_wait.h: the left and the right header
  std::uint32_t dsp_wait[2], dsp_call[2];
  // Off r13: the music job, the drive's command, its two error flags; and the command it holds while idle
  std::int32_t job, command, fatal, pause;
  std::uint32_t idle_command;
  // The frame-end wait's return from the loader, and what one trip is while the loader unpacks (dispatches, cycles) or
  // waits for the drive (dispatches). The generated code is split every 512 bytes, so this differs too.
  std::uint32_t poll, unpack_runs, unpack_cycles, drive_runs;
  // One trip of the entry's wait for the voices: cycles, dispatches
  std::uint32_t voice_cycles, voice_runs;
  // mapdecode.h: how far the unpacker (USA 0x801c6f1c) is from the USA's, and where it returns to
  std::uint32_t decoder_shift, decoder_return;
  // Sizes that differ: the packed and unpacked bytes of a099aa.mld and mg000.mld, the voices (rounded as they are read), and the
  // first boss's icons
  std::uint32_t map_packed, map_unpacked, model_packed, model_unpacked, voice_info, voice_samples, icons;
  // hw_dsp.cpp AramDma: 0 while the game stands still for a file it fetches back from sound memory (USA fn_8022ACA8)
  std::uint32_t sound_copy_done;
  // interp60.cpp: the field's camera manager (USA lbl_80311970): +0 its mode, from 2 on +0x10 the eye, +0x1C the angles
  std::uint32_t camera;
  // The battle's camera, written before the picture is drawn: +0 the view (3 rows of 4 floats, world to view), +0x40 the
  // attack's or spell's camera in charge (already the next picture's when one ends), +0x4C the eye. And the battle's
  // state: 4 to 7 while the camera is valid.
  std::uint32_t battle_camera, battle_state;
  // The pointer to the matrix stack's bottom: in the field's modes the view (as above) of the picture just drawn
  std::uint32_t view_pointer;
  // The view's sides (USA lbl_80345850): +8 right, +0x10 up, at depth 1 times the screen's scales at +0x28 and +0x2C
  std::uint32_t view_sides;
  // More loops that ask for the drive's or a file's state until it is done (LoadWait, cpu.cpp): the sound system's start,
  // the sound job (five) and a packed file's header. One place a loop: two in one take turns, and nothing is ever skipped.
  // (The game patch's own loop moves with the patch: LoadWaits finds it.) Then the two functions they ask, and MusyX's
  // wait for its full queue.
  std::uint32_t waits[7], drive_state, read_state, sound_queue;
  // hw_di.cpp ScriptBankRead: the return from the call in script command 0x45 (LoadSoundMlt), and what it calls
  std::uint32_t script_bank, bank_load;
  // The loops that wait for the memory card (LoadWait, cpu.cpp), one place a loop: a slot is opened (Continue, a save), looked
  // at, and the title's and the save menu's list. Where they come back from their look at the reset button, and that function:
  // the return from the card's result never comes to the main loop, the module goes on by itself there
  std::uint32_t card_wait[3], reset_look;
  // The next fight, set in the picture that starts it (BtlEncounterTick, USA 800c1d08): +0 a script's fight or -1, +2 the
  // enemies' group, +4 the arena (s###.sml; read at USA 8000cb70)
  std::uint32_t fight_setup;
};

inline constexpr TuningDisc TUNING_DISCS[] = {
    {"GEAE8P", 0x803475cc, 0x80311ac4, 0x8034733c, 0x80311a60, {0x801c659c, 0x801c6ec4},
     {0x80218d9c, 0x80219394, 0x80219538}, {0x4bfb88f5, 0x4bfb82fd, 0x4bfb8159},
     {0x80215d78, 0x80215de4}, {0x4bfbb919, 0x4bfbb8ad}, -28472, -27936, -27912, -27920, 0x803180e0,
     0x801dc498, 6, 115, 7, 105, 5, 0, 0x801c6b74, 341024, 570720, 312906, 608064, 0x53e0, 0x40140, 0x1880, 0x80347860, 0x80311970,
     0x80309ec8, 0x8034737c, 0x80347eb0, 0x80345850,
     {0x8021a018, 0x80216cec, 0x802180dc, 0x8021811c, 0x80218768, 0x802187a0, 0x801c6d10},
     0x801d168c, 0x8023cd10, 0x80284ba8, 0x801fa25c, 0x80219378,
     {0x801a2568, 0x801a2704, 0x801a29f8}, 0x801dc214, 0x803097f0},
    {"GEAP8P", 0x8034acec, 0x80315154, 0x8034aa54, 0x803150e0, {0x801c871c, 0x801c9044},
     {0x8021b610, 0x8021bc08, 0x8021bdac}, {0x4bfb7731, 0x4bfb7139, 0x4bfb6f95},
     {0x802185ec, 0x80218658}, {0x4bfba755, 0x4bfba6e9}, -28368, -27912, -27888, -27896, 0x8031b6a0,
     0x801de124, 6, 115, 7, 105, 5, 0x2180, 0x801c8cf4, 341024, 570720, 312906, 608064, 0x53e0, 0x40140, 0x1880, 0x8034af88, 0x80314ff0,
     0x8030d548, 0x8034aa94, 0x8034b590, 0x80348e10,
     {0x8021c88c, 0x80219560, 0x8021a950, 0x8021a990, 0x8021afdc, 0x8021b014, 0x801c8e90},
     0x801d2d3c, 0x8023f364, 0x80287394, 0x801fc87c, 0x8021bbec,
     {0x801a382c, 0x801a39c8, 0x801a3cbc}, 0x801dde28, 0x8030ce70},
    {"GEAJ8P", 0x80347048, 0x80311544, 0x80346dbc, 0x803114e0, {0x801c668c, 0x801c6fb4},
     {0x80218b14, 0x8021910c, 0x802192b0}, {0x4bfb8d2d, 0x4bfb8735, 0x4bfb8591},
     {0x80215af0, 0x80215b5c}, {0x4bfbbd51, 0x4bfbbce5}, -28472, -27944, -27920, -27928, 0x80317b60,
     0x801dc29c, 6, 115, 7, 105, 5, 0xf0, 0x801c6c64, 345237, 599392, 302146, 567104, 0x51c0, 0x447a0, 0x15e0, 0x803472d8, 0x803113f0,
     0x80309948, 0x80346dfc, 0x80347930, 0x803452d0,
     {0x80219d90, 0x80216a64, 0x80217e54, 0x80217e94, 0x802184e0, 0x80218518, 0x801c6e00},
     0x801d183c, 0x8023c894, 0x80284658, 0x801f9fd4, 0x802190f0,
     {0x801a2614, 0x801a27b0, 0x801a2aa4}, 0x801dc050, 0x80309270},
};

constexpr const TuningDisc* FindTuningDisc(std::string_view id)
{
  for (const TuningDisc& disc : TUNING_DISCS)
    if (disc.id == id)
      return &disc;
  return nullptr;
}

// The loaded module's; the USA's before one is loaded (cpu.cpp)
const TuningDisc& Tuning();
}  // namespace host
