// A piece of a set drawn a second time in a cutscene shot, where the set ends beside the original's picture. The game asks
// after each piece it has drawn (patches/game/again.S): here the piece's place, size and parts are changed in the game's
// memory for the copy, and put back at the next question.
//
//   0xCC007014 write  the object just drawn
//   0xCC007018 read   1 = draw it once more, 0 = go on
//
// A line only gets into the list after somebody has looked at the shot: whether a set's end is a fault can't be calculated.
//
// For tests, without a new build:
//   SKIES_SHOT_TWINS=0      no list
//   SKIES_SHOT_TWIN=230:94418D86:100:0/0/351.4:1/1/1:all,...   map:shot:object:place:size:parts ("0+3+7-9")
//   SKIES_SHOT_LOG=1        a line for each copy, once a shot
// SPDX-License-Identifier: GPL-3.0-or-later
#include "host.h"

#include <algorithm>
#include <bit>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iterator>
#include <string>
#include <utility>
#include <vector>

namespace host
{
namespace
{
// A point p of the map goes to place + size * p; size is 1, or -1 for a mirror.
// parts: in the order the game walks them (a part, its child, its next), the first is 0; nullptr = all.
struct Twin
{
  u32 map, key, object;
  float place[3];
  int size[3];
  const char* parts;
};

// Sorted by map, then shot. The last line ends the list.
constexpr Twin TWINS[] = {
#include "shots_twins.inc"
    {~0u, ~0u, 0, {}, {}, nullptr},
};
constexpr u64 Place(u32 map, u32 key)
{
  return u64(map) << 32 | key;
}
template <size_t N>
constexpr bool Good(const Twin (&list)[N])
{
  for (size_t i = 0; i + 1 < N; ++i)
  {
    if (Place(list[i + 1].map, list[i + 1].key) < Place(list[i].map, list[i].key))
      return false;
    for (const int size : list[i].size)
      if (size != 1 && size != -1)
        return false;
  }
  return true;
}
static_assert(Good(TWINS));

struct Tests
{
  bool list = true, log = false;
  std::vector<Twin> twins;
};
const Tests& GetTests()
{
  static std::vector<std::string>& parts = *new std::vector<std::string>;
  static const Tests tests = [] {
    Tests t;
    const char* list = std::getenv("SKIES_SHOT_TWINS");
    t.list = !list || std::strcmp(list, "0") != 0;
    const char* log = std::getenv("SKIES_SHOT_LOG");
    t.log = log && std::strcmp(log, "1") == 0;
    const char* text = std::getenv("SKIES_SHOT_TWIN");
    std::vector<int> all;
    while (text && *text)
    {
      const char* end = std::strchr(text, ',');
      const std::string part = end ? std::string(text, end) : std::string(text);
      text = end ? end + 1 : nullptr;
      Twin w{};
      char which[256] = "";
      const int got = std::sscanf(part.c_str(), "%u:%x:%u:%f/%f/%f:%d/%d/%d:%255[0-9+a-z-]", &w.map, &w.key, &w.object,
                                  &w.place[0], &w.place[1], &w.place[2], &w.size[0], &w.size[1], &w.size[2], which);
      bool good = got == 10;
      for (const int size : w.size)
        good = good && (size == 1 || size == -1);
      if (!good)
      {
        Log("[twin] SKIES_SHOT_TWIN: '%s' isn't map:shot:object:x/y/z:x/y/z:parts\n", part.c_str());
        continue;
      }
      all.push_back(std::strcmp(which, "all") == 0 ? -1 : static_cast<int>(parts.size()));
      if (all.back() >= 0)
        parts.push_back(which);
      t.twins.push_back(w);
    }
    for (size_t i = 0; i < all.size(); ++i)
      t.twins[i].parts = all[i] < 0 ? nullptr : parts[all[i]].c_str();
    return t;
  }();
  return tests;
}

// The object, as the game keeps it
constexpr u32 PLACE = 0x38, TURN = 0x44, SIZE = 0x50, MODEL = 0xE4, FACES = 0x16E, SECOND = 0x16C, NUMBER = 0x17A;
// A part: its flags, then the model, the move, the turn, the size, the child and the next
constexpr u32 PART_CHILD = 0x2C, PART_NEXT = 0x30, PART_HIDDEN = 8, PART_NO_CHILD = 0x10;
constexpr u32 MOST_PARTS = 4096;

u32 s_object = 0;
u32 s_map = 0, s_key = 0;  // the shot in the picture
u32 s_asked = 0;           // how often the game has asked for its width: once a picture while it shows
std::vector<std::pair<u32, u32>> s_drawn;  // object -> s_asked when it was here last
std::vector<std::pair<u32, u32>> s_old;    // what a copy has changed: address, the word before
std::vector<const Twin*> s_todo;           // the copies of this object still to come
std::vector<std::pair<const Twin*, u32>> s_logged;
bool s_copy = false;

void Change(u32 address, u32 value)
{
  s_old.emplace_back(address, Read32(address));
  Write32(address, value);
}

void PutBack()
{
  for (auto it = s_old.rbegin(); it != s_old.rend(); ++it)
    Write32(it->first, it->second);
  s_old.clear();
}

bool Wanted(const char* parts, u32 number)
{
  for (const char* p = parts; *p;)
  {
    char* end;
    const u32 from = static_cast<u32>(std::strtoul(p, &end, 10));
    if (end == p)
      return false;
    u32 to = from;
    if (*end == '-')
    {
      p = end + 1;
      to = static_cast<u32>(std::strtoul(p, &end, 10));
      if (end == p)
        return false;
    }
    if (number >= from && number <= to)
      return true;
    p = *end == '+' ? end + 1 : end;
    if (p == end && *end)
      return false;
  }
  return false;
}

// Hides the parts the copy leaves out. Returns how many it has; 0 = something is odd there
u32 ChooseParts(u32 model, const char* parts)
{
  if (model < 0x80000000u || model > 0x817FFF00u)
    return 0;
  if (const u32 first = Read32(model); first >> 24 >= 'A' && first >> 24 <= 'Z')
    model += 8;  // the header of a file's block: its name, its size
  std::vector<u32> todo{model};
  u32 number = 0, wanted = 0;
  while (!todo.empty())
  {
    const u32 part = todo.back();
    todo.pop_back();
    if (part < 0x80000000u || part > 0x817FFF00u || (part & 3) || number >= MOST_PARTS)
      return 0;
    const u32 flags = Read32(part);
    if (const u32 next = Read32(part + PART_NEXT))
      todo.push_back(next);
    if (const u32 child = Read32(part + PART_CHILD); child && !(flags & PART_NO_CHILD))
      todo.push_back(child);  // comes before the next
    if (!parts || Wanted(parts, number))
      ++wanted;
    else if (!(flags & PART_HIDDEN))
      Change(part, flags | PART_HIDDEN);
    ++number;
  }
  return wanted;
}

// Which way round a strip is seen: the game's two tables (ten words each, one behind the other), 1 and 2 = the one or the
// other side is left out. In a mirror it is the other one.
void SwapSides()
{
  const u8 region = DiscHeader()[3];
  const u32 table = region == 'P' ? 0x80303EF8 : region == 'J' ? 0x80300318 : 0x80300898;
  for (u32 i = 0; i < 20; ++i)
  {
    const u32 side = Read32(table + 4 * i);
    if (side == 1 || side == 2)
      Change(table + 4 * i, 3 - side);
  }
}

const char* Prepare(const Twin& twin, u32& parts)
{
  if (Read32(s_object + TURN) != 0 || Read32(s_object + TURN + 8) != 0)
    return "it is tilted";
  if (Read16(s_object + SECOND) != 0)
    return "it has a second place";
  if (Read16(s_object + FACES) != 0)
    return "it faces the camera";
  bool mirror = false;
  for (u32 i = 0; i < 3; ++i)
  {
    const float place = std::bit_cast<float>(Read32(s_object + PLACE + 4 * i));
    const float size = std::bit_cast<float>(Read32(s_object + SIZE + 4 * i));
    Change(s_object + PLACE + 4 * i, std::bit_cast<u32>(twin.place[i] + static_cast<float>(twin.size[i]) * place));
    Change(s_object + SIZE + 4 * i, std::bit_cast<u32>(static_cast<float>(twin.size[i]) * size));
    mirror ^= twin.size[i] < 0;
  }
  if (twin.size[0] != twin.size[2])  // a mirror to one side turns the other way round
    Change(s_object + TURN + 4, 0u - Read32(s_object + TURN + 4));
  if (mirror)
    SwapSides();
  parts = ChooseParts(Read32(s_object + MODEL), twin.parts);
  return parts ? nullptr : "its parts can't be read";
}

void Note(const Twin* twin, const char* wrong, u32 parts)
{
  if (!wrong && !GetTests().log)
    return;
  const std::pair<const Twin*, u32> line{twin, s_key};
  if (std::find(s_logged.begin(), s_logged.end(), line) != s_logged.end())
    return;
  s_logged.push_back(line);
  if (wrong)
    Log("[twin] map %u shot %08X object %u not drawn again: %s\n", s_map, s_key, twin->object, wrong);
  else
    Log("[twin] map %u shot %08X object %u drawn again, %u parts, place %g %g %g size %d %d %d\n", s_map, s_key,
        twin->object, parts, twin->place[0], twin->place[1], twin->place[2], twin->size[0], twin->size[1], twin->size[2]);
}

// The copies this object gets in this picture
void Find()
{
  s_todo.clear();
  if (s_asked == 0)
    return;
  const Tests& tests = GetTests();
  const u32 number = Read16(s_object + NUMBER);
  const auto add = [&](const Twin& twin) {
    if (twin.map == s_map && twin.key == s_key && twin.object == number)
      s_todo.push_back(&twin);
  };
  for (const Twin& twin : tests.twins)
    add(twin);
  if (tests.list && s_todo.empty())
  {
    const Twin* twin = std::lower_bound(std::begin(TWINS), std::end(TWINS), Place(s_map, s_key),
                                        [](const Twin& a, u64 b) { return Place(a.map, a.key) < b; });
    for (; twin != std::end(TWINS) && twin->map == s_map && twin->key == s_key; ++twin)
      add(*twin);
  }
  if (s_todo.empty())
    return;
  // Here a second time without a question for the shot between: it is over, and the picture is another one's
  const auto seen = std::find_if(s_drawn.begin(), s_drawn.end(), [](const auto& one) { return one.first == s_object; });
  if (seen == s_drawn.end())
    s_drawn.emplace_back(s_object, s_asked);
  else if (seen->second == s_asked)
    s_todo.clear();
  else
    seen->second = s_asked;
  std::reverse(s_todo.begin(), s_todo.end());
}
}  // namespace

// The game has asked for this shot's width (shots.cpp): it is the one in the picture
void TwinShot(u32 map, u32 key)
{
  if (map != s_map || key != s_key)
  {
    s_map = map;
    s_key = key;
    s_drawn.clear();
    s_logged.clear();
  }
  ++s_asked;
}

void TwinObject(u32 object)
{
  s_object = object;
}

u32 TwinAgain()
{
  if (s_copy)
  {
    PutBack();
    s_copy = false;
  }
  else
  {
    Find();
  }
  while (!s_todo.empty())
  {
    const Twin* const twin = s_todo.back();
    s_todo.pop_back();
    u32 parts = 0;
    const char* const wrong = Prepare(*twin, parts);
    Note(twin, wrong, parts);
    if (!wrong)
    {
      s_copy = true;
      return 1;
    }
    PutBack();
  }
  return 0;
}

// A state must not be saved with a copy's place in it, nor loaded over one
bool TwinDrawing()
{
  return s_copy;
}
}  // namespace host
