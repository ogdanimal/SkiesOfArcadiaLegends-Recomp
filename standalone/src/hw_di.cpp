// Disc interface: the DI registers and the drive commands a GameCube game sends
// (DVDInterface.cpp: RegisterMMIO, ExecuteCommand, UpdateInterrupts). Reads complete when Dolphin's
// drive model says (DVDMath.cpp, ScheduleReads: seeks, rotation, the CAV read speed and the 1 MiB read-ahead
// buffer), as the Dolphin build does by default; a faster drive left the USA intro waiting forever after its
// last model load. Audio streaming (DTK) is off, as the disc header asks.
// SPDX-License-Identifier: GPL-3.0-or-later
#include "dolphin_state.h"
#include "dsp_wait.h"
#include "host.h"
#include "state.h"

#if defined(__linux__) && !defined(__ANDROID__)
#include <sys/resource.h>
#include <time.h>
#endif
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include "music_wait.h"
#include <string_view>
#include <vector>

namespace host
{
namespace
{
enum : u32
{
  DISR_BREAK = 1,
  DISR_DEINTMASK = 2,
  DISR_DEINT = 4,
  DISR_TCINTMASK = 8,
  DISR_TCINT = 0x10,
  DISR_BRKINTMASK = 0x20,
  DISR_BRKINT = 0x40,
  DICVR_CVR = 1,
  DICVR_CVRINTMASK = 2,
  DICVR_CVRINT = 4,
};
enum DriveError : u32
{
  ERR_NONE = 0x000000,
  ERR_READ = 0x031100,  // unrecovered read error (DVDThread::FinishRead)
  ERR_INVALID_COMMAND = 0x052000,
  ERR_NO_AUDIO_BUF = 0x052001,
};

u32 s_disr = 0, s_dicvr = 0, s_cmd[3] = {}, s_dimar = 0, s_dilength = 0, s_dicr = 0, s_diimmbuf = 0;
u32 s_dicfg = 1;
u32 s_error = ERR_NONE;
bool s_drive_ready = false;  // a read has been made
bool s_pending_deint = false;
u64 s_reads = 0, s_bytes = 0;

// ---- Dolphin's drive timing (DVDMath.cpp and DVDInterface::ScheduleReads, GameCube discs only) ----
constexpr double WII_DISC_LAYER_SIZE = 0x118240000;
constexpr double DVD_INNER_RADIUS = 0.024;
constexpr double WII_DVD_OUTER_RADIUS = 0.058;
constexpr double GC_DVD_OUTER_RADIUS = 0.038;
constexpr double DVD_TRACK_PITCH = 0.00000074;
constexpr double GC_DISC_INNER_READ_SPEED = 1024 * 1024 * 2.1;    // bytes/s
constexpr double GC_DISC_OUTER_READ_SPEED = 1024 * 1024 * 3.325;  // bytes/s
constexpr double GC_ROTATIONS_PER_SECOND = 28.5;
constexpr double SHORT_SEEK_MAX_DISTANCE = 0.001;   // 1 mm
constexpr double SHORT_SEEK_CONSTANT = 0.035;       // seconds
constexpr double SHORT_SEEK_VELOCITY_INVERSE = 50;  // s/m
constexpr double LONG_SEEK_CONSTANT = 0.075;        // seconds
constexpr double LONG_SEEK_VELOCITY_INVERSE = 4.5;  // s/m
constexpr u64 MINIMUM_COMMAND_LATENCY_US = 300;
constexpr u64 READ_COMMAND_LATENCY_US = 600;
constexpr u64 STREAMING_BUFFER_SIZE = 1024 * 1024;
constexpr u64 DVD_ECC_BLOCK_SIZE = 16 * 0x800;
constexpr u64 BUFFER_TRANSFER_RATE = 32 * 1024 * 1024;  // bytes/s from the drive's buffer

// The read-ahead buffer (not in save states: after a load the next read starts unbuffered)
u64 s_buffer_start_offset = 0, s_buffer_end_offset = 0, s_buffer_start_time = 0, s_buffer_end_time = 0;

void ResetReadBuffer()
{
  s_buffer_start_offset = s_buffer_end_offset = s_buffer_start_time = s_buffer_end_time = 0;
}

double PhysicalPosition(u64 offset)
{
  return std::sqrt(static_cast<double>(offset) / WII_DISC_LAYER_SIZE *
                       (WII_DVD_OUTER_RADIUS * WII_DVD_OUTER_RADIUS - DVD_INNER_RADIUS * DVD_INNER_RADIUS) +
                   DVD_INNER_RADIUS * DVD_INNER_RADIUS);
}

double SeekTime(u64 from, u64 to)
{
  const double distance = std::fabs(PhysicalPosition(from) - PhysicalPosition(to));
  if (distance < SHORT_SEEK_MAX_DISTANCE)
    return distance * SHORT_SEEK_VELOCITY_INVERSE + SHORT_SEEK_CONSTANT;
  return distance * LONG_SEEK_VELOCITY_INVERSE + LONG_SEEK_CONSTANT;
}

double RotationalLatency(u64 offset, double time)
{
  const double target = std::fmod(PhysicalPosition(offset) / DVD_TRACK_PITCH, 1.0);
  const double start = std::fmod(time * GC_ROTATIONS_PER_SECOND, 1.0);
  return std::fmod(target + 1.0 - start, 1.0) / GC_ROTATIONS_PER_SECOND;
}

double RawReadTime(u64 offset, u64 length)
{
  const double position = PhysicalPosition(offset + length / 2);
  const double speed = (position - DVD_INNER_RADIUS) / (GC_DVD_OUTER_RADIUS - DVD_INNER_RADIUS) *
                           (GC_DISC_OUTER_READ_SPEED - GC_DISC_INNER_READ_SPEED) +
                       GC_DISC_INNER_READ_SPEED;
  return length / speed;
}

// SKIES_DI_FAST=1: the timing before 2026-10-27 (100 us a command, about 16 MB/s, no seeks), for test
// routes (SKIES_PRESS_FILE) recorded with it; it leaves the USA intro waiting after its last model load.
// Read on first use, not at static init: Android applies env.txt in main().
bool Fast()
{
  static const bool s_fast = [] {
    const char* v = std::getenv("SKIES_DI_FAST");
    return v && v[0] != '0';
  }();
  return s_fast;
}

// Opt-in experiment for the US world map. A cold boot, an unrelated battle or a
// loaded mid-battle state must never arm the return path on its own.
enum class BattleDrive { Normal, Battle, Returning };
bool s_battle_enabled = false;
// A disc whose files and addresses tuning_disc.h knows, with the drive's own timing: what a fight stops for is read
// without seeks (EntryInfoRead, BattleEffectRead), on every platform
bool s_fight_files = false;
BattleDrive s_phase = BattleDrive::Normal;
bool s_on_world_map = false;
bool s_prefetch_pending = false;
bool s_map_return = false;  // a fight on the world map was seen, and its return isn't over
u64 s_map_return_end = 0;   // once a bank has been read: when it is over
u64 s_ship_entry_end = 0;   // a ship battle's entry: over a second after its last read
int s_battle_return = 0;  // the way back from a fight: 1 the scene's files, 2 its sound banks (BattleReturnRead)
int s_map_change = 0;  // the map on its way, 0: none (MapChangeRead)
u64 s_world_entry_end = 0;  // the way to the world map: when it is over
u64 s_return_start = 0;
// Native state recovery is music-only. Do not alter drive speed, serialized state,
// pending DI completion or the live battle/return state machine.
bool s_music_restored_battle = false;
u64 s_music_restored_return = 0;

void ResetDriveTiming()
{
  dspwait::reset();
  ResetReadBuffer();
  s_phase = BattleDrive::Normal;
  s_map_return = false;
  s_map_return_end = 0;
  s_ship_entry_end = 0;
  s_battle_return = 0;
  s_map_change = 0;
  s_world_entry_end = 0;
  s_on_world_map = false;
  s_prefetch_pending = false;
  musicwait::reset();
  s_music_restored_battle = false;
  s_music_restored_return = 0;
  s_return_start = 0;
}

void ObserveBattle()
{
  if (!s_battle_enabled)
    return;
  const u32 mode = Read32(Tuning().mode);
  const bool map99 = Read32(Tuning().map) == 99;
  const bool field = map99 && mode == 6;
  // A native battle restore has no prior field observation. Re-enter only the
  // existing allowlisted return phase on the first confirmed map transition.
  static const bool resume_return = [] {
    const char* value = std::getenv("SKIES_RESTORE_RETURN");
    return value && std::string_view(value) == "1";
  }();
  const bool restored_return = resume_return && field && s_music_restored_battle;
  // Arm a fresh window only after observing the transition out of a restored
  // map-99 battle. Leave it on the next field exit, even if no bank was read.
  if (!field)
    s_music_restored_return = 0;
  if (s_music_restored_battle && !(map99 && mode == 7))
  {
    s_music_restored_battle = false;
    if (field)
      s_music_restored_return = Now();
  }
  BattleDrive next = BattleDrive::Normal;
  if (map99 && mode == 7 && (s_on_world_map || s_phase == BattleDrive::Battle))
    next = BattleDrive::Battle;
  else if (field && (s_phase == BattleDrive::Battle || restored_return))
  {
    s_return_start = Now();
    next = BattleDrive::Returning;
  }
  else if (field && s_phase == BattleDrive::Returning && Now() - s_return_start < 3ULL * CPU_HZ)
    next = BattleDrive::Returning;
  s_on_world_map = field;
  if (s_phase == next)
    return;
  ResetReadBuffer();
  s_phase = next;
  const char* prefetch = std::getenv("SKIES_RETURN_PREFETCH");
  s_prefetch_pending = next == BattleDrive::Battle && prefetch && std::string_view(prefetch) == "1";
  if (std::getenv("SKIES_DI_TRACE"))
    Log("[battle-di] %.3f s %s\n", static_cast<double>(Now()) / CPU_HZ,
        next == BattleDrive::Battle ? "battle" : next == BattleDrive::Returning ? "return" : "normal");
}

// The first boss's battle. Reject other assets and layouts, even on the same map.
bool AntonioEntryRead(u64 offset, u32 length)
{
  static const bool enabled = [] {
    const char* value = std::getenv("SKIES_ANTONIO_ENTRY");
    return value && std::string_view(value) == "1";
  }();
  if (!enabled || !FindTuningDisc(ModuleGameId()) || Read32(Tuning().map) != 101 ||
      Read32(Tuning().mode) != 7)
    return false;

  // By name and place in the file: where a file is on the disc differs between the disc's own table and the one in
  // a Dolphin build's state (DiscAdoptGuestFst)
  u64 at = 0;
  const auto file = DiscPathAt(offset, &at);
  const auto header_or = [&](u32 rest) { return (at == 0 && length == 0x20) || (at == 0x10 && length == rest); };
  if (file == "epevent.evp")
    return header_or(0x50e0);
  if (file == "stsicon.mld")
    return header_or(Tuning().icons);
  if (file == "s003.sml")
    return (at == 0 && length == 0x20) ||
           (at >= 0x10 && at < 0x120010 && (at - 0x10) % 0x20000 == 0 && length == 0x20000) ||
           (at == 0x120010 && length == 0x8940);
  if (file == "s003.sst")
    return header_or(0x1a0);
  return false;
}

bool BattleRead(u64 offset)
{
  ObserveBattle(); // The first command can precede the next VI field.
  if (s_phase == BattleDrive::Battle)
  {
    if (s_prefetch_pending && DiscPathAt(offset) == "pcwin.mlk")
    {
      s_prefetch_pending = false;
      DiscPrefetchReturn();
    }
    return true;
  }
  if (s_phase != BattleDrive::Returning)
    return false;
  // Only the measured map reload. Keep unrelated reads on the normal drive.
  static constexpr std::string_view assets[] = {
      "ts000110.gvr", "me099e.sct", "a099a.ect", "a099a_ep.enp", "sora00.mld", "hrs_bend.bin",
      "a099e.mld", "a099aa.mld", "fiel41a.mld", "fiel42a.mld", "fiel43a.mld", "fiel31a.mld",
      "fiel32a.mld", "fiel33a.mld", "fiel21a.mld", "fiel22a.mld", "fiel23a.mld"};
  const auto name = DiscPathAt(offset);
  return std::find(std::begin(assets), std::end(assets), name) != std::end(assets);
}

// On every platform (SKIES_ENTRY_INFO=0: the drive's own timing): just before a battle's transition the game stands
// still for the descriptions of the battle music (m0458 to m0465) and the voices (stv##), 20 to 37 KB each, about
// 0.1 s apiece for the drive's jump back to them. It does nothing else meanwhile, so nothing can overtake them. Without the seek.
bool EntryInfoRead(u64 offset, u32 length)
{
  static const bool enabled = [] {
    const char* value = std::getenv("SKIES_ENTRY_INFO");
    return !value || std::string_view(value) != "0";
  }();
  if (!enabled || length > 0x20000 || Read32(Tuning().mode) != 6)
    return false;
  const std::string name = DiscPathAt(offset);
  const auto digit = [&name](size_t at) { return name[at] >= '0' && name[at] <= '9'; };
  return name.size() == 10 && name.ends_with(".info") &&
         ((name.starts_with("stv") && digit(3) && digit(4)) || (name >= "m0458.info" && name <= "m0465.info"));
}

// On every platform (SKIES_BATTLE_FILES=0: the drive's own timing): in a battle on any map, what the game stops
// drawing for while an attack starts is read without the drive's seeks: spell and attack effects (f0500080.mlk, pcp00.mlk), voices (stv01.samp, .info) and the
// 96-byte headers of the streamed effects. World map battles read everything like that already. Scripts, models
// and the rest keep the drive's timing: the USA intro's script stalls when its files come too soon.
bool s_keep_place = false;  // WithoutSeek's last read: the drive is at the file afterwards, as with its own timing (ReadLatency)
bool BattleEffectRead(u64 offset, u32 length)
{
  static const bool enabled = [] {
    const char* value = std::getenv("SKIES_BATTLE_FILES");
    return !value || std::string_view(value) != "0";
  }();
  if (!enabled)
    return false;
  if (Read32(Tuning().mode) != 7)
  {
    // A ship battle (a map from 500 to 599, in the field's mode) streams only its victory
    const u32 map = Read32(Tuning().map);
    return s_keep_place = length == 0x60 && map >= 500 && map < 600 && DiscPathAt(offset).ends_with(".dsp");
  }
  const std::string name = DiscPathAt(offset);
  const auto matches = [&name](std::string_view pattern) {  // # = a digit
    return name.size() == pattern.size() &&
           std::equal(name.begin(), name.end(), pattern.begin(),
                      [](char c, char p) { return p == '#' ? c >= '0' && c <= '9' : c == p; });
  };
  s_keep_place = length == 0x60 && name.ends_with(".dsp");
  return s_keep_place || matches("f#######.mlk") || matches("pcp##.mlk") || matches("stv##.samp") ||
         matches("stv##.info");
}

// A file name against a pattern: # = a digit, ? = a letter
bool NameMatches(std::string_view name, std::string_view pattern)
{
  return name.size() == pattern.size() && std::equal(name.begin(), name.end(), pattern.begin(), [](char c, char p) {
    return p == '#' ? c >= '0' && c <= '9' : p == '?' ? c >= 'a' && c <= 'z' : c == p;
  });
}

// The way into a fight: its files are read by a thread of their own before the game asks for them, so that a slow card or a
// phone's storage doesn't hold up the game's thread. Nothing changes for the game: it reads the same bytes itself, at the same
// time. The fight's music comes first of all, 1.6 s before the arena; then the arena's number is known. Each figure's
// m?###0.std names its big m?###.mld (at least 1.3 s later). SKIES_FIGHT_AHEAD=0: as up to v0.95.5.
void FightAhead(u64 offset)
{
  static const bool enabled = [] {
    const char* value = std::getenv("SKIES_FIGHT_AHEAD");
    return (!value || std::string_view(value) != "0") && FindTuningDisc(ModuleGameId());
  }();
  static std::string s_cupil;
  if (!enabled)
    return;
  const u32 mode = Read32(Tuning().mode);
  if (mode != 6 && mode != 7)
    return;
  u64 at = 0;
  const std::string name = DiscPathAt(offset, &at);
  if (at != 0)
    return;
  if (mode == 6)
  {
    const bool music = NameMatches(name, "m04##.samp") && name >= "m0458.samp" && name <= "m0465.samp";
    if (music)
      DiscFightAhead(Read16(Tuning().fight_setup + 4));
    if (music || NameMatches(name, "stv##.samp"))
      DiscAhead({name.substr(0, name.size() - 5) + ".info"}, true);
  }
  else if (NameMatches(name, "m?###0.std"))
  {
    // Vyse, Aika and Fina are in memory from the field. With Fina comes Cupil, ma010 to ma025 by its form: the one of the
    // last fight, and before the first one all sixteen (2.6 MB), after everything else
    const std::string who = name.substr(0, 5);
    if (who == "ma002")
    {
      std::vector<std::string> forms;
      for (int form = 10; form <= 25; ++form)
        if (const std::string cupil = "ma0" + std::to_string(form); s_cupil.empty() || s_cupil == cupil)
          forms.insert(forms.end(), {cupil + ".mld", cupil + ".std"});
      DiscAhead(forms, !s_cupil.empty());
    }
    else if (who != "ma000" && who != "ma001")
      DiscAhead({who + ".mld", who + ".std"}, true);
  }
  else if (name >= "ma010.mld" && name <= "ma025.mld" && NameMatches(name, "ma0##.mld"))
    s_cupil = name.substr(0, 5);
}

// On every platform (SKIES_MAP_RETURN=0: the drive's own timing): from a fight or a ship battle back to the world map the picture is
// black while the game waits for the drive, up to 1 s before the EXP screen (its paper, then the map's script, camera, entry and sky
// files) and 0.5 s after it (the sound banks the script asks for); 2.4 s more after a ship battle (the map's pieces). It does nothing
// else meanwhile. Without the drive's jumps, for every story stage's files (me099a to me099q, sora00 to 02).
bool MapReturnRead(u64 offset)
{
  static const bool enabled = [] {
    const char* value = std::getenv("SKIES_MAP_RETURN");
    return !value || std::string_view(value) != "0";
  }();
  if (!enabled)
    return false;
  const u32 mode = Read32(Tuning().mode);
  const u32 map = Read32(Tuning().map);
  const bool ship = map >= 500 && map < 600 && mode == 6;  // a ship battle is a map of its own
  if (ship || (map == 99 && mode == 7))
    s_map_return = true;
  else if (map != 99 || mode != 6 || (s_map_return_end && Now() > s_map_return_end))
    s_map_return = false;
  if (!s_map_return || ship || mode != 6)
  {
    s_map_return_end = 0;
    return false;
  }
  const std::string name = DiscPathAt(offset);
  const auto matches = [&name](std::string_view pattern) { return NameMatches(name, pattern); };
  // The script's sound banks: the stage's music (m5980000), a story tune (m0232), the map's sounds (k8000002), in an order that differs
  // by stage. It is over a second after the last of them
  const bool bank = (name[0] == 'm' || name[0] == 'k') && (name.ends_with(".info") || name.ends_with(".samp"));
  // After a ship battle the map's pieces come after the banks, 2.4 s of them, and the picture stays black. After a fight on deck they
  // come during the EXP screen, where nothing waits for them
  const bool piece = s_map_return_end && matches("fiel##?.mld");
  if (bank || piece)
    s_map_return_end = Now() + CPU_HZ;
  return bank || piece || matches("ts000110.gvr") || matches("me099?.sct") || matches("a099a.ect") || matches("a099a_ep.enp") ||
         matches("a099a_##ep.enp") || matches("sora##.mld") || matches("hrs_bend.bin");
}

// The start of an ordinary battle: around the last picture of the transition the game waits while the drive jumps to the story fights'
// table (epevent.evp, 0.16 s, only in those), to the icons and to the arena, 0.4 s. Without the jumps. The fighters' own files load
// behind the camera's opening move and keep the drive's time.
bool BattleEntryRead(u64 offset)
{
  static const bool enabled = [] {
    const char* value = std::getenv("SKIES_BATTLE_ENTRY");
    return !value || std::string_view(value) != "0";
  }();
  if (!enabled || Read32(Tuning().mode) != 7)
    return false;
  const std::string name = DiscPathAt(offset);
  return name == "epevent.evp" || name == "stsicon.mld" || NameMatches(name, "s###.sml") || NameMatches(name, "s###.sst");
}

// The start of a ship battle (maps 500-599): from the read of its script until the last file of the entry, the picture is black
// and the drive jumps between eight places for about 0.8 s. Without the jumps. The entry's own files only.
bool ShipEntryRead(u64 offset)
{
  static const bool enabled = [] {
    const char* value = std::getenv("SKIES_SHIP_ENTRY");
    return !value || std::string_view(value) != "0";
  }();
  if (!enabled || Read32(Tuning().mode) != 6)
    return false;
  const std::string name = DiscPathAt(offset);
  const auto matches = [&name](std::string_view pattern) { return NameMatches(name, pattern); };
  const bool entry = Now() < s_ship_entry_end &&
                     (matches("r5##?.tec") || matches("a5##?.mld") || matches("sbek####.mld") || matches("stsicon.mld") ||
                      matches("HrsBin_sbp.mll") || matches("m####.info") || matches("m####.samp"));
  if (!entry && !matches("me5##?.sct"))
    return false;
  s_ship_entry_end = Now() + CPU_HZ;
  return true;
}

// The field's state (gModeStates[6], the same place after the map number on the three discs): 8 = its script runs
constexpr u32 FIELD_STATE = 0x28, FIELD_RUNS = 8;

// On every platform (SKIES_BATTLE_RETURN=0: the drive's own timing): the same way back to any other place, a story or dungeon fight.
// First the EXP screen's paper, then the scene's script, its random fights' tables (dungeons) and its camera. After the EXP screen,
// black again, the sound banks the script asks for in its first pass. The game waits for them with nothing else to do.
// MapReturnRead has the world map. It is over with the scene's first picture (DiPicture)
bool BattleReturnRead(u64 offset)
{
  static const bool enabled = [] {
    const char* value = std::getenv("SKIES_BATTLE_RETURN");
    return !value || std::string_view(value) != "0";
  }();
  if (!enabled)
    return false;
  const u32 mode = Read32(Tuning().mode);
  if (mode == 7)
    s_battle_return = 1;
  else if (mode != 6)
    s_battle_return = 0;  // the game's own reset in the fight: the title, then a new game's first scene
  if (!s_battle_return || mode != 6)
    return false;
  const std::string name = DiscPathAt(offset);
  const auto matches = [&name](std::string_view pattern) { return NameMatches(name, pattern); };
  if (s_battle_return == 1)
  {
    // Three scripts have capitals on the disc: ME199F.sct, ME355A.sct, ME398A.sct
    if (matches("ts000110.gvr") || matches("me###?.sct") || name == "ME199F.sct" || name == "ME355A.sct" || name == "ME398A.sct" ||
        matches("a###?.ect") || matches("a###?_ep.enp") ||
        matches("a###?_##ep.enp") || matches("hrs_bend.bin"))
      return true;
    s_battle_return = 2;  // the scene's own files, behind the EXP screen: the drive's time
  }
  return Read32(Tuning().map + FIELD_STATE) == FIELD_RUNS && (name[0] == 'm' || name[0] == 'k') &&
         (name.ends_with(".info") || name.ends_with(".samp"));
}

// On every platform (SKIES_WORLD_ENTRY=0: the drive's own timing): the way to the world map takes 4 to 5 s: its script and sky, the
// map, its banks (ScriptBankRead's), and then all its pieces in one picture, which stands for 2 s. Without the drive's jumps about
// 1 to 1.3 s. It is over a second after the last of them: after that the pieces come in while the ship sails, and nothing waits.
bool WorldEntryRead(u64 offset)
{
  static const bool enabled = [] {
    const char* value = std::getenv("SKIES_WORLD_ENTRY");
    return !value || std::string_view(value) != "0";
  }();
  if (!enabled || Read32(Tuning().mode) != 6 || Read32(Tuning().map) != 99)
  {
    s_world_entry_end = 0;
    return false;
  }
  const std::string name = DiscPathAt(offset);
  const auto matches = [&name](std::string_view pattern) { return NameMatches(name, pattern); };
  const bool below = Read32(Tuning().map + FIELD_STATE) < FIELD_RUNS;
  const bool starts = below && matches("me099?.sct") && !s_map_return && !s_battle_return;
  if (!starts && Now() >= s_world_entry_end)
    return false;
  if (!below && (name[0] == 'm' || name[0] == 'k') && (name.ends_with(".info") || name.ends_with(".samp")))
  {
    s_world_entry_end = Now() + CPU_HZ;  // the pieces come after the banks
    return false;
  }
  if (!starts && !matches("fiel##?.mld") &&
      !(below && (matches("me099?.sct") || matches("a099?.ect") || matches("a099?_ep.enp") || matches("a099?_##ep.enp") ||
                  matches("sora##.mld") || matches("a099?.mld") || matches("a099aa.mld"))))
    return false;
  s_world_entry_end = Now() + CPU_HZ;
  return true;
}

// On every platform (SKIES_MAP_ENTRY=0: the drive's own timing; SKIES_MAP_MODELS=0: that for the models only): from one place to
// the next the picture is black for about 2 s, while the game waits for the new map's script and tables, then for the player and
// the map itself. Without the drive's jumps about 0.5 to 0.8 s. The banks its script asks for next are
// ScriptBankRead's. The scenes from 200 up have a switch of their own (SKIES_MAP_SCENES=0): the USA intro stalls when a model that
// a RUNNING script of me299a asks for comes too soon; here none runs yet, and 299 stays out all the same. So does the world map
// (WorldEntryRead) and the way back from a fight.
enum class MapFile { None, Entry, Model };
MapFile MapChangeRead(u64 offset)
{
  static const auto enabled = [](const char* name) {
    const char* value = std::getenv(name);
    return !value || std::string_view(value) != "0";
  };
  static const bool entry = enabled("SKIES_MAP_ENTRY"), models = enabled("SKIES_MAP_MODELS"), scenes = enabled("SKIES_MAP_SCENES");
  const u32 state = Read32(Tuning().map + FIELD_STATE);
  if (!entry || Read32(Tuning().mode) != 6 || state >= FIELD_RUNS)
  {
    s_map_change = 0;
    return MapFile::None;
  }
  const std::string name = DiscPathAt(offset);
  const auto matches = [&name](std::string_view pattern) { return NameMatches(name, pattern); };
  const auto number = [&name](size_t at) { return (name[at] - '0') * 100 + (name[at + 1] - '0') * 10 + name[at + 2] - '0'; };
  if (name.ends_with(".sct"))
    s_map_change = 0;  // (ME355A.sct and two more are in capitals)
  if (matches("me###?.sct"))
  {
    const int map = number(2);
    const bool known = map > 0 && map != 99 && (map < 200 || (scenes && map < 499 && map != 299 && map != 355));
    s_map_change = state == 3 && known && !s_battle_return && !s_map_return ? map : 0;
  }
  if (!s_map_change)
    return MapFile::None;
  if (matches("me###?.sct") || matches("a###?.ect") || matches("a###?_ep.enp") || matches("a###?_##ep.enp"))
    return MapFile::Entry;
  // Some maps have another letter's model
  if (models && state < 7 && (name == "player.mld" || (matches("a###?.mld") && number(1) == s_map_change)))
    return MapFile::Model;
  return MapFile::None;
}

// On every platform (SKIES_MENU_FILES=0: the drive's own timing): the picture stands while the save menu, the world map's chart, a
// shop, the discoveries or the bounties load their pictures and letters, 0.2 to 0.35 s, mostly for the drive's jumps. All of them
// go through one loader that waits. (The status page's doesn't: it keeps the drive's time.) The drive is where it would be afterwards.
bool MenuFileRead(u64 offset)
{
  static const bool enabled = [] {
    const char* value = std::getenv("SKIES_MENU_FILES");
    return !value || std::string_view(value) != "0";
  }();
  if (!enabled || Read32(Tuning().mode) != 6 || Read32(Tuning().map + FIELD_STATE) != FIELD_RUNS)
    return false;
  const std::string name = DiscPathAt(offset);
  static constexpr std::string_view FILES[] = {
      "ea_mc_banner.tpl", "ea_mc_icon.tpl", "save_hrs.mll", "save_hrs?.mll",      // saving (? = the European languages)
      "shop_hrs.mll",     "shop_hrs?.mll",                                        // a shop
      "sekai2##.mld",     "hrs_wmap.mll",   "wmaparea.BIN", "sonar.mld",          // the chart
      "HrsBin_Hakken.mll", "wanted.mll"};                                         // discoveries, bounties
  return s_keep_place = std::any_of(std::begin(FILES), std::end(FILES), [&name](std::string_view file) { return NameMatches(name, file); });
}

// On every platform (SKIES_SCRIPT_BANKS=0: the drive's own timing): the sound banks a scene's script asks for with command 0x45,
// which waits for them: the picture stands 0.2 to 0.7 s, mostly for the drive's jumps. Command 0xF8 asks for some of the same files
// and goes on, so it isn't the name that tells but who asks: the calls on the stack. The bank's second file is asked for by the
// drive's interrupt while the command waits, on the same stack. No picture ends meanwhile, so nothing of the script can overtake
// anything; and the drive is where it would be afterwards, so the next file comes as late after the bank as ever.
bool ScriptBankRead(u64 offset)
{
  static const bool enabled = [] {
    const char* value = std::getenv("SKIES_SCRIPT_BANKS");
    return !value || std::string_view(value) != "0";
  }();
  if (!enabled || Read32(Tuning().mode) != 6)
    return false;
  const auto on_stack = [](u32 sp) { return sp >= 0x80003000 && sp < 0x817ffff8 && (sp & 3) == 0; };
  u32 sp = g_cpu.gpr[1];
  bool asked = false;
  for (int depth = 0; depth < 32 && on_stack(sp) && !asked; ++depth)
  {
    const u32 next = Read32(sp);
    if (next <= sp || !on_stack(next))
      break;
    asked = Read32(next + 4) == Tuning().script_bank;
    sp = next;
  }
  if (!asked)
    return false;
  const std::string name = DiscPathAt(offset);
  return s_keep_place = name.ends_with(".info") || name.ends_with(".samp");
}

// How many reads each of these made faster: a test that starts from a state with another file table, or anywhere a
// player doesn't, can pass with a switch that never acts (DiTuningReport)
u64 s_battle_reads = 0, s_boss_reads = 0, s_info_reads = 0, s_effect_reads = 0, s_return_reads = 0, s_ship_reads = 0, s_entry_reads = 0, s_back_reads = 0,
    s_world_reads = 0, s_change_reads = 0, s_model_reads = 0, s_menu_reads = 0, s_bank_reads = 0;

bool WithoutSeek(u64 offset, u32 length)
{
  const bool map_return = s_fight_files && MapReturnRead(offset);  // sees every read
  const bool ship_entry = s_fight_files && ShipEntryRead(offset);
  const bool battle_return = s_fight_files && BattleReturnRead(offset);
  const bool world_entry = s_fight_files && WorldEntryRead(offset);  // these two after the ways back: they ask whether one is on
  const MapFile map_change = s_fight_files ? MapChangeRead(offset) : MapFile::None;
  u64* const count = s_battle_enabled && BattleRead(offset)               ? &s_battle_reads :
                     s_battle_enabled && AntonioEntryRead(offset, length) ? &s_boss_reads :
                     s_fight_files && EntryInfoRead(offset, length)       ? &s_info_reads :
                     s_fight_files && BattleEffectRead(offset, length)    ? &s_effect_reads :
                     map_return                                           ? &s_return_reads :
                     ship_entry                                           ? &s_ship_reads :
                     s_fight_files && BattleEntryRead(offset)             ? &s_entry_reads :
                     battle_return                                        ? &s_back_reads :
                     world_entry                                          ? &s_world_reads :
                     map_change == MapFile::Entry                         ? &s_change_reads :
                     map_change == MapFile::Model                         ? &s_model_reads :
                     s_fight_files && MenuFileRead(offset)                ? &s_menu_reads :
                     s_fight_files && ScriptBankRead(offset)              ? &s_bank_reads :
                                                                            nullptr;
  if (count)
    ++*count;
  // The drive is at the map's file afterwards: often the first file its script asks for lies right behind it, and would otherwise
  // pay for a jump from the old place that it doesn't pay with the drive's own timing
  if (count == &s_world_reads || count == &s_change_reads || count == &s_model_reads)
    s_keep_place = true;
  return count != nullptr;
}

// Cycles until a read of LENGTH bytes at OFFSET completes, and the buffer's state after it
// (ScheduleReads; Dolphin completes each ECC block apart, but the game sees only the last one's interrupt)
u64 DriveLatency(u64 offset, u32 length)
{
  const u64 now = Now();
  bool seek = false;
  u64 head, buffer_start, buffer_end;
  u64 dvd_offset = offset / DVD_ECC_BLOCK_SIZE * DVD_ECC_BLOCK_SIZE;
  const u64 first_block = dvd_offset;
  if (s_buffer_start_time == s_buffer_end_time)
    buffer_start = buffer_end = head = 0;
  else
  {
    buffer_start = s_buffer_end_offset > STREAMING_BUFFER_SIZE ? s_buffer_end_offset - STREAMING_BUFFER_SIZE : 0;
    if (now >= s_buffer_end_time)
      buffer_end = s_buffer_end_offset;
    else
      buffer_end = s_buffer_start_offset +
                   (now - s_buffer_start_time) * (s_buffer_end_offset - s_buffer_start_offset) /
                       (s_buffer_end_time - s_buffer_start_time) / DVD_ECC_BLOCK_SIZE * DVD_ECC_BLOCK_SIZE;
    head = buffer_end;
    if (dvd_offset < buffer_start)
      buffer_start = buffer_end = 0;
  }
  u64 ticks = READ_COMMAND_LATENCY_US * (CPU_HZ / 1000000);
  do
  {
    u32 chunk = static_cast<u32>((offset + 1 + DVD_ECC_BLOCK_SIZE - 1) / DVD_ECC_BLOCK_SIZE * DVD_ECC_BLOCK_SIZE - offset);
    chunk = std::min(chunk, length);
    if (dvd_offset >= buffer_start && dvd_offset < buffer_end)
      ticks += static_cast<u64>(chunk) * CPU_HZ / BUFFER_TRANSFER_RATE;
    else
    {
      if (dvd_offset != head)
      {
        seek = true;
        ticks += static_cast<u64>(CPU_HZ * SeekTime(head, dvd_offset));
        const double after_seek = static_cast<double>(now + ticks) / CPU_HZ;
        ticks += static_cast<u64>(CPU_HZ * RotationalLatency(dvd_offset, after_seek));
      }
      else
        ticks += static_cast<u64>(CPU_HZ * RawReadTime(dvd_offset, DVD_ECC_BLOCK_SIZE));
      head = dvd_offset + DVD_ECC_BLOCK_SIZE;
    }
    offset += chunk;
    length -= chunk;
    dvd_offset += DVD_ECC_BLOCK_SIZE;
  } while (length > 0);
  // The blocks kept: the last one read, the one before it and everything after
  const u64 last_block = dvd_offset;
  constexpr u64 BACKWARD_LIMIT = DVD_ECC_BLOCK_SIZE * 2;
  if (!(last_block - buffer_start <= BACKWARD_LIMIT && buffer_start != buffer_end))
  {
    s_buffer_start_offset = last_block >= buffer_end ? last_block : buffer_end;
    s_buffer_end_offset = last_block + STREAMING_BUFFER_SIZE - BACKWARD_LIMIT;
    if (seek)
      s_buffer_end_offset = std::max(s_buffer_end_offset, first_block + STREAMING_BUFFER_SIZE);
    s_buffer_start_time = now + ticks;
    s_buffer_end_time = s_buffer_start_time +
                        static_cast<u64>(CPU_HZ * RawReadTime(s_buffer_start_offset,
                                                              s_buffer_end_offset - s_buffer_start_offset));
  }
  return ticks;
}

u64 ReadLatency(u64 offset, u32 length)
{
  u64 quick = CPU_HZ / 10000 + static_cast<u64>(length) * (CPU_HZ / 1000000) / 16;
  if (Fast())
    return quick;
  s_keep_place = false;
  if (!WithoutSeek(offset, length))
    return DriveLatency(offset, length);
  if (s_keep_place)
  {
    // Files a dark or standing picture waits for (map changes, the world map, menus, a script's banks). A trial: SKIES_MAP_RATE=32
    // (MB/s, as fast as the drive's own buffer): two pieces of a model in each picture instead of three in two
    static const u64 rate = [] {
      const char* value = std::getenv("SKIES_MAP_RATE");
      const int chosen = value ? std::atoi(value) : 0;
      return static_cast<u64>(chosen >= 8 && chosen <= 128 ? chosen : 16);
    }();
    quick = CPU_HZ / 10000 + static_cast<u64>(length) * (CPU_HZ / 1000000) / rate;
    // The drive is at the file afterwards, as with its own timing. A streamed sound's first piece, which the picture
    // doesn't wait for, comes as soon after the header as ever. Else it pays for the jump, and an attack's sound
    // starts about 0.1 s later against the picture. And the model after a script's sound bank pays for its own jump.
    const u64 done = Now() + DriveLatency(offset, length);
    if (s_buffer_start_time == done)
    {
      s_buffer_start_time -= done - (Now() + quick);
      s_buffer_end_time -= done - (Now() + quick);
    }
  }
  return quick;
}

void UpdateInterrupts()
{
  const bool set = ((s_disr & DISR_DEINT) && (s_disr & DISR_DEINTMASK)) ||
                   ((s_disr & DISR_TCINT) && (s_disr & DISR_TCINTMASK)) ||
                   ((s_disr & DISR_BRKINT) && (s_disr & DISR_BRKINTMASK)) ||
                   ((s_dicvr & DICVR_CVRINT) && (s_dicvr & DICVR_CVRINTMASK));
  PiSetInterrupt(PI_INT_DI, set);
}

void Complete(u64)
{
  musicwait::reset();
  dspwait::reset();
  s_dicr &= ~1u;  // TSTART
  if (!s_pending_deint)
  {
    // FinishExecutingCommand: a completed command consumes the whole DMA length
    s_dimar += s_dilength;
    s_dilength = 0;
  }
  s_disr |= s_pending_deint ? DISR_DEINT : DISR_TCINT;
  UpdateInterrupts();
}

// Read-only Linux probes. CPU and run-queue delay are distinct from blocking
// in a system call. Missing scheduler data is unknown, not a zero-length wait.
struct ReadSample
{
  double cpu = -1;
  double ready = -1;
  long blocks = -1;
  long voluntary = -1;
  long involuntary = -1;

  void Sample()
  {
#if defined(__linux__) && !defined(__ANDROID__)
    timespec ts{};
    if (clock_gettime(CLOCK_THREAD_CPUTIME_ID, &ts) == 0)
      cpu = ts.tv_sec * 1000.0 + ts.tv_nsec * 1e-6;
    if (auto* f = std::fopen("/proc/thread-self/schedstat", "r"))
    {
      unsigned long long runtime, delay;
      if (std::fscanf(f, "%llu %llu", &runtime, &delay) == 2 && delay != 0)
        ready = static_cast<double>(delay) * 1e-6;
      std::fclose(f);
    }
    rusage usage{};
    if (getrusage(RUSAGE_THREAD, &usage) == 0)
    {
      blocks = usage.ru_inblock;
      voluntary = usage.ru_nvcsw;
      involuntary = usage.ru_nivcsw;
    }
#endif
  }
};

bool DmaRead(u64 disc_offset, u32 source_length)
{
  const u32 length = s_dilength < source_length ? s_dilength : source_length;
  if (length)
  {
    u8* dst = RamPtr(s_dimar, length);
    static const bool trace = std::getenv("SKIES_RETURN_TRACE") != nullptr;
    const bool timing = trace && s_phase == BattleDrive::Returning;
    DiscReadStats stats;
    ReadSample before;
    if (timing)
      before.Sample();
    // A big read takes 10 ms and more on a phone, on this thread. One right after a frame's end kept the frame's 60 fps
    // replay waiting (it's posted with the game's next token or retrace): the in-between came late, and the picture before
    // stayed for two refreshes. The video thread makes it meanwhile. SKIES_READ_REPLAY=0: as before.
    static const bool release = [] {
      const char* value = std::getenv("SKIES_READ_REPLAY");
      return !value || std::string_view(value) != "0";
    }();
    if (release && length >= 16 * 1024)
      VideoReleaseDeferred();
    const auto start = timing ? std::chrono::steady_clock::now() : std::chrono::steady_clock::time_point{};
    const bool ok = dst && DiscRead(disc_offset, dst, length, timing ? &stats : nullptr);
    if (timing)
    {
      const auto elapsed = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start);
      ReadSample after;
      after.Sample();
      auto delta = [](auto x, auto y) { return x < 0 || y < x ? decltype(x)(-1) : y - x; };
      Log("[return-read] bytes=%u ms=%.3f open=%.3f seek=%.3f read=%.3f hits=%u opens=%u "
          "cpu=%.3f ready=%.3f blocks=%ld voluntary=%ld involuntary=%ld offset=%llu\n",
          length, elapsed.count(), stats.open_ms, stats.seek_ms, stats.read_ms, stats.hits, stats.opens,
          delta(before.cpu, after.cpu), delta(before.ready, after.ready), delta(before.blocks, after.blocks),
          delta(before.voluntary, after.voluntary), delta(before.involuntary, after.involuntary),
          static_cast<unsigned long long>(disc_offset));
    }
    if (!ok)
    {
      Log("[di] read %llx (%u bytes) to %08x failed\n", static_cast<unsigned long long>(disc_offset),
          length, s_dimar);
      return false;
    }
  }
  ++s_reads;
  s_bytes += length;
  return true;
}

void Execute()
{
  const u8 command = static_cast<u8>(s_cmd[0] >> 24);
  bool error = false;
  u64 latency = Fast() ? CPU_HZ / 10000 : MINIMUM_COMMAND_LATENCY_US * (CPU_HZ / 1000000);
  if (command != 0xE0)
    s_error = ERR_NONE;
  switch (command)
  {
  case 0x12:  // inquiry
    Write32(s_dimar, 0x00000002);
    Write32(s_dimar + 4, 0x20060526);
    Write32(s_dimar + 8, 0x41000000);
    break;
  case 0xA8:  // read
    if ((s_cmd[0] & 0xFF) == 0x40)
      error = !DmaRead(0, 0x20);  // disc ID
    else
    {
      const u32 length = s_dilength < s_cmd[2] ? s_dilength : s_cmd[2];
      latency = ReadLatency(static_cast<u64>(s_cmd[1]) << 2, length);
      const auto begun = std::chrono::steady_clock::now();
      error = !DmaRead(static_cast<u64>(s_cmd[1]) << 2, s_cmd[2]);
      const auto took = std::chrono::steady_clock::now() - begun;
      WaitNote(took, "disc, %u bytes of %s", length,
               took < std::chrono::milliseconds(50) ? "" : DiscPathAt(static_cast<u64>(s_cmd[1]) << 2).c_str());
      if (PictureLogOn())
        PictureLogRead(begun, length);
      FightAhead(static_cast<u64>(s_cmd[1]) << 2);
      static const bool s_trace = std::getenv("SKIES_DI_TRACE") != nullptr;
      if (s_trace)
        Log("[di] read %llx +%x to %08x (%.3f s) %s\n", static_cast<unsigned long long>(s_cmd[1]) << 2,
            length, s_dimar, static_cast<double>(Now()) / CPU_HZ,
            DiscPathAt(static_cast<u64>(s_cmd[1]) << 2).c_str());
      s_drive_ready = true;
    }
    if (error)
      s_error = ERR_READ;  // what the follow-up 0xE0 reports (Dolphin: DVDThread::FinishRead)
    break;
  case 0xAB:  // seek
    break;
  case 0xE0:  // request error
    s_diimmbuf = s_error;
    s_error = ERR_NONE;
    break;
  case 0xE1:  // audio stream
  case 0xE2:  // audio status
    s_error = ERR_NO_AUDIO_BUF;
    error = true;
    break;
  case 0xE3:  // stop motor
    break;
  case 0xE4:  // audio buffer config (DTK off)
    break;
  default:
    Log("[di] unhandled command %08x %08x %08x\n", s_cmd[0], s_cmd[1], s_cmd[2]);
    s_error = ERR_INVALID_COMMAND;
    error = true;
    break;
  }
  const u64 music_return = s_return_start ? s_return_start : s_music_restored_return;
  u64 file_at = 0;
  const std::string file = s_battle_enabled && !error && command == 0xa8 && (s_cmd[0] & 255) != 0x40 ?
                               DiscPathAt(static_cast<u64>(s_cmd[1]) << 2, &file_at) :
                               std::string();
  musicwait::arm(!error && command == 0xa8 && (s_cmd[0] & 255) != 0x40 && s_battle_enabled &&
                     s_on_world_map && s_phase == BattleDrive::Normal && music_return &&
                     Now() >= music_return && Now() - music_return < 12ULL * CPU_HZ,
                 file, file_at, std::min(s_dilength, s_cmd[2]), Now() + latency);
  // Probe the same SDK poll loop on battle entry without changing media timing.
  static const bool entry_wait = [] {
    const char* option = std::getenv("SKIES_ENTRY_MUSIC_WAIT");
    return option && std::string_view(option) == "1";
  }();
  if (entry_wait && !error && command == 0xa8 && (s_cmd[0] & 255) != 0x40 &&
      s_battle_enabled && !musicwait::deadline)
  {
    const u32 length = std::min(s_dilength, s_cmd[2]);
    // The alternate voice bank uses the same SDK status query. Only arm
    // this experiment for the exact pending transfer. The existing PC,
    // command state, interrupt and next-event checks in musicwait still apply.
    static const bool voice_wait = [] {
      const char* option = std::getenv("SKIES_VOICE_WAIT");
      return option && std::string_view(option) == "1";
    }();
    if (voice_wait && file_at == 0 && length == Tuning().voice_info && file == "stv00.info")
    {
      musicwait::voice = true;
      musicwait::deadline = Now() + latency;
      musicwait::entry = true;
    }

    struct EntryRead { u64 at; u32 bytes; const char* name; };
    static const EntryRead reads[] = {
        {0, 0x80000, "m0459.samp"}, {0x80000, 0x16a0, "m0459.samp"}, {0, 0x79a0, "m0459.info"},
        {0, 0x80000, "m0460.samp"}, {0x80000, 0x1f240, "m0460.samp"}, {0, 0x168c0, "m0460.info"},
        {0, Tuning().voice_samples, "stv01.samp"}, {0, Tuning().voice_info, "stv01.info"}};
    for (const auto& read : reads)
    {
      if (read.at == file_at && read.bytes == length && file == read.name)
      {
        musicwait::deadline = Now() + latency;
        musicwait::entry = true;
        break;
      }
    }
  }
  s_pending_deint = error;
  dspwait::reset();
  if (s_battle_enabled && dspwait::enabled() && !error && command == 0xa8 &&
      (s_cmd[0] & 255) != 0x40 && std::min(s_dilength, s_cmd[2]) == 96 &&
      dspwait::header(file))
    dspwait::deadline = Now() + latency;
  Schedule(EV_DI, latency, Complete);
}
}  // namespace

std::string DiTuningReport()
{
  std::string text = "reads: battle " + std::to_string(s_battle_reads) + ", first boss " + std::to_string(s_boss_reads) +
                     ", entry info " + std::to_string(s_info_reads) + ", attacks " + std::to_string(s_effect_reads) +
                     ", map return " + std::to_string(s_return_reads) + ", ship entry " + std::to_string(s_ship_reads) +
                     ", battle entry " + std::to_string(s_entry_reads) + ", battle return " + std::to_string(s_back_reads) +
                     ", world map " + std::to_string(s_world_reads) + ", map change " + std::to_string(s_change_reads) + ", map models " + std::to_string(s_model_reads) +
                     ", menu files " + std::to_string(s_menu_reads) + ", script banks " + std::to_string(s_bank_reads);
  return text;
}

bool DiReturning()
{
  return s_phase == BattleDrive::Returning;
}

namespace
{
// After a read error the game's drive library stops the motor and waits for the lid to be opened and closed: it never asks
// again by itself. Here nobody has a lid. So the failed read (still in the command registers) is tried quietly once a second,
// and when the file can be read again, the lid "closes": the library resets the drive, checks the disc and reads anew.
// The state is all in the registers, so a save state made on the error screen goes on too.
void CloseLidWhenReadable()
{
  // DVDLowWaitCoverClose: the cover interrupt let through, nothing running, the last command stopped the motor
  if (!(s_dicvr & DICVR_CVRINTMASK) || (s_dicvr & DICVR_CVRINT) || (s_dicr & 1) || (s_cmd[0] >> 24) != 0xE3)
    return;
  static u64 s_next = 0;
  const u64 now = Now();
  if (now < s_next && s_next - now <= 3 * CPU_HZ)  // further off: a state from an earlier time was loaded
    return;
  s_next = now + CPU_HZ;
  const u32 length = s_cmd[2];
  if (length == 0 || length > 0x1800000)
    return;
  std::vector<u8> data(length);
  if (!DiscRead(static_cast<u64>(s_cmd[1]) << 2, data.data(), length))
    return;
  Log("[di] the disc can be read again: the game reads anew\n");
  s_next = now + 3 * CPU_HZ;  // the library waits 1.15 s after the lid, with the same registers
  s_dicvr |= DICVR_CVRINT;
  UpdateInterrupts();
}
}  // namespace

// The game has finished a picture. One of the running field, or of neither field nor fight: the way back from a fight is over
void DiPicture()
{
  CloseLidWhenReadable();
  if (!s_battle_return)
    return;
  const u32 mode = Read32(Tuning().mode);
  if (mode == 6 ? Read32(Tuning().map + FIELD_STATE) == FIELD_RUNS : mode != 7)
    s_battle_return = 0;
}

void DiObserveField()
{
  ObserveBattle();
}

void DiInit()
{
  s_disr = s_dicvr = s_dimar = s_dilength = s_dicr = s_diimmbuf = 0;
  s_cmd[0] = s_cmd[1] = s_cmd[2] = 0;
  s_dicfg = 1;
  s_error = ERR_NONE;
  s_drive_ready = false;
  const char* option = std::getenv("SKIES_DI_BATTLE");
  s_fight_files = !Fast() && FindTuningDisc(ModuleGameId()) &&
                  std::string_view(reinterpret_cast<const char*>(DiscHeader()), 6) == ModuleGameId() &&
                  DiscHeader()[6] == 0 && DiscHeader()[7] == 0;
  s_battle_enabled = option && std::string_view(option) == "1" && s_fight_files;
  if (option && std::getenv("SKIES_DI_TRACE"))
    Log("[battle-di] enabled=%d\n", static_cast<int>(s_battle_enabled));
  ResetDriveTiming();
  SchedRegister(EV_DI, Complete);
}

void DiDoState(StateIO& p)
{
  p.Do(s_disr);
  p.Do(s_dicvr);
  p.DoArray(s_cmd, 3);
  p.Do(s_dimar);
  p.Do(s_dilength);
  p.Do(s_dicr);
  p.Do(s_diimmbuf);
  p.Do(s_dicfg);
  p.Do(s_error);
  p.Do(s_drive_ready);
  p.Do(s_pending_deint);
  // Only a load drops the buffer; a save (and the backup taken before each load) leaves the live one
  if (p.Reading())
  {
    ResetDriveTiming();
    // Native DoAll has already restored RAM. Never reuse a pre-load deadline.
    s_music_restored_battle = s_battle_enabled && Read32(Tuning().map) == 99 && Read32(Tuning().mode) == 7;
  }
}

// A Dolphin state's DI. A command it had in flight completes here at the same time: a disc read
// (FinishReadDVDThread) with the bytes the state holds for it (the DVD thread's results), copied to
// RAM now, which the game sees only at the transfer interrupt anyway.
void DiFromDolphin(const DolphinState& d)
{
  ResetDriveTiming();
  s_disr = static_cast<u32>(d.U("hw/dvd/DISR"));
  s_dicvr = static_cast<u32>(d.U("hw/dvd/DICVR"));
  d.Array("hw/dvd/DICMDBUF", s_cmd, 3);
  s_dimar = static_cast<u32>(d.U("hw/dvd/DIMAR"));
  s_dilength = static_cast<u32>(d.U("hw/dvd/DILENGTH"));
  s_dicr = static_cast<u32>(d.U("hw/dvd/DICR"));
  s_diimmbuf = static_cast<u32>(d.U("hw/dvd/DIIMMBUF"));
  s_dicfg = static_cast<u32>(d.U("hw/dvd/DICFG"));
  s_error = static_cast<u32>(d.U("hw/dvd/error_code"));
  s_drive_ready = d.U("hw/dvd/drive_state") == 0;  // DriveState::Ready (not ReadyNoReadsMade)
  s_pending_deint = false;
  // FinishExecutingCommand (scheduled by SchedFromDolphin): its interrupt type, DEINT = 0
  for (const DolphinState::Event& e : d.Events())
  {
    if (e.name == "FinishExecutingCommand" && (e.userdata >> 32) != 3)
      s_pending_deint = (e.userdata & 0xFFFFFFFF) == 0;
  }
  const DolphinState::Event* read = d.FindEvent("FinishReadDVDThread");
  if (!read)
    return;
  const u64 results = d.U("hw/dvd/thread/result_count");
  for (u64 i = 0; i < results; ++i)
  {
    const std::string at = "hw/dvd/thread/result[" + std::to_string(i) + "]/";
    if (d.U(at + "id_key") != read->userdata)
      continue;
    // DVDThread::ReadRequest: copy_to_ram @0, output_address @4, dvd_offset @8, length @16
    const std::span<const u8> request = d.Bytes(at + "request");
    const std::span<const u8> data = d.Bytes(at + "data/data");
    u32 output = 0, length = 0;
    std::memcpy(&output, request.data() + 4, 4);
    std::memcpy(&length, request.data() + 16, 4);
    s_pending_deint = data.size() != length;
    if (!s_pending_deint && request[0] != 0)
    {
      u8* dst = RamPtr(output, length);
      if (!dst)
        throw dsr::ParseError("the state's disc read goes outside RAM");
      std::memcpy(dst, data.data(), length);
    }
    Schedule(EV_DI, read->time > Now() ? read->time - Now() : 0, Complete);
    return;
  }
  throw dsr::ParseError("the state's disc read has no data");
}

u32 DiRead32(u32 offset)
{
  switch (offset)
  {
  case 0x00:
    return s_disr;
  case 0x04:
    return s_dicvr;
  case 0x08:
  case 0x0C:
  case 0x10:
    return s_cmd[(offset - 8) / 4];
  case 0x14:
    return s_dimar;
  case 0x18:
    return s_dilength;
  case 0x1C:
    return s_dicr;
  case 0x20:
    return s_diimmbuf;
  case 0x24:
    return s_dicfg;
  default:
    return 0;
  }
}

void DiWrite32(u32 offset, u32 value)
{
  switch (offset)
  {
  case 0x00:
    s_disr = (s_disr & (DISR_DEINT | DISR_TCINT | DISR_BRKINT)) |
             (value & (DISR_DEINTMASK | DISR_TCINTMASK | DISR_BRKINTMASK | DISR_BREAK));
    if (value & DISR_DEINT)
      s_disr &= ~DISR_DEINT;
    if (value & DISR_TCINT)
      s_disr &= ~DISR_TCINT;
    if (value & DISR_BRKINT)
      s_disr &= ~DISR_BRKINT;
    UpdateInterrupts();
    return;
  case 0x04:
    s_dicvr = (s_dicvr & ~DICVR_CVRINTMASK) | (value & DICVR_CVRINTMASK);
    if (value & DICVR_CVRINT)
      s_dicvr &= ~DICVR_CVRINT;
    UpdateInterrupts();
    return;
  case 0x08:
  case 0x0C:
  case 0x10:
    s_cmd[(offset - 8) / 4] = value;
    return;
  case 0x14:
    s_dimar = value & ~0xFC00001Fu;
    return;
  case 0x18:
    s_dilength = value & ~0x1Fu;
    return;
  case 0x1C:
    s_dicr = value & 7;
    if (s_dicr & 1)
      Execute();
    return;
  case 0x20:
    s_diimmbuf = value;
    return;
  default:
    return;
  }
}

void DiStats(u64* reads, u64* bytes)
{
  *reads = s_reads;
  *bytes = s_bytes;
}
}  // namespace host
