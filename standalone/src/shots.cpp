// What a cutscene shot may show in a wide picture, asked by the game patch (patches/game/left_out.S) through five words
// the console has no hardware at. The list is here and not in the game: there is no room for a long one there, and a new
// line needs no new game file.
//
//   0xCC007000 write  the map
//   0xCC007004 write  the shot (cs_shot.key, the hash of its camera command)
//   0xCC007008 read   the widest picture it may show, per mille (cutscene.h); 0 = nothing said here, 0xFFFF = any.
//                     The shot is now the one in the picture.
//   0xCC00700C write  a person's or thing's number in the scripts, the low half (0xFFFF = the player)
//   0xCC007010 read   1 = left out of the shot in the picture
//   0xCC007014, 0xCC007018: a piece of the set drawn once more (twins.cpp)
//
// For tests, without a new build:
//   SKIES_SHOT_LIST=0               no list, as before
//   SKIES_SHOT_WIDE=5:89AFA137:1480,...   map:shot:per mille; "all:1212" = every shot as narrow as the original
//   SKIES_SHOT_OUT=5:89AFA137:30000,...   map:shot:number
//   SKIES_SHOT_LOG=1                each shot with its frame, and who acts in it
// SPDX-License-Identifier: GPL-3.0-or-later
#include "host.h"

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <iterator>
#include <vector>

namespace host
{
namespace
{
struct Wide
{
  u32 map, key, aspect;
};
struct Out
{
  u32 map, key, id;
};

// Sorted by map, then shot (then number). The last line ends the list.
constexpr Wide WIDE[] = {
#include "shots_wide.inc"
    {~0u, ~0u, 0},
};
constexpr Out OUT[] = {
#include "shots_out.inc"
    {~0u, ~0u, 0},
};

constexpr u64 Place(u32 map, u32 key)
{
  return u64(map) << 32 | key;
}
template <typename T, size_t N>
constexpr bool Sorted(const T (&list)[N])
{
  for (size_t i = 1; i < N; ++i)
    if (Place(list[i].map, list[i].key) < Place(list[i - 1].map, list[i - 1].key))
      return false;
  return true;
}
static_assert(Sorted(WIDE) && Sorted(OUT));

struct Tests
{
  bool list = true, log = false;
  u32 all = 0;
  std::vector<Wide> wide;
  std::vector<Out> out;
};

// "map:shot:number,...", the map and the number decimal, the shot as cs_shot has it. A part that isn't like that is
// reported and left out.
template <typename T>
void ReadList(const char* name, std::vector<T>& list, u32* all)
{
  const char* text = std::getenv(name);
  while (text && *text)
  {
    const char* end = std::strchr(text, ',');
    const std::string part = end ? std::string(text, end) : std::string(text);
    text = end ? end + 1 : nullptr;
    unsigned map = 0, key = 0, number = 0;
    int used = 0;
    if (all && std::sscanf(part.c_str(), "all:%u%n", &number, &used) == 1 && size_t(used) == part.size())
      *all = number;
    else if (std::sscanf(part.c_str(), "%u:%x:%u%n", &map, &key, &number, &used) == 3 && size_t(used) == part.size())
      list.push_back({map, key, number});
    else
      Log("[shot] %s: '%s' isn't map:shot:number\n", name, part.c_str());
  }
}

const Tests& GetTests()
{
  static const Tests tests = [] {
    Tests t;
    const char* list = std::getenv("SKIES_SHOT_LIST");
    t.list = !list || std::strcmp(list, "0") != 0;
    const char* log = std::getenv("SKIES_SHOT_LOG");
    t.log = log && std::strcmp(log, "1") == 0;
    ReadList("SKIES_SHOT_WIDE", t.wide, &t.all);
    ReadList("SKIES_SHOT_OUT", t.out, nullptr);
    return t;
  }();
  return tests;
}

u32 s_map = 0, s_key = 0, s_id = 0;    // what the game wrote last
u32 s_shown_map = 0, s_shown_key = 0;  // the shot in the picture
std::vector<u32> s_seen;               // who acted in it so far, for the log

u32 FindWide()
{
  const Tests& tests = GetTests();
  for (const Wide& shot : tests.wide)
    if (shot.map == s_map && shot.key == s_key)
      return shot.aspect;
  if (tests.all)
    return tests.all;
  if (!tests.list)
    return 0;
  const Wide* shot = std::lower_bound(std::begin(WIDE), std::end(WIDE), Place(s_map, s_key),
                                      [](const Wide& a, u64 b) { return Place(a.map, a.key) < b; });
  return shot != std::end(WIDE) && shot->map == s_map && shot->key == s_key ? shot->aspect : 0;
}

bool FindOut(u32 id)
{
  const Tests& tests = GetTests();
  for (const Out& one : tests.out)
    if (one.map == s_shown_map && one.key == s_shown_key && one.id == id)
      return true;
  if (!tests.list)
    return false;
  const Out* one = std::lower_bound(std::begin(OUT), std::end(OUT), Place(s_shown_map, s_shown_key),
                                    [](const Out& a, u64 b) { return Place(a.map, a.key) < b; });
  for (; one != std::end(OUT) && one->map == s_shown_map && one->key == s_shown_key; ++one)
    if (one->id == id)
      return true;
  return false;
}
}  // namespace

u32 ShotRead(u32 offset)
{
  if (offset == 0x18)
    return TwinAgain();
  if (offset == 0x08)
  {
    const u32 aspect = FindWide();
    TwinShot(s_map, s_key);
    if (s_map != s_shown_map || s_key != s_shown_key)
    {
      s_shown_map = s_map;
      s_shown_key = s_key;
      s_seen.clear();
      if (GetTests().log)
        Log("[shot] map %u shot %08X wide %u\n", s_map, s_key, aspect);
    }
    return aspect;
  }
  if (offset == 0x10)
  {
    const bool out = FindOut(s_id);
    if (GetTests().log && std::find(s_seen.begin(), s_seen.end(), s_id) == s_seen.end())
    {
      s_seen.push_back(s_id);
      Log("[shot] map %u shot %08X number %u%s\n", s_shown_map, s_shown_key, s_id, out ? " left out" : "");
    }
    return out;
  }
  return 0;
}

void ShotWrite(u32 offset, u32 value)
{
  if (offset == 0x00)
    s_map = value;
  else if (offset == 0x04)
    s_key = value;
  else if (offset == 0x0C)
    s_id = value & 0xFFFF;
  else if (offset == 0x14)
    TwinObject(value);
}

// A state is loaded: nobody is left out until the game asks for its shot's width
void ShotForget()
{
  s_shown_map = 0;
  s_shown_key = 0;
  s_seen.clear();
}
}  // namespace host
