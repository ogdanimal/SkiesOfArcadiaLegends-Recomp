// The discoveries ([Skies] MinimapDiscoveries, DiscoveryCheat; the in-game menu's Discoveries tab): the list for
// the minimap's question marks (minimap.cpp) and the cheat that marks them as made.
//
// The game keeps them among the save data's event flags (a bit array, lowest bit first): 2900 + i = made,
// 2990 + i = someone else was first, 3170 + i = sold to the Sailors' Guild, and a byte with how many are made.
// Finding one (the script opcode fn_802104F8 in the European game) sets the first and counts the flags again,
// which is what DiscoveryMake does; nothing is marked as sold, so the Guild still buys them.
// SPDX-License-Identifier: GPL-3.0-or-later
#include "discoveries.h"

#include <array>

namespace host
{
namespace
{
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
// The event flags. Read in the European game; the USA and Japanese ones are derived (as minimap.cpp's STORY) and
// only used once the game's own count agrees with them.
const RegionAddress FLAGS{0x80310B2C, 0x803141BC, 0x803105AC};
constexpr u32 COUNT_BEFORE_FLAGS = 0xED;
constexpr u32 MADE_FLAG = 2900;
// The European game's table of them: 0x28 bytes each, the second word the name
constexpr u32 TABLE_EUROPE = 0x802EBF8C;
constexpr u32 TABLE_ENTRY = 0x28;
constexpr u32 TABLE_NAME = 4;
constexpr u32 NAME_MAX = 40;

constexpr float NOWHERE = 1e9f;
struct Entry
{
  const char* name;
  float x, z;
};
// Where they are: the world map's scripts (field/me099*.sct), and for the ones that move about (Wanderbirds, The
// Ghost Ship, ...) where they start (field/a099aa.mld). Four have no place: the story makes them, or they come up
// elsewhere.
constexpr std::array<Entry, DISCOVERIES> ENTRIES{
    Entry{"Dancing Lights", -2095.0f, 4834.0f},
    Entry{"Wanderbirds", -6329.0f, 5710.0f},
    Entry{"Rabbats", -2150.0f, 5555.0f},
    Entry{"Observatory", 7108.0f, 2259.0f},
    Entry{"Alupas", 6685.0f, 1794.0f},
    Entry{"Garpa Fruits", 5218.0f, 959.0f},
    Entry{"The Great Bird", 6230.0f, 1794.0f},
    Entry{"The Giant Throne", 3433.0f, 4084.0f},
    Entry{"Mysterious Rings", 5271.0f, 3776.0f},
    Entry{"Will o' Wisps", 5397.0f, 4053.0f},
    Entry{"Ixa'ness Village", 6078.0f, -386.0f},
    Entry{"Gates of Rixis", 6946.0f, 2513.0f},
    Entry{"Ixa'takan Palace", 5799.0f, 1859.0f},
    Entry{"Ixa'taka", NOWHERE, NOWHERE},
    Entry{"Icebird", 3962.0f, -4714.0f},
    Entry{"Lighthouse Ruins", 2432.0f, 6261.0f},
    Entry{"Golden Man", 5739.0f, 2115.0f},
    Entry{"Pirate's Grave", 3034.0f, 491.0f},
    Entry{"Moon Stone Lake", 2832.0f, -687.0f},
    Entry{"Grieving Prince", 7146.0f, -916.0f},
    Entry{"Sky Coral", 531.0f, 90.0f},
    Entry{"Aurora", 3470.0f, -4343.0f},
    Entry{"Roc's Nest", 6277.0f, 3725.0f},
    Entry{"Stone City", -882.0f, 6942.0f},
    Entry{"Ancient Palace", -297.0f, 5163.0f},
    Entry{"Guidestones", -114.0f, 3345.0f},
    Entry{"Loopers' Nest", 5400.0f, 5238.0f},
    Entry{"Silver Moon Pit", 457.0f, 972.0f},
    Entry{"Giant Squid Nest", -4093.0f, -4348.0f},
    Entry{"Philosophy Stone", -572.0f, -6526.0f},
    Entry{"Skull Rock", -3344.0f, 6698.0f},
    Entry{"Rainbow Island", -4371.0f, 4679.0f},
    Entry{"Ship Graveyard", -2224.0f, 3332.0f},
    Entry{"Valuan Wreckage", -1195.0f, 3638.0f},
    Entry{"Wandering Lake", -2689.0f, 1943.0f},
    Entry{"Sandfalls", -2867.0f, 1142.0f},
    Entry{"Oasis", -3298.0f, 642.0f},
    Entry{"Spice Island", -5326.0f, 1916.0f},
    Entry{"Blimp Wreck", -2650.0f, -2971.0f},
    Entry{"Balloon Flower", -3325.0f, -6858.0f},
    Entry{"Ruins of Rolana", -3867.0f, 1473.0f},
    Entry{"Flutterflies", 4979.0f, 3082.0f},
    Entry{"Beak Rock", 3422.0f, -1794.0f},
    Entry{"Ancient Fish", NOWHERE, NOWHERE},
    Entry{"Black Moon Stone", -1143.0f, 6657.0f},
    Entry{"Dheerse", -7692.0f, 4550.0f},
    Entry{"Mystic Orchard", 7762.0f, -3105.0f},
    Entry{"Inverse Isle", -6918.0f, -1622.0f},
    Entry{"Sky Anemone", 1108.0f, -2209.0f},
    Entry{"Topple Rock", -1988.0f, 1441.0f},
    Entry{"Bottomless Pit", 3756.0f, 1533.0f},
    Entry{"World is Round", -3309.0f, 5185.0f},
    Entry{"The Lands of Ice", NOWHERE, NOWHERE},
    Entry{"Yafutoma", -7357.0f, 3741.0f},
    Entry{"The Frozen Giant", 2403.0f, -3595.0f},
    Entry{"The Ghost Ship", -641.0f, -3834.0f},
    Entry{"Temple of Pyrynn", -3763.0f, 2352.0f},
    Entry{"Flying Machine", 2080.0f, 540.0f},
    Entry{"Eclipse Point", 5201.0f, -6757.0f},
    Entry{"The Mother Tree", -7143.0f, -6352.0f},
    Entry{"Uguisu's Nest", -5414.0f, -432.0f},
    Entry{"Guardian Walls", -6470.0f, -313.0f},
    Entry{"Southern Cross", 3561.0f, -2793.0f},
    Entry{"Iron Star", -3826.0f, 3998.0f},
    Entry{"Star Sand", -1398.0f, 191.0f},
    Entry{"Maroon Isle", -1143.0f, -197.0f},
    Entry{"Comma Rock", 2608.0f, -2430.0f},
    Entry{"Turtala Pole", 6632.0f, 297.0f},
    Entry{"Wings of Gold", 6807.0f, 1699.0f},
    Entry{"Giant's Hammer", 4374.0f, 5050.0f},
    Entry{"Tricyclone", 4313.0f, 4321.0f},
    Entry{"Map of Ages", -3355.0f, 4700.0f},
    Entry{"Balloon Seed", -3626.0f, 7000.0f},
    Entry{"Ice Lens", 3392.0f, -4685.0f},
    Entry{"Paper Airship", 5647.0f, -2812.0f},
    Entry{"Mirage Island", 1927.0f, 4572.0f},
    Entry{"Ryuguu Turtle", -7878.0f, -6646.0f},
    Entry{"Sky Ladder", -1619.0f, 6264.0f},
    Entry{"Ryuguu Island", -7905.0f, -6605.0f},
    Entry{"Tomb of Ice", 1707.0f, -4655.0f},
    Entry{"Stone Lovers", -6407.0f, 4185.0f},
    Entry{"Deep Iron Star", -8362.0f, -202.0f},
    Entry{"Sky Train", -3867.0f, 1557.0f},
    Entry{"Flying Flail", 540.0f, 5050.0f},
    Entry{"Rolling Stone", -7220.0f, -1160.0f},
    Entry{"Deep Snow", 5176.0f, -2859.0f},
    Entry{"Longline", 5696.0f, -5433.0f},
    Entry{"Moon Hamachou", NOWHERE, NOWHERE},
};

u32 FlagWord(u32 flag)
{
  return FLAGS + 4 * (flag >> 5);
}

bool Flag(u32 flag)
{
  return (Read32(FlagWord(flag)) >> (flag & 31) & 1) != 0;
}

int CountFlags()
{
  int made = 0;
  for (u32 i = 0; i < DISCOVERIES; ++i)
    made += Flag(MADE_FLAG + i) ? 1 : 0;
  return made;
}

bool Make(int index)
{
  if (index < 0 || index >= DISCOVERIES || Flag(MADE_FLAG + index))
    return false;
  const u32 flag = MADE_FLAG + static_cast<u32>(index);
  Write32(FlagWord(flag), Read32(FlagWord(flag)) | 1u << (flag & 31));
  const int made = CountFlags();
  Write8(FLAGS - COUNT_BEFORE_FLAGS, static_cast<u8>(made));
  Log("[discoveries] %d made by the menu (%d of %d now)\n", index, made, DISCOVERIES);
  return true;
}
}  // namespace

bool DiscoveriesReadable()
{
  if (DiscHeader()[3] == 'P')
    return true;
  const int made = CountFlags();
  return made > 0 && Read8(FLAGS - COUNT_BEFORE_FLAGS) == made;
}

bool DiscoveriesCanMake()
{
  return Read32(GAME_MODE) == 6 && DiscoveriesReadable();
}

bool DiscoveryMade(int index)
{
  return index >= 0 && index < DISCOVERIES && Flag(MADE_FLAG + static_cast<u32>(index));
}

int DiscoveriesMadeCount()
{
  return CountFlags();
}

std::string DiscoveryName(int index)
{
  if (index < 0 || index >= DISCOVERIES)
    return {};
  if (DiscHeader()[3] == 'P')
  {
    const u32 name = Read32(TABLE_EUROPE + TABLE_ENTRY * static_cast<u32>(index) + TABLE_NAME);
    if (name >= 0x80000000u && name < 0x80000000u + RAM_SIZE - NAME_MAX)
    {
      // Latin-1 to UTF-8
      std::string text;
      for (u32 i = 0; i < NAME_MAX; ++i)
      {
        const u8 c = Read8(name + i);
        if (c == 0)
        {
          if (!text.empty())
            return text;
          break;
        }
        if (c < 0x20 || (c >= 0x7F && c < 0xA0))
          break;
        if (c < 0x80)
          text += static_cast<char>(c);
        else
        {
          text += static_cast<char>(0xC0 | c >> 6);
          text += static_cast<char>(0x80 | (c & 0x3F));
        }
      }
    }
  }
  return ENTRIES[index].name;
}

bool DiscoveryPosition(int index, float* x, float* z)
{
  if (index < 0 || index >= DISCOVERIES || ENTRIES[index].x == NOWHERE)
    return false;
  *x = ENTRIES[index].x;
  *z = ENTRIES[index].z;
  return true;
}

bool DiscoveryMake(int index)
{
  return DiscoveriesCanMake() && Make(index);
}

int DiscoveryMakeAll()
{
  if (!DiscoveriesCanMake())
    return 0;
  int made = 0;
  for (int i = 0; i < DISCOVERIES; ++i)
    made += Make(i) ? 1 : 0;
  return made;
}
}  // namespace host
