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
//   SKIES_SHOT_TWIN=4:1FDBB706:23110:-0.4/0/0:-1/1/1:all,...   map:shot:object:place:size:parts ("0+3+7-9"), in place
//                           of the list's line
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
// The object's place and size for the copy, in place of its own. A size below 0 is a mirror; one a hair over 1 keeps the
// copy's points off the original's where they overlap (two faces in one place flicker).
// parts: in the order the game walks them (a part, its child, its next), the first is 0; nullptr = all.
struct Twin
{
  u32 map, key, object;
  float place[3];
  float size[3];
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
    for (const float size : list[i].size)
      if (size > -0.5f && size < 0.5f)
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
      const int got = std::sscanf(part.c_str(), "%u:%x:%u:%f/%f/%f:%f/%f/%f:%255[0-9+a-z-]", &w.map, &w.key, &w.object,
                                  &w.place[0], &w.place[1], &w.place[2], &w.size[0], &w.size[1], &w.size[2], which);
      bool good = got == 10;
      for (const float size : w.size)
        good = good && !(size > -0.5f && size < 0.5f);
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
constexpr u32 FADED = 0x1C, PLACE = 0x38, TURN = 0x44, SIZE = 0x50, MODEL = 0xE4, MOTION = 0xE8, SECOND = 0x16C,
              FACES = 0x16E, NUMBER = 0x17A;
// A part: its flags, then the model, the move, the turn, the size, the child and the next
constexpr u32 PART_CHILD = 0x2C, PART_NEXT = 0x30, PART_HIDDEN = 8, PART_NO_CHILD = 0x10;
constexpr u32 MOST_PARTS = 4096;

u32 s_object = 0;
u32 s_map = 0, s_key = 0;  // the shot in the picture
u32 s_asked = 0;           // how often the game has asked for its width: once a picture while it shows
std::vector<std::pair<const Twin*, u32>> s_drawn;  // a copy -> s_asked when it was drawn last
std::vector<std::pair<u32, u32>> s_old;    // what a copy has changed: address, the word before
std::vector<const Twin*> s_todo;           // the copies of this object still to come
std::vector<std::pair<const Twin*, u32>> s_logged;
const Twin* s_copy = nullptr;              // the copy being drawn
u32 s_parts = 0, s_points = 0;             // its parts; the points sent before it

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

// The game's words here, per disc: its two tables for which way round a strip is seen (ten words each, one behind the
// other), how many points it has sent, and the map we are on
struct Words
{
  u32 sides, points, map;
};
const Words& GetWords()
{
  static constexpr Words USA{0x80300898, 0x80347EF0, 0x80311AC4}, EUR{0x80303EF8, 0x8034B5D0, 0x80315154},
      JAP{0x80300318, 0x80347970, 0x80311544};
  const u8 region = DiscHeader()[3];
  return region == 'P' ? EUR : region == 'J' ? JAP : USA;
}

// In a mirror the other side of a strip is seen: 1 and 2 = the one or the other is left out
void SwapSides()
{
  for (u32 i = 0; i < 20; ++i)
  {
    const u32 at = GetWords().sides + 4 * i, side = Read32(at);
    if (side == 1 || side == 2)
      Change(at, 3 - side);
  }
}

const char* Prepare(const Twin& twin, u32& parts)
{
  for (u32 i = 0; i < 3; ++i)
    if (Read32(s_object + TURN + 4 * i) != 0)
      return "it is turned";
  if (Read16(s_object + SECOND) != 0)
    return "it has a second place";
  if (Read16(s_object + FACES) != 0)
    return "it faces the camera";
  if (Read32(s_object + MOTION) != 0)
    return "it moves";  // drawing it moves it on
  if (Read32(s_object + FADED) << 1 != 0)
    return "it is fading";
  bool mirror = false;
  for (u32 i = 0; i < 3; ++i)
  {
    Change(s_object + PLACE + 4 * i, std::bit_cast<u32>(twin.place[i]));
    Change(s_object + SIZE + 4 * i, std::bit_cast<u32>(twin.size[i]));
    mirror ^= twin.size[i] < 0;
  }
  if (mirror)
    SwapSides();
  parts = ChooseParts(Read32(s_object + MODEL), twin.parts);
  return parts ? nullptr : "its parts can't be read";
}

// A line for each copy, once a shot: that it was refused, or (SKIES_SHOT_LOG=1) that the game has sent points for it
void Note(const Twin* twin, const char* wrong, u32 points)
{
  if (!wrong && (points == 0 || !GetTests().log))
    return;
  const std::pair<const Twin*, u32> line{twin, wrong ? 1 : 0};
  if (std::find(s_logged.begin(), s_logged.end(), line) != s_logged.end())
    return;
  s_logged.push_back(line);
  if (wrong)
    Log("[twin] map %u shot %08X object %u not drawn again: %s\n", s_map, s_key, twin->object, wrong);
  else
    Log("[twin] map %u shot %08X object %u drawn again: %u parts, %u points, place %g %g %g, size %g %g %g\n", s_map,
        s_key, twin->object, s_parts, points, twin->place[0], twin->place[1], twin->place[2], twin->size[0],
        twin->size[1], twin->size[2]);
}

// The copies this object gets in this picture
void Find()
{
  s_todo.clear();
  // The last shot asked for stays known after its scene. The ground of nearly every map has the number 100
  if (s_asked == 0 || Read32(GetWords().map) != s_map)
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
  // Drawn before without a question for the shot since: it is over, and the picture is another one's. By the copy, not by
  // the object: a map loaded anew has its objects at other addresses
  std::erase_if(s_todo, [](const Twin* twin) {
    const auto seen = std::find_if(s_drawn.begin(), s_drawn.end(), [&](const auto& one) { return one.first == twin; });
    if (seen == s_drawn.end())
      s_drawn.emplace_back(twin, s_asked);
    else if (seen->second == s_asked)
      return true;
    else
      seen->second = s_asked;
    return false;
  });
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
    Note(s_copy, nullptr, Read32(GetWords().points) - s_points);
    s_copy = nullptr;
  }
  else
  {
    Find();
  }
  while (!s_todo.empty())
  {
    const Twin* const twin = s_todo.back();
    s_todo.pop_back();
    const char* const wrong = Prepare(*twin, s_parts);
    if (!wrong)
    {
      s_copy = twin;
      s_points = Read32(GetWords().points);
      return 1;
    }
    PutBack();
    Note(twin, wrong, 0);
  }
  return 0;
}

// A state is loaded: the shot in the picture is another one, until the game asks for its width
void TwinForget()
{
  s_asked = 0;
  s_drawn.clear();
}

// A state must not be saved with a copy's place in it, nor loaded over one
bool TwinDrawing()
{
  return s_copy != nullptr;
}
}  // namespace host
