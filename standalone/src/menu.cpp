// The in-game menu and the player options, as the Dolphin build has them
// (VideoCommon/SkiesMenu.cpp, Core/SkiesSettings.cpp, which this follows): Z+Start (or Esc, or a
// controller's Back / Select) opens the menu over the game, drawn with Dear ImGui through Aurora's
// overlay; the settings go to the same [Skies] keys and reach the game through the game patch's
// config words (ws_config, ws_hud_aspect, qol_input, cam_input); save states go through state.cpp.
// What the standalone host can't do yet isn't offered: 60 fps, the Dreamcast music and models, the
// European languages, HD textures, button mapping.
// SPDX-License-Identifier: GPL-3.0-or-later
#include "host.h"
#include "speed_rule.h"
#include "ui_font.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <mutex>
#include <bit>
#include <cfloat>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <initializer_list>
#include <memory>
#include <span>
#include <string>
#include <vector>

#ifdef SKIES_STANDALONE_AURORA
#include <SDL3/SDL.h>
#include <imgui.h>

#include <aurora/aurora.h>
#include <dolphin/vi.h>

#include "gxruntime/aurora_backend.h"
#include "minimap.h"

extern "C" {
void aurora_backend_set_overlay(const void* vertices, uint32_t vertex_count, const uint16_t* indices,
                                uint32_t index_count, const AuroraOverlayCmd* cmds, uint32_t cmd_count,
                                float display_width, float display_height);
void aurora_backend_set_overlay_texture(uint32_t id, uint32_t width, uint32_t height, const uint8_t* rgba);
}
#endif

namespace host
{
namespace
{
using Clock = std::chrono::steady_clock;
using std::chrono::milliseconds;

constexpr u16 PAD_BUTTON_LEFT = 0x0001;
constexpr u16 PAD_BUTTON_RIGHT = 0x0002;
constexpr u16 PAD_BUTTON_DOWN = 0x0004;
constexpr u16 PAD_BUTTON_UP = 0x0008;
constexpr u16 PAD_TRIGGER_Z = 0x0010;
constexpr u16 PAD_TRIGGER_R = 0x0020;
constexpr u16 PAD_TRIGGER_L = 0x0040;
constexpr u16 PAD_BUTTON_A = 0x0100;
constexpr u16 PAD_BUTTON_B = 0x0200;
constexpr u16 PAD_BUTTON_X = 0x0400;
constexpr u16 PAD_BUTTON_Y = 0x0800;
constexpr u16 PAD_BUTTON_START = 0x1000;
constexpr u8 STICK_CENTER = 0x80;

// Z is held back from the game this long after it goes down, to see whether Start follows (the
// open combo); a Z the game was denied that way is replayed as a tap when it's released early.
constexpr milliseconds Z_HOLD_BACK{150};
constexpr milliseconds REPEAT_DELAY{350};
constexpr milliseconds REPEAT_RATE{110};
constexpr int STICK_THRESHOLD = 0x40;

enum class Option
{
  SaveState,
  LoadState,
  AutoSave,
  Screen,
  Picture,
  Hud,
  ShipHud,
  CutsceneBars,
  FrameRate,
  Resolution,
  Antialiasing,
  TextureFilter,
  Anisotropy,
  Scaling,
  HdTextures,
  VSync,
  ShowFps,
  Renderer,
  Camera,
  MouseCamera,
  Minimap,
  MinimapPlaces,
  FastTravel,
  BattleSpeed,
  FieldSpeed,
  Encounters,
  HoldB,
  Exp,
  Gold,
  MagicExp,
  ItemDrops,
  WorldView,
  Invincible,
  Cheats,
  Volume,
  MuteInBackground,
  DeadZone,
  Rumble,
  ControllerLight,
  SpeedShortcuts,
  LightBrightness,
  MenuLight,
  LowHpLight,
  FieldLight,
  WorldMapLight,
  BattleLight,
  DeckTuning,
  TouchControls,
  TouchOpacity,
  TouchSize,
  Mapping,
  Language,
  TextFont,
  Music,
  Uncensored,
  Quit,
};

constexpr std::array SAVES_ROWS{Option::SaveState, Option::LoadState, Option::AutoSave, Option::Quit};
constexpr std::array GRAPHICS_ROWS{
#if !defined(__ANDROID__)
                                   Option::Screen,
#endif
                                   Option::Picture,    Option::Hud,          Option::ShipHud,
                                   Option::CutsceneBars,
                                   Option::FrameRate,  Option::Resolution,   Option::Antialiasing,
                                   Option::TextureFilter, Option::Anisotropy, Option::Scaling,
#if defined(__ANDROID__) || defined(__APPLE__)
                                   Option::HdTextures, Option::VSync,        Option::ShowFps};
#else
                                   Option::HdTextures, Option::VSync,        Option::ShowFps,
                                   Option::Renderer};
#endif
#if defined(__ANDROID__)
constexpr std::array GAMEPLAY_ROWS{Option::Camera,     Option::Minimap,     Option::MinimapPlaces,
                                   Option::FastTravel, Option::BattleSpeed, Option::FieldSpeed,
                                   Option::Encounters, Option::HoldB,       Option::Exp,
                                   Option::Gold,       Option::MagicExp,    Option::ItemDrops,
                                   Option::WorldView,  Option::Invincible,  Option::Cheats};
#else
constexpr std::array GAMEPLAY_ROWS{Option::Camera,        Option::MouseCamera, Option::Minimap,
                                   Option::MinimapPlaces, Option::FastTravel,  Option::BattleSpeed,
                                   Option::FieldSpeed,    Option::Encounters,  Option::HoldB,
                                   Option::Exp,           Option::Gold,        Option::MagicExp,
                                   Option::ItemDrops,     Option::WorldView,   Option::Invincible,
                                   Option::Cheats};
#endif
constexpr std::array LANGUAGE_ROWS{Option::Language, Option::TextFont};
#if defined(__ANDROID__)
constexpr std::array SOUND_ROWS{Option::Volume};
constexpr std::array SOUND_ROWS_DECK{Option::Volume, Option::DeckTuning};
#else
constexpr std::array SOUND_ROWS{Option::Volume, Option::MuteInBackground};
constexpr std::array SOUND_ROWS_DECK{Option::Volume, Option::MuteInBackground, Option::DeckTuning};
#endif
constexpr std::array DREAMCAST_ROWS{Option::Music, Option::Uncensored};
#if defined(__ANDROID__)
constexpr std::array CONTROLS_ROWS{Option::Mapping,       Option::DeadZone,        Option::Rumble,
                                   Option::ControllerLight, Option::LightBrightness, Option::MenuLight,
                                   Option::LowHpLight,    Option::TouchControls,   Option::TouchOpacity,
                                   Option::TouchSize,     Option::SpeedShortcuts,  Option::FieldLight,
                                   Option::WorldMapLight, Option::BattleLight};
#else
constexpr std::array CONTROLS_ROWS{Option::Mapping,         Option::DeadZone,      Option::Rumble,
                                   Option::ControllerLight, Option::LightBrightness, Option::MenuLight,
                                   Option::LowHpLight,      Option::SpeedShortcuts, Option::FieldLight,
                                   Option::WorldMapLight,   Option::BattleLight};
#endif
// Without a controller with a colour light: one row that says so, not seven. On Android all of them are more than Graphics
// has, and the longest tab sets the size of the menu's letters
#if defined(__ANDROID__)
constexpr std::array CONTROLS_ROWS_PLAIN{Option::Mapping,       Option::DeadZone,     Option::Rumble,
                                         Option::ControllerLight, Option::TouchControls, Option::TouchOpacity,
                                         Option::TouchSize,     Option::SpeedShortcuts};
#else
constexpr std::array CONTROLS_ROWS_PLAIN{Option::Mapping, Option::DeadZone, Option::Rumble, Option::ControllerLight,
                                         Option::SpeedShortcuts};
#endif
bool s_light_rows = false;  // set as the menu opens, and by LightRowsFollow
struct Tab
{
  const char* name;
  std::span<const Option> rows;
};
// Saves first, as in the Dolphin build: in game that's the one used most
constexpr std::array TABS{Tab{"Saves", SAVES_ROWS}, Tab{"Graphics", GRAPHICS_ROWS},
                          Tab{"Gameplay", GAMEPLAY_ROWS}, Tab{"Language", LANGUAGE_ROWS},
                          Tab{"Sound", SOUND_ROWS}, Tab{"Dreamcast", DREAMCAST_ROWS},
                          Tab{"Controls", CONTROLS_ROWS}};
// A tab's rows: Sound has the Steam Deck's row on one, Controls the light's rows only with a light
std::span<const Option> TabRows(int tab)
{
  const std::span<const Option> rows = TABS[tab].rows;
  if (rows.data() == CONTROLS_ROWS.data() && !s_light_rows)
    return CONTROLS_ROWS_PLAIN;
  return rows.data() == SOUND_ROWS.data() && DeckTuningOffered() ? std::span<const Option>(SOUND_ROWS_DECK) : rows;
}

// Save states (state.cpp) where and as the Dolphin build's menu kept them (StateDirectory: StateSaves,
// or another version's or a romhack's folder), so the launchers list, Continue from and back them up
// as before: the player's five slots are state-skies-slot1..5.sav, auto-saves
// recovery-skies-<date>-<time>.sav, the newest three kept. A slot the Dolphin build saved loads too
// (state.cpp converts its state), and the next save to it writes this host's.
constexpr int SAVE_SLOTS = 5;
constexpr int AUTO_KEEP = 3;
// Minutes between auto-saves (0 = off).
constexpr std::array AUTO_SAVE_MINUTES{0, 5, 10, 15, 30};

// Quality-of-life choices, in percent of the game's (patches/game/qol.c).
constexpr std::array ENCOUNTER_RATES{0, 25, 50, 100, 200, 400};
constexpr std::array REWARD_RATES{0, 50, 100, 200, 300, 400};
// Item drops: five times as often, and always (what a hand-edited setting above it means too)
constexpr int DROPS_ALWAYS = 10000;
constexpr std::array DROP_RATES{100, 500, DROPS_ALWAYS};
constexpr std::array BATTLE_SPEEDS{1, 2, 3, 4};
constexpr std::array FIELD_SPEEDS{100, 150, 200, 300};
constexpr std::array DEAD_ZONES{0, 5, 10, 15, 20, 25, 30};
// Internal resolution: 0 = the window's own (Aurora sizes the EFB to it), then the launchers' scales
constexpr std::array EFB_SCALES{0, 1, 2, 3, 4, 6};
// The Dolphin build's choices (Dolphin's enum values: TextureFilteringMode, AnisotropicFilteringMode,
// OutputResamplingMode)
constexpr std::array TEXTURE_FILTERS{0, 2, 1};
constexpr std::array ANISOTROPIES{-1, 1, 2, 3, 4};
constexpr std::array SCALINGS{0, 5, 6, 4};
// [Skies] Widescreen in menu order: 16:9, Match screen, the original 4:3.
constexpr std::array PICTURES{1, 2, 0};
// [Skies] Hud in menu order: the screen's edges, a 21:9 area, a 16:9 area, the original 4:3.
constexpr std::array HUDS{2, 3, 1, 0};
// [Skies] ShipHud in menu order: spread out, the Spirit bar and grid centred (the rest spread out), centred.
constexpr std::array SHIP_HUDS{0, 2, 1};
// [Skies] CutsceneBars: 0 = the game's letterbox bars, 1 = hidden (widescreen only; the game patch's ws_bars).
constexpr std::array CUTSCENE_BARS{0, 1};

// The settings' keys (the Dolphin build's: Core/Config/SkiesSettings.cpp, GraphicsSettings.cpp)
struct Key
{
  SettingFile file;
  const char* section;
  const char* name;
  int fallback;
  bool boolean = false;
  SettingHeld held{};  // its number, for Get
};
constexpr Key WIDESCREEN{SettingFile::Main, "Skies", "Widescreen", -1};
constexpr Key HUD{SettingFile::Main, "Skies", "Hud", -1};
// 0 = the ship battle HUD spread out with the rest, 1 = centred (issue #25)
constexpr Key SHIP_HUD{SettingFile::Main, "Skies", "ShipHud", 0};
constexpr Key CUTSCENE_BARS_KEY{SettingFile::Main, "Skies", "CutsceneBars", 0};
// -1 (unset) and 0: 30 fps, 1: 60 fps (interp60.cpp)
constexpr Key FRAME_MODE{SettingFile::Main, "Skies", "FrameMode", -1};
// 1 with 30 fps: Smooth 30 (video.cpp FollowScreenCheck). A key of its own: an older version reads FrameMode 3 as 2
constexpr Key SMOOTH_30{SettingFile::Main, "Skies", "Smooth30", 0};
constexpr Key CAMERA_CONTROL{SettingFile::Main, "Skies", "CameraControl", 1};
// Frame rate in menu order: FrameMode's numbers, and Smooth 30 (FrameMode 0 and Smooth30 1) where the screen has a clock
// of its own for us (screen_clock.h). Android always keeps the screen's time; macOS has no clock yet
constexpr int SMOOTH_30_CHOICE = 3;
#if defined(SKIES_STANDALONE_AURORA) && (defined(_WIN32) || (defined(__linux__) && !defined(__ANDROID__)))
constexpr bool SMOOTH_30_OFFERED = true;
constexpr std::array FRAME_MODES{0, SMOOTH_30_CHOICE, 1, 2};
#else
constexpr bool SMOOTH_30_OFFERED = false;
constexpr std::array FRAME_MODES{0, 1, 2};
#endif
constexpr Key MOUSE_CAMERA{SettingFile::Main, "Skies", "MouseCamera", 0};  // desktop: the mouse turns the camera
constexpr Key SPEED_SHORTCUTS{SettingFile::Main, "Skies", "SpeedShortcuts", 1};
constexpr Key DECK_TUNING{SettingFile::Main, "Skies", "DeckTuning", 1};  // deck_profile.cpp, at the next start
constexpr Key MUTE_IN_BACKGROUND{SettingFile::Main, "Skies", "MuteInBackground", 0};
constexpr Key LIGHT_BRIGHTNESS{SettingFile::Main, "Skies", "LightBrightness", 100};
constexpr std::array LIGHT_BRIGHTNESSES{25, 50, 75, 100};
constexpr Key MENU_LIGHT{SettingFile::Main, "Skies", "MenuLight", 0};
constexpr std::array MENU_LIGHTS{0, 1, 2};
constexpr Key LOW_HP_LIGHT{SettingFile::Main, "Skies", "LowHpLight", 0};
constexpr Key FIELD_LIGHT{SettingFile::Main, "Skies", "FieldLight", 0};
constexpr std::array FIELD_LIGHTS{0, 1, 2, 3, 4, 5, 6};
constexpr Key WORLD_MAP_LIGHT{SettingFile::Main, "Skies", "WorldMapLight", 0};
constexpr std::array WORLD_MAP_LIGHTS{0, 1, 2, 3, 4, 5, 6};
constexpr Key BATTLE_LIGHT{SettingFile::Main, "Skies", "BattleLight", 0};
constexpr std::array BATTLE_LIGHTS{0, 1, 2, 3};
// The world map's minimap, its pins, and Y in the map view (minimap.cpp reads the keys)
constexpr Key MINIMAP{SettingFile::Main, "Skies", "Minimap", 1};
constexpr Key MINIMAP_PLACES{SettingFile::Main, "Skies", "MinimapPlaces", 1};
constexpr Key FAST_TRAVEL{SettingFile::Main, "Skies", "FastTravel", 0};
constexpr Key CONTROLLER_LIGHT{SettingFile::Main, "Skies", "ControllerLight", 1};  // 0 off, 1 game, 2 fixed
constexpr std::array CONTROLLER_LIGHTS{0, 1, 2};
constexpr Key ENCOUNTERS{SettingFile::Main, "Skies", "Encounters", 100};
constexpr Key EXP{SettingFile::Main, "Skies", "Exp", 100};
constexpr Key GOLD{SettingFile::Main, "Skies", "Gold", 100};
constexpr Key MAGIC_EXP{SettingFile::Main, "Skies", "MagicExp", 100};
constexpr Key ITEM_DROPS{SettingFile::Main, "Skies", "ItemDrops", 100};
constexpr Key WORLD_VIEW{SettingFile::Main, "Skies", "WorldView", 0};  // 1 = the world map from almost twice as far
constexpr Key BATTLE_SPEED{SettingFile::Main, "Skies", "BattleSpeed", 1};
constexpr Key FIELD_SPEED{SettingFile::Main, "Skies", "FieldSpeed", 100};
constexpr Key INVINCIBLE{SettingFile::Main, "Skies", "Invincible", 0};
// Cheat codes (cheats.cpp): the enabled ones of Cheats/<disc ID>.ini (then GameSettings/), applied every frame while on
constexpr Key CHEATS{SettingFile::Main, "Skies", "Cheats", 0};
// Desktop: the graphics API tried first at the next start (main.cpp): 0 Auto, 1 D3D12, 2 Vulkan, 3 D3D11, 4 GL ES
constexpr Key RENDERER{SettingFile::Main, "Skies", "Renderer", 0};
#if defined(_WIN32)
constexpr std::array RENDERERS{0, 1, 2, 3};
#else
constexpr std::array RENDERERS{0, 2, 4};
#endif
const char* RendererText(int r)
{
  return r == 1 ? "Direct3D 12" : r == 2 ? "Vulkan" : r == 3 ? "Direct3D 11" : r == 4 ? "OpenGL ES" : "Auto";
}
constexpr Key HOLD_B{SettingFile::Main, "Skies", "HoldB", 0};
constexpr Key LAUNCHER_TEXT_SIZE{SettingFile::Main, "Skies", "LauncherTextSize", 100};
constexpr Key AUTO_SAVE{SettingFile::Main, "Skies", "AutoSave", 10};
// The standalone's own keys from before it read the controller profile (ReadDeadZone / ReadRumble below):
// controller 1's stick dead zone
constexpr Key DEAD_ZONE{SettingFile::Main, "Skies", "StandaloneDeadZone", 0};
// Controller vibration on / off
constexpr Key RUMBLE{SettingFile::Main, "Skies", "StandaloneRumble", 1};
// The launchers (desktop and Android) keep the dead zone and rumble in controller 1's profile, as the
// Dolphin build reads them: [GCPad1] Main Stick/Dead Zone (and C-Stick), Rumble/Motor/Range (percent).
// Those come first; the standalone's own keys above are the fallback (states before 2026-11-18), and the
// menu writes both, so the launchers' rows and this menu show the same choice.
int ReadDeadZone()
{
  const int pad = SettingGet(SettingFile::Pad, "GCPad1", "Main Stick/Dead Zone", -1);
  return std::clamp(pad >= 0 ? pad : SettingGet(DEAD_ZONE.file, DEAD_ZONE.section, DEAD_ZONE.name, DEAD_ZONE.fallback), 0,
                    DEAD_ZONES.back());
}
int ReadRumble()
{
  const int pad = SettingGet(SettingFile::Pad, "GCPad1", "Rumble/Motor/Range", -1);
  return pad >= 0 ? (pad > 0 ? 1 : 0) : (SettingGet(RUMBLE.file, RUMBLE.section, RUMBLE.name, RUMBLE.fallback) != 0 ? 1 : 0);
}
// Android's touch controls: 0 Auto (hidden while a controller is in use), 1 Always, 2 Off
constexpr Key TOUCH_CONTROLS{SettingFile::Main, "Skies", "TouchControls", 0};
constexpr std::array TOUCH_MODES{0, 1, 2};
// Their look, percent: how opaque, and how big (and how far in from the edges)
constexpr Key TOUCH_OPACITY{SettingFile::Main, "Skies", "TouchOpacity", 75};
constexpr Key TOUCH_SIZE{SettingFile::Main, "Skies", "TouchSize", 100};
constexpr std::array TOUCH_OPACITIES{25, 50, 75, 100};
// Up to 110%: the layout is as tall as a 16:9 screen allows (past ~112% the stick meets L, the face buttons Z / R)
constexpr std::array TOUCH_SIZES{75, 90, 100, 110};
constexpr Key VOLUME{SettingFile::Main, "DSP", "Volume", 100};
// The European disc's language (0 English, 1 Deutsch, 2 Français, 3 Español): the IPL's, which the
// game reads once at boot (hw_exi.cpp InitSram)
constexpr Key LANGUAGE{SettingFile::Main, "Skies", "Language", 0};
constexpr Key TEXT_FONT{SettingFile::Main, "Skies", "TextFont", 0};  // the letters' font (letter_font.h), 0 = the game's
constexpr int TEXT_FONTS = 4;
// Never set: 480p on Android, as its launcher shows (a phone's window is several times the pixels, more than the
// Pocket 5 draws at 60 fps); elsewhere config.ini has one from the first start on, else the window's own
#if defined(__ANDROID__)
constexpr Key EFB_SCALE{SettingFile::Gfx, "Settings", "InternalResolution", 1};
#else
constexpr Key EFB_SCALE{SettingFile::Gfx, "Settings", "InternalResolution", 0};
#endif
constexpr Key MSAA{SettingFile::Gfx, "Settings", "MSAA", 1};
constexpr Key TEXTURE_FILTER{SettingFile::Gfx, "Enhancements", "ForceTextureFiltering", 0};
constexpr Key ANISOTROPY{SettingFile::Gfx, "Enhancements", "MaxAnisotropy", -1};
constexpr Key SCALING{SettingFile::Gfx, "Enhancements", "OutputResampling", 0};
constexpr Key SHOW_FPS{SettingFile::Gfx, "Settings", "ShowFPS", 0, true};
constexpr Key VSYNC{SettingFile::Gfx, "Hardware", "VSync", 0, true};
// Dolphin's Load Custom Textures: the imported texture pack (hd_textures.cpp)
constexpr Key HD_TEXTURES{SettingFile::Gfx, "Settings", "HiresTextures", 0, true};
// The Dreamcast tab (dreamcast.cpp): the Dreamcast music, and the Japanese Dreamcast models
constexpr Key DC_MUSIC{SettingFile::Main, "Skies", "DreamcastMusic", 0};
constexpr Key UNCENSORED{SettingFile::Main, "Skies", "Uncensored", 0};

int Get(const Key& key)
{
  return SettingGet(key.file, key.section, key.name, key.fallback, key.held);
}

void Set(const Key& key, int value)
{
  SettingSet(key.file, key.section, key.name, value, key.boolean);
}

struct Values
{
  int widescreen = 1;
  int hud = 2;
  int ship_hud = 0;  // 1 = the ship battle HUD centred, 2 = its Spirit bar and grid only (issue #25)
  bool fullscreen = false;  // the window's own state (Alt+Enter changes it too), kept in config.ini
  int cutscene_bars = 0;  // 1 = the letterbox bars hidden (issue #34's request)
  int frame_mode = 0;  // FRAME_MODES
  int efb_scale = 0;
  int msaa = 1;
  int texture_filter = 0;  // 0 the game's, 1 nearest (Sharp), 2 linear (Smooth)
  int anisotropy = -1;     // -1 the game's, 0-4 = 1x-16x
  int scaling = 0;         // OutputResamplingMode
  bool texture_pack = false;  // a texture pack is imported (texture_pack.h), read with the rest
  int texture_pack_bc7 = 0;   // its BC7 textures, when this GPU can't draw them
  int hd_textures = 0;
  bool vsync = false;
  bool show_fps = false;
  int camera = 1;
  int mouse_camera = 0;
  int minimap = 1;
  int minimap_places = 1;
  int fast_travel = 0;
  int encounters = 100;
  int hold_b = 0;
  int exp = 100;
  int gold = 100;
  int magic_exp = 100;
  int item_drops = 100;
  int world_view = 0;
  int text_font = 0;
  int battle_speed = 1;
  int field_speed = 100;
  int invincible = 0;
  int cheats = 0;
  int renderer = 0;
  int volume = 100;
  int mute_in_background = 0;
  int language = 0;
  int dead_zone = 0;
  int rumble = 1;
  int controller_light = 1;
  int speed_shortcuts = 1;
  int deck_tuning = 1;
  int light_brightness = 100;
  int menu_light = 0;
  int low_hp_light = 0;
  int field_light = 0;
  int world_map_light = 0;
  int battle_light = 0;
  int touch = 0;  // TOUCH_CONTROLS
  int touch_opacity = 75;
  int touch_size = 100;
  int auto_save = 10;
  bool dc_music_installed = false;  // the Dreamcast disc's music is imported (dreamcast.cpp)
  bool pad_has_led = false;         // a connected controller has an RGB LED (DualShock 4 / DualSense / ...)
  bool uncensor_available = false;  // the running game has converted uncensored files
  int music = 0;                    // 1 = the Dreamcast music
  int uncensored = 0;
};

enum class Mode
{
  Closed,
  Open,
  Closing,  // closed, but the buttons that closed it are still down: the game doesn't get them yet
};

Mode s_mode = Mode::Closed;
// Language (European disc): the game reads it once, at boot, so a second A on a changed language
// restarts the game in it. The values are applied and saved with the close; then the run ends and
// main starts it again (MenuTakeRestartRequest).
bool s_restart_confirm = false;
bool s_restart_requested = false;

// When the menu last closed, and whether a slow release has been logged since
Clock::time_point s_closing_since;
bool s_closing_logged = false;

// Controls, Button mapping: a page of its own over the tabs, a row per GameCube input (input.cpp)
// and two columns (controller, keyboard), then the two resets. A on a binding waits for the new one.
bool s_mapping = false;
int s_map_row = 0;
int s_map_column = 0;  // 0 = controller, 1 = keyboard
bool s_capturing = false;
std::vector<std::array<std::string, 2>> s_map_labels;  // the bindings as shown
// The hints name keyboard keys while the keyboard is the one in use: these, read when the menu opens
bool s_keyboard_hints = false;
bool s_has_keyboard = false;
struct HintKeys
{
  std::string a = "A", b = "B", x = "X", l = "L", r = "R";
};
HintKeys s_hint_keys;
int s_tab = 0;
int s_selected = 0;  // row within the tab, TAB_BAR = the tab bar itself (as in the launchers)
constexpr int TAB_BAR = -1;

// Taps and clicks on the menu (MenuTap): Draw records where the tabs, the rows and their value boxes are, as
// fractions of the screen; a tap found there waits for the game thread (FilterOpen) as a pending action.
enum class HitKind : int
{
  None,
  Tab,        // index: the tab
  Row,        // index: the row (its label)
  ValueLeft,  // the row's value box, left third: Left
  ValueMid,   // middle: A
  ValueRight, // right third: Right
  Outside,    // off the window: close, as B
};
struct HitArea
{
  float x0, y0, x1, y1;
  HitKind kind;
  int index;
};
std::mutex s_hits_lock;
std::vector<HitArea> s_hits;  // empty while the menu isn't drawn
std::atomic<int> s_tap{0};    // pending: kind << 8 | index + 1, 0 = none
int s_text_percent = 100;
Values s_staged;
Values s_current;

// Z hold-back for the open combo (and, where the camera can be moved, for the camera hold).
bool s_z_held_back = false;
bool s_z_camera_used = false;
bool s_speed_chord = false;  // Z+X switched the field speed; both held back until let go
bool s_z_passed = false;
Clock::time_point s_z_down;
int s_z_replay_polls = 0;

// Save states: the slot each row points at, the load row's "press A again", when each slot was
// saved (0 = empty; [0] is the newest auto-save; read when the menu opens).
int s_save_slot = 1;
int s_load_slot = 0;  // 0 = the newest auto-save
bool s_load_confirm = false;
// Quit game takes a second A too (play since the last save is lost)
bool s_quit_confirm = false;
std::array<std::time_t, SAVE_SLOTS + 1> s_slot_time{};
std::string s_newest_auto;

// Menu navigation edges and repeat.
u16 s_previous = 0;
u16 s_repeat_button = 0;
Clock::time_point s_repeat_next;

// The values the host applies itself (the game patch's words are written from the settings
// every frame and poll); -1 = not applied yet.
int s_applied_efb_scale = -1;
int s_applied_vsync = -1;
int s_applied_msaa = -1;
int s_applied_texture_filter = -2;
int s_applied_anisotropy = -2;
int s_applied_scaling = -1;
// Cached for the audio path and the pad filter (read once per change, not per sample block)
int s_volume = 100;
bool s_mute_background = false;
std::atomic<bool> s_window_focused{true};
int s_dead_zone = 0;
bool s_rumble = true;
// 60 fps is held off while the game runs fast (qol::Write)
bool s_interp_held = false;
bool s_climbs = false;  // a battle on its way up to 2x that keeps 60 fps
bool s_battle_held = false;  // the same, in a battle
// Whether a texture pack is imported: at the first frame, then whenever the menu opens
bool s_texture_pack = false;

// The hotkeys outside the GameCube's buttons: the menu (Esc, a controller's Back / Select) and
// Invincible (L3 / R3), from SDL directly.
bool s_menu_key_down = false;
// Android's Back (SkiesGameActivity.onBackPressed, any thread): counts as one menu key press
std::atomic<bool> s_back_request{false};
// F1 (desktop): save a state to the menu's slot, as the Dolphin build's F1 (issue #19), unless F1 is bound; F2: load it.
std::atomic<bool> s_f1_request{false};
std::atomic<bool> s_f2_request{false};
std::atomic<bool> s_alt_enter_request{false}, s_f11_request{false};  // full screen on or off (desktop)
// The Invincible hotkey's keyboard key (none unless bound), latched as it goes down like the menu key
std::atomic<bool> s_invincible_request{false};
bool s_stick_click = false;

enum class Region
{
  Usa,
  Europe,
  Japan,
};

Region GameRegion()
{
  const u8 code = DiscHeader()[3];
  return code == 'P' ? Region::Europe : code == 'J' ? Region::Japan : Region::Usa;
}

bool IsEurope()
{
  return GameRegion() == Region::Europe;
}

// A restart for a new language: the desktop starts its own executable again (main.cpp). Not on
// Android yet (the activity would have to be relaunched; untested), where it applies next start.
bool CanRestart()
{
  return IsEurope();
}

// A game address (or an instruction word) in the USA release, the European one and the Japanese
// one (patches/game/GEAP8P.addresses.json, GEAJ8P.addresses.json). The patch's own blocks in the
// low-memory gap are at the same addresses in all three.
struct RegionAddress
{
  u32 usa;
  u32 europe;
  u32 japan;
  operator u32() const
  {
    const Region r = GameRegion();
    return r == Region::Europe ? europe : r == Region::Japan ? japan : usa;
  }
};

PadStatus Released(const PadStatus& raw)
{
  PadStatus status;
  status.connected = raw.connected;
  return status;
}

// ---- the picture (Core/SkiesSettings.cpp) ----------------------------------------------------------
constexpr u32 WS_CONFIG_ADDRESS = 0x80002A00;
constexpr u32 WS_CONFIG_MAGIC = 0x57534346;  // 'WSCF'
constexpr u32 WS_DISPLAY_ASPECT_OFFSET = 8;
constexpr float WIDE_ASPECT = 16.0f / 9.0f;
// The game patch's ws_hud_aspect: 0 = the HUD at the picture's edges, an aspect = at the edges of
// a centred area that wide, < 0 = the original 4:3 layout.
constexpr u32 WS_HUD_ASPECT_ADDRESS = 0x80002E9C;
// The game patch's ws_ship_hud (ws35; free in earlier patches): 0 = spread out, 1 = centred.
constexpr u32 WS_SHIP_HUD_ADDRESS = 0x80002EEC;
// The game patch's ws_bars (ws37; free in earlier patches): 1 = the letterbox bars hidden.
constexpr u32 WS_BARS_ADDRESS = 0x80002EE8;
// ws_config's HUD anchors (patches/game/widescreen.c WS_HUD_ANCHORS), after its six header words: 12 bytes
// each (lo, size.16 side.8 kind.8, dx.16 dy.16). The ship battle's Spirit bar (5), turn bar (9) and command
// grid (10) are at the same places in every disc's table. ShipHud 2 (issue #25: those centred, the rest
// spread out) writes no move into them (side, dx and dy 0: drawn where the game puts them); the others put
// the patch's own moves back.
constexpr u32 WS_ANCHORS_ADDRESS = WS_CONFIG_ADDRESS + 24;
constexpr u32 WS_ANCHOR_SIZE = 12;
constexpr u32 WS_SHIP_KIND = 0x10;
struct ShipAnchor
{
  u32 index;
  s8 side;
  s16 dx, dy;
};
constexpr std::array SHIP_CENTRE_ANCHORS{ShipAnchor{5, -100, 0, 0}, ShipAnchor{9, 100, 175, -34},
                                         ShipAnchor{10, 100, 175, -34}};
constexpr int MATCH_SCREEN = 2;
constexpr float MIN_SCREEN_ASPECT = 4.0f / 3.0f;
constexpr float MAX_SCREEN_ASPECT = 32.0f / 9.0f;

float ScreenAspect()
{
  unsigned width = 0, height = 0;
  if (!VideoSurfaceSize(&width, &height) || width == 0 || height == 0)
    return WIDE_ASPECT;  // no window yet: the first frames as 16:9
  return std::clamp(static_cast<float>(width) / static_cast<float>(height), MIN_SCREEN_ASPECT,
                    MAX_SCREEN_ASPECT);
}

// [Skies] Widescreen as it's set; not set: 16:9, but the original 4:3 on a 4:3 screen (a handheld's 1280x960, an old
// monitor), where 16:9 leaves a quarter of the screen black. Only full screen: a window's shape says nothing about it.
int PictureChoice()
{
  const int set = Get(WIDESCREEN);
  if (set >= 0)
    return set;
#if defined(__ANDROID__)
  constexpr bool fullscreen = true;
#else
  const bool fullscreen = VideoFullscreen();
#endif
  unsigned width = 0, height = 0;
  if (!fullscreen || !VideoSurfaceSize(&width, &height) || width == 0 || height == 0)
    return 1;
  const float aspect = static_cast<float>(width) / static_cast<float>(height);
  return aspect > 1.28f && aspect < 1.38f ? 0 : 1;
}

// Anti-aliasing: the MSAA counts the device renders (Aurora probes them: WebGPU's 1 and 4, plus 2 and
// 8 where its Dawn and the GPU allow, as the Dolphin build's backends list them)
// (asked once the window is open; fixed for the run)
const std::vector<int>& MsaaModes()
{
  static const std::vector<int> s_modes = [] {
    std::vector<int> modes;
#ifdef SKIES_STANDALONE_AURORA
    std::array<u32, 8> counts{};
    const u32 n = std::min<u32>(aurora_get_msaa_modes(counts.data(), counts.size()), counts.size());
    modes.assign(counts.begin(), counts.begin() + n);
#endif
    if (modes.empty())
      modes.push_back(1);
    return modes;
  }();
  return s_modes;
}

// A setting's count as it runs: the largest mode not above it (a count from the Dolphin build this
// device doesn't have)
int MsaaRunning(int samples)
{
  int running = 1;
  for (const int mode : MsaaModes())
    if (mode <= samples)
      running = mode;
  return running;
}

// How much of a change of it is ready, in percent; -1: none is under way (Aurora makes its shaders first)
int MsaaProgress()
{
#ifdef SKIES_STANDALONE_AURORA
  return aurora_get_msaa_progress();
#else
  return -1;
#endif
}

// ---- options read from the settings ----------------------------------------------------------------
Values ReadValues()
{
  Values values;
  values.fullscreen = VideoFullscreen();
  values.widescreen = PictureChoice();
  const int hud = Get(HUD);
  values.hud = hud < 0 ? 2 : hud;
  values.ship_hud = std::clamp(Get(SHIP_HUD), 0, 2);
  values.cutscene_bars = std::clamp(Get(CUTSCENE_BARS_KEY), 0, 1);
  values.frame_mode = std::clamp(Get(FRAME_MODE), 0, 2);
  if (SMOOTH_30_OFFERED && values.frame_mode == 0 && Get(SMOOTH_30) != 0)
    values.frame_mode = SMOOTH_30_CHOICE;
  values.efb_scale = Get(EFB_SCALE);
  values.msaa = MsaaRunning(Get(MSAA));
  values.texture_filter = std::clamp(Get(TEXTURE_FILTER), 0, 2);
  values.anisotropy = std::clamp(Get(ANISOTROPY), -1, 4);
  values.scaling = Get(SCALING);
#ifdef SKIES_STANDALONE_AURORA
  values.texture_pack = TexturePackImported();
  values.texture_pack_bc7 = values.texture_pack ? TexturePackBc7Skipped() : 0;
  s_texture_pack = values.texture_pack;
#endif
  values.hd_textures = Get(HD_TEXTURES) != 0 ? 1 : 0;
  values.vsync = Get(VSYNC) != 0;
  values.show_fps = Get(SHOW_FPS) != 0;
  values.camera = Get(CAMERA_CONTROL) != 0 ? 1 : 0;
  values.mouse_camera = Get(MOUSE_CAMERA) != 0 ? 1 : 0;
#if defined(__ANDROID__) && defined(SKIES_STANDALONE_AURORA)
  values.minimap = std::clamp(MinimapMode(), 0, 2);
#else
  values.minimap = std::clamp(Get(MINIMAP), 0, 2);
#endif
  values.minimap_places = Get(MINIMAP_PLACES) != 0 ? 1 : 0;
  values.fast_travel = Get(FAST_TRAVEL) != 0 ? 1 : 0;
  values.encounters = Get(ENCOUNTERS);
  values.hold_b = Get(HOLD_B) != 0 ? 1 : 0;
  values.exp = Get(EXP);
  values.gold = Get(GOLD);
  values.magic_exp = Get(MAGIC_EXP);
  values.item_drops = Get(ITEM_DROPS);
  values.world_view = Get(WORLD_VIEW) != 0 ? 1 : 0;
  values.battle_speed = Get(BATTLE_SPEED);
  values.field_speed = std::clamp(Get(FIELD_SPEED), 100, FIELD_SPEEDS.back());
  values.invincible = Get(INVINCIBLE) != 0 ? 1 : 0;
  values.cheats = Get(CHEATS) != 0 ? 1 : 0;
  values.renderer = Get(RENDERER);
  values.volume = std::clamp(Get(VOLUME), 0, 100);
  values.mute_in_background = Get(MUTE_IN_BACKGROUND) != 0 ? 1 : 0;
  values.language = std::clamp(Get(LANGUAGE), 0, 3);
  values.text_font = std::clamp(Get(TEXT_FONT), 0, TEXT_FONTS - 1);
  values.dead_zone = ReadDeadZone();
  values.rumble = ReadRumble();
  values.speed_shortcuts = Get(SPEED_SHORTCUTS) != 0;
  values.deck_tuning = Get(DECK_TUNING) != 0;
  values.light_brightness = std::clamp(Get(LIGHT_BRIGHTNESS), 25, 100);
  values.menu_light = std::clamp(Get(MENU_LIGHT), 0, 2);
  values.low_hp_light = Get(LOW_HP_LIGHT) != 0 ? 1 : 0;
  values.field_light = std::clamp(Get(FIELD_LIGHT), 0, 6);
  values.world_map_light = std::clamp(Get(WORLD_MAP_LIGHT), 0, 6);
  values.battle_light = std::clamp(Get(BATTLE_LIGHT), 0, 3);
  values.controller_light = std::clamp(Get(CONTROLLER_LIGHT), 0, 2);
  values.pad_has_led = VideoPadHasLED();
  values.touch = std::clamp(Get(TOUCH_CONTROLS), 0, 2);
  values.touch_opacity = std::clamp(Get(TOUCH_OPACITY), 25, 100);
  values.touch_size = std::clamp(Get(TOUCH_SIZE), 75, 110);
  values.auto_save = std::max(0, Get(AUTO_SAVE));
#ifdef SKIES_STANDALONE_AURORA
  values.dc_music_installed = DreamcastMusicInstalled();
  values.uncensor_available = DreamcastUncensorAvailable();
#endif
  values.music = Get(DC_MUSIC) != 0 ? 1 : 0;
  values.uncensored = Get(UNCENSORED) != 0 ? 1 : 0;
  return values;
}

// The menu just closed: the changed values to the settings files; the frame end and the next
// polls pick them up.
void Apply(const Values& values, const Values& before)
{
  bool changed = false;
  const auto set = [&](const Key& key, int value, int old) {
    if (value != old)
    {
      Set(key, value);
      changed = true;
    }
  };
  if (values.fullscreen != before.fullscreen)
  {
    VideoSetFullscreen(values.fullscreen);
    FrontendFullscreenChanged(values.fullscreen);
  }
  set(WIDESCREEN, values.widescreen, before.widescreen);
  set(HUD, values.hud, before.hud);
  set(SHIP_HUD, values.ship_hud, before.ship_hud);
  set(CUTSCENE_BARS_KEY, values.cutscene_bars, before.cutscene_bars);
  const auto smooth = [](const Values& v) { return v.frame_mode == SMOOTH_30_CHOICE ? 1 : 0; };
  set(FRAME_MODE, smooth(values) ? 0 : values.frame_mode, smooth(before) ? 0 : before.frame_mode);
  if (SMOOTH_30_OFFERED && values.frame_mode != before.frame_mode)
    set(SMOOTH_30, smooth(values), Get(SMOOTH_30));  // (it may still stand from a 60 the launcher or an older version chose)
  set(EFB_SCALE, values.efb_scale, before.efb_scale);
  if (values.efb_scale != before.efb_scale)
    FrontendResolutionChanged(values.efb_scale);
  set(MSAA, values.msaa, before.msaa);
  set(TEXTURE_FILTER, values.texture_filter, before.texture_filter);
  set(ANISOTROPY, values.anisotropy, before.anisotropy);
  set(SCALING, values.scaling, before.scaling);
  set(HD_TEXTURES, values.hd_textures, before.hd_textures);
  set(VSYNC, values.vsync, before.vsync);
  set(SHOW_FPS, values.show_fps, before.show_fps);
  set(CAMERA_CONTROL, values.camera, before.camera);
  set(MOUSE_CAMERA, values.mouse_camera, before.mouse_camera);
  set(MINIMAP, values.minimap, before.minimap);
  set(MINIMAP_PLACES, values.minimap_places, before.minimap_places);
  set(FAST_TRAVEL, values.fast_travel, before.fast_travel);
  set(ENCOUNTERS, values.encounters, before.encounters);
  set(HOLD_B, values.hold_b, before.hold_b);
  set(EXP, values.exp, before.exp);
  set(GOLD, values.gold, before.gold);
  set(MAGIC_EXP, values.magic_exp, before.magic_exp);
  set(ITEM_DROPS, values.item_drops, before.item_drops);
  set(WORLD_VIEW, values.world_view, before.world_view);
  set(BATTLE_SPEED, values.battle_speed, before.battle_speed);
  set(FIELD_SPEED, values.field_speed, before.field_speed);
  set(INVINCIBLE, values.invincible, before.invincible);
  set(CHEATS, values.cheats, before.cheats);
  set(RENDERER, values.renderer, before.renderer);
  set(VOLUME, values.volume, before.volume);
  set(MUTE_IN_BACKGROUND, values.mute_in_background, before.mute_in_background);
  set(LANGUAGE, values.language, before.language);
  set(TEXT_FONT, values.text_font, before.text_font);
  set(DEAD_ZONE, values.dead_zone, before.dead_zone);
  set(RUMBLE, values.rumble, before.rumble);
  set(CONTROLLER_LIGHT, values.controller_light, before.controller_light);
  set(SPEED_SHORTCUTS, values.speed_shortcuts, before.speed_shortcuts);
  set(DECK_TUNING, values.deck_tuning, before.deck_tuning);
  set(LIGHT_BRIGHTNESS, values.light_brightness, before.light_brightness);
  set(MENU_LIGHT, values.menu_light, before.menu_light);
  set(LOW_HP_LIGHT, values.low_hp_light, before.low_hp_light);
  set(FIELD_LIGHT, values.field_light, before.field_light);
  set(WORLD_MAP_LIGHT, values.world_map_light, before.world_map_light);
  set(BATTLE_LIGHT, values.battle_light, before.battle_light);
  if (values.dead_zone != before.dead_zone)
  {
    SettingSet(SettingFile::Pad, "GCPad1", "Main Stick/Dead Zone", values.dead_zone);
    SettingSet(SettingFile::Pad, "GCPad1", "C-Stick/Dead Zone", values.dead_zone);
  }
  if (values.rumble != before.rumble)
    SettingSet(SettingFile::Pad, "GCPad1", "Rumble/Motor/Range", values.rumble ? 100 : 0);
  set(TOUCH_CONTROLS, values.touch, before.touch);
  set(TOUCH_OPACITY, values.touch_opacity, before.touch_opacity);
  set(TOUCH_SIZE, values.touch_size, before.touch_size);
  TouchModeSet(values.touch, values.touch_opacity, values.touch_size);
  set(AUTO_SAVE, values.auto_save, before.auto_save);
  set(DC_MUSIC, values.music, before.music);
  set(UNCENSORED, values.uncensored, before.uncensored);
  s_volume = values.volume;
  s_mute_background = values.mute_in_background != 0;
  s_dead_zone = values.dead_zone;
  s_rumble = values.rumble != 0;
  if (changed)
    SettingsSave();
}

// The next value in a list: Left/Right stop at the ends, A (wrap) goes round. A value that isn't in
// the list (set elsewhere) moves to the nearest entry in that direction.
int Step(std::span<const int> list, int value, int direction, bool wrap)
{
  const int count = static_cast<int>(list.size());
  int index = -1;
  for (int i = 0; i < count; ++i)
  {
    if (list[i] == value)
      index = i;
  }
  if (index < 0)
  {
    for (int i = 0; i < count; ++i)
    {
      if (direction > 0 ? list[i] > value : list[i] < value)
        index = direction > 0 ? (index < 0 ? i : index) : i;
    }
    return index < 0 ? (wrap ? list[0] : value) : list[index];
  }
  index += direction;
  if (wrap)
    index = (index + count) % count;
  return list[std::clamp(index, 0, count - 1)];
}


std::string FrameRateText(int mode)
{
  if (mode == 0)
    return "30 fps (original)";
  if (mode == SMOOTH_30_CHOICE)
    return "30 fps, smooth";
  if (mode == 1)
    return "60 fps (interpolated)";
  const double hz = VideoDisplayHz();
  if (hz < 1.0)
    return "Display refresh (interpolated)";
  char text[64];
  std::snprintf(text, sizeof(text), "Display refresh (%.0f fps)", hz);
  return text;
}

// What the Frame rate row says while Smooth 30 is chosen: also why it can't work now (the rules of video.cpp's
// FollowScreenCheck and main.cpp's FollowDisplay). Then the game plays as at 30 fps.
std::string Smooth30Text(bool vsync)
{
#if defined(_WIN32)
  constexpr const char* API = "Direct3D";
#else
  constexpr const char* API = "Vulkan";
#endif
  if (vsync)
    return "Turn V-Sync off to use this. Until then it is the same as 30 fps.";
  const std::string now = VideoRendererName();
  if (!now.empty() && now.compare(0, std::strlen(API), API) != 0)
    return std::string("This needs ") + API + ". Pick it in the Renderer row, then start the game again.";
  const double hz = VideoDisplayHz();
  if (hz >= 1.0 && (hz < 59.0 || hz > 61.0))
  {
    char text[96];
    std::snprintf(text, sizeof(text), "This is made for 60 Hz screens. Yours is at %.0f Hz, so nothing changes.", hz);
    return text;
  }
#if defined(__linux__)
  return "Shows each picture for the same time, so walking and flying look more even. For 60 Hz screens. "
         "Does nothing with NVIDIA's own driver.";
#else
  return "Shows each picture for the same time, so walking and flying look more even. For 60 Hz screens.";
#endif
}

std::string ResolutionText(int scale)
{
  switch (scale)
  {
  case 0:
    return "Match window";
  case 1:
    return "Native (480p)";
  case 2:
    return "2x (720p)";
  case 3:
    return "3x (1080p)";
  case 4:
    return "4x (1440p)";
  case 6:
    return "6x (4K)";
  default:
    return std::to_string(scale) + "x";
  }
}

std::string RateText(int percent)
{
  switch (percent)
  {
  case 0:
    return "Off";
  case 25:
    return "1/4";
  case 50:
    return "1/2";
  case 100:
    return "Normal";
  default:
    return percent % 100 == 0 ? std::to_string(percent / 100) + "x" : std::to_string(percent) + "%";
  }
}

std::string SpeedText(int speed)
{
  return speed <= 1 ? "Normal (Z in battle)" : std::to_string(speed) + "x (Z in battle)";
}

std::string Decimal(double value)
{
  char buf[32];
  std::snprintf(buf, sizeof(buf), "%g", value);
  return buf;
}

// Percent
std::string FieldSpeedText(int speed)
{
  return speed <= 100 ? "Normal (Z+X)" : Decimal(speed / 100.0) + "x (Z+X)";
}

// ---- save state files --------------------------------------------------------------------------
std::string SlotPath(int slot)
{
  return (std::filesystem::path(StateDirectory()) / ("state-skies-slot" + std::to_string(slot) + ".sav"))
      .string();
}

constexpr std::string_view AUTO_PREFIX = "recovery-skies-";

// The auto-saves, oldest first (their names sort by time)
std::vector<std::filesystem::path> AutoSaves()
{
  std::vector<std::filesystem::path> found;
  std::error_code ec;
  for (const auto& entry : std::filesystem::directory_iterator(StateDirectory(), ec))
  {
    const std::string name = entry.path().filename().string();
    if (name.starts_with(AUTO_PREFIX) && entry.path().extension() == ".sav")
      found.push_back(entry.path());
  }
  std::sort(found.begin(), found.end());
  return found;
}

// When a file was last written, 0 if it isn't there.
std::time_t WriteTime(const std::filesystem::path& path)
{
  std::error_code ec;
  const auto written = std::filesystem::last_write_time(path, ec);
  if (ec)
    return 0;
  const auto system = std::chrono::time_point_cast<std::chrono::system_clock::duration>(
      written - std::filesystem::file_time_type::clock::now() + std::chrono::system_clock::now());
  return std::chrono::system_clock::to_time_t(system);
}

void ReadSlotTimes()
{
  s_slot_time = {};
  s_newest_auto.clear();
  if (StateDirectory().empty())
    return;
  for (int slot = 1; slot <= SAVE_SLOTS; ++slot)
    s_slot_time[slot] = WriteTime(SlotPath(slot));
  const auto autos = AutoSaves();
  if (!autos.empty())
  {
    s_newest_auto = autos.back().string();
    s_slot_time[0] = WriteTime(autos.back());
  }
}

std::string SlotTime(int slot)
{
  if (s_slot_time[slot] == 0)
    return "empty";
  char text[32];
  const std::tm* local = std::localtime(&s_slot_time[slot]);
  if (!local || !std::strftime(text, sizeof(text), "%b %d %H:%M", local))
    return "saved";
  return text;
}

void Change(Option option, int direction, bool wrap)
{
  Values& v = s_staged;
  switch (option)
  {
  case Option::SaveState:
    s_save_slot = (s_save_slot - 1 + direction + SAVE_SLOTS) % SAVE_SLOTS + 1;
    break;
  case Option::LoadState:
    s_load_slot = (s_load_slot + direction + SAVE_SLOTS + 1) % (SAVE_SLOTS + 1);
    s_load_confirm = false;
    break;
  case Option::Quit:
    s_quit_confirm = false;
    break;
  case Option::AutoSave:
    v.auto_save = Step(AUTO_SAVE_MINUTES, v.auto_save, direction, wrap);
    break;
  case Option::Screen:
    v.fullscreen = !v.fullscreen;
    break;
  case Option::Picture:
    v.widescreen = Step(PICTURES, v.widescreen, direction, wrap);
    break;
  case Option::Hud:
    v.hud = Step(HUDS, v.hud, direction, wrap);
    break;
  case Option::ShipHud:
    v.ship_hud = Step(SHIP_HUDS, v.ship_hud, direction, wrap);
    break;
  case Option::CutsceneBars:
    v.cutscene_bars = Step(CUTSCENE_BARS, v.cutscene_bars, direction, wrap);
    break;
  case Option::FrameRate:
    v.frame_mode = Step(FRAME_MODES, v.frame_mode, direction, wrap);
    break;
  case Option::Resolution:
    v.efb_scale = Step(EFB_SCALES, v.efb_scale, direction, wrap);
    break;
  case Option::Antialiasing:
    v.msaa = Step(MsaaModes(), v.msaa, direction, wrap);
    break;
  case Option::TextureFilter:
    v.texture_filter = Step(TEXTURE_FILTERS, v.texture_filter, direction, wrap);
    break;
  case Option::Anisotropy:
    v.anisotropy = Step(ANISOTROPIES, v.anisotropy, direction, wrap);
    break;
  case Option::Scaling:
    v.scaling = Step(SCALINGS, v.scaling, direction, wrap);
    break;
  case Option::HdTextures:
    if (v.texture_pack)
      v.hd_textures = v.hd_textures ? 0 : 1;
    break;
  case Option::Music:
    if (v.dc_music_installed)
      v.music = v.music ? 0 : 1;
    break;
  case Option::Uncensored:
    if (v.uncensor_available)
      v.uncensored = v.uncensored ? 0 : 1;
    break;
  case Option::VSync:
    v.vsync = !v.vsync;
    break;
  case Option::ShowFps:
    v.show_fps = !v.show_fps;
    break;
  case Option::Renderer:
    v.renderer = Step(RENDERERS, v.renderer, direction, wrap);
    break;
  case Option::Camera:
    v.camera = v.camera ? 0 : 1;
    break;
  case Option::MouseCamera:
    v.mouse_camera = v.mouse_camera ? 0 : 1;
    break;
  case Option::Minimap:
#if defined(__ANDROID__) && defined(SKIES_STANDALONE_AURORA)
    if (MinimapThor())
    {
      constexpr std::array choices{0, 1, 2};
      v.minimap = Step(choices, v.minimap, direction, wrap);
      break;
    }
#endif
    v.minimap = v.minimap ? 0 : 1;
    break;
  case Option::MinimapPlaces:
    v.minimap_places = v.minimap_places ? 0 : 1;
    break;
  case Option::FastTravel:
    v.fast_travel = v.fast_travel ? 0 : 1;
    break;
  case Option::DeadZone:
    v.dead_zone = Step(DEAD_ZONES, v.dead_zone, direction, wrap);
    break;
  case Option::SpeedShortcuts:
    v.speed_shortcuts = !v.speed_shortcuts;
    break;
  case Option::DeckTuning:
    v.deck_tuning = !v.deck_tuning;
    break;
  case Option::LightBrightness:
    if (v.pad_has_led)
      v.light_brightness = Step(LIGHT_BRIGHTNESSES, v.light_brightness, direction, wrap);
    break;
  case Option::MenuLight:
    if (v.pad_has_led)
      v.menu_light = Step(MENU_LIGHTS, v.menu_light, direction, wrap);
    break;
  case Option::LowHpLight:
    if (v.pad_has_led)
      v.low_hp_light = v.low_hp_light ? 0 : 1;
    break;
  case Option::FieldLight:
    if (v.pad_has_led)
      v.field_light = Step(FIELD_LIGHTS, v.field_light, direction, wrap);
    break;
  case Option::WorldMapLight:
    if (v.pad_has_led)
      v.world_map_light = Step(WORLD_MAP_LIGHTS, v.world_map_light, direction, wrap);
    break;
  case Option::BattleLight:
    if (v.pad_has_led)
      v.battle_light = Step(BATTLE_LIGHTS, v.battle_light, direction, wrap);
    break;
  case Option::ControllerLight:
    if (v.pad_has_led)
      v.controller_light = Step(CONTROLLER_LIGHTS, v.controller_light, direction, wrap);
    break;
  case Option::Rumble:
    v.rumble = v.rumble ? 0 : 1;
    break;
  case Option::TouchControls:
    v.touch = Step(TOUCH_MODES, v.touch, direction, wrap);
    break;
  case Option::TouchOpacity:
    v.touch_opacity = Step(TOUCH_OPACITIES, v.touch_opacity, direction, wrap);
    break;
  case Option::TouchSize:
    v.touch_size = Step(TOUCH_SIZES, v.touch_size, direction, wrap);
    break;
  case Option::Mapping:
    break;
  case Option::Language:
    if (IsEurope())
      v.language = (v.language + direction + 4) % 4;
    s_restart_confirm = false;
    break;
  case Option::TextFont:
    v.text_font = (v.text_font + direction + TEXT_FONTS) % TEXT_FONTS;
    break;
  case Option::Encounters:
    v.encounters = Step(ENCOUNTER_RATES, v.encounters, direction, wrap);
    break;
  case Option::HoldB:
    v.hold_b = v.hold_b ? 0 : 1;
    break;
  case Option::Exp:
    v.exp = Step(REWARD_RATES, v.exp, direction, wrap);
    break;
  case Option::Gold:
    v.gold = Step(REWARD_RATES, v.gold, direction, wrap);
    break;
  case Option::MagicExp:
    v.magic_exp = Step(REWARD_RATES, v.magic_exp, direction, wrap);
    break;
  case Option::ItemDrops:
    v.item_drops = Step(DROP_RATES, v.item_drops, direction, wrap);
    break;
  case Option::WorldView:
    v.world_view = v.world_view ? 0 : 1;
    break;
  case Option::BattleSpeed:
    v.battle_speed = Step(BATTLE_SPEEDS, v.battle_speed, direction, wrap);
    break;
  case Option::FieldSpeed:
    v.field_speed = Step(FIELD_SPEEDS, v.field_speed, direction, wrap);
    break;
  case Option::Invincible:
    v.invincible = v.invincible ? 0 : 1;
    break;
  case Option::Cheats:
    v.cheats = v.cheats ? 0 : 1;
    break;
  case Option::Volume:
    v.volume = std::clamp(v.volume + direction * 10, 0, 100);
    break;
  case Option::MuteInBackground:
    v.mute_in_background = v.mute_in_background ? 0 : 1;
    break;
  }
}

// The buttons that act in the menu (confirm, back, tabs, close): held when it closes, the game
// doesn't get them until they're let go
constexpr u16 CLOSING_BUTTONS = PAD_BUTTON_A | PAD_BUTTON_B | PAD_BUTTON_X | PAD_BUTTON_Y |
                                PAD_TRIGGER_Z | PAD_BUTTON_START | PAD_TRIGGER_L | PAD_TRIGGER_R;

// Buttons, with the main stick folded into the D-pad.
u16 MenuButtons(const PadStatus& raw)
{
  u16 buttons = raw.buttons;
  if (raw.stick_y > STICK_CENTER + STICK_THRESHOLD)
    buttons |= PAD_BUTTON_UP;
  if (raw.stick_y < STICK_CENTER - STICK_THRESHOLD)
    buttons |= PAD_BUTTON_DOWN;
  if (raw.stick_x > STICK_CENTER + STICK_THRESHOLD)
    buttons |= PAD_BUTTON_RIGHT;
  if (raw.stick_x < STICK_CENTER - STICK_THRESHOLD)
    buttons |= PAD_BUTTON_LEFT;
  // L / R switch tabs: the analog triggers count once pressed most of the way
  if (raw.trig_l > 0xA0)
    buttons |= PAD_TRIGGER_L;
  if (raw.trig_r > 0xA0)
    buttons |= PAD_TRIGGER_R;
  return buttons;
}

// Up/Down repeat while held, and Left/Right too on a ranged option (repeating them on a toggle
// would flip it back and forth); other buttons act once per press.
u16 Pressed(u16 buttons, bool repeat_sideways)
{
  const Clock::time_point now = Clock::now();
  u16 pressed = buttons & ~s_previous;
  const u16 repeating = PAD_BUTTON_UP | PAD_BUTTON_DOWN |
                        (repeat_sideways ? PAD_BUTTON_LEFT | PAD_BUTTON_RIGHT : 0);
  const u16 new_direction = pressed & repeating;
  if (new_direction)
  {
    s_repeat_button = new_direction & -new_direction;  // one of them
    s_repeat_next = now + REPEAT_DELAY;
  }
  else if ((s_repeat_button & repeating) && (buttons & s_repeat_button) && now >= s_repeat_next)
  {
    pressed |= s_repeat_button;
    s_repeat_next = now + REPEAT_RATE;
  }
  if (!(buttons & s_repeat_button))
    s_repeat_button = 0;
  s_previous = buttons;
  return pressed;
}

// The keyboard's keys for the hints' buttons (rows A, B, X, L, R of the mapping page)
void ReadHintKeys()
{
  const auto key = [](int row, const char* fallback) {
    const std::string label = InputBindingLabel(row, InputSlot::Keyboard);
    return label.empty() || label == "-" ? std::string(fallback) : label;
  };
  s_hint_keys = {key(0, "A"), key(1, "B"), key(2, "X"), key(6, "L"), key(7, "R")};
}

void Open()
{
  s_tap.store(0);  // a tap from before it opened isn't for it
  s_mode = Mode::Open;
  s_tab = 0;
  s_selected = 0;
  s_text_percent = std::clamp(Get(LAUNCHER_TEXT_SIZE), 80, 160);
  s_current = ReadValues();
  s_light_rows = s_current.pad_has_led;
  s_staged = s_current;
  s_previous = 0xFFFF;  // nothing counts as pressed until it's released once
  s_repeat_button = 0;
  s_load_confirm = false;
  s_restart_confirm = false;
  s_quit_confirm = false;
  s_mapping = false;
  s_capturing = false;
  s_keyboard_hints = InputKeyboardInUse();
  s_has_keyboard = InputHasKeyboard();
  ReadHintKeys();
  ReadSlotTimes();
  CheatsReload();  // an edited cheat file counts at the next open
  InputHotkeysReload();  // and the hotkeys as the settings now hold them (the mapping page writes them)
  Log("[menu] open\n");
}

void Close()
{
  s_mode = Mode::Closing;
  s_closing_since = Clock::now();
  s_closing_logged = false;
  Apply(s_staged, s_current);
  Log("[menu] closed\n");
}

// A ship battle runs inside field mode 6, on a map from 500 to 599 (the game's own test, in
// fn_8012A26C); the game patch's qol_ship_live (patches/game/qol.c) is set from the battle data's
// allocation until its results.
bool InShipBattle()
{
  const RegionAddress GAME_MODE{0x803475CC, 0x8034ACEC, 0x80347048};
  const RegionAddress MAP_ID{0x80311AC4, 0x80315154, 0x80311544};
  constexpr u32 QOL_SHIP_LIVE = 0x80002BA8;
  const u32 map = Read32(MAP_ID);
  return Read32(GAME_MODE) == 6 && map >= 500 && map <= 599 && Read32(QOL_SHIP_LIVE) != 0;
}

// Camera control: hold Z, then the C-stick tilts the camera (and on the world map turns it around
// the ship) and the L/R triggers zoom; the game patch (patches/game/camera.c) applies the offsets
// it finds in cam_input. Only where the game's camera manager follows the field camera object:
// towns, dungeons and the world map.
// ---- the mouse camera (desktop) ----------------------------------------------------------------------
// Dusklight's mouse look (src/dusk/mouse.cpp, TwilitRealm/dusklight): with [Skies] MouseCamera on, a click
// on the picture takes the mouse (SDL's relative mode) while the menu is closed; Esc, the menu or another
// window lets it go. Its motion goes to the camera control (camera::ApplyMouse) where that works (the field
// and the world map), the wheel zooms. Anywhere, the cursor hides after a second without moving. Under Gamescope
// (the Steam Deck's Gaming Mode) it only shows with the menu open: a tap on the screen moves it, and showing or
// hiding it holds the graphics chip up for 40-60 ms there, a skip a second after every tap.
namespace mouse
{
std::atomic<float> s_dx{0.0f}, s_dy{0.0f}, s_wheel{0.0f};  // since the game's last poll
std::atomic<bool> s_wanted{false};    // the setting on and the menu closed (the game's thread)
std::atomic<bool> s_captured{false};  // the video thread's
std::atomic<s64> s_moved_ns{0};       // the cursor's last motion
std::atomic<bool> s_cursor_hidden{false};
std::atomic<bool> s_menu_open{false};  // the game's thread sets it

s64 NowNs()
{
  return std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now().time_since_epoch())
      .count();
}

#ifdef SKIES_STANDALONE_AURORA
void Release(SDL_Window* window)
{
  if (!s_captured.exchange(false))
    return;
  if (window)
    SDL_SetWindowRelativeMouseMode(window, false);
  s_dx = s_dy = s_wheel = 0.0f;
}

void ReleaseAny()
{
  int count = 0;
  SDL_Window** windows = SDL_GetWindows(&count);
  Release(windows && count > 0 ? windows[0] : nullptr);
  SDL_free(windows);
}

// From MenuKeyWatch, on the video thread. True: the event was the mouse camera's (not a menu tap).
bool Event(SDL_Event* event)
{
  switch (event->type)
  {
  case SDL_EVENT_MOUSE_MOTION:
    if (s_captured)
    {
      s_dx.fetch_add(event->motion.xrel);
      s_dy.fetch_add(event->motion.yrel);
      return true;
    }
    if (VideoGamescope() && !s_menu_open)
      return false;
    s_moved_ns = NowNs();
    if (s_cursor_hidden.exchange(false))
      SDL_ShowCursor();
    return false;
  case SDL_EVENT_MOUSE_WHEEL:
    if (s_captured)
      s_wheel.fetch_add(event->wheel.y);
    return s_captured;
  case SDL_EVENT_MOUSE_BUTTON_DOWN:
    if (s_captured)
      return true;
    if (event->button.button == SDL_BUTTON_LEFT && s_wanted)
    {
      if (SDL_Window* window = SDL_GetWindowFromEvent(event); window && SDL_SetWindowRelativeMouseMode(window, true))
      {
        s_captured = true;
        s_dx = s_dy = s_wheel = 0.0f;
        return true;
      }
    }
    return false;
  case SDL_EVENT_WINDOW_FOCUS_LOST:
    Release(SDL_GetWindowFromEvent(event));
    return false;
  default:
    return false;
  }
}
#endif
}  // namespace mouse

namespace camera
{
const RegionAddress GAME_MODE{0x803475CC, 0x8034ACEC, 0x80347048};  // 6 = field / world map
const RegionAddress MANAGER{0x80311970, 0x80314FF0, 0x803113F0};    // +0 mode (2 = follow), +8 eye source
const RegionAddress FIELD_CAMERA_EYE{0x80302F94, 0x80306614, 0x80302A14};
const RegionAddress FIELD_CAMERA_PITCH{0x80302FA0, 0x80306620, 0x80302A20};
const RegionAddress MAP_ID{0x80311AC4, 0x80315154, 0x80311544};  // 0x63 = the world map
constexpr u32 WORLD_MAP = 0x63;
const RegionAddress HOOK_SITE{0x8022D910, 0x80230BB0, 0x8022D494};  // bl fn_8022D1F8 in the unpatched game
constexpr u32 HOOK_ORIGINAL = 0x4BFFF8E9;
constexpr u32 INPUT = 0x80002EC0;        // camera.c's cam_input
constexpr u32 INPUT_MAGIC = 0x43414D43;  // 'CAMC'

constexpr float DEGREES = 65536.0f / 360.0f;    // Ninja angle units
constexpr float PITCH_SPEED = 80.0f * DEGREES;  // per second, stick fully over
constexpr float YAW_SPEED = 120.0f * DEGREES;
constexpr float ZOOM_SPEED = 0.8f;  // distance factor per second, trigger fully in
constexpr float YAW_RETURN = 3.0f;  // world map: the turn eases back at this rate
constexpr int STICK_DEAD = 24;
constexpr int TRIGGER_DEAD = 40;

struct Offsets
{
  float pitch = 0.0f;
  float yaw = 0.0f;
  float zoom = 1.0f;
};
struct Limits
{
  float pitch_lo, pitch_hi;  // the tilted pitch, in Ninja units (negative: looking down)
  float zoom_lo, zoom_hi;
  float rise;  // > 0: the eye stays within this of the game's own eye height (camera.c)
};
// Field: the camera stays between the game's own camera and Vyse (rooms have low ceilings and the
// game has no camera collision), down to -40 degrees.
constexpr Limits FIELD_LIMITS{-40.0f * DEGREES, -1.0f * DEGREES, 0.5f, 1.0f, 0.5f};
constexpr Limits WORLD_LIMITS{-35.0f * DEGREES, 25.0f * DEGREES, 0.6f, 2.0f, 0.0f};

Offsets s_field;
Offsets s_world;
u64 s_last_poll = 0;  // guest cycles

struct Context
{
  bool movable = false;  // the game is following the field camera object
  bool world_map = false;
  float game_pitch = 0.0f;
};

Context ReadContext()
{
  Context context;
  if (Read32(HOOK_SITE) == HOOK_ORIGINAL)  // a DOL without camera.c
    return context;
  context.movable = Read32(GAME_MODE) == 6 && Read32(MANAGER) == 2 &&
                    Read32(MANAGER + 8) == FIELD_CAMERA_EYE;
  context.world_map = Read32(MAP_ID) == WORLD_MAP;
  context.game_pitch = static_cast<float>(static_cast<s16>(Read32(FIELD_CAMERA_PITCH)));
  return context;
}

float Axis(u8 value)
{
  const int v = static_cast<int>(value) - STICK_CENTER;
  if (std::abs(v) < STICK_DEAD)
    return 0.0f;
  return std::clamp(static_cast<float>(v) / 100.0f, -1.0f, 1.0f);
}

float Trigger(u8 value)
{
  return value < TRIGGER_DEAD ? 0.0f : static_cast<float>(value - TRIGGER_DEAD) / (255 - TRIGGER_DEAD);
}

// Applies one poll of camera input (z: Z is held). Returns true if the player moved the camera.
bool Update(const Context& context, const PadStatus& raw, bool z, float dt)
{
  Offsets& offsets = context.world_map ? s_world : s_field;
  const Limits& limits = context.world_map ? WORLD_LIMITS : FIELD_LIMITS;
  bool moved = false;
  if (z)
  {
    const float stick_y = Axis(raw.sub_y);
    const float stick_x = Axis(raw.sub_x);
    const float zoom = Trigger(raw.trig_r) - Trigger(raw.trig_l);
    // Up: the camera rises and looks down more.
    offsets.pitch -= stick_y * PITCH_SPEED * dt;
    offsets.zoom += zoom * ZOOM_SPEED * dt;
    if (context.world_map)
      offsets.yaw -= stick_x * YAW_SPEED * dt;
    // In the field the game turns the camera with C-stick X itself; that counts too (a Z hold that
    // turned the camera mustn't become a tap on release).
    moved = stick_y != 0.0f || zoom != 0.0f || stick_x != 0.0f;
  }
  if (context.world_map && !(z && Axis(raw.sub_x) != 0.0f))
    offsets.yaw -= offsets.yaw * std::min(1.0f, YAW_RETURN * dt);
  // Keep the total pitch in range, so pushing past a limit doesn't wind up.
  offsets.pitch = std::clamp(offsets.pitch, std::min(0.0f, limits.pitch_lo - context.game_pitch),
                             std::max(0.0f, limits.pitch_hi - context.game_pitch));
  offsets.zoom = std::clamp(offsets.zoom, limits.zoom_lo, limits.zoom_hi);
  return moved;
}

// The mouse camera (mouse:: above): its motion since the last poll on the offsets: up and down tilt, the
// wheel zooms, and on the world map left and right turn. In the field the game turns its own camera (and
// Vyse walks by it): the turn goes to the game as C-stick X, which fn_80090DBC makes a turn of
// X / -44 * 512 a frame, steered toward the yaw the mouse asks for (the camera object's target yaw, +0x74,
// in the rooms of camera type 2, else its output yaw). Returns the C-stick X to send (STICK_CENTER: the
// pad's own). SKIES_MOUSE_TRACE=1: each poll in the log.
constexpr float MOUSE_TURN = 0.15f * DEGREES;  // per pixel (Dusklight's 0.0025 rad is 0.14 degrees)
constexpr float MOUSE_TILT = 0.12f * DEGREES;
constexpr float MOUSE_ZOOM = 0.08f;  // per wheel notch
const RegionAddress FIELD_CAMERA_TYPE{0x80302F20, 0x803065A0, 0x803029A0};  // the object's +0x8 halfword
const RegionAddress FIELD_YAW_TARGET{0x80302F8C, 0x8030660C, 0x80302A0C};   // +0x74
struct MouseYaw
{
  bool active = false;
  s32 goal = 0;  // 0..0xFFFF
  int settled = 0;
  s32 last_error = 0;
  int stalled = 0;  // polls without the error changing
  u32 map = 0;
};
MouseYaw s_mouse_yaw;

s32 Wrap16(s32 v)
{
  v &= 0xFFFF;
  return v >= 0x8000 ? v - 0x10000 : v;
}

int ApplyMouse(const Context& context, float dx, float dy, float wheel)
{
  Offsets& offsets = context.world_map ? s_world : s_field;
  const Limits& limits = context.world_map ? WORLD_LIMITS : FIELD_LIMITS;
  offsets.pitch -= dy * MOUSE_TILT;
  offsets.zoom = std::clamp(offsets.zoom - wheel * MOUSE_ZOOM, limits.zoom_lo, limits.zoom_hi);
  offsets.pitch = std::clamp(offsets.pitch, std::min(0.0f, limits.pitch_lo - context.game_pitch),
                             std::max(0.0f, limits.pitch_hi - context.game_pitch));
  if (context.world_map)
  {
    offsets.yaw -= dx * MOUSE_TURN;
    s_mouse_yaw.active = false;
    return STICK_CENTER;
  }
  const bool target = (Read32(FIELD_CAMERA_TYPE) >> 16) == 2;
  const s32 current = static_cast<s32>(Read32(target ? FIELD_YAW_TARGET : FIELD_CAMERA_PITCH + 4) & 0xFFFF);
  MouseYaw& yaw = s_mouse_yaw;
  if (const u32 map = Read32(MAP_ID); map != yaw.map)
  {
    yaw = {};  // a turn begun on another map ends there
    yaw.map = map;
  }
  if (dx != 0.0f)
  {
    if (!yaw.active)
      yaw.goal = current;
    yaw.active = true;
    yaw.settled = 0;
    yaw.stalled = 0;
    yaw.goal = (yaw.goal + static_cast<s32>(std::lround(-dx * MOUSE_TURN))) & 0xFFFF;
  }
  if (!yaw.active)
    return STICK_CENTER;
  const s32 error = Wrap16(yaw.goal - current);
  static const bool s_trace = std::getenv("SKIES_MOUSE_TRACE") != nullptr;
  if (s_trace)
    Log("[mouse] dx %.1f dy %.1f: yaw %04x goal %04x (%s) error %d\n", dx, dy, current, yaw.goal,
        target ? "target" : "output", error);
  // The game turns in whole steps of 0x200 (X / -44 is an integer), so the goal is met within half a step.
  // Not getting closer for a while counts as there too: the stick must never stay on (it would hold the
  // pad's and the keyboard's camera turn off for good; seen on the Mac with .10: error 170 for ever).
  if (error != yaw.last_error)
  {
    yaw.last_error = error;
    yaw.stalled = 0;
  }
  if (std::abs(error) < 0x100 || ++yaw.stalled > 30)
  {
    // There: the game's own camera again after a moment (its follow, the pad's C-stick)
    if (++yaw.settled > 30)
      yaw.active = false;
    return STICK_CENTER;
  }
  // The stick that turns the rest of the way in one frame, at most fully over; at least one step's worth
  const int want = static_cast<int>(std::lround(-error * 44.0f / 512.0f));
  const int stick = std::clamp(want < 0 ? std::min(want, -60) : std::max(want, 60), -100, 100);
  return STICK_CENTER + stick;
}

void Write(const Context& context, bool enabled)
{
  if (Read32(HOOK_SITE) == HOOK_ORIGINAL)
    return;
  const Offsets& offsets = context.world_map ? s_world : s_field;
  const Limits& limits = context.world_map ? WORLD_LIMITS : FIELD_LIMITS;
  Write32(INPUT, INPUT_MAGIC);
  Write32(INPUT + 4, enabled ? 1 : 0);
  Write32(INPUT + 8, static_cast<u32>(static_cast<s32>(offsets.pitch)));
  Write32(INPUT + 12, static_cast<u32>(static_cast<s32>(offsets.yaw)));
  Write32(INPUT + 16, std::bit_cast<u32>(offsets.zoom));
  Write32(INPUT + 20, static_cast<u32>(static_cast<s32>(limits.pitch_lo)));
  Write32(INPUT + 24, static_cast<u32>(static_cast<s32>(limits.pitch_hi)));
  Write32(INPUT + 28, std::bit_cast<u32>(limits.rise));
}
}  // namespace camera

// Shared battle record addresses (also used by qol::ScaleDrops / qol::WriteDrops, from patches/game/qol.c).
const RegionAddress BATTLE_UNITS{0x80309DE4, 0x8030D464, 0x80309864};  // 12 records, the enemies' from 4 on
const RegionAddress BATTLE_STATE{0x8034737C, 0x8034AA94, 0x80346DFC};  // 4 to 7: the units are this battle's

// The controllers' colour light (Dusklight's gamepad_color.cpp: the light follows the game), every poll on the
// game's thread: sky blue in the field, lighter over the world map, red-orange in battle, easing between
// them. [Skies] ControllerLight 0 leaves the light alone (from the moment it's turned off).
void ControllerLight()
{
  static bool s_was_on = false;
  const int led_mode = std::clamp(Get(CONTROLLER_LIGHT), 0, 2);  // 0 off, 1 by the game, 2 fixed (FieldLight)
  if (led_mode == 0)
  {
    s_was_on = false;
    return;
  }
  const u32 mode = Read32(camera::GAME_MODE);
  const bool on_foot = mode == 7;
  const bool battle = on_foot || InShipBattle();
  const bool world = mode == 6 && Read32(camera::MAP_ID) == camera::WORLD_MAP;
  static constexpr float battle_colors[][3] = {{255, 60, 20}, {255, 0, 0}, {255, 140, 0}, {0, 255, 0}};
  static constexpr float field_colors[][3] = {{40, 120, 255}, {90, 190, 255}, {255, 40, 40}, {255, 140, 0},
                                              {0, 220, 80},   {170, 60, 255}, {210, 220, 235}};
  static constexpr float world_colors[][3] = {{90, 190, 255}, {40, 120, 255}, {255, 40, 40}, {255, 140, 0},
                                              {0, 220, 80},   {170, 60, 255}, {210, 220, 235}};
  const auto& target = led_mode == 2 ? field_colors[std::clamp(Get(FIELD_LIGHT), 0, 6)]
                     : battle        ? battle_colors[std::clamp(Get(BATTLE_LIGHT), 0, 3)]
                     : world         ? world_colors[std::clamp(Get(WORLD_MAP_LIGHT), 0, 6)]
                                     : field_colors[std::clamp(Get(FIELD_LIGHT), 0, 6)];
  // Check party HP in battle (BATTLE_UNITS[0..3]: HP +0x14, max +0x18; only valid while BATTLE_STATE is 4..7).
  // Not in ship battles: these records are the fight's on foot.
  bool low_hp = false;
  if (on_foot && Get(LOW_HP_LIGHT) != 0)
  {
    const u32 bstate = Read32(BATTLE_STATE);
    if (bstate >= 4 && bstate <= 7)
    {
      const u32 table = BATTLE_UNITS;
      for (u32 slot = 0; slot < 4 && !low_hp; ++slot)
      {
        const u32 unit = Read32(table + slot * 4);
        if (unit < 0x80000000u || unit >= 0x817FFFE0u)
          continue;
        const s32 hp = static_cast<s32>(Read32(unit + 0x14));
        const s32 max_hp = static_cast<s32>(Read32(unit + 0x18));
        if (hp > 0 && max_hp > 0 && hp * 4 <= max_hp)
          low_hp = true;
      }
    }
  }
  static float s_color[3] = {40.0f, 120.0f, 255.0f};
  static u8 s_sent[3] = {0, 0, 0};
  static u64 s_last = 0;
  const u64 now = Now();
  const float dt = s_last == 0 ? 1.0f : std::clamp(static_cast<float>(now - s_last) / CPU_HZ, 0.0f, 1.0f);
  s_last = now;
  const float k = std::min(1.0f, dt * 3.0f);  // about a third of a second
  float scale = static_cast<float>(std::clamp(Get(LIGHT_BRIGHTNESS), 25, 100)) * 0.01f;
  const int menu_light = std::clamp(Get(MENU_LIGHT), 0, 2);
  if (mouse::s_menu_open.load(std::memory_order_relaxed))
    scale *= menu_light == 2 ? 0.0f : menu_light == 1 ? 0.25f : 1.0f;
  if (low_hp)
  {
    const float phase = std::fmod(static_cast<float>(now) / static_cast<float>(CPU_HZ) * 2.0f, 1.0f);
    const float pulse = 0.25f + 0.75f * (0.5f + 0.5f * std::sin(phase * 6.2831853f));
    static constexpr float low_color[3] = {255.0f, 20.0f, 20.0f};
    for (int i = 0; i < 3; ++i)
      s_color[i] += (low_color[i] * pulse - s_color[i]) * std::min(1.0f, dt * 10.0f);
  }
  else
  {
    for (int i = 0; i < 3; ++i)
      s_color[i] += (target[i] - s_color[i]) * k;
  }
  u8 c[3];
  for (int i = 0; i < 3; ++i)
    c[i] = static_cast<u8>(std::clamp(std::lround(s_color[i] * scale), 0l, 255l));
  // The same colour again every two seconds: a controller that comes back, or a second one, starts out white
  static u64 s_sent_at = 0;
  if (s_was_on && now - s_sent_at < CPU_HZ * 2 && c[0] == s_sent[0] && c[1] == s_sent[1] && c[2] == s_sent[2])
    return;
  // Nobody has a colour light: asked again twice a second, not at every picture
  static u64 s_none = 0;
  if (s_none != 0 && now - s_none < CPU_HZ / 2)
    return;
  if (!VideoPadColor(c[0], c[1], c[2]))
  {
    s_none = VideoPadHasLED() ? 0 : now;
    return;
  }
  s_none = 0;
  s_was_on = true;
  s_sent_at = now;
  std::memcpy(s_sent, c, 3);
}

// Quality-of-life options: the settings go to the game patch (patches/game/qol.c) through
// qol_input every poll; a Z tap in battle cycles the battle speed, Z+X in the field the field speed.
namespace qol
{
const RegionAddress HOOK_SITE{0x800C207C, 0x800C2430, 0x800C2064};  // bl fn_8025ECC4 (rand) in the unpatched game
const RegionAddress HOOK_ORIGINAL{0x4819CC49, 0x4819EFD5, 0x4819C711};
constexpr u32 INPUT = 0x80002EA0;        // qol.c's qol_input
constexpr u32 INPUT_MAGIC = 0x514F4C43;  // 'QOLC'
const RegionAddress GAME_MODE{0x803475CC, 0x8034ACEC, 0x80347048};  // 7 = battle (ship battles: InShipBattle)
const RegionAddress MAP_ID{0x80311AC4, 0x80315154, 0x80311544};
// In qol_input's speed word (ws26): the speed holds in the field (game mode 6) too.
constexpr u32 SPEED_FIELD = 0x100;

enum class Place
{
  Other,
  Battle,
  Field,
};

// Speeds are in quarters here (4 = normal, 6 = 1.5x). A battle at 3x or 4x the host can't keep up
// with (under 95% for 1.5 s) steps down a whole step, to 2x at the lowest, until it ends. The field
// steps down from 1.25x on, straight to the quarter the measured speed says the host holds, to
// normal at the lowest, until the map changes or a try a quarter higher holds.
int s_speed_cap = 16;
Place s_cap_place = Place::Other;
u32 s_cap_map = 0;
Clock::time_point s_slow_since{};
constexpr std::chrono::seconds RETRY_FIRST{30};
constexpr std::chrono::seconds RETRY_MOST{600};
std::chrono::seconds s_retry_wait = RETRY_FIRST;
Clock::time_point s_full_since{};
bool s_retrying = false;  // the cap was raised by a try
double s_field_emulation = 1.0;  // the field's speed, smoothed over about half a second
constexpr std::chrono::seconds FIELD_GRACE{3};  // not judged for a moment after a new map
Clock::time_point s_cap_since{};

bool Present()
{
  const u32 site = Read32(HOOK_SITE);
  return site != HOOK_ORIGINAL && site >> 26 == 18;  // a bl, to qol.c
}

// Item drops, without the game patch. When an enemy falls the game goes through the four entries of its record (+0x72, 6
// bytes each: chance in percent, count, item) and takes the first whose roll succeeds (USA 8002ba8c). It uses only the
// chance's low byte, so the high one keeps the game's own chance: a fight in a save state, or the next one with the same
// record, is known as changed already, and Normal puts everything back. An entry's share of what falls stays the game's:
// only raising the first ones would take the rare last one away.

void ScaleDrops(std::array<u16, 4>& chances, int percent)
{
  std::array<int, 4> own{};
  double left = 1.0, all = 0.0;
  std::array<double, 4> share{};  // how often the game takes this one
  int last = -1;
  for (int i = 0; i < 4; ++i)
  {
    const int high = chances[i] >> 8, low = chances[i] & 0xFF;
    own[i] = high >= 1 && high <= 100 && low <= 100 ? high : low;
    if (chances[i] == 0xFFFF || own[i] == 0 || own[i] > 100)
    {
      own[i] = 0;  // none, never, or a rule of its own (101 to 104; no enemy has one): left alone
      continue;
    }
    share[i] = left * own[i] / 100.0;
    left -= share[i];
    all += share[i];
    last = i;
  }
  if (last < 0)
    return;
  const double more = percent >= DROPS_ALWAYS ? 1.0 / all : std::min(percent / 100.0, 1.0 / all);
  left = 1.0;
  for (int i = 0; i <= last; ++i)
  {
    if (own[i] == 0)
      continue;
    int chance = own[i];
    if (more > 1.0)
    {
      const double wanted = share[i] * more;
      chance = left > wanted ? static_cast<int>(std::lround(100.0 * wanted / left)) : 100;
      chance = std::clamp(chance, own[i], i < last ? std::max(own[i], 99) : 100);
      left -= wanted;
    }
    chances[i] = static_cast<u16>(chance == own[i] ? own[i] : own[i] << 8 | chance);
  }
}

void WriteDrops()
{
  // The log's proof that the setting acts: each fight's records once, while it isn't Normal
  static std::array<u32, 8> s_told{};
  static int s_told_percent = 100;
  const u32 state = Read32(BATTLE_STATE);
  if (Read32(GAME_MODE) != 7 || state < 4 || state > 7)
  {
    s_told = {};
    return;
  }
  const auto in_ram = [](u32 p) { return p >= 0x80000000 && p < 0x817FF000 && p % 4 == 0; };
  const int percent = std::clamp(Get(ITEM_DROPS), 100, DROPS_ALWAYS);
  if (percent != s_told_percent)
  {
    s_told = {};
    s_told_percent = percent;
  }
  std::string told;
  for (u32 unit = 4; unit < 12; ++unit)
  {
    const u32 record = Read32(BATTLE_UNITS + unit * 4);
    const u32 enemy = in_ram(record) ? Read32(record + 0x110) : 0;
    if (!in_ram(enemy))
      continue;
    std::array<u16, 4> before{};
    for (u32 i = 0; i < 4; ++i)
      before[i] = Read16(enemy + 0x72 + i * 6);
    std::array<u16, 4> after = before;
    ScaleDrops(after, percent);
    for (u32 i = 0; i < 4; ++i)
      if (after[i] != before[i])
        Write16(enemy + 0x72 + i * 6, after[i]);
    // Enemies of a kind share one record
    if (percent == 100 || std::find(s_told.begin(), s_told.end(), enemy) != s_told.end())
      continue;
    s_told[unit - 4] = enemy;
    told += (told.empty() ? "" : ";") + (" unit " + std::to_string(unit));
    bool any = false;
    for (u32 i = 0; i < 4; ++i)
    {
      if (after[i] == 0xFFFF)
        continue;
      const int now = after[i] & 0xFF, own = after[i] >> 8 ? after[i] >> 8 : now;
      told += (any ? ", item " : ": item ") + std::to_string(Read16(enemy + 0x76 + i * 6)) + " " + std::to_string(own) +
              "% > " + std::to_string(now) + "%";
      any = true;
    }
    if (!any)
      told += ": no item";
  }
  if (!told.empty())
    LogLater("[drops] %s:%s\n", percent >= DROPS_ALWAYS ? "Always" : "More often", told.c_str());
}

// Invincible against attacks that kill at once (Eterni, Death Strike): they set the HP to 0 without a hit that qol.c could
// take away. Before one the game rolls against the target's own resistance to them (+0x42: 10 = the usual chance), and 0
// means never. So 0 stands there while the setting is on; at each round's end the game puts its own number back. Only for
// members on their feet. Not in the three fights nobody can win or run from (an enemy with 9,999,999 HP): only the party's
// fall ends those. After two of them the story goes on; the third, Galcian on the map of me107d, is a Game Over.
void WriteNoSuddenDeath()
{
  static bool s_told = false;
  const u32 state = Read32(BATTLE_STATE);
  if (Read32(GAME_MODE) != 7 || state < 4 || state > 7)
  {
    s_told = false;
    return;
  }
  if (Get(INVINCIBLE) == 0)
    return;
  const auto unit_at = [](u32 slot) {
    const u32 unit = Read32(BATTLE_UNITS + slot * 4);
    return unit >= 0x80000000 && unit < 0x817FF000 && unit % 4 == 0 ? unit : 0;
  };
  for (u32 slot = 4; slot < 12; ++slot)
  {
    const u32 enemy = unit_at(slot);
    if (enemy == 0 || Read32(enemy + 0x18) < 1000000)
      continue;
    if (!s_told)
      LogLater("[invincible] a fight to be lost: attacks that kill at once stay\n");
    s_told = true;
    return;
  }
  int members = 0;
  for (u32 slot = 0; slot < 4; ++slot)
  {
    const u32 member = unit_at(slot);
    if (member == 0 || static_cast<s32>(Read32(member + 0x14)) <= 0 || Read16(member + 0x42) == 0)
      continue;
    Write16(member + 0x42, 0);
    ++members;
  }
  if (members > 0 && !s_told)
  {
    LogLater("[invincible] attacks that kill at once: never (%d members)\n", members);
    s_told = true;
  }
}

// Ship battles, too. A ship's own table names for each of its up to three items a rule by number, and each item is
// rolled for itself. The rules are eight routines in one list, used for nothing else: 0 = always, 1 to 4 = 1, 10, 20 and
// 50 in a hundred, 5 to 7 = the state of our own ship or crew. So the list alone decides, and only 1 to 4 are changed
// here: each gets the routine whose chance is nearest to the wanted one. Outside a ship battle the game's own list
// stands, so that a save state made there holds nothing of this.
const RegionAddress SHIP_DROP_RULES{0x802E5D50, 0x802E4A10, 0x802E5870};
struct ShipDropRule
{
  int percent;
  RegionAddress routine;
};
const std::array<ShipDropRule, 5> SHIP_DROP_ROUTINES{{{100, {0x80143374, 0x80143AAC, 0x80143354}},
                                                      {1, {0x8014332C, 0x80143A64, 0x8014330C}},
                                                      {10, {0x801432E4, 0x80143A1C, 0x801432C4}},
                                                      {20, {0x8014329C, 0x801439D4, 0x8014327C}},
                                                      {50, {0x80143274, 0x801439AC, 0x80143254}}}};

void WriteShipDrops()
{
  if (Read32(SHIP_DROP_RULES) != SHIP_DROP_ROUTINES[0].routine)
    return;  // the game isn't loaded yet
  const bool battle = InShipBattle();
  const int percent = battle ? std::clamp(Get(ITEM_DROPS), 100, DROPS_ALWAYS) : 100;
  std::string told;
  for (u32 rule = 1; rule < SHIP_DROP_ROUTINES.size(); ++rule)
  {
    const u32 now = Read32(SHIP_DROP_RULES + rule * 4);
    const int own = SHIP_DROP_ROUTINES[rule].percent;
    const int wanted = percent >= DROPS_ALWAYS ? 100 : std::min(own * percent / 100, 100);
    const ShipDropRule* best = &SHIP_DROP_ROUTINES[rule];
    bool known = false;
    for (const ShipDropRule& r : SHIP_DROP_ROUTINES)
    {
      known |= now == r.routine;
      if (r.percent > own && std::abs(r.percent - wanted) < std::abs(best->percent - wanted))
        best = &r;
    }
    if (!known)
      return;  // something else has changed the list
    if (now == best->routine)
      continue;
    Write32(SHIP_DROP_RULES + rule * 4, best->routine);
    if (battle)
      told += " " + std::to_string(own) + "% > " + std::to_string(best->percent) + "%";
  }
  if (!told.empty())
    LogLater("[drops] ship battle, %s:%s\n",
             percent >= DROPS_ALWAYS ? "Always" : percent > 100 ? "More often" : "Normal", told.c_str());
}

// Draw distance. How far the world map is drawn stands in nine numbers among the game's constants, at other addresses on
// each disc, and only the world map's things read them, anew for every picture: seven limits, the distance at which
// another ship is drawn and moves on (one number for both), and the end of the haze. Nothing has to be loaded for it: the
// game keeps all land up to 2400 around the ship in memory. Off the world map the game's own numbers stand.
struct WorldViewNumber
{
  RegionAddress at;
  u32 own, wide;
};
constexpr u32 VIEW_OWN = 0xC4960000, VIEW_WIDE = 0xC50CA000;  // -1200, -2250
const std::array<WorldViewNumber, 9> WORLD_VIEW_NUMBERS{{
    {{0x80349174, 0x8034CA14, 0x80348C1C}, VIEW_OWN, VIEW_WIDE},      // islands, drifting rocks, clouds
    {{0x80348C38, 0x8034C4D8, 0x803486E0}, VIEW_OWN, VIEW_WIDE},      // the sea of clouds
    {{0x803491B8, 0x8034CA58, 0x80348C60}, VIEW_OWN, VIEW_WIDE},      // birds and fish
    {{0x803494B8, 0x8034CD58, 0x80348F60}, VIEW_OWN, VIEW_WIDE},      // small clouds
    {{0x80349570, 0x8034CE10, 0x80349008}, VIEW_OWN, VIEW_WIDE},      // other scenery
    {{0x803495D0, 0x8034CE70, 0x80349068}, VIEW_OWN, VIEW_WIDE},      // rock walls, storms, discoveries
    {{0x80349A94, 0x8034D334, 0x80349534}, VIEW_OWN, VIEW_WIDE},      // other ships
    {{0x80349AA8, 0x8034D348, 0x80349548}, 0x44960000, 0x450CA000},   // where they are drawn and move: 1200, 2250
    {{0x80348CE8, 0x8034C588, 0x80348790}, 0xC4A00000, 0xC5160000}}}; // the haze is full: -1280, -2400
bool s_world_wide = false;

void WriteWorldView()
{
  const bool map = Read32(camera::MAP_ID) == camera::WORLD_MAP;
  const bool wide = map && Get(WORLD_VIEW) != 0;
  s_world_wide = false;
  bool differs = false;
  for (const WorldViewNumber& n : WORLD_VIEW_NUMBERS)
  {
    const u32 now = Read32(n.at);
    if (now != n.own && now != n.wide)
      return;  // the game isn't loaded yet, or something else has changed them
    differs |= now != (wide ? n.wide : n.own);
  }
  s_world_wide = wide;
  if (!differs)
    return;
  for (const WorldViewNumber& n : WORLD_VIEW_NUMBERS)
    Write32(n.at, wide ? n.wide : n.own);
  LogLater("[map] draw distance: %s\n", wide ? "far (2250)" : "the game's (1200)");
}

bool InBattle()
{
  return Read32(GAME_MODE) == 7 || InShipBattle();
}

Place WhereNow()
{
  if (InBattle())
    return Place::Battle;
  return Read32(GAME_MODE) == 6 ? Place::Field : Place::Other;
}

int FieldSpeed()
{
  return std::clamp(Get(FIELD_SPEED), 100, FIELD_SPEEDS.back());
}

std::string QuartersText(int quarters)
{
  return quarters <= 4 ? "normal" : Decimal(quarters / 4.0) + "x";
}

int EffectiveQuarters(Place place, int quarters)
{
  // The field steps down per map (the world map is the dearest), and so tries again on the next
  const u32 map = place == Place::Field ? Read32(MAP_ID) : 0;
  if (place != s_cap_place || map != s_cap_map)
  {
    s_cap_place = place;
    s_cap_map = map;
    s_speed_cap = 16;
    s_slow_since = {};
    s_retry_wait = RETRY_FIRST;
    s_full_since = {};
    s_retrying = false;
    s_field_emulation = 1.0;
    s_cap_since = Clock::now();
  }
  if (place == Place::Other)
    return quarters;
  const int effective = std::min(quarters, s_speed_cap);
  const Clock::time_point now = Clock::now();
  double emulation = EmulationSpeed();
  if (place == Place::Field)
  {
    if (now - s_cap_since < FIELD_GRACE)
      return effective;
    s_field_emulation += (emulation - s_field_emulation) * 0.03;  // per poll, 60 a second
    emulation = s_field_emulation;
  }
  if (place == Place::Field && effective < quarters)
  {
    if (emulation < 0.98)
    {
      s_full_since = {};
    }
    else if (s_full_since == Clock::time_point{})
    {
      s_full_since = now;
    }
    else if (now - s_full_since > s_retry_wait)
    {
      s_speed_cap = effective + 1;
      s_retrying = true;
      s_full_since = {};
      s_slow_since = {};
      return std::min(quarters, s_speed_cap);
    }
  }
  if (effective < (place == Place::Field ? 5 : 12))
    return effective;
  // The field plays on for a long time, so it holds a little closer to full speed
  if (emulation >= (place == Place::Field ? 0.98 : 0.95))
  {
    s_slow_since = {};
  }
  else if (s_slow_since == Clock::time_point{})
  {
    s_slow_since = now;
  }
  else if (now - s_slow_since > std::chrono::milliseconds(1500))
  {
    s_speed_cap = place == Place::Battle ?
                      effective - 4 :
                      std::clamp(static_cast<int>(effective * emulation), 4, effective - 1);
    s_slow_since = {};
    s_full_since = {};
    if (s_retrying)
    {
      // A try that didn't hold: quietly back, and wait longer before the next
      s_retry_wait = std::min(s_retry_wait * 2, RETRY_MOST);
      s_retrying = false;
    }
    else
    {
      MenuMessage(std::string(place == Place::Battle ? "Battle" : "Field") + " speed: " +
                      QuartersText(s_speed_cap) + " (the most this device keeps up with)",
                  2500);
    }
  }
  return std::min(quarters, s_speed_cap);
}

// A battle at speed gives way as the game falls behind the clock, before the sound (40 ms of it on a Steam Deck) runs
// out: the further behind, the slower, down to normal speed. It settles where the device just keeps up, and one that
// keeps up never gets here. The step down above only judges 1.5 s of it; a battle's start, its rounds' first moments
// and its end are each too much for less than that. SKIES_BATTLE_GIVE=0: not.
constexpr double GIVE_FROM_MS = 8, GIVE_ALL_MS = 24;
Clock::time_point s_battle_since{};
// On a device that fell behind lately, a battle works up to its speed instead of jumping there: at its start, after
// the commands, and after a spell or special attack (normal speed), whose end also loads
Clock::time_point s_ramp_since{};
bool s_struggles = true;
// How long it has kept up since, counted while it really runs at speed (not over commands or special attacks)
std::chrono::duration<double> s_kept_up{};
Clock::time_point s_give_poll{};
constexpr u32 NORMAL_SPEED = 0x80002BDC;  // 1: a spell or special attack in a battle at speed (qol.c)
// The most a battle goes, in quarters, instead of climbing back to the same speed for every attack: a quarter less each
// second it is behind above 2x, a quarter more for each second it keeps up there. A processor saving power needs that
// long to clock up (a Steam Deck 2.0 to 3.4 GHz in 1-3 s after a special attack), so what it holds at first isn't what
// it holds. Not below 2x, not before the first command (it still loads), nor for a busy moment on the way up, below 3x.
// SKIES_BATTLE_MOST=0: not.
int s_most = 16, s_most_wanted = 0, s_tried = 4;
bool s_commanded = false;
Clock::time_point s_most_at{};
std::chrono::duration<double> s_at_speed{}, s_speeds{};

// SKIES_SOUND_TRACE: a round's average speed, without the commands and the special attacks
void LogSpeed()
{
  static const bool trace = std::getenv("SKIES_SOUND_TRACE") != nullptr;
  if (trace && s_at_speed.count() > 0)
    Log("[sound] the round ran at %.2fx, %.1f s\n", s_speeds / s_at_speed, s_at_speed.count());
  s_at_speed = s_speeds = {};
}

int GiveWay(Place place, int quarters)
{
  static const bool enabled = [] {
    const char* option = std::getenv("SKIES_BATTLE_GIVE");
    return !option || std::string_view(option) != "0";
  }();
  const Clock::time_point now = Clock::now();
  if (place != Place::Battle)
  {
    LogSpeed();
    s_battle_since = now;
    s_most = 16;
    s_tried = 4;
    s_commanded = false;
  }
  if (!enabled || place != Place::Battle)
    return quarters;
  // It starts by loading behind a black screen, about half a second of it
  if (now - s_battle_since < std::chrono::milliseconds(600))
  {
    s_ramp_since = now;
    return std::min(quarters, 4);
  }
  static const bool remember = [] {
    const char* option = std::getenv("SKIES_BATTLE_MOST");
    return !option || std::string_view(option) != "0";
  }();
  const std::chrono::duration<double> step = std::min<Clock::duration>(now - s_give_poll, std::chrono::milliseconds(50));
  s_give_poll = now;
  const bool special = Read32(NORMAL_SPEED) == 1;
  if (special)
  {
    s_ramp_since = now;
    s_tried = 4;
  }
  else if (quarters > 4)
    s_kept_up += step;
  const int wanted = Get(BATTLE_SPEED);
  if (wanted != s_most_wanted)  // the player chose again
  {
    s_most_wanted = wanted;
    s_most = 16;
  }
  if (ThrottleLate() > GIVE_FROM_MS)
  {
    s_kept_up = {};
    s_struggles = true;
    if (remember && s_commanded && s_tried > 8 && s_tried >= std::min(12, s_most) &&
        now - s_most_at > std::chrono::seconds(1))
    {
      s_most = std::max(8, s_tried - 1);
      s_most_at = now;
      static const bool trace = std::getenv("SKIES_SOUND_TRACE") != nullptr;
      if (trace)
        Log("[sound] the battle fell behind, at most %.2fx from here\n", s_most / 4.0);
    }
  }
  else
  {
    if (s_kept_up > std::chrono::seconds(10))
      s_struggles = false;
    if (s_tried < s_most || ThrottleLate() > GIVE_FROM_MS / 2)
      s_most_at = std::max(s_most_at, now - std::chrono::milliseconds(500));  // not at its most, or only just
    else if (s_most < 16 && now - s_most_at > std::chrono::seconds(1))
    {
      ++s_most;
      s_most_at = now;
    }
  }
  if (s_struggles && quarters > 4)
    // (before the first command, its loading and its opening shots: 2x)
    quarters = std::min<int>(quarters, s_commanded ? 4 + (now - s_ramp_since) / std::chrono::milliseconds(75) : 8);
  quarters = s_tried = std::min(quarters, s_most);
  const double behind = std::clamp((ThrottleLate() - GIVE_FROM_MS) / (GIVE_ALL_MS - GIVE_FROM_MS), 0.0, 1.0);
  const int gives = std::min(quarters, 16 - static_cast<int>(behind * 12 + 0.5));
  // The game says a special attack plays only at a speed above 1x: at 1x it took it back, the speed went up again, and
  // 60 fps switched on and off up to 15 times a second
  if (special)
    return std::max(gives, 5);
  s_at_speed += step;
  s_speeds += step * (gives / 4.0);
  return gives;
}

// The player choosing commands in a battle, which plays at normal speed (at speed the command wheel
// turns too fast to pick from): a ground battle's command input task (fn_8007CAB0) in the game's task
// list (lbl_803475A8 -> the root task, linked through +4; the wheel's and the party panels' tasks
// come and go with it), a ship battle's turn not playing (lbl_803472DC, 1.0 while it plays).
const RegionAddress TASK_ROOT{0x803475A8, 0x8034ACC0, 0x80347028};
const RegionAddress COMMAND_INPUT_TASK{0x8007CAB0, 0x8007CE74, 0x8007CA98};
const RegionAddress SHIP_TURN_PLAYING{0x803472DC, 0x8034A9F4, 0x80346D5C};

bool ChoosingCommands()
{
  if (InShipBattle())
    return Read32(SHIP_TURN_PLAYING) == 0;
  if (Read32(GAME_MODE) != 7)
    return false;
  const u32 root = Read32(TASK_ROOT);
  const u32 input = COMMAND_INPUT_TASK;
  u32 task = root;
  for (int i = 0; i < 1024 && task >= 0x80000000u && task < 0x81800000u; ++i)
  {
    if (Read32(task) == input)
      return true;
    task = Read32(task + 4);
    if (task == root)
      break;
  }
  return false;
}

// The player picking from a list in the field whose held direction the game counts in pictures (0x80311A14 in the USA
// game), so at 2x a held stick moves on after half the time and runs twice as fast: a talk's choice box (fn_8010D4F4,
// step 6 = waits for the choice, moves on after 15 pictures) and the world map's menu (fn_800D8214, step 1, after 30).
// Both play at normal speed while they wait, as a battle's commands do. The list is read from its beginning: the world
// map's menu comes before TASK_ROOT in it. SKIES_LIST_SPEED=0: not.
const RegionAddress FIRST_TASK{0x80311A84, 0x80315104, 0x80311504};  // (gTaskState + 0xC; the last one's next is 0)
const RegionAddress CHOICE_BOX_TASK{0x8010D4F4, 0x8010DB58, 0x8010D4D4};
const RegionAddress MAP_MENU_TASK{0x800D8214, 0x800D866C, 0x800D8200};

bool PickingInField()
{
  static const bool enabled = [] {
    const char* option = std::getenv("SKIES_LIST_SPEED");
    return !option || std::string_view(option) != "0";
  }();
  if (!enabled || Read32(GAME_MODE) != 6)
    return false;
  const u32 choice = CHOICE_BOX_TASK, menu = MAP_MENU_TASK;
  u32 task = Read32(FIRST_TASK);
  for (int i = 0; i < 4096 && task >= 0x80000000u && task < 0x817FFFC0u; ++i)
  {
    const u32 run = Read32(task);
    if (run == choice || run == menu)
    {
      const u32 flags = Read32(task + 0x18);  // flags, step
      if (!(flags & 0x40000000) && (flags >> 16 & 0xFF) == (run == choice ? 6u : 1u))
        return true;
    }
    task = Read32(task + 4);
  }
  return false;
}

// SKIES_SPEED_RULE=1: one rule for the field and the battles (speed_rule.h) instead of EffectiveQuarters and GiveWay.
// ALLOWED: the most it plays at now, without the moments it gives way in.
int RuledSpeed(Place place, int wanted, bool choosing, int& allowed)
{
  static SpeedRule rule;
  static Place last_place = Place::Other;
  static u32 last_map = 0;
  static Clock::time_point last_poll{};
  static Clock::duration last_idle{};
  static double slept = 0;
  const Clock::time_point now = Clock::now();
  const Clock::duration idle = ThrottleIdle();
  const std::chrono::duration<double> passed = now - last_poll, idled = idle - last_idle;
  last_poll = now;
  last_idle = idle;
  const bool paused = passed.count() > 0.25;  // a load, or our menu was open
  if (paused || passed.count() <= 0 || idled.count() < 0)
    slept = 0;
  else
    slept += (std::min(idled / passed, 1.0) - slept) * std::min(passed.count() / 0.5, 1.0);
  const u32 map = place == Place::Field ? Read32(MAP_ID) : 0;
  const bool arrived = place != last_place || map != last_map || paused;
  last_place = place;
  last_map = map;
  if (place != Place::Battle)
  {
    LogSpeed();
    s_battle_since = now;
    s_commanded = false;
  }
  allowed = wanted;
  if (place == Place::Other || wanted <= 4)
    return wanted;
  const SpeedRule::Kind kind = place == Place::Battle && InShipBattle() ? SpeedRule::ShipBattle :
                               place == Place::Battle                   ? SpeedRule::Battle :
                               map == camera::WORLD_MAP                 ? SpeedRule::WorldMap :
                                                                          SpeedRule::Field;
  if (choosing)
  {
    allowed = 4;
    return 4;
  }
  SpeedRule::Input in{kind, wanted, ThrottleLate(), slept, passed.count(), arrived, false};
  int most = 16;
  bool special = false;
  if (place == Place::Battle)
  {
    // Its shell is GiveWay's: it starts by loading behind a black screen, about half a second of it; a device that fell
    // behind lately works up to its speed; a special attack plays at the game's normal speed
    special = Read32(NORMAL_SPEED) == 1;
    if (special || now - s_battle_since < std::chrono::milliseconds(600))
      s_ramp_since = now;
    if (in.late > GIVE_FROM_MS)
    {
      s_kept_up = {};
      s_struggles = true;
    }
    else if (!special && now - s_battle_since >= std::chrono::milliseconds(600) &&  // (GiveWay counts from there too)
             (s_kept_up += std::min<std::chrono::duration<double>>(passed, std::chrono::milliseconds(50))) >
                 std::chrono::seconds(10))
      s_struggles = false;
    if (now - s_battle_since < std::chrono::milliseconds(600))
      most = 4;
    else if (s_struggles)
      most = s_commanded ? 4 + static_cast<int>(std::min<long long>((now - s_ramp_since) / std::chrono::milliseconds(75), 12)) : 8;
    in.settle |= !s_commanded;
    in.normal = special || most < rule.Allowed(kind, wanted);
  }
  const int before = rule.Allowed(kind, wanted);
  const int ruled = rule.Step(in);
  allowed = rule.Allowed(kind, wanted);
  static const bool trace = std::getenv("SKIES_SOUND_TRACE") != nullptr;
  if (trace && allowed != before)
    Log("[speed] %s: at most %.2fx from here (was %.2fx), %.0f ms behind, %.0f%% to spare\n",
        place == Place::Battle ? "battle" : map == camera::WORLD_MAP ? "world map" : "field", allowed / 4.0, before / 4.0,
        in.late, slept * 100);
  if (rule.stepped_down)
    MenuMessage(std::string(place == Place::Battle ? "Battle" : "Field") + " speed: " + QuartersText(allowed) +
                    " (the most this device keeps up with)",
                2500);
  const int gives = std::min(ruled, most);
  if (special)
    return std::max(gives, 5);  // (as in GiveWay)
  if (place == Place::Battle && now - s_battle_since >= std::chrono::milliseconds(600))
  {
    const std::chrono::duration<double> step = std::min<Clock::duration>(now - s_give_poll, std::chrono::milliseconds(50));
    s_at_speed += step;
    s_speeds += step * (gives / 4.0);
  }
  s_give_poll = now;
  return gives;
}

void Write()
{
  static const bool one_rule = [] {
    const char* option = std::getenv("SKIES_SPEED_RULE");
    return option && std::string_view(option) == "1";
  }();
  const Place place = WhereNow();
  const int wanted = place == Place::Field ? (FieldSpeed() * 4 + 50) / 100 :
                                             std::clamp(Get(BATTLE_SPEED), 1, 4) * 4;
  const bool picking = place == Place::Field && wanted > 4 && PickingInField();
  const bool choosing = picking || (place == Place::Battle && wanted > 4 && ChoosingCommands());
  int allowed = choosing || one_rule ? 4 : EffectiveQuarters(place, wanted);
  static bool s_picking = false;
  static const bool trace_picking = std::getenv("SKIES_SOUND_TRACE") != nullptr;
  if (trace_picking && picking != s_picking)
    Log("[speed] a list in the field: %s\n", picking ? "normal speed" : "over");
  s_picking = picking;
  if (picking)
    s_slow_since = {};  // (how slow it was before the list says nothing about after it)
  else if (choosing)
  {
    LogSpeed();
    s_ramp_since = Clock::now();
    s_tried = 4;
    s_commanded = true;
  }
  const int quarters = one_rule ? RuledSpeed(place, wanted, choosing, allowed) : choosing ? 4 : GiveWay(place, allowed);
  Write32(INPUT, INPUT_MAGIC);
  // Percentages, held to the menus' range: a hand-edited Dolphin.ini can say anything.
  const auto percent = [](const Key& key, int most) {
    return static_cast<u32>(std::clamp(Get(key), 0, most));
  };
  Write32(INPUT + 4, percent(ENCOUNTERS, ENCOUNTER_RATES.back()));
  Write32(INPUT + 8, percent(EXP, REWARD_RATES.back()));
  Write32(INPUT + 12, percent(GOLD, REWARD_RATES.back()));
  Write32(INPUT + 16, percent(MAGIC_EXP, REWARD_RATES.back()));
  // The field's in quarters, the battle's in whole steps unless it gives way (GiveWay)
  Write32(INPUT + 20, place == Place::Field || quarters % 4 != 0 ? SPEED_FIELD | static_cast<u32>(quarters) :
                                              static_cast<u32>(quarters / 4));
  Write32(INPUT + 24, Get(INVINCIBLE) ? 1 : 0);
  Write32(INPUT + 28, Get(HOLD_B) != 0 ? 1 : 0);

  // A world map or ship battle frame takes about a retrace of the emulated CPU's time, so skipping
  // the waits takes it to 2x and no further: faster needs the CPU clocked up (the Dolphin build's
  // overclock, with the same factors).
  const bool fast = place != Place::Other && quarters > 4;
  const float speed = quarters / 4.0f;
  g_overclock = !fast                  ? 1.0f :
                place == Place::Field ? (quarters <= 5 ? 1.0f : std::max(1.25f, speed - 1.0f)) :
                                        std::max(1.0f, speed / 2.0f);
  // A world map frame needs nearly all of its one retrace: one that runs over stays for three fields and the next for
  // one, which the 60 fps mode shows as judder. A fifth more clock there ends it (still 30 frames a second, the same
  // pictures). SKIES_MAP_CLOCK=1: without.
  static const float map_clock = [] {
    const char* env = std::getenv("SKIES_MAP_CLOCK");
    return env ? std::clamp(static_cast<float>(std::atof(env)), 1.0f, 2.0f) : 1.2f;
  }();
  // With the draw distance on Far a frame there takes about a tenth longer: the same clock at 30 fps too.
  g_overclock_yields = !fast && place == Place::Field && (InterpMode() >= 1 || s_world_wide) &&
                       Read32(MAP_ID) == camera::WORLD_MAP;
  if (g_overclock_yields)
    g_overclock = map_clock;
  // 60 fps is held off while the game runs fast, as in the Dolphin build: its frames come quicker
  // than in-between ones could add to. A spell or special attack in a battle at speed plays at normal
  // speed (the game patch's qol_normal_speed, ws28), so interpolation comes back for it.
  // Nor for the moments a battle gives way in, which have no time for more pictures.
  // On the way up to 2x (GiveWay's climb, a battle's black start) the game's pictures still come slower than the
  // screen's: 60 fps stays until it is there, unless the battle gives way because it is behind.
  // Once held, held: one late moment must not switch it on and off.
  // Whether there is time for it is asked at normal speed only: the climb itself takes the time that is asked for. One that
  // fell behind with 60 fps was the last in this fight.
  static bool s_climb_spare = false, s_climb_failed = false, s_climbing = false;
  if (place != Place::Battle)
    s_climb_failed = false;
  else if (s_climbs && ThrottleLate() > GIVE_FROM_MS)
    s_climb_failed = true;
  if (quarters <= 4 || Read32(NORMAL_SPEED) == 1)
    s_climb_spare = InterpClimbSpare();
  const bool climbing = place == Place::Battle && allowed >= 8 && quarters > 4 && quarters < 8 && InterpMode() == 1;
  const bool climbs = !s_interp_held && InterpMode() == 1 && s_climb_spare && !s_climb_failed && place == Place::Battle &&
                      allowed >= 8 && quarters < 8 && ThrottleLate() <= GIVE_FROM_MS;
  static const bool trace = std::getenv("SKIES_SOUND_TRACE") != nullptr;
  if (trace && climbing && !s_climbing && Clock::now() - s_ramp_since < std::chrono::seconds(1))  // not a battle that gives way for a moment
    Log("[interp] climb %s 60 fps%s\n", climbs ? "with" : "without", s_climb_failed ? " (one fell behind)" : "");
  s_climbing = climbing;
  s_climbs = climbs && climbing;
  s_interp_held = place != Place::Other && allowed > 4 && !climbs &&
                  !(place == Place::Battle && Read32(NORMAL_SPEED) == 1);
  s_battle_held = s_interp_held && place == Place::Battle;
}

// Z tapped in battle: next battle speed; Z+X in the field: next field speed.
void CycleSpeed(Place place)
{
  if (place == Place::Battle)
  {
    const int speed = Get(BATTLE_SPEED) >= 4 ? 1 : Get(BATTLE_SPEED) + 1;
    Set(BATTLE_SPEED, speed);
    SettingsSave();
    MenuMessage(speed <= 1 ? "Battle speed: normal" : "Battle speed: " + std::to_string(speed) + "x",
                1500);
  }
  else if (place == Place::Field)
  {
    const auto next = std::upper_bound(FIELD_SPEEDS.begin(), FIELD_SPEEDS.end(), FieldSpeed());
    const int speed = next == FIELD_SPEEDS.end() ? FIELD_SPEEDS.front() : *next;
    Set(FIELD_SPEED, speed);
    SettingsSave();
    MenuMessage(speed <= 100 ? "Field speed: normal" : "Field speed: " + Decimal(speed / 100.0) + "x",
                1500);
  }
}

// The Invincible hotkey (L3 / R3, the stick clicks of a controller, which aren't GameCube buttons)
void ToggleInvincible()
{
  const int on = Get(INVINCIBLE) ? 0 : 1;
  Set(INVINCIBLE, on);
  SettingsSave();
  MenuMessage(on ? "Invincible: on (HP, MP and Spirit full in battle)" : "Invincible: off", 2000);
}
}  // namespace qol

PadStatus FilterClosed(const PadStatus& raw)
{
  PadStatus out = raw;
  const bool z = raw.buttons & PAD_TRIGGER_Z;
  const bool start = raw.buttons & PAD_BUTTON_START;
  const bool x = raw.buttons & PAD_BUTTON_X;
  const Clock::time_point now = Clock::now();
  // The camera moves in guest time (the same at full speed, and runs with the same input repeat)
  const u64 guest = Now();
  const float dt = camera::s_last_poll == 0 ?
                       0.0f :
                       std::clamp(static_cast<float>(guest - camera::s_last_poll) / CPU_HZ, 0.0f, 0.1f);
  camera::s_last_poll = guest;

  qol::WriteDrops();
  qol::WriteShipDrops();
  qol::WriteWorldView();
  const bool qol_present = qol::Present();
  if (qol_present)
  {
    qol::Write();
    qol::WriteNoSuddenDeath();
  }
  else
    g_overclock = 1.0f;
  const camera::Context context = camera::ReadContext();
  const bool camera_on = context.movable && Get(CAMERA_CONTROL) != 0;
  if (!camera_on)
    camera::s_mouse_yaw = {};  // a fight, a scene, the title: what is left of a turn doesn't wait for the next place

  if (z && !s_z_held_back && !s_z_passed)
  {
    s_z_held_back = true;
    s_z_camera_used = false;
    s_z_down = now;
  }
  // Z+Start opens the menu however long Z was held first: also once Z has been passed on to the
  // game (where it was held back only briefly).
  if (z && start && (s_z_held_back || s_z_passed))
  {
    s_z_held_back = false;
    Open();
    return Released(raw);
  }
  // Z+X in the field: the field speed (a Z tap there is the game's: the minimap on foot, the world
  // map's menu). Neither reaches the game until both are let go.
  const qol::Place place = qol_present && Get(SPEED_SHORTCUTS) ? qol::WhereNow() : qol::Place::Other;
  if (s_speed_chord && !z && !x)
    s_speed_chord = false;
  if (!s_speed_chord && z && x && (s_z_held_back || s_z_passed) && place == qol::Place::Field)
  {
    s_speed_chord = true;
    s_z_held_back = false;
    s_z_passed = false;
    qol::CycleSpeed(place);
  }
  if (s_speed_chord)
  {
    out.buttons &= ~(PAD_TRIGGER_Z | PAD_BUTTON_X);
    return out;
  }
  int mouse_stick = STICK_CENTER;
  // SKIES_MOUSE_SCRIPT=+T:DX,DY[,WHEEL];... (tests): that motion at T guest seconds after the start, as if
  // the mouse were taken (no window or pointer needed)
  static const std::vector<std::array<double, 4>> s_mouse_script = [] {
    std::vector<std::array<double, 4>> list;
    const char* spec = std::getenv("SKIES_MOUSE_SCRIPT");
    for (std::string rest = spec ? spec : ""; !rest.empty();)
    {
      const size_t semi = rest.find(';');
      const std::string one = rest.substr(0, semi);
      rest = semi == std::string::npos ? "" : rest.substr(semi + 1);
      std::array<double, 4> e{0, 0, 0, 0};
      if (std::sscanf(one.c_str(), "+%lf:%lf,%lf,%lf", &e[0], &e[1], &e[2], &e[3]) >= 3)
        list.push_back(e);
    }
    return list;
  }();
  static size_t s_mouse_next = 0;
  const bool scripted = !s_mouse_script.empty();
  while (scripted && s_mouse_next < s_mouse_script.size() &&
         static_cast<double>(Now()) / CPU_HZ >= g_run_start_seconds + s_mouse_script[s_mouse_next][0])
  {
    const auto& e = s_mouse_script[s_mouse_next++];
    mouse::s_dx.fetch_add(static_cast<float>(e[1]));
    mouse::s_dy.fetch_add(static_cast<float>(e[2]));
    mouse::s_wheel.fetch_add(static_cast<float>(e[3]));
  }
  if (mouse::s_captured || scripted)
  {
    const float dx = mouse::s_dx.exchange(0.0f), dy = mouse::s_dy.exchange(0.0f);
    const float wheel = mouse::s_wheel.exchange(0.0f);
    if (camera_on)
      mouse_stick = camera::ApplyMouse(context, dx, dy, wheel);
  }
  if (camera_on)
  {
    if (camera::Update(context, raw, s_z_held_back && z, dt))
      s_z_camera_used = true;
    camera::Write(context, true);
    if (mouse_stick != STICK_CENTER && !context.world_map)
      out.sub_x = static_cast<u8>(mouse_stick);
    if (s_z_held_back && z)
    {
      // The camera has the C-stick's tilt (and on the world map its turn) and the triggers.
      out.sub_y = STICK_CENTER;
      if (context.world_map)
        out.sub_x = STICK_CENTER;
      out.trig_l = 0;
      out.trig_r = 0;
      out.buttons &= ~(PAD_TRIGGER_Z | PAD_TRIGGER_L | PAD_TRIGGER_R);
      return out;
    }
  }
  else if (context.movable)
  {
    camera::Write(context, false);
  }
  if (s_z_held_back)
  {
    if (!z)
    {
      // Released before Start came (and without moving the camera): in battle that's the battle
      // speed (the game doesn't use Z there), elsewhere the game gets its tap late.
      s_z_held_back = false;
      if (place == qol::Place::Battle)
        qol::CycleSpeed(place);
      else if (!s_z_camera_used)
        s_z_replay_polls = 4;
    }
    else if (now - s_z_down < Z_HOLD_BACK || place == qol::Place::Battle)
    {
      // In battle the game has no use for Z: held back until it's released (a tap: the battle
      // speed) or Start comes (the menu).
      out.buttons &= ~PAD_TRIGGER_Z;
      return out;
    }
    else
    {
      s_z_held_back = false;
      s_z_passed = true;
    }
  }
  if (!z)
    s_z_passed = false;
  if (s_z_replay_polls > 0)
  {
    --s_z_replay_polls;
    out.buttons |= PAD_TRIGGER_Z;
  }
  return out;
}

// The mapping page's rows: the inputs, then the two resets
int MappingRows()
{
  return InputMappingRows() + 2;
}

void ReadMapping()
{
  const int count = InputMappingRows();
  s_map_labels.resize(count);
  for (int i = 0; i < count; ++i)
    s_map_labels[i] = {InputBindingLabel(i, InputSlot::Controller), InputBindingLabel(i, InputSlot::Keyboard)};
  ReadHintKeys();
}

void OpenMapping()
{
  s_mapping = true;
  s_map_row = 0;
  s_map_column = InputKeyboardInUse() ? 1 : 0;
  s_capturing = false;
  ReadMapping();
}

PadStatus FilterMapping(const PadStatus& raw)
{
  const InputSlot slot = s_map_column ? InputSlot::Keyboard : InputSlot::Controller;
  if (s_capturing)
  {
    // The press goes to the binding, not the menu, and counts once it's been released
    if (!InputPollCapture())
    {
      s_capturing = false;
      s_previous = 0xFFFF;
      ReadMapping();
    }
    return Released(raw);
  }
  const u16 pressed = Pressed(MenuButtons(raw), false);
  const int count = InputMappingRows();
  const int rows = MappingRows();
  if (pressed & PAD_BUTTON_UP)
    s_map_row = (s_map_row + rows - 1) % rows;
  else if (pressed & PAD_BUTTON_DOWN)
    s_map_row = (s_map_row + 1) % rows;
  else if (pressed & (PAD_BUTTON_LEFT | PAD_BUTTON_RIGHT))
    s_map_column = s_map_column ? 0 : 1;
  else if (pressed & PAD_BUTTON_A)
  {
    if (s_map_row < count)
    {
      s_capturing = InputStartCapture(s_map_row, slot);
    }
    else
    {
      const bool controller = s_map_row == count;
      if (InputResetDefaults(controller ? InputSlot::Controller : InputSlot::Keyboard))
      {
        ReadMapping();
        MenuMessage(controller ? "Controller buttons reset" : "Keyboard keys reset", 2000);
      }
    }
  }
  else if ((pressed & PAD_BUTTON_X) && s_map_row < count && InputClearable(s_map_row, slot))
  {
    InputClear(s_map_row, slot);
    ReadMapping();
  }
  else if (pressed & (PAD_BUTTON_B | PAD_BUTTON_START))
  {
    s_mapping = false;
  }
  return Released(raw);
}

// A controller with a colour light, plugged in while the menu is open: its rows come at once. The chosen setting stays
// chosen (those below the light's rows move down). Pulled out again, the rows stay until the menu closes and say "No RGB LED"
void LightRowsFollow()
{
  static Clock::time_point s_asked{};
  const Clock::time_point now = Clock::now();
  if (now - s_asked < std::chrono::milliseconds(500))
    return;
  s_asked = now;
  const bool has = VideoPadHasLED();
  s_current.pad_has_led = s_staged.pad_has_led = has;
  if (!has || s_light_rows)
    return;
  const std::span<const Option> before = TabRows(s_tab);
  const bool on_row = s_selected != TAB_BAR && s_selected < static_cast<int>(before.size());
  const Option chosen = on_row ? before[s_selected] : Option::ControllerLight;
  {
    // A tap aimed at the rows as they were drawn goes first; from now on none lands until they are drawn anew
    std::lock_guard lk(s_hits_lock);
    if (s_tap.load() != 0)
      return;
    s_hits = {HitArea{0.0f, 0.0f, 1.0f, 1.0f, HitKind::None, 0}};
  }
  s_light_rows = true;
  const std::span<const Option> after = TabRows(s_tab);
  if (const auto it = std::find(after.begin(), after.end(), chosen); on_row && it != after.end())
    s_selected = static_cast<int>(it - after.begin());
  Log("[menu] a controller with a colour light came: its rows are shown\n");
}

PadStatus FilterOpen(const PadStatus& raw)
{
  s_keyboard_hints = InputKeyboardInUse();
  if (s_mapping)
  {
    s_tap.store(0);  // the mapping page takes the controller only
    return FilterMapping(raw);
  }
  LightRowsFollow();
  // A tap or click: select what it hit, then act on it as the matching button
  u16 tapped = 0;
  if (const int tap = s_tap.exchange(0); tap != 0)
  {
    const HitKind kind = static_cast<HitKind>(tap >> 8);
    const int index = (tap & 0xFF) - 1;
    if (kind == HitKind::Outside)
      tapped = PAD_BUTTON_B;
    else if (kind == HitKind::Tab && index >= 0 && index < static_cast<int>(TABS.size()))
    {
      if (s_tab != index)
      {
        s_tab = index;
        s_load_confirm = s_restart_confirm = s_quit_confirm = false;
      }
      s_selected = TAB_BAR;
    }
    else if (index >= 0 && index < static_cast<int>(TabRows(s_tab).size()))
    {
      if (s_selected != index)
      {
        s_selected = index;
        s_load_confirm = s_restart_confirm = s_quit_confirm = false;
      }
      tapped = kind == HitKind::ValueLeft ? PAD_BUTTON_LEFT :
               kind == HitKind::ValueRight ? PAD_BUTTON_RIGHT :
               kind == HitKind::ValueMid  ? PAD_BUTTON_A :
                                            0;
    }
  }
  const std::span<const Option> rows = TabRows(s_tab);
  const bool on_tabs = s_selected == TAB_BAR;
  const u16 pressed = static_cast<u16>(Pressed(MenuButtons(raw), !on_tabs && rows[s_selected] == Option::Volume) |
                                       tapped);
  const int tab_count = static_cast<int>(TABS.size());
  const auto switch_tab = [&](int direction) {
    s_tab = (s_tab + direction + tab_count) % tab_count;
    s_load_confirm = false;
    s_restart_confirm = false;
    s_quit_confirm = false;
  };
  if (pressed & (PAD_TRIGGER_L | PAD_TRIGGER_R))
  {
    switch_tab((pressed & PAD_TRIGGER_R) ? 1 : -1);
    if (!on_tabs)
      s_selected = 0;
    return Released(raw);
  }
  const int count = static_cast<int>(rows.size());
  if (on_tabs)
  {
    // The tab bar: Left / Right switch tabs, Down or A go into the tab's settings
    if (pressed & PAD_BUTTON_LEFT)
      switch_tab(-1);
    if (pressed & PAD_BUTTON_RIGHT)
      switch_tab(1);
    if (pressed & (PAD_BUTTON_DOWN | PAD_BUTTON_A))
      s_selected = 0;
    else if (pressed & PAD_BUTTON_UP)
      s_selected = static_cast<int>(TabRows(s_tab).size()) - 1;
    else if (pressed & (PAD_BUTTON_B | PAD_BUTTON_START))
      Close();
    return Released(raw);
  }
  if (pressed & (PAD_BUTTON_UP | PAD_BUTTON_DOWN))
  {
    s_load_confirm = false;
    s_restart_confirm = false;
    s_quit_confirm = false;
  }
  // Up from the first setting and Down from the last reach the tab bar
  if (pressed & PAD_BUTTON_UP)
    s_selected = s_selected == 0 ? TAB_BAR : s_selected - 1;
  else if (pressed & PAD_BUTTON_DOWN)
    s_selected = s_selected == count - 1 ? TAB_BAR : s_selected + 1;
  if (s_selected == TAB_BAR)
    return Released(raw);
  const Option option = rows[s_selected];
  if (pressed & PAD_BUTTON_LEFT)
    Change(option, -1, false);
  if (pressed & PAD_BUTTON_RIGHT)
    Change(option, 1, false);
  const bool saves = !StateDirectory().empty();
  if ((pressed & PAD_BUTTON_A) && option == Option::SaveState)
  {
    if (saves)
    {
      StateRequestSave(SlotPath(s_save_slot), "Saved to slot " + std::to_string(s_save_slot));
      Close();
    }
  }
  else if ((pressed & PAD_BUTTON_A) && option == Option::LoadState)
  {
    // Loading throws away the play since that state, so it takes a second A.
    if (saves && s_slot_time[s_load_slot] != 0)
    {
      if (s_load_confirm)
      {
        StateRequestLoad(s_load_slot == 0 ? s_newest_auto : SlotPath(s_load_slot),
                         s_load_slot == 0 ? std::string("Loaded the auto-save") :
                                            "Loaded slot " + std::to_string(s_load_slot));
        Close();
      }
      s_load_confirm = !s_load_confirm;
    }
  }
  else if ((pressed & PAD_BUTTON_A) && option == Option::Quit)
  {
    // Back to the launcher (Android) or the desktop: the card is flushed on the way out
    if (s_quit_confirm)
    {
      Close();
      Log("[menu] quit\n");
      RequestQuit();
    }
    s_quit_confirm = !s_quit_confirm;
  }
  else if ((pressed & PAD_BUTTON_A) && option == Option::Mapping)
    OpenMapping();
  else if ((pressed & PAD_BUTTON_A) && option == Option::Language && s_staged.language != s_current.language &&
           CanRestart())
  {
    // Restarting throws away the play since the last save, so it takes a second A too.
    if (s_restart_confirm)
    {
      Close();
      s_restart_requested = true;
      Log("[menu] restart for the language\n");
    }
    s_restart_confirm = !s_restart_confirm;
  }
  else if (pressed & PAD_BUTTON_A)
    Change(option, 1, true);
  else if (pressed & (PAD_BUTTON_B | PAD_BUTTON_START))
    Close();
  return Released(raw);
}

// Auto-save: every [Skies] AutoSave minutes a save state goes to a new auto-save file (the oldest
// go, so that AUTO_KEEP remain), but only at a quiet moment: on the field or world map (game mode
// 6, outside a ship battle, which runs in mode 6 too) and with the memory card left alone for a
// while (a state holds no card transfer half done). Waits for such a moment once it's due.
namespace autosave
{
const RegionAddress GAME_MODE{0x803475CC, 0x8034ACEC, 0x80347048};  // 6 = field / world map
const RegionAddress MAP{0x80311AC4, 0x80315154, 0x80311544};
const RegionAddress TITLE{0x80311AE0, 0x80315170, 0x80311560};  // autoload's TITLE_STATE
const RegionAddress FIELD_STATE{0x80311AEC, 0x8031517C, 0x8031156C};  // 8: a scene runs; others: between two scenes
const RegionAddress DRIVE_FATAL{0x80347A18, 0x8034B0F0, 0x80347490};    // the drive has given up: "turn the power off"
const RegionAddress DRIVE_COMMAND{0x80347A00, 0x8034B0D8, 0x80347478};  // the command block the drive works on, or 0
constexpr double CARD_QUIET_SECONDS = 10.0;
// One that came due in a fight or on the way to another scene fell on the very first picture after it, where the game has
// the most to do. It waits until play has gone on for this long
constexpr std::chrono::seconds PLAY_QUIET{5};

// The disc error screen is up, whichever of its messages, or the drive looks at the disc again after one. The game asks
// DVDGetDriveStatus, which is this: a read that failed leaves the drive waiting in state 11, with the fatal flag at 0
bool DriveError()
{
  if (Read32(DRIVE_FATAL) != 0)
    return true;
  const u32 block = Read32(DRIVE_COMMAND);
  if (block < 0x80000000 || block >= 0x81800000)
    return false;
  const u32 state = Read32(block + 0xC);
  return state == 0xFFFFFFFF ||        // an error has occurred
         (state >= 3 && state <= 6) ||  // the lid was closed, no disc, the lid is open, another disc
         state == 11;                   // the disc could not be read
}

// Moments that run in the field's mode but aren't play: the title's films (7, 8; New Game leaves 15
// there, Continue 0x12), the game over scene, the disc error screen and the way from one scene to the
// next. (The game over scene asks for a scene that doesn't exist, me002z, to get to the title: for its
// last frames the map is 2, not 90.)
bool NotPlay()
{
  const u32 title = Read32(TITLE);
  return title == 7 || title == 8 || Read32(MAP) == 90 || Read32(FIELD_STATE) != 8 || DriveError();
}

Clock::time_point s_due{};
int s_minutes = 0;

std::chrono::seconds Interval(int minutes)
{
  // SKIES_AUTO_SAVE_SECONDS=N: every N seconds instead (tests). Read on first use, not at static init:
  // Android applies env.txt in main().
  static const int s_test_seconds = [] {
    const char* v = std::getenv("SKIES_AUTO_SAVE_SECONDS");
    return v ? std::atoi(v) : 0;
  }();
  return std::chrono::seconds(s_test_seconds > 0 ? s_test_seconds : minutes * 60);
}

void Poll()
{
  const int minutes = StateDirectory().empty() ? 0 : Get(AUTO_SAVE);
  const Clock::time_point now = Clock::now();
  if (minutes <= 0)
  {
    s_due = {};
    s_minutes = 0;
    return;
  }
  if (s_due == Clock::time_point{} || minutes != s_minutes)
  {
    s_minutes = minutes;
    s_due = now + Interval(minutes);
    return;
  }
  static Clock::time_point s_not_play = now;
  if (Read32(GAME_MODE) != 6 || InShipBattle() || NotPlay())
    s_not_play = now;
  if (now < s_due || s_mode != Mode::Closed || g_state_request || now - s_not_play < PLAY_QUIET ||
      CardSecondsSinceLastAccess() < CARD_QUIET_SECONDS)
    return;
  s_due = now + Interval(minutes);
  char stamp[32];
  const std::time_t t = std::time(nullptr);
  const std::tm* local = std::localtime(&t);
  if (!local || !std::strftime(stamp, sizeof(stamp), "%Y%m%d-%H%M%S", local))
    std::snprintf(stamp, sizeof(stamp), "%lld", static_cast<long long>(t));
  const std::string path =
      (std::filesystem::path(StateDirectory()) / (std::string(AUTO_PREFIX) + stamp + ".sav")).string();
  Log("[menu] auto-save to %s\n", path.c_str());
  StateRequestSave(path, "");
}
}  // namespace autosave

// Continue from a card save (the Dolphin build's SkiesMenu.cpp autoload): the game patch's
// autoload.c loads file N at boot when the request block holds 'LOAD'; the host writes it once the
// DOL is in RAM and follows its status.
namespace autoload
{
constexpr Key AUTO_LOAD_CARD{SettingFile::Main, "Skies", "AutoLoadCard", 0};
constexpr u32 REQUEST = 0x80002EF0;        // autoload.c's load_request: magic, file, status, error
constexpr u32 REQUEST_MAGIC = 0x4C4F4144;  // 'LOAD'
const RegionAddress HOOK_SITE{0x801DC350, 0x801DDFDC, 0x801DC170};  // the title's call, redirected to dl_title
const RegionAddress HOOK_ORIGINAL{0x4804C6D1, 0x4804DC89, 0x4804C625};  // bl fn_80228A20
const RegionAddress GAME_MODE{0x803475CC, 0x8034ACEC, 0x80347048};
const RegionAddress TITLE_STATE{0x80311AE0, 0x80315170, 0x80311560};  // lbl_80311AD4[3]
enum : u32
{
  PENDING = 0,
  RUNNING = 1,
  DONE = 2,
  FAILED = 3,
};

int s_requested = 0;    // MenuContinue's file (0 = the key's)
bool s_checked = false;  // the request was considered (one shot per boot)
int s_file = 0;         // 1..99: the file asked for (0 = nothing running)
Clock::time_point s_deadline;

void Stop(const char* message)
{
  s_file = 0;
  if (message)
    MenuMessage(message, 6000);
  else
    Log("[menu] auto-load: done at %.2f s guest\n", static_cast<double>(Now()) / CPU_HZ);
}

void Start()
{
  // Not before the DOL is in memory (its data section would overwrite the request)
  const u32 site = Read32(HOOK_SITE);
  if (site >> 26 != 18)  // not a bl yet
    return;
  s_checked = true;
  int file = s_requested != 0 ? s_requested : Get(AUTO_LOAD_CARD);
  if (Get(AUTO_LOAD_CARD) != 0)
  {
    Set(AUTO_LOAD_CARD, 0);
    SettingsSave();
  }
  if (file == CONTINUE_NEWEST)
  {
    file = CardNewestSaveFile();
    if (file == 0)
    {
      MenuMessage("No memory card save to continue from", 6000);
      return;
    }
  }
  if (file < 1 || file > 99)
    return;
  if (site == HOOK_ORIGINAL)
  {
    Stop("This game patch can't load a save directly: load it on the title screen");
    return;
  }
  // The game reads the magic, then the file: the magic goes in last
  Write32(REQUEST + 8, 0);
  Write32(REQUEST + 12, 0);
  Write32(REQUEST + 4, static_cast<u32>(file));
  Write32(REQUEST, REQUEST_MAGIC);
  s_file = file;
  s_deadline = Clock::now() + std::chrono::seconds(30);
  MenuMessage("Loading your memory card save (file " + std::to_string(file) + ")...", 3000);
}

void Poll()
{
  if (s_file == 0)
  {
    if (!s_checked)
      Start();
    return;
  }
  const u32 status = Read32(REQUEST + 8);
  if (status == DONE)
  {
    Write32(REQUEST, 0);
    Stop(nullptr);
  }
  else if (status == FAILED)
  {
    const u32 error = Read32(REQUEST + 12);
    Write32(REQUEST, 0);
    Stop(error == 1 ? "Your memory card save wasn't found on card A" :
         error == 2 ? "The memory card couldn't be read" :
                      "That memory card save is damaged");
  }
  else if (status == PENDING &&
           ((Read32(GAME_MODE) == 3 && Read32(TITLE_STATE) > 1) || Read32(GAME_MODE) == 6))
  {
    // The title went on (to the title proper, or the intro's field scenes) before the request
    // arrived
    Write32(REQUEST, 0);
    Stop("Couldn't load your save directly: load it on the title screen");
  }
  else if (Clock::now() > s_deadline)
  {
    Write32(REQUEST, 0);
    Stop("Loading your save took too long");
  }
}
}  // namespace autoload

// A, B or Start skips the SEGA and Overworks logos (the intro after them has its own Start). The game leaves
// each logo when its fade is over and what loads behind it is there (the font, then the files every battle
// needs: autoload.c), so only the fade is cut short: the loading still ends first, on a black screen.
namespace logos
{
constexpr u32 SEGA = 3, OVERWORKS = 4;  // title states
// fn_8022A728's step (0 start, 1 fading in, 2 held, 3 faded out or on the way), then its frames held
const RegionAddress STEP{0x80347820, 0x8034AF48, 0x803472A0};
constexpr u32 STEP_START = 0, STEP_HELD = 2, STEP_OUT = 3, HOLD_FRAMES = 150;
bool s_skip = false;
u16 s_buttons = 0;

bool Showing()
{
  if (Read32(autoload::GAME_MODE) != 3)
    return false;
  const u32 state = Read32(autoload::TITLE_STATE);
  return state == SEGA || state == OVERWORKS;
}

// Each controller read while the menu is closed
void Press(u16 buttons)
{
  const u16 pressed = buttons & ~s_buttons;
  s_buttons = buttons;
  if ((pressed & (PAD_BUTTON_A | PAD_BUTTON_B | PAD_BUTTON_START)) != 0 && !s_skip && Showing())
  {
    s_skip = true;
    Log("[menu] logos skipped at %.2f s guest\n", static_cast<double>(Now()) / CPU_HZ);
  }
}

// Each frame
void Poll()
{
  if (!s_skip)
    return;
  if (!Showing())
  {
    s_skip = false;
    return;
  }
  const u32 step = Read32(STEP);
  if (step == STEP_HELD)
    Write32(STEP + 4, HOLD_FRAMES);
  else if (step == STEP_START && Read32(autoload::TITLE_STATE) == OVERWORKS)
    Write32(STEP, STEP_OUT);  // still black from the first logo's fade: the second doesn't start
}
}  // namespace logos

// Controller 1's sticks with the dead zone: inside it centred, outside it scaled to the full range.
void ApplyDeadZone(u8& x, u8& y, int percent)
{
  if (percent <= 0)
    return;
  const float fx = (static_cast<int>(x) - STICK_CENTER) / 127.0f;
  const float fy = (static_cast<int>(y) - STICK_CENTER) / 127.0f;
  const float r = std::sqrt(fx * fx + fy * fy);
  const float dz = percent / 100.0f;
  if (r <= dz)
  {
    x = y = STICK_CENTER;
    return;
  }
  const float k = std::min(1.0f, (r - dz) / (1.0f - dz)) / r;
  x = static_cast<u8>(std::clamp(std::lround(STICK_CENTER + fx * k * 127.0f), 0l, 255l));
  y = static_cast<u8>(std::clamp(std::lround(STICK_CENTER + fy * k * 127.0f), 0l, 255l));
}

// ---- the hotkeys, from SDL -------------------------------------------------------------------------
struct Hotkeys
{
  bool menu = false;        // Esc / Android Back, or a controller's Back / Select
  bool stick_click = false;  // L3 or R3
};


#ifdef SKIES_STANDALONE_AURORA
// Esc / Back latched as they go down (the video thread pumps SDL's events): polling the keyboard state missed a
// tap shorter than a pad read (a quick Back, adb's input keyevent), and polling it as well would count a press twice.
bool SDLCALL MenuKeyWatch(void*, SDL_Event* event)
{
  // The Menu hotkey's key (Escape unless rebound) and Android's Back key
  if (event->type == SDL_EVENT_KEY_DOWN && !event->key.repeat &&
      (static_cast<int>(event->key.scancode) == InputHotkeyKey(0) || event->key.scancode == SDL_SCANCODE_AC_BACK))
  {
    s_back_request.store(true);
    mouse::Release(SDL_GetWindowFromEvent(event));  // the menu opens: the mouse is the player's again
  }
#if !defined(__ANDROID__)
  if (mouse::Event(event))
    return true;
  // Full screen: only noted here, as the window can't change inside its own event
  if (event->type == SDL_EVENT_KEY_DOWN && !event->key.repeat)
  {
    if (event->key.scancode == SDL_SCANCODE_RETURN && (event->key.mod & SDL_KMOD_ALT))
      s_alt_enter_request.store(true);
    else if (event->key.scancode == SDL_SCANCODE_F11)
      s_f11_request.store(true);
  }
#endif
  if (event->type == SDL_EVENT_WINDOW_FOCUS_LOST)
    s_window_focused.store(false, std::memory_order_relaxed);
  else if (event->type == SDL_EVENT_WINDOW_FOCUS_GAINED)
    s_window_focused.store(true, std::memory_order_relaxed);
  if (event->type == SDL_EVENT_KEY_DOWN && !event->key.repeat && event->key.scancode == SDL_SCANCODE_F1)
    s_f1_request.store(true);
  if (event->type == SDL_EVENT_KEY_DOWN && !event->key.repeat && event->key.scancode == SDL_SCANCODE_F2)
    s_f2_request.store(true);
  if (event->type == SDL_EVENT_KEY_DOWN && !event->key.repeat &&
      static_cast<int>(event->key.scancode) == InputHotkeyKey(1))
    s_invincible_request.store(true);
  // A left click on the menu (a desktop touch screen's tap arrives as one too)
  if (event->type == SDL_EVENT_MOUSE_BUTTON_DOWN && event->button.button == SDL_BUTTON_LEFT)
  {
    int w = 0, h = 0;
    if (SDL_Window* window = SDL_GetWindowFromEvent(event); window && SDL_GetWindowSize(window, &w, &h) && w > 0 &&
                                                              h > 0)
      MenuTap(event->button.x / static_cast<float>(w), event->button.y / static_cast<float>(h));
  }
  return true;
}
#endif

Hotkeys ReadHotkeys()
{
  Hotkeys keys;
#ifdef SKIES_STANDALONE_AURORA
  if (!VideoSurfaceSize(nullptr, nullptr))
    return keys;
  // The bindings MenuKeyWatch reads (loaded here, on the game thread)
  InputHotkeysRefresh();
  static bool s_watching = false;
  if (!s_watching)
  {
    s_watching = SDL_AddEventWatch(MenuKeyWatch, nullptr);
    s_window_focused.store(SDL_GetKeyboardFocus() != nullptr, std::memory_order_relaxed);
  }
  // Esc and Android's Back key (SDL's AC_BACK) count through MenuKeyWatch's latch only, once per press; a
  // gesture Back comes through MenuRequestBack
  int count = 0;
  if (SDL_JoystickID* ids = SDL_GetGamepads(&count))
  {
    for (int i = 0; i < count; ++i)
    {
      SDL_Gamepad* pad = SDL_GetGamepadFromID(ids[i]);
      if (!pad)
        continue;
      // As the profile binds them (InputHotkeyHeld: Back and the stick clicks unless rebound)
      keys.menu |= InputHotkeyHeld(pad, 0);
      keys.stick_click |= InputHotkeyHeld(pad, 1);
    }
    SDL_free(ids);
  }
#endif
  return keys;
}

// ---- messages and the overlay ----------------------------------------------------------------------
struct Message
{
  std::string text;
  Clock::time_point until;
};
std::vector<Message> s_messages;

// Frames per second for Show FPS: XFB copies counted over the last second
u64 s_fps_frames = 0;
Clock::time_point s_fps_since{};
double s_fps = 0.0;
}  // namespace

float g_overclock = 1.0f;
bool g_overclock_yields = false;

bool MenuTap(float x, float y)
{
  if (VideoShaderPrepSkip())
    return true;  // the start's shader preparation took it as its skip
  std::lock_guard lk(s_hits_lock);
  if (s_hits.empty())
    return false;  // the menu isn't open
  // The last area holding the point is the most specific (the window comes first)
  const auto in = [&](const HitArea& h) { return x >= h.x0 && x < h.x1 && y >= h.y0 && y < h.y1; };
  const auto found = std::find_if(s_hits.rbegin(), s_hits.rend(), in);
  const HitKind kind = found == s_hits.rend() ? HitKind::Outside : found->kind;
  if (kind != HitKind::None)
    s_tap.store(static_cast<int>(kind) << 8 | ((found == s_hits.rend() ? 0 : found->index) + 1));
  return true;
}

void MenuContinue(int file)
{
  autoload::s_requested = file;
}

void MenuRequestBack()
{
  if (VideoShaderPrepSkip())
    return;  // skips the start's shader preparation rather than opening the menu once the game starts
  Log("[menu] Back pressed (Android)\n");
  s_back_request.store(true);
}

void MenuVideoFrame()
{
  autoload::Poll();
  logos::Poll();
}

bool MenuAutoSaveWritten(const std::string& path, bool written)
{
  if (!std::filesystem::path(path).filename().string().starts_with(AUTO_PREFIX))
    return false;
  if (!written)
    return true;
  auto autos = AutoSaves();
  std::error_code ec;
  while (autos.size() > AUTO_KEEP)
  {
    std::filesystem::remove(autos.front(), ec);
    autos.erase(autos.begin());
  }
  return true;
}

void MenuMessage(const std::string& text, int milliseconds)
{
  Log("[menu] %s\n", text.c_str());
  s_messages.push_back({text, Clock::now() + std::chrono::milliseconds(milliseconds)});
  if (s_messages.size() > 6)
    s_messages.erase(s_messages.begin());
}

int MenuVolume()
{
  if (s_mute_background && !s_window_focused.load(std::memory_order_relaxed))
    return 0;
  return s_volume;
}

bool MenuTakeRestartRequest()
{
  const bool requested = s_restart_requested;
  s_restart_requested = false;
  return requested;
}

bool MenuInterpHeld()
{
  return s_interp_held;
}

bool MenuClimbs()
{
  return s_climbs;
}

bool MenuBattleHeld()
{
  return s_battle_held;
}

bool MenuRumbleAllowed()
{
  return s_rumble && s_mode != Mode::Open;
}

// The picture settings in the game patch's config words
void MenuApplyPicture()
{
  if (Read32(WS_CONFIG_ADDRESS) == WS_CONFIG_MAGIC)
  {
    const int widescreen = PictureChoice();
    const float aspect = widescreen == MATCH_SCREEN ? ScreenAspect() : widescreen ? WIDE_ASPECT : 0.0f;
    const u32 address = WS_CONFIG_ADDRESS + WS_DISPLAY_ASPECT_OFFSET;
    if (Read32(address) != std::bit_cast<u32>(aspect))
    {
      Write32(address, std::bit_cast<u32>(aspect));
      Log("[menu] picture %s (%.3f)\n",
          widescreen == MATCH_SCREEN ? "match screen" : widescreen ? "16:9" : "4:3", aspect);
    }
    int hud = Get(HUD);
    if (hud < 0)
      hud = 2;
    const float hud_aspect = hud == 0 ? -1.0f : hud == 1 ? WIDE_ASPECT : hud == 3 ? 64.0f / 27.0f : 0.0f;
    if (Read32(WS_HUD_ASPECT_ADDRESS) != std::bit_cast<u32>(hud_aspect))
      Write32(WS_HUD_ASPECT_ADDRESS, std::bit_cast<u32>(hud_aspect));
    const int ship_mode = std::clamp(Get(SHIP_HUD), 0, 2);
    const u32 ship_hud = ship_mode == 1 ? 1 : 0;
    if (Read32(WS_SHIP_HUD_ADDRESS) != ship_hud)
      Write32(WS_SHIP_HUD_ADDRESS, ship_hud);
    const u32 bars = std::clamp(Get(CUTSCENE_BARS_KEY), 0, 1) == 1 ? 1 : 0;
    if (Read32(WS_BARS_ADDRESS) != bars)
      Write32(WS_BARS_ADDRESS, bars);
    // Every frame: a state load or a boot brings the patch's defaults back (ws_check)
    for (const ShipAnchor& a : SHIP_CENTRE_ANCHORS)
    {
      const u32 entry = WS_ANCHORS_ADDRESS + a.index * WS_ANCHOR_SIZE;
      const u32 size_side_kind = Read32(entry + 4);
      if (Read32(entry) == 0 || (size_side_kind & 0xFF) != WS_SHIP_KIND)
        continue;  // not the table this code knows
      const bool centre = ship_mode == 2;
      const u32 want_side = static_cast<u8>(centre ? 0 : a.side);
      const u32 want_moves = centre ? 0 : (u32(u16(a.dx)) << 16) | u16(a.dy);
      const u32 want_word = (size_side_kind & 0xFFFF00FF) | (want_side << 8);
      if (size_side_kind != want_word || Read32(entry + 8) != want_moves)
      {
        Write32(entry + 4, want_word);
        Write32(entry + 8, want_moves);
      }
    }
    static int s_logged_ship_mode = -1;
    if (s_logged_ship_mode != ship_mode)
    {
      s_logged_ship_mode = ship_mode;
      Log("[menu] ship battle HUD %s\n",
          ship_mode == 1 ? "centred" : ship_mode == 2 ? "Spirit bar and grid centred" : "spread out");
    }
  }
}

void MenuApplyGame()
{
  static bool s_first = true;
  if (s_first)
  {
    s_first = false;
    s_volume = std::clamp(Get(VOLUME), 0, 100);
    s_mute_background = Get(MUTE_IN_BACKGROUND) != 0;
    s_dead_zone = ReadDeadZone();
    s_rumble = ReadRumble() != 0;
    TouchModeSet(std::clamp(Get(TOUCH_CONTROLS), 0, 2), std::clamp(Get(TOUCH_OPACITY), 25, 100),
                 std::clamp(Get(TOUCH_SIZE), 75, 110));
  }
  autosave::Poll();
  mouse::s_menu_open.store(s_mode == Mode::Open, std::memory_order_relaxed);
  ControllerLight();
  MenuApplyPicture();
#ifdef SKIES_STANDALONE_AURORA
  if (!VideoSurfaceSize(nullptr, nullptr))
    return;
  // SKIES_EFB_SCALE overrides the setting (tests)
  static const char* s_env_scale = std::getenv("SKIES_EFB_SCALE");
  const int scale = s_env_scale ? std::atoi(s_env_scale) : std::max(0, Get(EFB_SCALE));
  if (scale != s_applied_efb_scale)
  {
    s_applied_efb_scale = scale;
    Log("[menu] resolution %s\n", scale > 0 ? (std::to_string(scale) + "x").c_str() : "the window's");
    VideoPost([scale] { VISetFrameBufferScale(static_cast<float>(scale)); });
  }
  if (unsigned lines = 0; scale > 0 || VideoSurfaceSize(nullptr, &lines))
    SharpText(std::clamp(Get(TEXT_FONT), 0, TEXT_FONTS - 1), scale > 0 ? static_cast<u32>(scale) * 480 : lines);
  // Anti-aliasing, texture filtering, anisotropy and scaling: live in Aurora (fork 0038)
  const int msaa = MsaaRunning(Get(MSAA));
  if (msaa != s_applied_msaa)
  {
    s_applied_msaa = msaa;
    Log("[menu] anti-aliasing %s\n", msaa > 1 ? (std::to_string(msaa) + "x MSAA").c_str() : "off");
    VideoPost([msaa] { aurora_set_msaa(static_cast<u32>(msaa)); });
  }
  // Aurora takes it once its shaders are made, up to a minute or so later on a phone. The menu is closed by then (it applies
  // its values when it closes), so the player is told. Opened again it shows how far it is, and it goes faster meanwhile.
  static bool s_msaa_waits = false;
  if (const bool waits = MsaaProgress() >= 0; waits != s_msaa_waits)
  {
    s_msaa_waits = waits;
    if (waits)
      MenuMessage("Anti-aliasing: getting ready. The game keeps the old setting until then.", 5000);
    else
      MenuMessage("Anti-aliasing is now " + (msaa > 1 ? std::to_string(msaa) + "x MSAA." : std::string("off.")), 3000);
  }
  aurora_set_msaa_hurry(s_mode == Mode::Open);
  const int texture_filter = std::clamp(Get(TEXTURE_FILTER), 0, 2);
  if (texture_filter != s_applied_texture_filter)
  {
    s_applied_texture_filter = texture_filter;
    VideoPost([texture_filter] { aurora_set_texture_filtering(texture_filter); });
  }
  const int anisotropy = std::clamp(Get(ANISOTROPY), -1, 4);
  if (anisotropy != s_applied_anisotropy)
  {
    s_applied_anisotropy = anisotropy;
    VideoPost([anisotropy] { aurora_set_max_anisotropy(anisotropy); });
  }
  const int scaling = Get(SCALING);
  if (scaling != s_applied_scaling)
  {
    s_applied_scaling = scaling;
    // Dolphin's OutputResamplingMode on Aurora's samplers: the cubic family as Catmull-Rom, nearest
    // and default as bilinear
    const auto sampler = scaling == 5 ? SAMPLER_SHARP_BILINEAR :
                         scaling == 6 ? SAMPLER_AREA :
                         scaling == 2 || scaling == 3 || scaling == 4 || scaling == 8 ? SAMPLER_BICUBIC :
                                                                                         SAMPLER_BILINEAR;
    VideoPost([sampler] { aurora_set_resampler(sampler); });
  }
  // HD textures: the imported pack, live (hd_textures.cpp)
  static const bool s_pack_read = [] {
    s_texture_pack = TexturePackImported();
    return true;
  }();
  (void)s_pack_read;
  VideoHdTextures(s_texture_pack && Get(HD_TEXTURES) != 0);
  static const bool s_env_vsync = std::getenv("SKIES_VSYNC") != nullptr;
  // SKIES_VSYNC_AUTO=1 (a trial): while the player hasn't chosen (no VSync in GFX.ini), by the screen's rate
  static const bool s_vsync_auto = [] {
    const char* v = std::getenv("SKIES_VSYNC_AUTO");
    if (!v || v[0] != '1')
      return false;
    const bool chosen = SettingGet(SettingFile::Gfx, "Hardware", "VSync", -1) >= 0;
    const bool usable = !s_env_vsync && !chosen && Throttled() && !VideoGamescope();
    if (!usable)
      Log("[menu] V-Sync Auto isn't used: %s\n", chosen ? "GFX.ini has a VSync" : "a test's setting, or the Deck");
    return usable;
  }();
  if (s_vsync_auto && ViFrameCycles() != 0 && SettingGet(SettingFile::Gfx, "Hardware", "VSync", -1) < 0)
  {
    static Clock::time_point s_next{};
    if (const Clock::time_point now = Clock::now(); now >= s_next)
    {
      s_next = now + std::chrono::seconds(1);
      const double field_hz = 2.0 * CPU_HZ / static_cast<double>(ViFrameCycles());
      VideoPost([field_hz, display = Get(FRAME_MODE) == 2] { VideoVsyncAuto(field_hz, display); });
    }
  }
  const int vsync = s_env_vsync || Get(VSYNC) != 0 ? 1 : 0;
  if (vsync != s_applied_vsync)
  {
    // The window opened with the setting; later changes go to the swap chain
    if (s_applied_vsync >= 0)
      VideoSetVsync(vsync != 0);
    s_applied_vsync = vsync;
  }
  // (an older version leaves its 1 standing when 60 is chosen there)
  VideoSetSmooth30(SMOOTH_30_OFFERED && Get(FRAME_MODE) <= 0 && Get(SMOOTH_30) != 0);
#endif
}

// The mouse camera: wanted while its setting is on and the menu closed; the motion goes to the camera
// where the camera control works (else it's dropped, as the cursor is the game's then). Asked with the menu
// open too: a click there is the menu's, not the camera's.
static void MouseFollowsMenu()
{
  const bool menu_open = s_mode == Mode::Open;
  const bool wanted = Get(MOUSE_CAMERA) != 0 && !menu_open;
  mouse::s_wanted = wanted;
#if defined(SKIES_STANDALONE_AURORA) && !defined(__ANDROID__)
  if (!wanted && mouse::s_captured)
    VideoPost([] { mouse::ReleaseAny(); });
  // The cursor out of the way a second after it stopped (it comes back as it moves: mouse::Event), but not in the menu
  const s64 moved = mouse::s_moved_ns.load();
  mouse::s_menu_open = menu_open;
  static const bool gamescope = VideoGamescope();
  if (!menu_open && !mouse::s_cursor_hidden && (gamescope || (moved != 0 && mouse::NowNs() - moved > 1'000'000'000)))
  {
    mouse::s_cursor_hidden = true;
    VideoPost([] {
      if (mouse::s_cursor_hidden)
        SDL_HideCursor();
    });
  }
#endif
}

void MenuFilterPad(PadStatus& pad)
{
  const Hotkeys keys = ReadHotkeys();
  const bool menu_key = (keys.menu && !s_menu_key_down) || s_back_request.exchange(false);
  s_menu_key_down = keys.menu;
  // Taken every frame, so an F1/F2 pressed in the menu or during a Continue doesn't fire later
  const bool f1 = s_f1_request.exchange(false);
  const bool f2 = s_f2_request.exchange(false);
  (void)f1;  // used by the Aurora build only
  (void)f2;
  // Alt+Enter and F11 (unless a game button or hotkey has it) switch full screen, in the menu too
  const bool f11 = s_f11_request.exchange(false);
  if (s_alt_enter_request.exchange(false) || (f11 && InputF11Free()))
  {
    VideoSetFullscreen(!VideoFullscreen());
    FrontendFullscreenChanged(VideoFullscreen());
    s_staged.fullscreen = s_current.fullscreen = VideoFullscreen();  // an open menu's row
  }
  // Taken every frame too, so a key pressed in the menu doesn't toggle after it closes
  const bool invincible_key = s_invincible_request.exchange(false);
  if (((keys.stick_click && !s_stick_click) || invincible_key) && s_mode == Mode::Closed)
    qol::ToggleInvincible();
  s_stick_click = keys.stick_click;
  ApplyDeadZone(pad.stick_x, pad.stick_y, s_dead_zone);
  ApplyDeadZone(pad.sub_x, pad.sub_y, s_dead_zone);

  // Nor behind the menu, where a state of another place can be loaded
  if (s_mode != Mode::Closed)
    camera::s_mouse_yaw = {};
  switch (s_mode)
  {
  case Mode::Closed:
    // While a Continue loads, the game gets the controller as it is and the menu stays shut
    if (autoload::s_file > 0)
      break;
    if (menu_key)
    {
      Open();
      pad = Released(pad);
      break;
    }
#ifdef SKIES_STANDALONE_AURORA
    if (f1 && !InputKeyBound(SDL_SCANCODE_F1) && !StateDirectory().empty())
      StateRequestSave(SlotPath(s_save_slot), "Saved to slot " + std::to_string(s_save_slot));
    if (f2 && !g_state_request && !InputKeyBound(SDL_SCANCODE_F2) &&
        InputHotkeyKey(1) != SDL_SCANCODE_F2 && !StateDirectory().empty())
    {
      static int s_f2_confirm_slot = 0;
      static Clock::time_point s_f2_confirm_until{};
      const std::string path = SlotPath(s_save_slot);
      std::error_code ec;
      if (!std::filesystem::exists(path, ec))
      {
        s_f2_confirm_slot = 0;
        MenuMessage("No save in slot " + std::to_string(s_save_slot), 2000);
      }
      else
      {
        const auto now = Clock::now();
        if (s_f2_confirm_slot == s_save_slot && now <= s_f2_confirm_until)
        {
          s_f2_confirm_slot = 0;
          StateRequestLoad(path, "Loaded slot " + std::to_string(s_save_slot));
        }
        else
        {
          s_f2_confirm_slot = s_save_slot;
          s_f2_confirm_until = now + std::chrono::seconds(3);
          ReadSlotTimes();
          const std::string stamp = SlotTime(s_save_slot);
          MenuMessage("Press F2 again to load slot " + std::to_string(s_save_slot) +
                          (stamp.empty() ? "" : " (" + stamp + ")"),
                      3000);
        }
      }
    }
#endif
    pad = FilterClosed(pad);
    logos::Press(pad.buttons);
#ifdef SKIES_STANDALONE_AURORA
    if (s_mode == Mode::Closed)
      MinimapFilterPad(pad);
#endif
    break;
  case Mode::Open:
    // Esc / Back during a capture cancel it (input.cpp), not the menu
    if (menu_key && !s_capturing)
    {
      Close();
      pad = Released(pad);
      break;
    }
    pad = FilterOpen(pad);
    break;
  case Mode::Closing:
    // Only the buttons that act in the menu wait to be let go: the sticks and the D-pad reach the
    // game at once.
    if ((pad.buttons & CLOSING_BUTTONS) != 0 || pad.trig_l > 0xA0 || pad.trig_r > 0xA0)
    {
      if (!s_closing_logged && Clock::now() - s_closing_since > std::chrono::seconds(2))
      {
        s_closing_logged = true;
        Log("[menu] closed 2 s ago, still waiting for release: buttons %04x triggers %u,%u\n",
            pad.buttons, pad.trig_l, pad.trig_r);
      }
      pad = Released(pad);
    }
    else
    {
      s_mode = Mode::Closed;
      s_z_held_back = false;
      s_z_passed = false;
    }
    break;
  }
  MouseFollowsMenu();
#if defined(__ANDROID__)
  // The touch controls lie over the open menu: faint there, but as they are on the rows that set their look
  bool fade = s_mode == Mode::Open;
  if (fade && s_selected != TAB_BAR)
  {
    const std::span<const Option> rows = TabRows(s_tab);
    if (s_selected < static_cast<int>(rows.size()))
      fade = rows[s_selected] != Option::TouchOpacity && rows[s_selected] != Option::TouchSize;
  }
  TouchFade(fade);
#endif
}

#ifdef SKIES_STANDALONE_AURORA
namespace
{
ImFont* s_ui_font = nullptr;
ImFont* s_title_font = nullptr;
bool s_overlay_init = false;
bool s_overlay_shown = false;  // the last frame drew something (an empty frame clears it once)
Clock::time_point s_last_frame{};

void LoadFonts()
{
  // The launchers' faces: Segoe UI on Windows, Roboto on Android, DejaVu Sans on Linux (the Dolphin
  // build's list); where there is none of them (macOS, the Steam Deck, Wine) the DejaVu Sans in the program.
  const auto add = [](std::initializer_list<std::string> candidates) -> ImFont* {
    for (const std::string& path : candidates)
    {
      if (path.empty())
        continue;
      if (std::FILE* f = std::fopen(path.c_str(), "rb"))
      {
        std::fclose(f);
        return ImGui::GetIO().Fonts->AddFontFromFileTTF(path.c_str());
      }
    }
    return nullptr;
  };
  ImGui::GetIO().Fonts->AddFontDefault();
  const char* windir = std::getenv("windir");
  const std::string windows = windir ? std::string(windir) + "\\Fonts\\" : std::string();
  s_ui_font = add({windows.empty() ? "" : windows + "segoeui.ttf", "/system/fonts/Roboto-Regular.ttf",
                   "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf"});
  s_title_font = add({windows.empty() ? "" : windows + "segoeuib.ttf",
                      "/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf"});
  if (!s_ui_font)
  {
    const auto own = [](bool bold) {
      const moderngekko::frontend::EmbeddedFont font = moderngekko::frontend::UiFont(bold);
      ImFontConfig config;
      config.FontDataOwnedByAtlas = false;
      return ImGui::GetIO().Fonts->AddFontFromMemoryTTF(const_cast<void*>(font.data), static_cast<int>(font.size), 0.0f, &config);
    };
    s_ui_font = own(false);
    s_title_font = own(true);
    Log("[menu] no system font known here: the program's own\n");
  }
  if (!s_title_font)
    s_title_font = s_ui_font;
}

// Aurora's present pass draws ImGui's draw data over the picture (fork 0026): the textures (the
// font atlas, which ImGui 1.92 grows as new sizes are drawn) uploaded whole when created or changed.
void Sink(ImDrawData* draw_data)
{
  static u32 s_next_texture = 1;
  if (draw_data->Textures != nullptr)
  {
    for (ImTextureData* tex : *draw_data->Textures)
    {
      if (tex->Status == ImTextureStatus_WantCreate || tex->Status == ImTextureStatus_WantUpdates)
      {
        if (tex->Status == ImTextureStatus_WantCreate)
          tex->SetTexID(static_cast<ImTextureID>(s_next_texture++));
        // A copy for the video thread (ImGui changes the atlas in place)
        const auto* pixels = static_cast<const uint8_t*>(tex->GetPixels());
        auto rgba = std::make_shared<std::vector<uint8_t>>(
            pixels, pixels + static_cast<size_t>(tex->Width) * tex->Height * 4);
        VideoPost([id = static_cast<u32>(tex->GetTexID()), width = static_cast<u32>(tex->Width),
                   height = static_cast<u32>(tex->Height), rgba] {
          aurora_backend_set_overlay_texture(id, width, height, rgba->data());
        });
        tex->SetStatus(ImTextureStatus_OK);
      }
      else if (tex->Status == ImTextureStatus_WantDestroy && tex->UnusedFrames > 0)
      {
        tex->SetTexID(ImTextureID_Invalid);
        tex->SetStatus(ImTextureStatus_Destroyed);
      }
    }
  }
  // Handed to the video thread with the frame
  struct Overlay
  {
    std::vector<u8> vertices;
    std::vector<u16> indices;
    std::vector<AuroraOverlayCmd> cmds;
  };
  auto overlay = std::make_shared<Overlay>();
  std::vector<u8>& vertices = overlay->vertices;
  std::vector<u16>& indices = overlay->indices;
  std::vector<AuroraOverlayCmd>& cmds = overlay->cmds;
  static_assert(sizeof(ImDrawVert) == 20, "the overlay expects ImGui's default vertex layout");
  static_assert(sizeof(ImDrawIdx) == 2, "the overlay expects 16-bit ImGui indices");
  const ImVec2 pos = draw_data->DisplayPos;
  for (int n = 0; n < draw_data->CmdListsCount; ++n)
  {
    const ImDrawList* list = draw_data->CmdLists[n];
    const u32 base_vertex = static_cast<u32>(vertices.size() / sizeof(ImDrawVert));
    const u32 base_index = static_cast<u32>(indices.size());
    const auto* vb = reinterpret_cast<const u8*>(list->VtxBuffer.Data);
    vertices.insert(vertices.end(), vb, vb + static_cast<size_t>(list->VtxBuffer.Size) * sizeof(ImDrawVert));
    indices.insert(indices.end(), list->IdxBuffer.Data, list->IdxBuffer.Data + list->IdxBuffer.Size);
    for (const ImDrawCmd& cmd : list->CmdBuffer)
    {
      if (cmd.UserCallback != nullptr || cmd.ElemCount == 0 || cmd.GetTexID() == ImTextureID_Invalid)
        continue;
      cmds.push_back(AuroraOverlayCmd{
          .clip = {cmd.ClipRect.x - pos.x, cmd.ClipRect.y - pos.y, cmd.ClipRect.z - pos.x, cmd.ClipRect.w - pos.y},
          .texture = static_cast<u32>(cmd.GetTexID()),
          .index_offset = base_index + cmd.IdxOffset,
          .index_count = cmd.ElemCount,
          .vertex_offset = base_vertex + cmd.VtxOffset,
      });
    }
  }
  VideoPost([overlay, width = draw_data->DisplaySize.x, height = draw_data->DisplaySize.y] {
    aurora_backend_set_overlay(overlay->vertices.data(),
                               static_cast<u32>(overlay->vertices.size() / sizeof(ImDrawVert)),
                               overlay->indices.data(), static_cast<u32>(overlay->indices.size()),
                               overlay->cmds.data(), static_cast<u32>(overlay->cmds.size()), width, height);
  });
}

const char* OnOff(bool value)
{
  return value ? "On" : "Off";
}

void OverlayInit()
{
  if (s_overlay_init)
    return;
  s_overlay_init = true;
  ImGui::CreateContext();
  ImGuiIO& io = ImGui::GetIO();
  io.IniFilename = nullptr;
  io.LogFilename = nullptr;
  io.BackendFlags |= ImGuiBackendFlags_RendererHasTextures;
  LoadFonts();
}

// Text with a dark edge, readable over any picture (messages, FPS)
void ShadowText(ImDrawList* draw, ImFont* font, float size, ImVec2 at, ImU32 colour, const char* text)
{
  const float d = std::max(1.0f, size / 14.0f);
  draw->AddText(font, size, ImVec2(at.x + d, at.y + d), IM_COL32(0, 0, 0, (colour >> 24) * 3 / 4), text);
  draw->AddText(font, size, at, colour, text);
}

void DrawMessages(float unit)
{
  const Clock::time_point now = Clock::now();
  s_messages.erase(std::remove_if(s_messages.begin(), s_messages.end(),
                                  [&](const Message& m) { return now >= m.until; }),
                   s_messages.end());
  ImFont* font = s_ui_font ? s_ui_font : ImGui::GetFont();
  const float size = std::floor(15.0f * unit);
  float y = 12.0f * unit;
  for (const Message& m : s_messages)
  {
    const float left = std::chrono::duration<float>(m.until - now).count();
    const int alpha = static_cast<int>(255 * std::clamp(left / 0.4f, 0.0f, 1.0f));
    ShadowText(ImGui::GetForegroundDrawList(), font, size, ImVec2(14.0f * unit, y),
               IM_COL32(255, 230, 140, alpha), m.text.c_str());
    y += size * 1.35f;
  }
}

void DrawFps(float unit)
{
  char text[32];
  std::snprintf(text, sizeof(text), "FPS %.0f", s_fps);
  ImFont* font = s_ui_font ? s_ui_font : ImGui::GetFont();
  const float size = std::floor(15.0f * unit);
  const float w = font->CalcTextSizeA(size, FLT_MAX, 0.0f, text).x;
  const ImGuiViewport* viewport = ImGui::GetMainViewport();
  ShadowText(ImGui::GetForegroundDrawList(), font, size,
             ImVec2(viewport->Size.x - w - 14.0f * unit, 12.0f * unit), IM_COL32(242, 242, 242, 255),
             text);
}

void Draw(float scale)
{
  const Values v = s_staged;
  const int tab = s_tab, selected = s_selected;
  // The buttons' names in hints, in the keyboard's keys while it's the one in use
  const HintKeys keys = s_keyboard_hints ? s_hint_keys : HintKeys{};

  struct Row
  {
    const char* label;
    std::string value;
    const char* description;
  };
  const bool patched = Read32(WS_CONFIG_ADDRESS) == WS_CONFIG_MAGIC;
  const bool saves = !StateDirectory().empty();
  const char* const no_saves = "Save states need a user folder (start with --user).";
  const auto row_of = [&](Option option) -> Row {
    switch (option)
    {
    case Option::SaveState:
      return {"Save state", "Slot " + std::to_string(s_save_slot) + "   " + SlotTime(s_save_slot),
              saves ? "Left / Right picks a slot, A saves to it." : no_saves};
    case Option::LoadState:
      return {"Load state",
              s_load_confirm   ? "Press " + keys.a + " again to load" :
              s_load_slot == 0 ? "Auto-save   " + SlotTime(0) :
                                 "Slot " + std::to_string(s_load_slot) + "   " + SlotTime(s_load_slot),
              saves ? "Left / Right picks a slot or the newest auto-save, A twice loads it." : no_saves};
    case Option::AutoSave:
      return {"Auto-save",
              v.auto_save <= 0 ? std::string("Off") : "Every " + std::to_string(v.auto_save) + " min",
              saves ? "Saves your place at quiet moments." : no_saves};
    case Option::Screen:
      return {"Screen", v.fullscreen ? "Fullscreen" : "Windowed",
#if defined(__APPLE__)
              "Fullscreen, or a window you can move and resize. Option+Enter switches too."};  // F11 is macOS's Show Desktop
#else
              "Fullscreen, or a window you can move and resize. Alt+Enter or F11 switches too."};
#endif
    case Option::Picture:
      return {"Picture",
              v.widescreen == 2 ? "Match screen" :
              v.widescreen      ? "Widescreen 16:9" :
                                  "Original 4:3",
              patched ? "Widescreen fills a 16:9 screen; Match screen fills any shape, ultrawide too; "
                        "Original keeps the GameCube's 4:3 picture." :
                        "Needs the game patch (widescreen DOL): this game runs unpatched, in 4:3."};
    case Option::Hud:
      return {"HUD",
              v.hud == 3 ? "21:9 area" :
              v.hud == 1 ? "16:9 area" :
              v.hud == 0 ? "Original 4:3" :
                           "Screen edges",
              "Where the HUD sits on a wide picture: at the edges, or nearer the middle. Original keeps "
              "the GameCube's places."};
    case Option::ShipHud:
      return {"Ship battle HUD",
              v.ship_hud == 1 ? "Centred" : v.ship_hud == 2 ? "Bar + grid centred" : "Spread out",
              "Spread out uses the sides. Bar + grid keeps the Spirit bar and the grid in the middle."};
    case Option::CutsceneBars:
      return {"Cutscene bars", v.cutscene_bars == 1 ? "Hidden" : "Shown",
              "Hidden takes away the black bars in some cutscenes. Works only with a wide picture."};
    case Option::FrameRate:
      if (v.frame_mode == SMOOTH_30_CHOICE)
      {
        static std::string s_text;  // Row keeps a pointer
        s_text = Smooth30Text(v.vsync);
        return {"Frame rate", FrameRateText(v.frame_mode), s_text.c_str()};
      }
      return {"Frame rate", FrameRateText(v.frame_mode),
              "30 is the original, 60 is smoother. Display refresh is for fast screens, a frame later."};
    case Option::Resolution:
    {
      // With the size it draws at now (Dusklight's graphics tuner shows it too)
      static std::string s_text;  // Row keeps a pointer: the text must outlive this call
      s_text = "Higher is sharper but needs a faster graphics chip. Match window draws at the window's own size.";
      u32 width = 0, height = 0;
      if (VideoRenderSize(&width, &height))
        s_text += " Drawing at " + std::to_string(width) + "x" + std::to_string(height) + " now.";
      return {"Resolution", ResolutionText(v.efb_scale), s_text.c_str()};
    }
    case Option::Antialiasing:
    {
      static std::string s_text;  // (as the Resolution row's)
      const int ready = MsaaProgress();
      s_text = ready >= 0 ? "Smooths jagged edges. Getting ready: " + std::to_string(ready) +
                                "%. The game keeps the old setting until then." :
                            std::string("Smooths jagged edges. Higher settings need a faster graphics chip. "
                                        "A change can take about a minute to show.");
      return {"Anti-aliasing", v.msaa > 1 ? std::to_string(v.msaa) + "x MSAA" : "Off", s_text.c_str()};
    }
    case Option::TextureFilter:
      return {"Texture filtering",
              v.texture_filter == 2 ? "Smooth" : v.texture_filter == 1 ? "Sharp" : "Original",
              "Smooth blends textures' pixels; Sharp shows them as crisp pixels."};
    case Option::Anisotropy:
      return {"Anisotropic filtering",
              v.anisotropy < 1 ? std::string("Off") : std::to_string(1 << v.anisotropy) + "x",
              "Keeps textures seen at a slant sharp."};
    case Option::Scaling:
      return {"Scaling",
              v.scaling == 5 ? "Sharp" : v.scaling == 6 ? "Smooth" : v.scaling == 4 ? "Bicubic" :
                                                                          "Default",
              "How the picture fits the screen. Sharp keeps a low Resolution crisp."};
    case Option::HdTextures:
      if (!v.texture_pack)
      {
        return {"HD textures", "Off",
                "Needs a texture pack you downloaded: import it in the launcher's Settings, "
                "Graphics tab."};
      }
      if (v.texture_pack_bc7 > 0)
      {
        static std::string s_bc7_note;
        s_bc7_note = "This graphics chip can't draw " + std::to_string(v.texture_pack_bc7) +
                     " of the pack's textures. Import its PNG download instead.";
        return {"HD textures", OnOff(v.hd_textures != 0), s_bc7_note.c_str()};
      }
      return {"HD textures", OnOff(v.hd_textures != 0),
              "Replaces the game's textures with the imported pack's."};
    case Option::Music:
      if (!v.dc_music_installed)
      {
        return {"Music", "GameCube",
                "The Dreamcast version's music needs your Dreamcast disc: import it in the "
                "launcher's Settings, Dreamcast tab."};
      }
      return {"Music", v.music ? "Dreamcast" : "GameCube",
              "Dreamcast plays the original Dreamcast music, from your own disc."};
    case Option::Uncensored:
      if (!v.uncensor_available)
      {
        return {"Uncensored", "Off",
                "Needs Eternal Arcadia, the Japanese Dreamcast release: import it in the "
                "launcher's Settings, Dreamcast tab."};
      }
      return {"Uncensored", v.uncensored ? "On" : "Off",
              "Brings back the original Japanese models and textures, from the next area or scene."};
    case Option::VSync:
      return {"V-Sync", OnOff(v.vsync), "Stops screen tearing. Can add a little input delay."};
    case Option::ShowFps:
      return {"Show FPS", OnOff(v.show_fps), "Show the frame rate in a corner of the screen."};
    case Option::Renderer:
    {
      static std::string s_text;  // Row keeps a pointer
      s_text = std::string("If the game crashes or looks wrong, try another. From the next start. Now: ") +
               VideoRendererName() + ".";
      return {"Renderer", RendererText(v.renderer), s_text.c_str()};
    }
    case Option::Camera:
      return {"Camera", v.camera ? "Hold Z to move" : "Original",
              "Hold Z, then tilt with the C-stick and zoom with L / R. Original keeps the game's "
              "fixed camera."};
    case Option::MouseCamera:
      return {"Mouse camera", v.mouse_camera ? "On" : "Off",
              "Click the picture to turn the camera with the mouse (the wheel zooms). Esc or the menu "
              "lets the mouse go."};
    case Option::Minimap:
#ifdef __ANDROID__
      if (MinimapThor())
        return {"Map display", v.minimap == 2 ? "Lower screen" : v.minimap ? "Map in the corner" : "Compass only",
                "Lower screen moves maps below the game when available. Start toggles local maps."};
#endif
      return {"World map", v.minimap ? "Map in the corner" : "Compass only",
              "While sailing, shows the world map in the top right corner with your ship on it."};
    case Option::MinimapPlaces:
      return {"Known places", OnOff(v.minimap_places != 0),
              "Marks known places on the sailing map."};
    case Option::FastTravel:
      return {"Fast travel", OnOff(v.fast_travel != 0),
              "Experimental. Open the map with Z, select a known place and press Y. "
              "Check for obstacles on arrival. Your altitude stays the same."};
    case Option::BattleSpeed:
      return {"Battle speed", SpeedText(v.battle_speed),
              "Plays battles faster. With Speed shortcuts enabled, tap Z to switch speeds."};
    case Option::FieldSpeed:
      return {"Field speed", FieldSpeedText(v.field_speed),
              "With Speed shortcuts enabled, hold Z and press X outside battle to "
              "switch speeds."};
    case Option::Encounters:
      return {"Encounters", RateText(v.encounters), "How often random battles happen. Off means none."};
    case Option::HoldB:
      return {"Hold B", v.hold_b ? "No battles while held" : "Off",
              "While you hold B, on foot or sailing, no random battle starts."};
    case Option::Exp:
      return {"EXP", RateText(v.exp), "Experience from battles, for levelling up."};
    case Option::Gold:
      return {"Gold", RateText(v.gold), "Gold won from battles."};
    case Option::MagicExp:
      return {"Magic EXP", RateText(v.magic_exp), "Magic experience from battles, for learning new spells."};
    case Option::ItemDrops:
      return {"Item drops", v.item_drops >= DROPS_ALWAYS ? "Always" : v.item_drops > 100 ? "More often" : "Normal",
              "How often beaten enemies and ships leave an item. Rare items stay rarer."};
    case Option::WorldView:
      return {"Draw distance", v.world_view ? "Far" : "Original",
              "World map only: Far shows islands and ships from almost twice as far away. Needs more power."};
    case Option::Invincible:
      return {"Invincible", v.invincible ? "On" : "Off",
              "Keeps HP and MP full. Change or clear its shortcut in Controls > Button mapping."};
    case Option::Cheats:
    {
      const int n = CheatsEnabledCount(), skipped = CheatsSkippedCount();
      const std::string file = "Cheats/" + CheatsFileName();
      std::string value = v.cheats ? "On" : "Off";
      if (n > 0)
        value += " (" + std::to_string(n) + (n == 1 ? " code)" : " codes)");
      static std::string s_text;  // Row keeps a pointer: the text must outlive this call
      s_text = n == 0 && skipped == 0 ?
                  "Action Replay / Gecko memory codes from " + file + " in the data folder, Dolphin's format "
                  "(none enabled there yet)." :
                  "Action Replay and Gecko codes from " + file + "." +
                      (skipped ? " " + std::to_string(skipped) + " skipped, see the log." : "");
      return {"Cheats", value, s_text.c_str()};
    }
    case Option::Volume:
      return {"Volume", v.volume == 0 ? std::string("0% (muted)") : std::to_string(v.volume) + "%",
              "Music and sound effects."};
    case Option::MuteInBackground:
      return {"Mute in background", v.mute_in_background ? "On" : "Off",
              "Mute the game's audio while the window is not focused."};
    case Option::DeadZone:
      return {"Stick dead zone", v.dead_zone <= 0 ? std::string("Off") : std::to_string(v.dead_zone) + "%",
              "Ignores small stick movements. Raise it if a stick drifts."};
    case Option::SpeedShortcuts:
      return {"Speed shortcuts", v.speed_shortcuts ? "On" : "Off",
              "Switch speeds with Z in battle or Z and X in the field. Off keeps the current speeds."};
    case Option::DeckTuning:
      return {"Steam Deck tuning", v.deck_tuning ? "On" : "Off",
              "Steadier sound, faster battle loading. 60 fps can drop to 30 for a while. From the next start."};
    case Option::LightBrightness:
      if (!v.pad_has_led)
        return {"Light brightness", "No RGB LED",
                "Needs a controller with an RGB light (such as DualShock 4 or DualSense)."};
      return {"Light brightness", std::to_string(v.light_brightness) + "%",
              "Brightness of the controller light."};
    case Option::MenuLight:
    {
      if (!v.pad_has_led)
        return {"Menu light", "No RGB LED",
                "Needs a controller with an RGB light (such as DualShock 4 or DualSense)."};
      static constexpr const char* names[] = {"Keep", "Dim", "Off"};
      return {"Menu light", names[v.menu_light], "Controller light while this menu is open."};
    }
    case Option::LowHpLight:
      if (!v.pad_has_led)
        return {"Low HP light", "No RGB LED",
                "Needs a controller with an RGB light (such as DualShock 4 or DualSense)."};
      return {"Low HP light", v.low_hp_light ? "On" : "Off",
              "Pulses red in battles on foot when someone is at 25% HP or lower. Not while Controller light is off."};
    case Option::FieldLight:
    {
      if (!v.pad_has_led)
        return {"Field light", "No RGB LED",
                "Needs a controller with an RGB light (such as DualShock 4 or DualSense)."};
      static constexpr const char* names[] = {"Original", "Sky", "Red", "Amber", "Green", "Purple", "Silver"};
      return {"Field light", names[v.field_light],
              "Field colour (and Fixed colour) when Controller light is enabled."};
    }
    case Option::WorldMapLight:
    {
      if (!v.pad_has_led)
        return {"World map light", "No RGB LED",
                "Needs a controller with an RGB light (such as DualShock 4 or DualSense)."};
      static constexpr const char* names[] = {"Original", "Blue", "Red", "Amber", "Green", "Purple", "Silver"};
      return {"World map light", names[v.world_map_light],
              "Colour on the world map, while Controller light is By the game."};
    }
    case Option::BattleLight:
    {
      if (!v.pad_has_led)
        return {"Battle light", "No RGB LED",
                "Needs a controller with an RGB light (such as DualShock 4 or DualSense)."};
      static constexpr const char* names[] = {"Original", "Red", "Amber", "Green"};
      return {"Battle light", names[v.battle_light], "Colour in battles, on foot and in ships, while Controller light is By the game."};
    }
    case Option::ControllerLight:
    {
      if (!v.pad_has_led)
        return {"Controller light", "No RGB LED",
                "Needs a controller with an RGB light (such as DualShock 4 or DualSense)."};
      static constexpr const char* names[] = {"Off", "By the game", "Fixed (Field)"};
      return {"Controller light", names[v.controller_light],
              "By the game changes colour by area; Fixed (Field) keeps the Field light colour everywhere."};
    }
    case Option::Rumble:
      return {"Rumble", v.rumble ? "On" : "Off", "Controller vibration."};
    case Option::TouchControls:
      return {"Touch controls", v.touch == 1 ? "Always" : v.touch == 2 ? "Off" : "Auto",
              "Auto hides them while you use a controller. Always keeps them. Off hides them if one is "
              "connected."};
    case Option::TouchOpacity:
      return {"Touch controls opacity", std::to_string(v.touch_opacity) + "%",
              "How solid the touch controls are drawn: lower shows more of the game through them."};
    case Option::TouchSize:
      return {"Touch controls size", std::to_string(v.touch_size) + "%",
              "How big the touch controls are (and how far in from the screen's edges)."};
    case Option::Language:
    {
      static constexpr const char* LANGUAGES[] = {"English", "Deutsch", "Fran\xc3\xa7" "ais", "Espa\xc3\xb1ol"};
      if (GameRegion() == Region::Japan)
        return {"Language", "Japanese", "The Japanese disc is in Japanese only."};
      if (!IsEurope())
        return {"Language", "English", "Other languages need the European disc."};
      if (v.language == s_current.language)
        return {"Language", LANGUAGES[v.language],
                "The game's text. The European disc has English, German, French and Spanish."};
      if (s_restart_confirm)
        return {"Language", "Press " + keys.a + " again to restart",
                "The game starts again at its title screen: play since your last save is lost."};
      return {"Language", LANGUAGES[v.language],
              CanRestart() ? "Restart the game to use it now, or it changes when the game next starts." :
                             "Changes when the game next starts."};
    }
    case Option::TextFont:
    {
      static constexpr const char* FONTS[TEXT_FONTS] = {"Original", "Clean", "Book", "Round"};
      return {"Text font", FONTS[v.text_font],
              GameRegion() == Region::Japan ? "The font of Western letters and numbers. Japanese text stays the game's own." :
                                              "The letters in talks, menus and battles. All but Original are sharper."};
    }
    case Option::Quit:
      return {"Quit game", s_quit_confirm ? "Press " + keys.a + " again to quit" : std::string("Quit..."),
              "Ends the game: play since your last save is lost."};
    case Option::Mapping:
      return {"Button mapping", "Change...",
              s_keyboard_hints || !s_has_keyboard ?
                  "The controller button and keyboard key for each GameCube button." :
                  "The controller button and keyboard key for each GameCube button. "
                  "The keyboard plays too: Esc opens this menu."};
    }
    return {"", "", ""};
  };
  const std::span<const Option> options = TabRows(tab);
  const bool on_tabs = selected == TAB_BAR;
  // The controls for the selected row, in the keyboard's keys while it's the one in use
  const bool mapping = s_mapping;
  const int map_row = s_map_row, map_column = s_map_column;
  const int input_count = static_cast<int>(s_map_labels.size());
  const InputSlot map_slot = map_column ? InputSlot::Keyboard : InputSlot::Controller;
  const std::string tabs = keys.l + " / " + keys.r + ": tab    ";
  const std::string close = "    " + keys.b + " or Esc: close";
  const Option current = on_tabs ? Option::Picture : options[selected];
  const std::string hint =
      mapping   ? (s_capturing ? std::string("Press the new button or key (Esc, Back or wait: keep the old one)") :
                                 "Up / Down: choose    Left / Right: column    " + keys.a +
                                     (map_row < input_count ? ": change    " : ": reset    ") +
                                     (InputClearable(map_row, map_slot) ? keys.x + ": clear    " : "") +
                                     keys.b + ": back") :
      on_tabs   ? "Left / Right or " + keys.l + " / " + keys.r + ": tab    Down or " + keys.a + ": settings" + close :
      current == Option::SaveState ? tabs + "Up / Down: choose    Left / Right: slot    " + keys.a + ": save" + close :
      current == Option::LoadState ? tabs + "Up / Down: choose    Left / Right: slot    " + keys.a + ": load" + close :
      current == Option::Mapping   ? tabs + "Up / Down: choose    " + keys.a + ": open" + close :
      current == Option::Quit      ? tabs + "Up / Down: choose    " + keys.a + ": quit" + close :
      current == Option::Language && v.language != s_current.language && CanRestart() ?
                                     tabs + "Up / Down: choose    Left / Right: change    " + keys.a + ": restart" + close :
                                     tabs + "Up / Down: choose    Left / Right or " + keys.a + ": change" + close;

  // The layout is in units of the picture (a 480-line picture = 1 unit per pixel), times the
  // launchers' text size, shrunk to fit the screen. Every length comes from these constants, not
  // from last frame's measurements, so the menu can't settle between two sizes.
  constexpr float PAD = 22.0f, LABEL_W = 190.0f, VALUE_W = 340.0f, CONTENT_W = 690.0f;
  constexpr float TITLE = 24.0f, TEXT = 15.0f, SMALL = 12.5f;
  constexpr float TITLE_H = 34.0f, TAB_H = 28.0f, BOX_H = 28.0f, ROW_GAP = 3.0f, FOOTER_H = 30.0f;
  // The selected row's description has a place of its own above the footer: two lines, kept when no row is selected
  const auto desc_height = [&](float unit) { return 2.0f * std::max(1.0f, std::floor(SMALL * unit)) / unit; };
  ImFont* const ui = s_ui_font ? s_ui_font : ImGui::GetFont();
  ImFont* const bold = s_title_font ? s_title_font : ui;
  const auto window_height = [&](float unit) {
    std::size_t most = 0;
    for (int t = 0; t < static_cast<int>(TABS.size()); ++t)
      most = std::max(most, TabRows(t).size());
    return PAD + TITLE_H + 6.0f + TAB_H + 12.0f + static_cast<float>(most) * (BOX_H + ROW_GAP) + 6.0f +
           desc_height(unit) + FOOTER_H + PAD * 0.6f;
  };
  const ImGuiViewport* viewport = ImGui::GetMainViewport();
  const float base = std::max(scale, viewport->Size.y / 480.0f) * s_text_percent / 100.0f;
  const float width_units = CONTENT_W + 2.0f * PAD;
  float u = base;
  // Fit: twice, since the description's height goes by whole pixels
  for (int pass = 0; pass < 2; ++pass)
  {
    const float fit = std::min(viewport->Size.x * 0.94f / (width_units * u),
                               viewport->Size.y * 0.94f / (window_height(u) * u));
    if (fit >= 1.0f)
      break;
    u *= fit;
  }
  const auto px = [&](float size) { return std::max(1.0f, std::floor(size * u)); };

  const ImVec2 size(width_units * u, window_height(u) * u);
  const ImVec2 origin(viewport->Pos.x + (viewport->Size.x - size.x) * 0.5f,
                      viewport->Pos.y + (viewport->Size.y - size.y) * 0.5f);
  const auto at = [&](float x, float y) { return ImVec2(origin.x + x * u, origin.y + y * u); };
  ImDrawList* draw = ImGui::GetForegroundDrawList();
  const ImU32 white = IM_COL32(242, 242, 242, 255);
  const ImU32 gold = IM_COL32(255, 201, 74, 255);
  const ImU32 dim = IM_COL32(168, 184, 214, 255);
  const ImU32 blue = IM_COL32(41, 87, 173, 255);

  // The game dimmed behind, the window
  draw->AddRectFilled(viewport->Pos,
                      ImVec2(viewport->Pos.x + viewport->Size.x, viewport->Pos.y + viewport->Size.y),
                      IM_COL32(0, 5, 15, 110));
  draw->AddRectFilled(origin, ImVec2(origin.x + size.x, origin.y + size.y), IM_COL32(9, 14, 28, 242),
                      14.0f * u);
  draw->AddRect(origin, ImVec2(origin.x + size.x, origin.y + size.y), IM_COL32(255, 255, 255, 56),
                14.0f * u, 0, std::max(1.0f, 1.5f * u));
  // Where a tap lands (MenuTap), as fractions of the screen; the window itself first, so a tap inside it
  // that hits nothing does nothing, and one outside it closes the menu
  std::vector<HitArea> hits;
  const auto hit = [&](ImVec2 a, ImVec2 b, HitKind kind, int index) {
    hits.push_back({(a.x - viewport->Pos.x) / viewport->Size.x, (a.y - viewport->Pos.y) / viewport->Size.y,
                    (b.x - viewport->Pos.x) / viewport->Size.x, (b.y - viewport->Pos.y) / viewport->Size.y, kind,
                    index});
  };
  const struct HitsOut
  {
    std::vector<HitArea>& hits;
    ~HitsOut()
    {
      std::lock_guard lk(s_hits_lock);
      s_hits = std::move(hits);
    }
  } hits_out{hits};
  hit(origin, ImVec2(origin.x + size.x, origin.y + size.y), HitKind::None, 0);

  float y = PAD;
  draw->AddText(bold, px(TITLE), at(PAD, y), white, mapping ? "Button mapping" : "Settings");
  y += TITLE_H + 6.0f;
  const float footer_y = size.y / u - PAD * 0.6f - FOOTER_H;

  if (mapping)
  {
    // Columns: the GameCube input, its controller binding, its keyboard binding; the rows scroll
    // with the selection
    constexpr float MAP_BOX_W = 240.0f, MAP_GAP = 10.0f, MAP_ROW_H = 30.0f;
    const float column_x[2] = {PAD + LABEL_W, PAD + LABEL_W + MAP_BOX_W + MAP_GAP};
    const float header_y = y;
    draw->AddText(ui, px(SMALL), at(PAD, header_y), dim, "GameCube");
    draw->AddText(ui, px(SMALL), at(column_x[0] + 4.0f, header_y), map_column == 0 ? gold : dim, "Controller");
    draw->AddText(ui, px(SMALL), at(column_x[1] + 4.0f, header_y), map_column == 1 ? gold : dim, "Keyboard");
    y += 22.0f;
    const int row_count = input_count + 2;
    const int visible = std::max(1, static_cast<int>((footer_y - 8.0f - y) / MAP_ROW_H));
    const int first = std::clamp(map_row - visible / 2, 0, std::max(0, row_count - visible));
    const ImU32 box = IM_COL32(26, 41, 77, 255), box_selected = IM_COL32(41, 66, 118, 255);
    for (int i = first; i < std::min(row_count, first + visible); ++i)
    {
      const float text_y = y + (BOX_H - TEXT * 1.33f) * 0.5f;
      const bool row_selected = i == map_row;
      if (i >= input_count)
      {
        // The resets: one box across both columns
        const char* label = i == input_count ? "Reset controller buttons" : "Reset keyboard keys";
        const ImVec2 a = at(column_x[0], y), b = at(column_x[1] + MAP_BOX_W, y + BOX_H);
        draw->AddRectFilled(a, b, row_selected ? box_selected : box, 6.0f * u);
        if (row_selected)
          draw->AddRect(a, b, gold, 6.0f * u, 0, std::max(1.0f, 2.0f * u));
        draw->AddText(ui, px(TEXT), at(column_x[0] + 12.0f, text_y), row_selected ? gold : white, label);
      }
      else
      {
        draw->AddText(ui, px(TEXT), at(PAD, text_y), row_selected ? gold : white, InputMappingName(i));
        for (int column = 0; column < 2; ++column)
        {
          const bool cell_selected = row_selected && column == map_column;
          const ImVec2 a = at(column_x[column], y), b = at(column_x[column] + MAP_BOX_W, y + BOX_H);
          draw->AddRectFilled(a, b, cell_selected ? box_selected : box, 6.0f * u);
          if (cell_selected)
            draw->AddRect(a, b, gold, 6.0f * u, 0, std::max(1.0f, 2.0f * u));
          const bool waiting = cell_selected && s_capturing;
          const std::string& text = waiting ? std::string(column ? "Press a key..." : "Press a button...") :
                                              s_map_labels[i][column];
          draw->AddText(ui, px(TEXT), at(column_x[column] + 12.0f, text_y),
                        waiting ? gold : text == "-" ? dim : white, text.c_str());
        }
      }
      y += MAP_ROW_H;
    }
    // More above / below
    if (first > 0)
      draw->AddText(ui, px(SMALL), at(PAD + CONTENT_W - 14.0f, header_y), dim, "^");
    if (first + visible < row_count)
      draw->AddText(ui, px(SMALL), at(PAD + CONTENT_W - 14.0f, footer_y - 20.0f), dim, "v");
    draw->AddRectFilled(at(PAD, footer_y), at(PAD + CONTENT_W, footer_y + 1.0f), IM_COL32(255, 255, 255, 40));
    draw->AddText(ui, px(SMALL), at(PAD, footer_y + 9.0f), dim, hint.c_str());
    return;
  }

  // Tabs: the current one blue with a gold line on top
  float x = PAD;
  for (int i = 0; i < static_cast<int>(TABS.size()); ++i)
  {
    const float text_w = ui->CalcTextSizeA(px(TEXT), FLT_MAX, 0.0f, TABS[i].name).x / u;
    const float w = text_w + 26.0f;
    const ImVec2 a = at(x, y), b = at(x + w, y + TAB_H);
    draw->AddRectFilled(a, b, i == tab ? blue : IM_COL32(26, 41, 77, 230), 6.0f * u,
                        ImDrawFlags_RoundCornersTop);
    if (i == tab)
      draw->AddRectFilled(a, ImVec2(b.x, a.y + std::max(1.0f, 2.5f * u)), gold, 6.0f * u,
                          ImDrawFlags_RoundCornersTop);
    // The tab bar has the focus: the current tab gets the gold edge, like a selected value
    if (i == tab && on_tabs)
      draw->AddRect(a, b, gold, 6.0f * u, ImDrawFlags_RoundCornersTop, std::max(1.0f, 2.0f * u));
    draw->AddText(ui, px(TEXT), at(x + 13.0f, y + (TAB_H - TEXT * 1.33f) * 0.5f),
                  i == tab ? white : IM_COL32(242, 242, 242, 200), TABS[i].name);
    hit(a, b, HitKind::Tab, i);
    x += w + 6.0f;
  }
  y += TAB_H;
  draw->AddRectFilled(at(PAD, y), at(PAD + CONTENT_W, y + 1.5f), blue);
  y += 12.0f;

  // Rows: label, value box (the selected one gold-edged, with arrows); the selected one's description
  for (int i = 0; i < static_cast<int>(options.size()); ++i)
  {
    const Row row = row_of(options[i]);
    const bool is_selected = !on_tabs && i == selected;
    const float text_y = y + (BOX_H - TEXT * 1.33f) * 0.5f;
    draw->AddText(ui, px(TEXT), at(PAD, text_y), is_selected ? gold : white, row.label);
    const ImVec2 box_a = at(PAD + LABEL_W, y), box_b = at(PAD + LABEL_W + VALUE_W, y + BOX_H);
    hit(at(PAD, y), at(PAD + LABEL_W, y + BOX_H), HitKind::Row, i);
    hit(box_a, at(PAD + LABEL_W + VALUE_W / 3.0f, y + BOX_H), HitKind::ValueLeft, i);
    hit(at(PAD + LABEL_W + VALUE_W / 3.0f, y), at(PAD + LABEL_W + VALUE_W * 2.0f / 3.0f, y + BOX_H),
        HitKind::ValueMid, i);
    hit(at(PAD + LABEL_W + VALUE_W * 2.0f / 3.0f, y), box_b, HitKind::ValueRight, i);
    draw->AddRectFilled(box_a, box_b, is_selected ? IM_COL32(41, 66, 118, 255) : IM_COL32(26, 41, 77, 255),
                        6.0f * u);
    if (is_selected)
      draw->AddRect(box_a, box_b, gold, 6.0f * u, 0, std::max(1.0f, 2.0f * u));
    // Arrows where Left / Right change the value
    if (is_selected && options[i] != Option::Mapping && options[i] != Option::Quit)
    {
      const float mid = y + BOX_H * 0.5f, s = 5.0f;
      const float lx = PAD + LABEL_W + 10.0f, rx = PAD + LABEL_W + VALUE_W - 10.0f;
      draw->AddTriangleFilled(at(lx, mid), at(lx + s, mid - s), at(lx + s, mid + s), gold);
      draw->AddTriangleFilled(at(rx, mid), at(rx - s, mid - s), at(rx - s, mid + s), gold);
    }
    const bool confirm = (options[i] == Option::LoadState && s_load_confirm) ||
                         (options[i] == Option::Language && s_restart_confirm) ||
                         (options[i] == Option::Quit && s_quit_confirm);
    draw->AddText(ui, px(TEXT), at(PAD + LABEL_W + 22.0f, text_y), confirm ? gold : white,
                  row.value.c_str());
    if (is_selected)
      draw->AddText(ui, px(SMALL), at(PAD, footer_y - 3.0f - desc_height(u)), white, row.description, nullptr,
                    CONTENT_W * u);
    y += BOX_H + ROW_GAP;
  }

  // Footer: the controls for the selected row
  draw->AddRectFilled(at(PAD, footer_y), at(PAD + CONTENT_W, footer_y + 1.0f), IM_COL32(255, 255, 255, 40));
  draw->AddText(ui, px(SMALL), at(PAD, footer_y + 9.0f), dim, hint.c_str());
}
}  // namespace
#endif

// The start's shader preparation (video.cpp VideoPrepareShaders): a progress bar over the black window while
// Aurora compiles the pipelines it knows the game uses (the packaged initial_pipeline_cache.db and the player's
// own cache), so the game's first scenes don't draw with pieces missing (issue #34: the Valuan gate came in
// late on an AYN Thor). Video thread, before the game's thread starts.
void MenuShaderProgress(unsigned width, unsigned height, unsigned done, unsigned total, bool touch)
{
#ifdef SKIES_STANDALONE_AURORA
  if (width == 0 || height == 0)
    return;
  OverlayInit();
  ImGuiIO& io = ImGui::GetIO();
  io.DisplaySize = ImVec2(static_cast<float>(width), static_cast<float>(height));
  io.DeltaTime = 1.0f / 60.0f;
  ImGui::NewFrame();
  const float unit = std::max(1.0f, static_cast<float>(height) / 720.0f);
  ImDrawList* draw = ImGui::GetForegroundDrawList();
  ImFont* ui = s_ui_font ? s_ui_font : ImGui::GetFont();
  ImFont* title = s_title_font ? s_title_font : ui;
  const float cx = static_cast<float>(width) / 2.0f, cy = static_cast<float>(height) / 2.0f;
  const auto centred = [&](ImFont* font, float size, float y, ImU32 colour, const char* text) {
    const float w = font->CalcTextSizeA(size, FLT_MAX, 0.0f, text).x;
    draw->AddText(font, size, ImVec2(std::floor(cx - w / 2.0f), std::floor(y)), colour, text);
  };
  centred(title, std::floor(24.0f * unit), cy - 52.0f * unit, IM_COL32(242, 242, 242, 255), "Preparing shaders");
  const float bar_w = std::min(static_cast<float>(width) * 0.6f, 520.0f * unit), bar_h = std::floor(8.0f * unit);
  const ImVec2 bar0(std::floor(cx - bar_w / 2.0f), std::floor(cy - bar_h / 2.0f));
  const ImVec2 bar1(bar0.x + bar_w, bar0.y + bar_h);
  const float part = total ? std::clamp(static_cast<float>(done) / static_cast<float>(total), 0.0f, 1.0f) : 0.0f;
  draw->AddRectFilled(bar0, bar1, IM_COL32(255, 255, 255, 40), bar_h / 2.0f);
  if (part > 0.0f)
    draw->AddRectFilled(bar0, ImVec2(bar0.x + bar_w * part, bar1.y), IM_COL32(255, 230, 140, 255), bar_h / 2.0f);
  char count[64];
  std::snprintf(count, sizeof(count), "%u of %u", done, total);
  centred(ui, std::floor(15.0f * unit), cy + 16.0f * unit, IM_COL32(242, 242, 242, 200), count);
  centred(ui, std::floor(14.0f * unit), cy + 44.0f * unit, IM_COL32(242, 242, 242, 140),
          touch ? "Tap to skip" : "Press any button to skip");
  ImGui::Render();
  Sink(ImGui::GetDrawData());
  s_overlay_shown = true;
#else
  (void)width, (void)height, (void)done, (void)total, (void)touch;
#endif
}

// The preparation's bar taken off (video thread, the game's thread not started yet)
void MenuShaderProgressEnd()
{
#ifdef SKIES_STANDALONE_AURORA
  aurora_backend_set_overlay(nullptr, 0, nullptr, 0, nullptr, 0, 0.0f, 0.0f);
  s_overlay_shown = false;
#endif
}

void MenuFrame()
{
  const Clock::time_point now = Clock::now();
  // The pictures presented, real and in-between (issue #35: the counter said 30 with 60 fps on, where the
  // Dolphin build's counted every picture; issue #24: over the display's rate at FrameMode 2)
  s_fps_frames += VideoTakePicturesShown();
  if (s_fps_since == Clock::time_point{})
    s_fps_since = now;
  const double elapsed = std::chrono::duration<double>(now - s_fps_since).count();
  if (elapsed >= 1.0)
  {
    s_fps = s_fps_frames / elapsed;
    s_fps_frames = 0;
    s_fps_since = now;
    VideoSetTitleFps(s_fps);
  }
#ifdef SKIES_STANDALONE_AURORA
  // The menu's tap areas only while it's open (the returns below skip drawing it): a tap on the game
  // afterwards isn't the menu's
  if (s_mode != Mode::Open)
  {
    std::lock_guard lk(s_hits_lock);
    s_hits.clear();
  }
  unsigned width = 0, height = 0;
  if (!VideoSurfaceSize(&width, &height) || width == 0 || height == 0)
    return;
  const bool show_fps = Get(SHOW_FPS) != 0;
  const bool minimap = MinimapUpdate(s_mode != Mode::Open);
  const bool anything = s_mode == Mode::Open || !s_messages.empty() || show_fps || minimap;
  if (!anything)
  {
    if (s_overlay_shown)
    {
      VideoPost([width, height] {
        aurora_backend_set_overlay(nullptr, 0, nullptr, 0, nullptr, 0, static_cast<float>(width),
                                   static_cast<float>(height));
      });
      s_overlay_shown = false;
    }
    return;
  }
  OverlayInit();
  ImGuiIO& io = ImGui::GetIO();
  io.DisplaySize = ImVec2(static_cast<float>(width), static_cast<float>(height));
  const float dt = s_last_frame == Clock::time_point{} ?
                       1.0f / 60.0f :
                       std::chrono::duration<float>(now - s_last_frame).count();
  s_last_frame = now;
  io.DeltaTime = std::clamp(dt, 1.0f / 1000.0f, 0.5f);
  ImGui::NewFrame();
  // Messages and the counter sized to the picture's height, as the menu
  const float unit = std::max(1.0f, static_cast<float>(height) / 720.0f);
  if (minimap)
    MinimapDraw(s_ui_font ? s_ui_font : ImGui::GetFont(), show_fps);
  DrawMessages(unit);
  if (show_fps)
    DrawFps(unit);
  if (s_mode == Mode::Open)
    Draw(1.0f);
  ImGui::Render();
  Sink(ImGui::GetDrawData());
  s_overlay_shown = true;
#endif
}
}  // namespace host
