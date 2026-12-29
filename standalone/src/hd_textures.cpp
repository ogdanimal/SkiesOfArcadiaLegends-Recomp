// HD textures: the texture packs the player imported (texture_pack.cpp, the Dolphin build's import)
// into USER/Load/Textures/GEA, drawn through Aurora's texture replacement, the port of Dolphin's
// custom texture loader (GXRuntime graphics/aurora/lib/gfx/texture_replacement.cpp: the same
// tex1_WxH[_m]_<hash>[_<tlut>]_<fmt> names and hashes). GFX.ini [Settings] HiresTextures, as the
// Dolphin build's Load Custom Textures; the menu's Graphics > HD textures turns it on and off live.
// Files whose names lack the palette's hash are found too (short_name_key there).
// The files are registered when it's turned on. Each loads when the game has read its texture from the
// disc (HdTexturesAhead), at the latest the first time the game draws it; turning it off drops them and
// the game's own textures come back.
// SPDX-License-Identifier: GPL-3.0-or-later
#include "host.h"
#include "texture_pack.h"
#include "texture_pack_file.h"

#include <aurora/texture.hpp>

#include <array>
#include <atomic>
#include <cstdlib>
#include <string>
#include <vector>

namespace host
{
namespace
{
aurora::texture::ReplacementGroup s_group;
bool s_on = false;      // the video thread's
bool s_wanted = false;  // the game's thread's (asked every frame, posted when it changes)
std::atomic<bool> s_registered{false};  // the packs' files are known, up to 30,000 of them

void Apply(bool on)
{
  if (on == s_on)
    return;
  s_on = on;
  s_registered = false;
  aurora::texture::unregister_replacements(s_group);
  s_group = {};
  if (!on)
  {
    Log("[textures] HD textures off\n");
    return;
  }
  // Dolphin's folders for the game: the region-free GEA (where the import puts packs) and the
  // disc's own ID, if the player made one by hand
  const std::string dir = TexturesDir();
  const std::string disc_id(reinterpret_cast<const char*>(DiscHeader()), 6);
  for (const std::string& folder : {std::string("GEA"), disc_id})
  {
    if (!File::IsDirectory(dir + folder))
      continue;
    aurora::texture::ReplacementGroup group =
        aurora::texture::load_replacement_directory(StringToPath(dir + folder));
    s_group.registrations.insert(s_group.registrations.end(), group.registrations.begin(),
                                 group.registrations.end());
  }
  const std::string pack = TexturePackImport::Describe(dir);
  Log("[textures] HD textures on: %zu files registered (%s)%s\n", s_group.registrations.size(),
      pack.empty() ? "nothing imported" : pack.c_str(),
      TexturePackImport::Bc7Count(dir) > 0 && !aurora::texture::bc7_supported() ?
          ", BC7 skipped on this GPU" :
          "");
  s_registered = true;
}
}  // namespace

std::string TexturesDir()
{
  if (SettingsUserDir().empty())
    return {};
  return SettingsUserDir() + DIR_SEP "Load" DIR_SEP "Textures" DIR_SEP;
}

bool TexturePackImported()
{
  const std::string dir = TexturesDir();
  return !dir.empty() && !TexturePackImport::Describe(dir).empty();
}

int TexturePackBc7Skipped()
{
  return aurora::texture::bc7_supported() ? 0 : TexturePackImport::Bc7Count(TexturesDir());
}

void VideoHdTextures(bool on)
{
  if (on == s_wanted)
    return;
  s_wanted = on;
  VideoPost([on] { Apply(on); });
}

// The game keeps a list of the textures it has in memory: 0x48 bytes each, the number (-1 = free), then the
// format, the size in points, flags, and where the picture is. It is looked through every field, as
// the game finishes no picture for up to two seconds while it loads (VideoRetrace). A new
// texture's file is asked for at once: it is read while the screen is still dark, instead of the game's own
// texture showing for a moment. SKIES_HD_AHEAD=0: only when a texture is drawn, as before.
namespace
{
// Where the list's length is kept, its address right after it: USA, Europe, Japan
constexpr u32 ListPlace(u8 region)
{
  return region == 'P' ? 0x8034B5A8u : region == 'J' ? 0x80347948u : 0x80347EC8u;
}
constexpr u32 MOST = 1024, STEP = 0x48;
constexpr u32 OWN_PALETTE = 0x40000000, OTHER_PALETTE = 0x8000;
// Decoded files that wait to be drawn. Later ones push the oldest out.
#if defined(__ANDROID__)
constexpr u64 WAITING = 128ull << 20;
#else
constexpr u64 WAITING = 384ull << 20;
#endif
// Fields until another look when no file was found: a texture may be in the list before all of it is read
constexpr std::array<u8, 3> AGAIN{2, 10, 40};

struct Seen
{
  u32 number = ~0u;
  u32 picture = 0;
  u32 size = 0;
  u8 looks = 0;
  u8 wait = 0;  // fields until the next look, 0 = none
};
std::array<Seen, MOST> s_seen;
bool s_looking = false;
}  // namespace

void HdTexturesAhead()
{
  static const bool s_allowed = [] {
    const char* env = std::getenv("SKIES_HD_AHEAD");
    return !(env && env[0] == '0');
  }();
  if (!s_wanted || !s_allowed || !s_registered)
  {
    s_looking = false;
    return;
  }
  if (!s_looking)
  {
    s_looking = true;
    s_seen.fill({});
  }
  for (const u32 slot : aurora::texture::take_unprepared())
    if (slot < MOST && s_seen[slot].looks < AGAIN.size())
      s_seen[slot].wait = AGAIN[s_seen[slot].looks++];

  static const u32 s_place = ListPlace(DiscHeader()[3]);
  const u32 count = Read32(s_place), list = Read32(s_place + 4);
  const u8* row = count && count <= MOST ? RamPtr(list, count * STEP) : nullptr;
  if (!row)
    return;
  static std::vector<aurora::texture::TextureInMemory> s_new;
  s_new.clear();
  for (u32 slot = 0; slot < count; ++slot, row += STEP)
  {
    Seen& seen = s_seen[slot];
    const u32 number = BE32(row);
    if (number == ~0u)
    {
      seen.number = number;
      continue;
    }
    const u32 picture = BE32(row + 0x20), size = BE32(row + 0x18);
    if (number != seen.number || picture != seen.picture || size != seen.size)
      seen = {number, picture, size, 0, 1};
    if (!seen.wait || --seen.wait)
      continue;
    const u32 format = BE32(row + 4) & 0xFF, flags = BE32(row + 0x1C);
    const u32 width = BE32(row + 0x10), height = BE32(row + 0x14);
    const u8* bytes = size && size <= RAM_SIZE ? RamPtr(picture, size) : nullptr;
    // (with a palette from elsewhere the file isn't known before it is drawn)
    if (!bytes || !width || !height || width > 1024 || height > 1024 || (flags & OTHER_PALETTE))
      continue;
    aurora::texture::TextureInMemory texture{
        .data = bytes, .width = width, .height = height, .format = format, .tag = slot};
    if (flags & OWN_PALETTE)
    {
      const u32 colours = format == 8 ? 16 : format == 9 ? 256 : 0;  // before the picture
      if (!colours || size <= colours * 2)
        continue;
      texture.tlut = bytes;
      texture.tlutEntries = colours;
      texture.data = bytes + colours * 2;
    }
    s_new.push_back(texture);
  }
  aurora::texture::prepare_replacements(s_new, WAITING);
}

// Every 600 frames while on: how many of the pack's textures have loaded (the game used them) so far
void HdTexturesLog()
{
  if (!s_on)
    return;
  static aurora::texture::ReplacementStats s_last;
  const aurora::texture::ReplacementStats stats = aurora::texture::replacement_stats();
  if (stats.loaded == s_last.loaded && stats.failed == s_last.failed && stats.refused == s_last.refused)
    return;
  s_last = stats;
  Log("[textures] %u of %u loaded, %u failed, %.0f MB; decodes %.0f ms (longest %.1f), uploads %.0f "
      "ms (longest %.1f); ahead %u, drawn %u, dropped %u, waiting %.0f MB; "
      "%u by a short name, %u refused\n",
      stats.loaded, stats.registered, stats.failed, static_cast<double>(stats.bytes) / (1 << 20),
      stats.loadMsTotal, stats.loadMsMax, stats.uploadMsTotal, stats.uploadMsMax, stats.prepared,
      stats.preparedUsed, stats.preparedDropped, static_cast<double>(stats.preparedBytes) / (1 << 20),
      stats.shortNames, stats.refused);
}

int TexturePackCommand(const std::string& pack, bool remove)
{
  const std::string dir = TexturesDir();
  if (remove)
  {
    if (!TexturePackImport::Remove(dir))
    {
      Log("Can't remove %sGEA\n", dir.c_str());
      return 1;
    }
    Log("Texture packs removed\n");
    return 0;
  }
  std::string summary;
  const std::string error = TexturePackImport::Import(
      pack, dir, &summary, [](const std::string& status) { Log("%s\n", status.c_str()); });
  if (!error.empty())
  {
    Log("Import failed: %s\n", error.c_str());
    return 1;
  }
  Log("Imported. Now in %sGEA: %s\n", dir.c_str(), summary.c_str());
  const int bc7 = TexturePackImport::Bc7Count(dir);
  if (bc7 > 0)
    Log("%d of these are BC7 DDS textures, which most phones can't load.\n", bc7);
  return 0;
}
}  // namespace host
