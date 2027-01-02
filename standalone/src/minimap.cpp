// The world map's minimap and fast travel ([Skies] Minimap, MinimapPlaces, FastTravel; the in-game menu's
// Gameplay tab). Nothing here changes the game's code: it reads the game's variables, draws through the menu's
// overlay, and fast travel writes the ship's position.
//
// The minimap: while sailing, the map of the game's own world map menu in the top right corner (the compass
// has the bottom right one) with the ship on it, decoded from the player's disc (field/sekai200.mld ..
// sekai216.mld, one per stage of the story: three 256x256 CMPR textures). The ship is put where the world map
// menu puts it (fn_800EDF04 in the European game), the places the player knows are the map view's pins, and the
// squares the player hasn't sailed to yet are covered as the map view covers them. It shows while the compass is
// shown and the camera follows the ship, so battles, cutscenes and the world map's menus hide it. The map is read
// from the disc and decoded on a thread of its own, and shows once it's ready.
//
// Fast travel ([Skies] FastTravel, off by default): in the map view (Z, Map), Y on a known place moves the ship to
// just short of it.
//
// The addresses were read in each of the three games (the small-data ones matched by the code around each European
// use, the save data's by the code that builds its address).
// SPDX-License-Identifier: GPL-3.0-or-later
#include "minimap.h"

#ifdef __ANDROID__
#include <jni.h>
#include <mutex>
#endif

#include <algorithm>
#include <array>
#include <bit>
#include <cfloat>
#include <cmath>
#include <cstring>
#include <memory>
#include <fstream>
#include <future>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

#include <imgui.h>

#include "dreamcast/DiscIO/SkiesUncensorConvert.h"
#include "gxruntime/aurora_backend.h"
#include "minimap_logo.inc"

extern "C" void aurora_backend_set_overlay_texture(uint32_t id, uint32_t width, uint32_t height, const uint8_t* rgba);

namespace host
{
namespace
{
constexpr u16 PAD_BUTTON_Y = 0x0800;

struct RegionAddress
{
  u32 usa;
  u32 europe;
  u32 japan;
  operator u32() const
  {
    const u8 code = DiscHeader()[3];
    return code == 'P' ? europe : code == 'J' ? japan : usa;
  }
};

const RegionAddress GAME_MODE{0x803475CC, 0x8034ACEC, 0x80347048};  // 6 = field / world map
const RegionAddress MAP_ID{0x80311AC4, 0x80315154, 0x80311544};     // 0x63 = the world map
constexpr u32 WORLD_MAP = 0x63;
// The field camera object's look-at point: on the world map, the ship
const RegionAddress FIELD_CAMERA_LOOK_AT{0x80302F3C, 0x803065BC, 0x803029BC};
// The camera manager: +8 points at the eye it copies, the field camera object's while sailing; the world map's
// own menus (Z: Map, To the bridge, Save; X: the party menu) and its map view switch it to their own camera,
// though the compass's task stays
const RegionAddress CAMERA_MANAGER{0x80311970, 0x80314FF0, 0x803113F0};
const RegionAddress FIELD_CAMERA_EYE{0x80302F94, 0x80306614, 0x80302A14};
// The compass's task (its first word is its function, fn_8016CBA8 in the European game) and the ship's object
// (a Ninja object: position, angles, scale), both small-data pointers (European game: r13 - 0x7630, r13 - 0x7278; USA
// and Japanese: r13 - 0x7670, r13 - 0x72D0)
const RegionAddress COMPASS_FN{0x8016C204, 0x8016CBA8, 0x8016C1E4};
const RegionAddress COMPASS_SLOT{0x803470B0, 0x8034A7B0, 0x80346B30};
const RegionAddress SHIP_SLOT{0x80347450, 0x8034AB68, 0x80346ED0};
const RegionAddress ENCOUNTER{0x803473DC, 0x8034AAF4, 0x80346E5C};
const RegionAddress PARTY_MENU{0x803473E4, 0x8034AAFC, 0x80346E64};
const RegionAddress FIELD_BUSY{0x80347444, 0x8034AB5C, 0x80346EC4};
const RegionAddress FADE{0x80347508, 0x8034AC20, 0x80346F88};
constexpr u32 TASK_STATE = 25;       // the compass task's byte: 1 = shown (2 = going)
// The compass task's +0x24 points at its state; the state's byte +1 is set while the game hides the compass (in
// scenes): it draws the compass only while it's 0 (fn_8016C36C)
constexpr u32 COMPASS_STATE = 0x24;
constexpr u32 COMPASS_HIDDEN = 1;
constexpr u32 SHIP_POSITION = 0x38;
constexpr u32 SHIP_YAW = 0x48;
constexpr u32 SHIP_SCALE = 0x50;

// The game patch's ws_config and ws_hud_aspect (patches/game/widescreen.c): where the HUD sits on a wide
// picture (0 = the picture's edges, an aspect = the edges of a centred area that wide, < 0 = 4:3)
constexpr u32 WS_CONFIG = 0x80002A00;
constexpr u32 WS_CONFIG_MAGIC = 0x57534346;  // 'WSCF'
constexpr u32 WS_HUD_ASPECT = 0x80002E9C;

// The world map menu's map: 448x384, made of three 256x256 textures, each holding two 224x128 strips (the top
// one the map's left half of a row, the bottom one its right half): ts0041N0, ts0041N1, ts0041N2 for row 0, 1,
// 2, where N is the stage's own drawing of the map
constexpr int MAP_WIDTH = 448;
constexpr int MAP_HEIGHT = 384;
constexpr int MAP_ROWS = 3;
constexpr std::string_view MAP_TEXTURE_PREFIX = "ts0041";
constexpr int CRESCENT_ISLE = 20;  // its number among the places (the order of their names in english.sot)
// How the map covers the world (fn_800EDF04), by how much of it the story has opened: world units per map
// pixel, and the map pixel of the world's origin
struct MapProjection
{
  float scale;
  float origin_x;
  float origin_y;
};
constexpr std::array<MapProjection, 3> PROJECTIONS{
    MapProjection{18.0f, 200.0f, 320.0f}, MapProjection{28.0f, 264.0f, 256.0f}, MapProjection{37.0f, 232.0f, 256.0f}};
constexpr int WHOLE_WORLD = 2;
// On the whole world's map the world wraps north to south: the map's bottom shows z in (-7200, -4800), moved up
// by 14400
constexpr float WRAP_LOW = -7200.0f;
constexpr float WRAP_HIGH = -4800.0f;
constexpr float WRAP = 14400.0f;

// The world map's own data (r13 - 0x78CC, USA and Japanese r13 - 0x790C; set up by fn_800EEBA0 as the world map loads):
// the map's stage (1-3), the cursor (the magnifier, 640x480 screen units), the number of its sekai2NN.mld and that
// file's stage, and a byte per place: 1 = the player knows it, so it has a pin
const RegionAddress WORLD_MAP_SLOT{0x80346E14, 0x8034A514, 0x80346894};
const RegionAddress WORLD_MAP_FN{0x800EDB70, 0x800EE1B0, 0x800EDB60};
constexpr u32 WM_STAGE = 0x0;
constexpr u32 WM_CURSOR_X = 0xC;
constexpr u32 WM_CURSOR_Y = 0x10;
constexpr u32 WM_VARIANT = 0x38;
constexpr u32 WM_ENTRY_STAGE = 0x44;
constexpr u32 WM_KNOWN = 0x314;
constexpr u32 WM_SIZE = 0x334 + 8 * 29;
constexpr u32 MAP_VIEW_BEFORE_SLOT = 0x10;  // a word this far before the pointer is 1 while the map view is open
// The tables behind it: an entry per sekai2NN.mld (its stage, halfword, then a pointer to its file name), then
// the places' map points per stage (29 x, y float pairs, -1 = no place on that map).
constexpr int VARIANTS = 17;
constexpr int PLACES = 29;
const RegionAddress MAP_TABLES{0x802E3E68, 0x802E2A40, 0x802E3988};
constexpr u32 MAP_TABLE_ENTRY = 8;
constexpr u32 PLACE_TABLE = MAP_TABLE_ENTRY * VARIANTS;
constexpr u32 PLACE_TABLE_STAGE = 8 * PLACES;
constexpr std::string_view FIRST_MAP_FILE = "/field/sekai200.mld";
constexpr std::size_t MAP_FILE_COMMON = 13;  // "/field/sekai2"
// The save data's story part, where fn_800EEBA0 reads which sekai2NN.mld it is (a byte at +6), and its event
// flags (a bit array at +0x120, lowest bit first). Place i is known when flag 1280 + i is set and the stage's
// map has a point for it, with fn_800EF634's exceptions: before map 15 place 26 is left out, from map 15 on
// places 3 and 4, and place 5 once the flag word at +0x30 has bit 0x08000000.
const RegionAddress STORY{0x80310A1C, 0x8031409C, 0x8031049C};
constexpr u32 STORY_VARIANT = 6;
constexpr u32 STORY_FLAGS = 0x120;
constexpr u32 PLACE_FLAG = 1280;
constexpr u32 PLACE_5_WORD = 0x30;
constexpr u32 PLACE_5_HIDDEN = 0x08000000;
// The squares the player has sailed to: flag 0x520 + i, the map in 14 x 12 squares of 32 x 32 pixels, i = 0 the
// bottom right one, then leftwards and up a row after 14 (fn_800EEBA0 copies them so for the map view, which covers
// the others)
constexpr u32 SEEN_FLAG = 0x520;
constexpr int SQUARE = 32;
constexpr int SQUARE_COLUMNS = MAP_WIDTH / SQUARE;
constexpr int SQUARE_ROWS = MAP_HEIGHT / SQUARE;

// The map view draws the map from (36, 52); fn_800EF570 picks the first known place whose pin, 8 above its
// point, is within 16 of the cursor either way
constexpr float MAP_SCREEN_X = 36.0f;
constexpr float MAP_SCREEN_Y = 52.0f;
constexpr float PIN_LIFT = 8.0f;
constexpr float PIN_REACH = 16.0f;
// The ship arrives this far short of the place, on the side it came from, facing it, at the height it was
// flying at (the places' own points sit on their islands or in their rocks)
constexpr float ARRIVE_SHORT = 700.0f;

struct Place
{
  int id;
  float x, y;  // map pixels
};

struct MapState
{
  int variant = 0;  // sekai200.mld + variant
  int stage = WHOLE_WORLD;
  u32 data = 0;  // the world map's own data, 0 if it isn't there
  std::vector<Place> places;
  std::array<bool, SQUARE_COLUMNS * SQUARE_ROWS> covered{};  // row by row from the top left
};

// What the last MinimapUpdate found to draw
struct Shown
{
  bool map = false;
  bool hint = false;
  float x = 0.0f, z = 0.0f;
  u32 yaw = 0;  // Ninja angle, 0x10000 = 360 degrees
  float hud_aspect = 0.0f;
  MapState state;
};
Shown s_shown;

bool s_y_down = false;

bool Enabled(const char* key, int fallback = 1)
{
  return SettingGet(SettingFile::Main, "Skies", key, fallback) != 0;
}

// An address the game could use as a pointer to size bytes (RamPtr takes any segment)
bool InRam(u32 address, u32 size)
{
  return address >= 0x80000000u && address < 0x80000000u + RAM_SIZE && size <= 0x80000000u + RAM_SIZE - address;
}

float ReadFloat(u32 address)
{
  return std::bit_cast<float>(Read32(address));
}

bool OnWorldMap()
{
  return Read32(GAME_MODE) == 6 && Read32(MAP_ID) == WORLD_MAP;
}

bool CompassAt(u32 slot)
{
  if (!InRam(slot, 4))
    return false;
  const u32 task = Read32(slot);
  return InRam(task, TASK_STATE + 1) && Read32(task) == COMPASS_FN;
}

// An object at scale 1 with a finite position
bool ShipObjectAt(u32 slot)
{
  if (!InRam(slot, 4))
    return false;
  const u32 ship = Read32(slot);
  if ((ship & 3) != 0 || !InRam(ship, SHIP_SCALE + 12))
    return false;
  for (u32 i = 0; i < 3; ++i)
  {
    if (ReadFloat(ship + SHIP_SCALE + 4 * i) != 1.0f || !std::isfinite(ReadFloat(ship + SHIP_POSITION + 4 * i)))
      return false;
  }
  return true;
}

// The ship: that, and the field camera looks at it
bool ShipAt(u32 slot)
{
  if (!ShipObjectAt(slot))
    return false;
  const u32 ship = Read32(slot);
  return std::abs(ReadFloat(ship + SHIP_POSITION) - ReadFloat(FIELD_CAMERA_LOOK_AT)) < 200.0f &&
         std::abs(ReadFloat(ship + SHIP_POSITION + 8) - ReadFloat(FIELD_CAMERA_LOOK_AT + 8)) < 200.0f;
}

bool WorldMapAt(u32 slot)
{
  if (!InRam(slot, 4))
    return false;
  const u32 data = Read32(slot);
  if (!InRam(data, WM_SIZE))
    return false;
  const u32 stage = Read32(data + WM_STAGE);
  return stage >= 1 && stage <= PROJECTIONS.size() && Read16(data + WM_VARIANT) < VARIANTS &&
         Read16(data + WM_ENTRY_STAGE) == stage;
}

bool MapTablesAt(u32 tables)
{
  if (!InRam(tables, PLACE_TABLE + PLACE_TABLE_STAGE * static_cast<u32>(PROJECTIONS.size())))
    return false;
  for (u32 i = 0; i < VARIANTS; ++i)
  {
    const u32 stage = Read16(tables + MAP_TABLE_ENTRY * i);
    const u32 name = Read32(tables + MAP_TABLE_ENTRY * i + 4);
    if (stage < 1 || stage > PROJECTIONS.size() || !InRam(name, static_cast<u32>(FIRST_MAP_FILE.size())) ||
        std::memcmp(RamPtr(name, MAP_FILE_COMMON), FIRST_MAP_FILE.data(), MAP_FILE_COMMON) != 0)
    {
      return false;
    }
  }
  return true;
}

bool ReadMap(MapState* map)
{
  map->places.clear();
  const u32 tables = MAP_TABLES;
  const u32 variant = Read8(STORY + STORY_VARIANT);
  if (variant >= VARIANTS || !MapTablesAt(tables))
    return false;
  map->variant = static_cast<int>(variant);
  // Artwork follows the chapter. The ship, pins and exploration flags use the active chart.
  const u8 chart = Read8(STORY + 0x30);
  if (chart >= PROJECTIONS.size())
    return false;
  map->stage = chart;
  map->data = WorldMapAt(WORLD_MAP_SLOT) ? Read32(WORLD_MAP_SLOT) : 0;

  const u32 points = tables + PLACE_TABLE + PLACE_TABLE_STAGE * static_cast<u32>(map->stage);
  const u32 flags = STORY + STORY_FLAGS;
  const auto flag = [flags](u32 n) { return (Read32(flags + 4 * (n >> 5)) >> (n & 31) & 1) != 0; };
  for (u32 i = 0; i < PLACES; ++i)
  {
    const float x = ReadFloat(points + 8 * i), y = ReadFloat(points + 8 * i + 4);
    bool known = flag(PLACE_FLAG + i) && x >= 0.0f && y >= 0.0f;
    if (variant < 15 ? i == 26 : (i == 3 || i == 4))
      known = false;
    if (i == 5 && (Read32(flags + PLACE_5_WORD) & PLACE_5_HIDDEN) != 0)
      known = false;
    if (known && x <= MAP_WIDTH && y <= MAP_HEIGHT)
      map->places.push_back({static_cast<int>(i), x, y});
  }
  for (int i = 0; i < SQUARE_COLUMNS * SQUARE_ROWS; ++i)
    map->covered[SQUARE_COLUMNS * SQUARE_ROWS - 1 - i] = !flag(SEEN_FLAG + static_cast<u32>(i));
  return true;
}

// A map task can still exist during a transition. Check the live event and
// encounter state before displaying the sailing chart or accepting a jump.
bool SailingBlocked()
{
  constexpr u32 event = 0x43F;
  return Read8(STORY + 0x11) == 2 || (Read32(STORY + STORY_FLAGS + 4 * (event / 32)) & (1u << (event % 32))) ||
         Read32(ENCOUNTER) || Read32(FADE) == 1;
}

bool ReadSailing(Shown* shown)
{
  if (Read32(CAMERA_MANAGER + 8) != FIELD_CAMERA_EYE || SailingBlocked() || Read32(PARTY_MENU) ||
      Read32(FIELD_BUSY) ||
      !CompassAt(COMPASS_SLOT) || Read8(Read32(COMPASS_SLOT) + TASK_STATE) != 1)
    return false;
  const u32 compass = Read32(COMPASS_SLOT);
  if (!InRam(compass, COMPASS_STATE + 4))
    return false;
  const u32 state = Read32(compass + COMPASS_STATE);
  if (!InRam(state, COMPASS_HIDDEN + 1) || Read8(state + COMPASS_HIDDEN) != 0 ||
      !ShipAt(SHIP_SLOT) || !ReadMap(&shown->state))
    return false;
  const u32 ship = Read32(SHIP_SLOT);
  shown->x = ReadFloat(ship + SHIP_POSITION);
  shown->z = ReadFloat(ship + SHIP_POSITION + 8);
  shown->yaw = Read32(ship + SHIP_YAW) & 0xFFFF;
  shown->hud_aspect = Read32(WS_CONFIG) == WS_CONFIG_MAGIC ? ReadFloat(WS_HUD_ASPECT) : -1.0f;
  if (!std::isfinite(shown->hud_aspect))
    shown->hud_aspect = 0.0f;
  return true;
}

// ---- fast travel ---------------------------------------------------------------------------------------

// Map view has its own camera. Resolve the ship from the disc's exact slot, even on a fresh
// load with the corner map disabled. Never use a nearby object for writes.
u32 TravelShip()
{
  return ShipObjectAt(SHIP_SLOT) ? Read32(SHIP_SLOT) : 0;
}

// The known place under the map view's cursor; false when there's none or the map view isn't open
bool PlaceUnderCursor(MapState* map, Place* place)
{
  if (!OnWorldMap() || SailingBlocked() || TravelShip() == 0 || !ReadMap(map) || map->data == 0 ||
      Read32(WORLD_MAP_SLOT - MAP_VIEW_BEFORE_SLOT) != 1 ||
      Read32(map->data + WM_STAGE) != static_cast<u32>(map->stage + 1) ||
      Read16(map->data + WM_VARIANT) != map->variant)
  {
    return false;
  }
  // The quick menu itself holds FIELD_BUSY while the map accepts input.
  // The active bit also covers the opening and closing fades. Only the running cursor accepts Y.
  const u32 task = Read32(WORLD_MAP_SLOT + 4);
  if (!InRam(task, 0x28) || Read32(task) != WORLD_MAP_FN || Read8(task + TASK_STATE) != 2 ||
      Read32(task + 0x24) != map->data)
  {
    return false;
  }
  const float cx = static_cast<float>(static_cast<s32>(Read32(map->data + WM_CURSOR_X)));
  const float cy = static_cast<float>(static_cast<s32>(Read32(map->data + WM_CURSOR_Y)));
  for (const Place& p : map->places)
  {
    if (Read8(map->data + WM_KNOWN + p.id) == 1 && std::abs(p.x + MAP_SCREEN_X - cx) < PIN_REACH &&
        std::abs(p.y + MAP_SCREEN_Y - PIN_LIFT - cy) < PIN_REACH)
    {
      *place = p;
      return true;
    }
  }
  return false;
}

void TravelTo(const MapState& map, const Place& place)
{
  const u32 ship = TravelShip();
  const MapProjection& projection = PROJECTIONS[map.stage];
  const float place_x = (projection.origin_x - place.x) * projection.scale;
  float place_z = (projection.origin_y - place.y) * projection.scale;
  if (map.stage == WHOLE_WORLD && place_z > WRAP_LOW + WRAP)
    place_z -= WRAP;
  float away_x = ReadFloat(ship + SHIP_POSITION) - place_x;
  float away_z = ReadFloat(ship + SHIP_POSITION + 8) - place_z;
  const double length = std::hypot(static_cast<double>(away_x), static_cast<double>(away_z));
  if (length < 1.0f)
  {
    away_x = 0.0f;
    away_z = 1.0f;
  }
  else
  {
    away_x = static_cast<float>(away_x / length);
    away_z = static_cast<float>(away_z / length);
  }
  const float x = place_x + away_x * ARRIVE_SHORT;
  const float z = place_z + away_z * ARRIVE_SHORT;
  // Ninja angles: the ship's forward is (sin, cos) of its yaw; the high half counts whole turns
  const float angle = std::atan2(-away_x, -away_z);
  const u32 yaw = static_cast<u32>(std::lround(angle * (65536.0f / 6.28318530718f))) & 0xFFFF;
  Write32(ship + SHIP_POSITION, std::bit_cast<u32>(x));
  Write32(ship + SHIP_POSITION + 8, std::bit_cast<u32>(z));
  Write32(ship + SHIP_YAW, (Read32(ship + SHIP_YAW) & 0xFFFF0000u) | yaw);
  Log("[minimap] fast travel to place %d: ship at %.0f, %.0f\n", place.id, x, z);
}

// ---- the textures -----------------------------------------------------------------------------------------

u32 Word(const std::vector<u8>& d, std::size_t p)
{
  return p + 4 <= d.size() ? static_cast<u32>(d[p]) << 24 | static_cast<u32>(d[p + 1]) << 16 |
                                 static_cast<u32>(d[p + 2]) << 8 | d[p + 3] :
                             0;
}

u16 Half(const std::vector<u8>& d, std::size_t p)
{
  return p + 2 <= d.size() ? static_cast<u16>(d[p] << 8 | d[p + 1]) : 0;
}

// Finds a map texture (MAP_TEXTURE_PREFIX, any digit, then row) in an MLD's texture archive (tools/uncensor/mldsplice.py: the header's
// fifth word points at a count and 0x2C-byte records, name first and size at +0x28; the textures
// follow, 32-byte aligned in field files), and returns where its CMPR pixels start, or 0.
std::size_t FindCmprTexture(const std::vector<u8>& d, int row, int width, int height,
                            std::string_view exact = {}, u8 format = 0x0E)
{
  const u32 table = Word(d, 16);
  const u32 count = Word(d, table);
  if (table == 0 || count == 0 || count > 4096 || table + 4 + 0x2Cull * count > d.size())
    return 0;
  std::size_t data = table + 4 + 0x2Cull * count;
  const auto magic = [&](std::size_t p) {
    return p + 4 <= d.size() &&
           (std::memcmp(&d[p], "GCIX", 4) == 0 || std::memcmp(&d[p], "GBIX", 4) == 0 ||
            std::memcmp(&d[p], "GVRT", 4) == 0);
  };
  if (!magic(data))
    data = (data + 31) & ~std::size_t{31};
  for (u32 i = 0; i < count; ++i)
  {
    const std::size_t record = table + 4 + 0x2Cull * i;
    const std::size_t size = Word(d, record + 0x28);
    const char* record_name = reinterpret_cast<const char*>(&d[record]);
    const std::string_view entry(record_name, strnlen(record_name, 0x20));
    if (!exact.empty() ? entry == exact :
                         entry.size() == MAP_TEXTURE_PREFIX.size() + 2 &&
                             entry.starts_with(MAP_TEXTURE_PREFIX) && entry.back() == '0' + row)
    {
      for (std::size_t p = data; p + 16 <= std::min(d.size(), data + 0x40); p += 4)
      {
        if (std::memcmp(&d[p], "GVRT", 4) != 0)
          continue;
        const std::size_t pixels = p + 16;
        // Format 0x0E is CMPR (GameCube DXT1), 0x05 RGB5A3
        if (d[p + 11] != format || Half(d, p + 12) != width || Half(d, p + 14) != height ||
            pixels + static_cast<std::size_t>(width) * height / 2 > d.size())
        {
          return 0;
        }
        return pixels;
      }
      return 0;
    }
    data += size;
  }
  return 0;
}

u32 Rgba565(u16 c)
{
  const u32 r = (c >> 11 & 31) * 255 / 31;
  const u32 g = (c >> 5 & 63) * 255 / 63;
  const u32 b = (c & 31) * 255 / 31;
  return r | g << 8 | b << 16 | 0xFF000000u;
}

u32 Mix(u32 a, u32 b, u32 wa, u32 wb)
{
  u32 out = 0;
  for (u32 shift = 0; shift < 32; shift += 8)
  {
    const u32 ca = a >> shift & 0xFF;
    const u32 cb = b >> shift & 0xFF;
    out |= (ca * wa + cb * wb) / (wa + wb) << shift;
  }
  return out;
}

// Decodes a CMPR texture (8x8 tiles of four 4x4 DXT1 blocks, big-endian) into RGBA8 pixels, with
// the texture's pixel (tx, ty) going to out[(oy + ty - y0) * stride + ox + tx - x0] for the
// part x0 <= tx < x1, y0 <= ty < y1.
void DecodeCmprPart(const u8* src, int width, int height, int x0, int y0, int x1, int y1, int ox,
                    int oy, std::vector<u32>* out, int stride = MAP_WIDTH)
{
  for (int ty = 0; ty < height; ty += 8)
  {
    for (int tx = 0; tx < width; tx += 8)
    {
      for (int sub = 0; sub < 4; ++sub, src += 8)
      {
        const int bx = tx + (sub & 1) * 4;
        const int by = ty + (sub >> 1) * 4;
        const u16 c0 = static_cast<u16>(src[0] << 8 | src[1]);
        const u16 c1 = static_cast<u16>(src[2] << 8 | src[3]);
        const u32 bits = static_cast<u32>(src[4]) << 24 | static_cast<u32>(src[5]) << 16 |
                         static_cast<u32>(src[6]) << 8 | src[7];
        std::array<u32, 4> colors;
        colors[0] = Rgba565(c0);
        colors[1] = Rgba565(c1);
        if (c0 > c1)
        {
          colors[2] = Mix(colors[0], colors[1], 2, 1);
          colors[3] = Mix(colors[0], colors[1], 1, 2);
        }
        else
        {
          colors[2] = Mix(colors[0], colors[1], 1, 1);
          colors[3] = 0;
        }
        for (int y = 0; y < 4; ++y)
        {
          for (int x = 0; x < 4; ++x)
          {
            const int px = bx + x;
            const int py = by + y;
            if (px < x0 || px >= x1 || py < y0 || py >= y1)
              continue;
            const u32 index = bits >> (30 - 2 * (y * 4 + x)) & 3;
            (*out)[static_cast<std::size_t>(oy + py - y0) * stride + ox + px - x0] =
                colors[index];
          }
        }
      }
    }
  }
}

// The overlay's texture IDs (menu.cpp's Sink counts ImGui's own up from 1)
constexpr u32 TEXTURE_MAP = 0x534B0001;
constexpr u32 TEXTURE_PIN = 0x534B0002;
constexpr u32 TEXTURE_LOGO = 0x534B0003;
constexpr u32 TEXTURE_COVER = 0x534B0004;

// RGB5A3 (4x4 tiles, big-endian: 1rrrrrgggggbbbbb opaque, else 0aaarrrrggggbbbb) into RGBA8
void DecodeRgb5a3(const u8* src, int width, int height, std::vector<u32>* out)
{
  out->assign(static_cast<std::size_t>(width) * height, 0);
  for (int ty = 0; ty < height; ty += 4)
  {
    for (int tx = 0; tx < width; tx += 4)
    {
      for (int y = 0; y < 4; ++y)
      {
        for (int x = 0; x < 4; ++x, src += 2)
        {
          const u32 v = static_cast<u32>(src[0] << 8 | src[1]);
          const u32 c = (v & 0x8000) != 0 ?
                            (v >> 10 & 31) * 255 / 31 | ((v >> 5 & 31) * 255 / 31) << 8 | ((v & 31) * 255 / 31) << 16 |
                                0xFF000000u :
                            (v >> 8 & 15) * 17 | ((v >> 4 & 15) * 17) << 8 | ((v & 15) * 17) << 16 |
                                ((v >> 12 & 7) * 255 / 7) << 24;
          if (tx + x < width && ty + y < height)
            (*out)[static_cast<std::size_t>(ty + y) * width + tx + x] = c;
        }
      }
    }
  }
}

// The map view's pin (ts004003, 128x128 CMPR, the same in every stage's file): its head, needle and shadow are
// this part of the texture, the needle's tip at PIN_TIP in it
constexpr std::string_view PIN_TEXTURE = "ts004003";
constexpr int PIN_X0 = 112, PIN_Y0 = 62, PIN_W = 16, PIN_H = 19;
constexpr float PIN_TIP_X = 1.5f, PIN_TIP_Y = 16.5f;
// The parchment the map view covers a square with (ts004000, 32x32 RGB5A3)
constexpr std::string_view COVER_TEXTURE = "ts004000";

// A stage's textures, read and decoded on a thread of its own (the file is up to a few hundred KB, AKLZ-packed):
// the game's thread takes them when they're ready
struct Decoded
{
  int variant = -1;
  std::vector<u32> map, pin, cover;
  std::string message;  // logged by the game's thread
};

Decoded Decode(int variant, const std::string& path)
{
  Decoded out;
  out.variant = variant;
  const std::string name = "sekai" + std::to_string(200 + variant) + ".mld";
  std::vector<u8> file, data;
  std::ifstream input(path, std::ios::binary | std::ios::ate);
  const std::streamoff size = input.tellg();
  if (size > 0 && size <= RAM_SIZE)
    file.resize(static_cast<std::size_t>(size));
  if (file.empty() || !input.seekg(0).read(reinterpret_cast<char*>(file.data()), size) ||
      !DiscIO::SkiesUncensor::AklzDecompress(file.data(), file.size(), &data))
  {
    out.message = "[minimap] can't read field/" + name + "\n";
    return out;
  }
  std::vector<u32> pixels(static_cast<std::size_t>(MAP_WIDTH) * MAP_HEIGHT, 0);
  for (int row = 0; row < MAP_ROWS; ++row)
  {
    const std::size_t start = FindCmprTexture(data, row, 256, 256);
    if (start == 0)
    {
      out.message = "[minimap] no world map in field/" + name + "\n";
      return out;
    }
    DecodeCmprPart(&data[start], 256, 256, 0, 0, 224, 128, 0, row * 128, &pixels);
    DecodeCmprPart(&data[start], 256, 256, 0, 128, 224, 256, 224, row * 128, &pixels);
  }
  out.map = std::move(pixels);
  if (const std::size_t start = FindCmprTexture(data, 0, 128, 128, PIN_TEXTURE); start != 0)
  {
    out.pin.assign(PIN_W * PIN_H, 0);
    DecodeCmprPart(&data[start], 128, 128, PIN_X0, PIN_Y0, PIN_X0 + PIN_W, PIN_Y0 + PIN_H, 0, 0, &out.pin, PIN_W);
  }
  if (const std::size_t start = FindCmprTexture(data, 0, SQUARE, SQUARE, COVER_TEXTURE, 0x05);
      start != 0 && start + SQUARE * SQUARE * 2 <= data.size())
  {
    DecodeRgb5a3(&data[start], SQUARE, SQUARE, &out.cover);
  }
  out.message = "[minimap] world map field/" + name + "\n";
  return out;
}

// The stage asked for last, and whether its textures are up; the pin, the cover and the logo once
int s_map_variant = -1;
bool s_map_ready = false, s_pin_ready = false, s_cover_ready = false, s_logo_ready = false;
// A worker owns its path and result. The last future waits on shutdown, before static teardown.
std::future<Decoded> s_decode;

// One snapshot for both displays. Only the game thread reads guest memory.
ImVec2 ShipOnChart()
{
  const MapProjection& projection = PROJECTIONS[s_shown.state.stage];
  float z = s_shown.z;
  if (s_shown.state.stage == WHOLE_WORLD && z > WRAP_LOW && z < WRAP_HIGH)
    z += WRAP;
  return {std::clamp(projection.origin_x - s_shown.x / projection.scale, 0.0f, static_cast<float>(MAP_WIDTH)),
          std::clamp(projection.origin_y - z / projection.scale, 0.0f, static_cast<float>(MAP_HEIGHT))};
}

#ifdef __ANDROID__
// Java receives the art once per chart change, then just the position, heading, cover and pins.
// The application thread never waits on disc I/O or calls into Android's window manager.
using MapPixels = std::vector<jint>;
using MapClock = std::chrono::steady_clock;
struct LowerMap
{
  std::shared_ptr<const MapPixels> pixels;
  int revision = 0;
  u32 task = 0, scene = 0, placement = 0;
  std::array<jfloat, 4 + SQUARE_COLUMNS * SQUARE_ROWS + 2 * PLACES> state{};
  MapClock::time_point updated{};
};
std::shared_ptr<const MapPixels> s_art;
int s_revision = 0;
std::mutex s_lower_lock;
LowerMap s_lower;
MapClock::time_point s_acknowledged{};
std::atomic<bool> s_thor{false};

jint AndroidColor(u32 c)
{
  return static_cast<jint>((c & 0xff00ff00u) | ((c & 255) << 16) | ((c >> 16) & 255));
}

// On foot the guest already selected the floor and drew the explored portion. Read only
// the two bound textures, on the game thread. No room index, discovery flags or disc I/O.
constexpr int AREA_SIDE = 128;
constexpr int AREA_PIXELS = AREA_SIDE * AREA_SIDE;
const RegionAddress AREA_SLOT{0x80346DBC, 0x8034A4BC, 0x8034683C};
const RegionAddress AREA_DRAW{0x800E23B0, 0x800E28B4, 0x800E239C};
const RegionAddress AREA_HIDDEN{0x803473A4, 0x8034AABC, 0x80346E24};
const RegionAddress FIELD_TEXT{0x80346E64, 0x8034A564, 0x803468E4};

struct AreaLayer
{
  const u8* data = nullptr;
  u32 bytes = 0;
};

bool BoundLayer(u32 row, AreaLayer& layer)
{
  const u32 binding = Read32(row + 8);
  if (!(Read32(row + 4) & 0x200000) || !InRam(binding, 16))
    return false;
  const u32 image = Read32(binding + 12);
  if (!InRam(image, 0x24) || Read32(image) == 0xffffffffu ||
      Read32(image + 16) != AREA_SIDE || Read32(image + 20) != AREA_SIDE)
    return false;
  const u32 format = Read32(image + 4);
  if (format != 5 && format != 14)
    return false;
  layer.bytes = format == 5 ? AREA_PIXELS * 2 : AREA_PIXELS / 2;
  const u32 data = Read32(image + 32);
  if (Read32(image + 24) != layer.bytes || !InRam(data, layer.bytes))
    return false;
  layer.data = RamPtr(data, layer.bytes);
  return true;
}

bool AreaMarker(u32 params, u32 player, LowerMap& map)
{
  if (!InRam(params, 64) || Read32(params) < 15 || !InRam(player, SHIP_YAW + 4))
    return false;
  const auto value = [params](int index) { return static_cast<int>(Read32(params + 4 + 4 * index)); };
  const int scale = value(12), plane = value(13), degrees = value(14);
  if (scale <= 0 || plane < 0 || plane > 4 || degrees % 90 != 0)
    return false;

  // Express everything relative to the artwork, independent of the region's HUD offset.
  const float x = ReadFloat(player + SHIP_POSITION);
  const float y = ReadFloat(player + SHIP_POSITION + 4);
  const float z = ReadFloat(player + SHIP_POSITION + 8);
  const float across = plane < 2 ? x : plane == 2 ? z : -z;
  const float dx = float(value(8)) - 64 + across / scale;
  const float dy = float(value(9)) - 64 + (plane == 0 ? z : -y) / scale;
  const int turn = (degrees / 90) & 3;
  const std::array<float, 4> axes{dx, dy, -dx, -dy};
  const float u = 64 + axes[turn], v = 64 + axes[(turn + 1) % 4];
  if (!(u >= 0 && u <= AREA_SIDE && v >= 0 && v <= AREA_SIDE))
    return false;

  // The Android arrow points up at zero and rotates counterclockwise. In a side
  // view the game's arrow only points left or right.
  int heading = int(Read32(player + SHIP_YAW) & 0xffff) + turn * 16384 - 32768;
  if (plane != 0)
  {
    const unsigned angle = unsigned(-heading) & 0xffff;
    const bool right = plane % 2 ? angle < 32768 : (angle >= 16384 && angle <= 49152);
    heading = right != (plane > 2) ? -16384 : 16384;
  }
  map.state[0] = u;
  map.state[1] = v;
  map.state[2] = float(heading);
  return true;
}

void ReadArea(LowerMap& map)
{
  const u16 text = Read16(FIELD_TEXT);
  if (Read32(GAME_MODE) != 6 || Read32(AREA_HIDDEN) || (text >= 2 && text < 8) ||
      Read32(PARTY_MENU) || Read32(FIELD_BUSY) || Read32(ENCOUNTER) || Read32(FADE) == 1 ||
      (Read32(STORY + STORY_FLAGS + 4 * 0x22) & 0x40))
    return;
  const u32 task = Read32(AREA_SLOT);
  if (!InRam(task, 0x28) || Read32(task) != AREA_DRAW || Read8(task + TASK_STATE) != 2)
    return;
  const u32 actor = Read32(task + 0x24);
  if (!InRam(actor, 0x268) || Read16(actor + 0x17a) != Read16(AREA_SLOT + 4))
    return;
  const u32 placement = Read32(actor + 0x1c8);
  if (!InRam(placement, 0x24) || !AreaMarker(Read32(placement + 16), Read32(SHIP_SLOT), map))
    return;
  const u32 list = Read32(placement + 32);
  if (!InRam(list, 8) || Read32(list + 4) != 3)
    return;
  const u32 rows = Read32(list);
  std::array<AreaLayer, 2> layers;
  if (!InRam(rows, 24) || !BoundLayer(rows, layers[0]) || !BoundLayer(rows + 12, layers[1]))
    return;

  // RGB5A3 foregrounds use a mutable exploration buffer. Require an exact match
  // before displaying anything, including across state loads. CMPR maps are static.
  const u32 visible = Read32(actor + 0x260);
  if (layers[1].bytes == AREA_PIXELS * 2)
  {
    if (!InRam(visible, layers[1].bytes) || Read32(actor + 0x210) != layers[1].bytes ||
        visible == Read32(actor + 0x264) ||
        std::memcmp(layers[1].data, RamPtr(visible, layers[1].bytes), layers[1].bytes) != 0)
      return;
  }
  else if (visible || Read32(actor + 0x264))
    return;

  // Reused addresses don't imply reused art. Compare the bytes, then decode only
  // when the room or coverage changes. Negative revisions distinguish area maps
  // from the cached sailing chart, including when returning to the same chart.
  static std::array<std::vector<u8>, 2> previous;
  static std::shared_ptr<const MapPixels> art;
  static int revision = 0;
  bool changed = false;
  for (size_t i = 0; i < layers.size(); ++i)
    changed |= previous[i].size() != layers[i].bytes ||
               std::memcmp(previous[i].data(), layers[i].data, layers[i].bytes) != 0;
  if (changed)
  {
    auto pixels = std::make_shared<MapPixels>();
    pixels->reserve(2 * AREA_PIXELS);
    std::vector<u32> rgba(AREA_PIXELS);
    for (size_t i = 0; i < layers.size(); ++i)
    {
      const auto& layer = layers[i];
      previous[i].assign(layer.data, layer.data + layer.bytes);
      if (layer.bytes == AREA_PIXELS * 2)
        DecodeRgb5a3(layer.data, AREA_SIDE, AREA_SIDE, &rgba);
      else
        DecodeCmprPart(layer.data, AREA_SIDE, AREA_SIDE, 0, 0, AREA_SIDE, AREA_SIDE, 0, 0, &rgba, AREA_SIDE);
      for (u32 c : rgba)
        pixels->push_back(AndroidColor(c));
    }
    art = std::move(pixels);
    --revision;
  }
  map.task = task;
  map.scene = Read32(MAP_ID);
  map.placement = placement;
  map.pixels = art;
  map.revision = revision;
  map.updated = MapClock::now();
}

void PublishLowerMap(bool wanted, bool on_foot = false)
{
  LowerMap next;
  if (on_foot)
    ReadArea(next);
  else if (wanted && s_shown.map && s_art)
  {
    const ImVec2 point = ShipOnChart();
    next.pixels = s_art;
    next.revision = s_revision;
    next.updated = MapClock::now();
    next.state[0] = point.x;
    next.state[1] = point.y;
    next.state[2] = static_cast<float>(s_shown.yaw);
    size_t at = 4;
    for (bool covered : s_shown.state.covered)
      next.state[at++] = covered ? 1.0f : 0.0f;
    if (Enabled("MinimapPlaces"))
    {
      next.state[3] = static_cast<float>(s_shown.state.places.size());
      for (const Place& p : s_shown.state.places)
      {
        next.state[at++] = p.x;
        next.state[at++] = p.y;
      }
    }
  }
  std::lock_guard lock(s_lower_lock);
  if (!next.pixels || next.task != s_lower.task || next.scene != s_lower.scene || next.placement != s_lower.placement)
    s_acknowledged = {};
  s_lower = std::move(next);
  if (s_lower.pixels && !on_foot && s_acknowledged != MapClock::time_point{} &&
      s_lower.updated - s_acknowledged < std::chrono::milliseconds(250))
    s_shown.map = false;  // Fall back to the corner if the second window stops responding.
}
#endif

void Upload(u32 id, int width, int height, const void* rgba)
{
  const auto* bytes = static_cast<const u8*>(rgba);
  auto copy = std::make_shared<std::vector<u8>>(bytes, bytes + static_cast<std::size_t>(width) * height * 4);
  VideoPost([id, width, height, copy] {
    aurora_backend_set_overlay_texture(id, static_cast<u32>(width), static_cast<u32>(height), copy->data());
  });
}

// Uploads what the thread finished, if it's still the stage wanted
void TakeTextures()
{
  if (!s_decode.valid() || s_decode.wait_for(std::chrono::seconds(0)) != std::future_status::ready)
    return;
  Decoded done;
  try
  {
    done = s_decode.get();
  }
  catch (const std::exception& e)
  {
    Log("[minimap] decode failed: %s\n", e.what());
    return;
  }
  Log("%s", done.message.c_str());
  if (done.variant != s_map_variant)
    return;
  if (!done.map.empty())
  {
    Upload(TEXTURE_MAP, MAP_WIDTH, MAP_HEIGHT, done.map.data());
#ifdef __ANDROID__
    if (MinimapThor())
    {
      auto pixels = std::make_shared<MapPixels>();
      pixels->reserve(done.map.size());
      for (u32 c : done.map)
        pixels->push_back(AndroidColor(c));
      s_art = std::move(pixels);
      ++s_revision;
    }
#endif
    s_map_ready = true;
  }
  if (!s_pin_ready && !done.pin.empty())
  {
    Upload(TEXTURE_PIN, PIN_W, PIN_H, done.pin.data());
    s_pin_ready = true;
  }
  if (!s_cover_ready && !done.cover.empty())
  {
    Upload(TEXTURE_COVER, SQUARE, SQUARE, done.cover.data());
    s_cover_ready = true;
  }
}

// Starts reading the stage's map, unless it's up or being read (a stage asked for while another is read is started
// once that one is in)
void RequestTextures(int variant)
{
  if (!s_logo_ready)
  {
    Upload(TEXTURE_LOGO, SKIES_LOGO_WIDTH, SKIES_LOGO_HEIGHT, SKIES_LOGO_RGBA);
    s_logo_ready = true;
  }
  if (s_decode.valid() || s_map_variant == variant)
    return;
  s_map_variant = variant;
  s_map_ready = false;
  const std::string path = DiscFilePath("field/sekai" + std::to_string(200 + variant) + ".mld");
  try
  {
    s_decode = std::async(std::launch::async, Decode, variant, path);
  }
  catch (const std::system_error& e)
  {
    Log("[minimap] cannot start reader: %s\n", e.what());
  }
}

void DrawHint(ImFont* font, const ImVec2& origin, float width, float height)
{
  const float unit = height / 480.0f;
  const char* text = "Y: Fast travel here";
  const float size = std::floor(15.0f * unit);
  const ImVec2 extent = font->CalcTextSizeA(size, FLT_MAX, 0.0f, text);
  const ImVec2 at(origin.x + (width - extent.x) / 2.0f, origin.y + height - 34.0f * unit);
  ImDrawList* draw = ImGui::GetBackgroundDrawList();
  draw->AddRectFilled(ImVec2(at.x - 8.0f * unit, at.y - 4.0f * unit),
                      ImVec2(at.x + extent.x + 8.0f * unit, at.y + extent.y + 4.0f * unit), IM_COL32(40, 28, 14, 210),
                      4.0f * unit);
  draw->AddText(font, size, at, IM_COL32(255, 240, 210, 255), text);
}
}  // namespace

#ifdef __ANDROID__
bool MinimapThor()
{
  return s_thor.load(std::memory_order_relaxed);
}

int MinimapMode()
{
  return SettingGet(SettingFile::Main, "Skies", "Minimap", MinimapThor() ? 2 : 1);
}

u32 MinimapAreaEntry()
{
  return AREA_DRAW;
}

ScopedAreaDisplay::ScopedAreaDisplay(u32 task)
{
  if (!MinimapThor() || !task || Read32(AREA_SLOT) != task || !InRam(task, 0x28) ||
      Read32(task) != AREA_DRAW || Read8(task + TASK_STATE) != 2 || Read32(AREA_HIDDEN) != 0 ||
      Read32(GAME_MODE) != 6 || Read32(FADE) == 1 || MinimapMode() != 2)
    return;
  const u32 actor = Read32(task + 0x24);
  if (!InRam(actor, 0x1cc) || Read16(actor + 0x17a) != Read16(AREA_SLOT + 4))
    return;
  std::lock_guard lock(s_lower_lock);
  if (s_lower.task != task || s_lower.scene != Read32(MAP_ID) ||
      s_lower.placement != Read32(actor + 0x1c8) || !s_lower.pixels ||
      s_acknowledged == MapClock::time_point{} || MapClock::now() - s_acknowledged >= std::chrono::milliseconds(250))
    return;
  // Use the game's own no-draw path. Discovery still runs, and the task
  // continues publishing its live map. No setting or state file is changed.
  m_address = AREA_HIDDEN;
  Write32(m_address, 0xffffffffu);
}

ScopedAreaDisplay::~ScopedAreaDisplay()
{
  if (m_address)
    Write32(m_address, 0);
}

extern "C" JNIEXPORT void JNICALL
Java_org_dolphinemu_dolphinemu_skies_SkiesGameActivity_nativeThor(JNIEnv*, jclass, jboolean active)
{
  s_thor.store(active, std::memory_order_relaxed);
  if (!active)
  {
    std::lock_guard lock(s_lower_lock);
    s_acknowledged = {};
    s_lower = {};
  }
}

extern "C" JNIEXPORT jint JNICALL
Java_org_dolphinemu_dolphinemu_skies_SkiesGameActivity_nativeChart(JNIEnv* env, jclass, jfloatArray state,
                                                                  jintArray pixels, jint revision, jboolean showing)
{
  LowerMap snapshot;
  {
    std::lock_guard lock(s_lower_lock);
    const auto now = MapClock::now();
    if (!s_lower.pixels || now - s_lower.updated > std::chrono::milliseconds(500))
    {
      s_acknowledged = {};
      return 0;
    }
    snapshot = s_lower;
  }
  if (env->GetArrayLength(state) != static_cast<jsize>(snapshot.state.size()) ||
      env->GetArrayLength(pixels) != MAP_WIDTH * MAP_HEIGHT ||
      snapshot.pixels->size() > MAP_WIDTH * MAP_HEIGHT)
    return 0;
  env->SetFloatArrayRegion(state, 0, static_cast<jsize>(snapshot.state.size()), snapshot.state.data());
  if (snapshot.revision != revision && !env->ExceptionCheck())
    env->SetIntArrayRegion(pixels, 0, static_cast<jsize>(snapshot.pixels->size()), snapshot.pixels->data());
  if (env->ExceptionCheck())
    return 0;
  {
    std::lock_guard lock(s_lower_lock);
    if (!s_lower.pixels || s_lower.revision != snapshot.revision)
      return 0;
    if (!showing)
      s_acknowledged = {};
    else if (revision == snapshot.revision)
      s_acknowledged = MapClock::now();
  }
  return snapshot.revision;
}
#endif

bool MinimapUpdate(bool visible)
{
  s_shown = {};
  if (!visible || !OnWorldMap())
  {
#ifdef __ANDROID__
    if (MinimapThor())
      PublishLowerMap(false, visible && MinimapMode() == 2);
#endif
    return false;
  }
#ifdef __ANDROID__
  const int mode = MinimapMode();
#else
  const int mode = SettingGet(SettingFile::Main, "Skies", "Minimap", 1);
#endif
  s_shown.map = mode != 0 && ReadSailing(&s_shown);
  MapState map;
  Place place;
  s_shown.hint = !s_shown.map && Enabled("FastTravel", 0) && PlaceUnderCursor(&map, &place);
  TakeTextures();
  if (s_shown.map)
  {
    RequestTextures(s_shown.state.variant);
    s_shown.map = s_map_ready && s_map_variant == s_shown.state.variant;
  }
#ifdef __ANDROID__
  if (MinimapThor())
    PublishLowerMap(mode == 2);
#endif
  return s_shown.map || s_shown.hint;
}

void MinimapFilterPad(PadStatus& pad)
{
  const bool y = (pad.buttons & PAD_BUTTON_Y) != 0;
  const bool pressed = y && !s_y_down;
  s_y_down = y;
  if (!y || !Enabled("FastTravel", 0))
    return;
  // Y normally closes the map. Consume it only while fast travel can use the selected pin.
  MapState map;
  Place place;
  if (!PlaceUnderCursor(&map, &place))
    return;
  pad.buttons &= ~PAD_BUTTON_Y;
  if (pressed)
  {
    TravelTo(map, place);
    MenuMessage("Fast travel: close the map (B) to fly in", 2500);
  }
}

void MinimapDraw(ImFont* font, bool below_fps)
{
  int left = 0, top = 0, picture_w = 0, picture_h = 0;
  if (!VideoPictureRect(&left, &top, &picture_w, &picture_h) || picture_w <= 0 || picture_h <= 0)
    return;
  const float width = static_cast<float>(picture_w), height = static_cast<float>(picture_h);
  const ImVec2 origin(static_cast<float>(left), static_cast<float>(top));
  if (s_shown.hint)
    DrawHint(font, origin, width, height);
  if (!s_shown.map)
    return;

  // The HUD's area on the picture, as the game patch places it, in the game's 640x480 units
  const float picture_aspect = width / height;
  const float hud_aspect = s_shown.hud_aspect < 0.0f  ? 4.0f / 3.0f :
                           s_shown.hud_aspect == 0.0f ? picture_aspect :
                                                        std::min(s_shown.hud_aspect, picture_aspect);
  const float unit = height / 480.0f;
  const float right = origin.x + (width + height * hud_aspect) / 2.0f;
  const float map_h = 150.0f * unit;
  const float map_w = map_h * MAP_WIDTH / MAP_HEIGHT;
  const ImVec2 p1(right - 16.0f * unit, origin.y + (below_fps ? 26.0f : 16.0f) * unit + map_h);
  const ImVec2 p0(p1.x - map_w, p1.y - map_h);

  ImDrawList* draw = ImGui::GetBackgroundDrawList();
  const float frame = 2.0f * unit;
  const ImVec2 f0(p0.x - frame, p0.y - frame), f1(p1.x + frame, p1.y + frame);
  draw->AddRectFilled(f0, f1, IM_COL32(40, 28, 14, 200), 3.0f * unit);
  draw->AddImage(static_cast<ImTextureID>(TEXTURE_MAP), p0, p1, ImVec2(0, 0), ImVec2(1, 1),
                 IM_COL32(255, 255, 255, 235));
  draw->AddRect(f0, f1, IM_COL32(120, 92, 52, 230), 3.0f * unit, 0, 1.5f * unit);

  // The squares not sailed to yet, under the map view's parchment and its grid lines
  const float square_w = map_w / SQUARE_COLUMNS, square_h = map_h / SQUARE_ROWS;
  for (int row = 0; row < SQUARE_ROWS; ++row)
  {
    for (int column = 0; column < SQUARE_COLUMNS; ++column)
    {
      if (!s_shown.state.covered[row * SQUARE_COLUMNS + column])
        continue;
      const ImVec2 a(p0.x + column * square_w, p0.y + row * square_h), b(a.x + square_w, a.y + square_h);
      if (s_cover_ready)
        draw->AddImage(static_cast<ImTextureID>(TEXTURE_COVER), a, b);
      else
        draw->AddRectFilled(a, b, IM_COL32(214, 190, 150, 255));
      draw->AddRect(a, ImVec2(b.x + 0.5f * unit, b.y + 0.5f * unit), IM_COL32(150, 118, 80, 110), 0.0f, 0,
                    std::max(1.0f, 0.5f * unit));
    }
  }

  // The places the player knows as the map view's pins (the needle's tip on the place), Crescent Isle as the Blue
  // Rogues' emblem; red dots if the pin can't be read
  const auto on_map = [&](float x, float y) {
    return ImVec2(p0.x + x * map_w / MAP_WIDTH, p0.y + y * map_h / MAP_HEIGHT);
  };
  if (Enabled("MinimapPlaces"))
  {
    for (const Place& p : s_shown.state.places)
    {
      const ImVec2 place = on_map(p.x, p.y);
      if (p.id == CRESCENT_ISLE)
      {
        const float w = 15.0f * unit, h = w * SKIES_LOGO_HEIGHT / SKIES_LOGO_WIDTH;
        draw->AddImage(static_cast<ImTextureID>(TEXTURE_LOGO), ImVec2(place.x - w / 2, place.y - h / 2),
                       ImVec2(place.x + w / 2, place.y + h / 2));
      }
      else if (s_pin_ready)
      {
        const float scale = 0.75f * unit;
        const ImVec2 at(place.x - PIN_TIP_X * scale, place.y - PIN_TIP_Y * scale);
        draw->AddImage(static_cast<ImTextureID>(TEXTURE_PIN), at, ImVec2(at.x + PIN_W * scale, at.y + PIN_H * scale));
      }
      else
      {
        draw->AddCircleFilled(place, 3.2f * unit, IM_COL32(60, 20, 10, 220));
        draw->AddCircleFilled(place, 2.4f * unit, IM_COL32(225, 35, 45, 255));
      }
    }
  }

  // The ship, where the game's world map menu puts it
  const ImVec2 point = ShipOnChart();
  const ImVec2 ship = on_map(point.x, point.y);
  // Heading: the world's +x and +z are the map's left and up
  const float angle = static_cast<float>(s_shown.yaw) * (6.28318530718f / 65536.0f);
  const ImVec2 dir(-std::sin(angle), -std::cos(angle));
  const ImVec2 side(-dir.y, dir.x);
  const float length = 7.0f * unit, half = 4.5f * unit;
  const ImVec2 tip(ship.x + dir.x * length, ship.y + dir.y * length);
  const ImVec2 back(ship.x - dir.x * length * 0.55f, ship.y - dir.y * length * 0.55f);
  const ImVec2 wing_a(back.x + side.x * half, back.y + side.y * half);
  const ImVec2 wing_b(back.x - side.x * half, back.y - side.y * half);
  draw->AddTriangleFilled(tip, wing_a, wing_b, IM_COL32(220, 40, 30, 255));
  draw->AddTriangle(tip, wing_a, wing_b, IM_COL32(255, 245, 225, 255), 1.2f * unit);
}
}  // namespace host
