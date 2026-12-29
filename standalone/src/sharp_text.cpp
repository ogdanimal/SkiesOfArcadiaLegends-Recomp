// Sharp letters without a texture pack (issue 29). A trial: SKIES_SHARP_TEXT=1 draws them for the picture's height, 2 to 10 at that many
// times the game's size; off without it.
//
// The game writes its text with pictures of 24x24 points from its file FontData, two narrow letters side by side in each. Every letter
// has a fixed box of 12x24. Here the same letters are drawn from the program's own font into bigger pictures, each where the
// game's stands in its box, and handed to Aurora in place of the game's (as a texture pack's are, which go first). So widths and line breaks stay.
// Only the narrow letters, and only for a FontData that is known by its hash: a translation's may have other signs at the same places.
// SPDX-License-Identifier: GPL-3.0-or-later
#include "host.h"
#include "ui_font.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <memory>
#include <vector>

#include <aurora/texture.hpp>

#define STBTT_STATIC
#define STB_TRUETYPE_IMPLEMENTATION
#if defined(__GNUC__) || defined(__clang__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#endif
#include "imstb_truetype.h"
#if defined(__GNUC__) || defined(__clang__)
#pragma GCC diagnostic pop
#endif

namespace host
{
namespace
{
constexpr u32 BOX = 24, NARROW = 12, PICTURE = BOX * BOX / 2;  // points, points, bytes
constexpr u32 FORMAT_I4 = 0, FORMAT_RGBA8 = 0x46;              // GX_TF_I4, GX_TF_RGBA8_PC
constexpr float CAP_TOP = 2.0f, BASE = 21.0f;                  // the rows a capital letter fills in the game's pictures
constexpr float BAR = 2.0f, BAR_WIDE = 6.0f;                   // the capital I's bars, as thick and wide as the game's
constexpr float EDGE = 0.5f;                                   // free at a box's sides: the neighbour lies right behind

struct KnownFont
{
  const char* file;
  u64 hash;  // FNV-1a of the file
  u32 pairs;
};
constexpr std::array<KnownFont, 3> KNOWN = {{{"FontData.US", 0xb6c9793dc9bdf103ull, 48},
                                             {"FontData.EU", 0x390f2f5a52900328ull, 112},
                                             {"FontData.jp", 0x00c55a712c98e42bull, 48}}};

u32 Big(const std::vector<u8>& f, size_t at)
{
  return at + 4 <= f.size() ? u32{f[at]} << 24 | u32{f[at + 1]} << 16 | u32{f[at + 2]} << 8 | f[at + 3] : 0;
}

// One picture of the font's first table, unpacked. False: the file ends too early
bool Unpack(const std::vector<u8>& file, u32 index, std::array<u8, PICTURE>& out)
{
  const size_t entry = size_t{Big(file, Big(file, 8))} + 8 * size_t{index};
  const u32 kind = Big(file, entry);
  size_t at = Big(file, entry + 4);
  if (!at || at >= file.size())
    return false;
  if (!(kind >> 16))
  {
    if (at + PICTURE > file.size())
      return false;
    std::copy_n(file.begin() + static_cast<std::ptrdiff_t>(at), PICTURE, out.begin());
    return true;
  }
  for (u32 filled = 0; filled < PICTURE; at += 2)  // (a byte, how often)
  {
    if (at + 2 > file.size() || !file[at + 1])
      return false;
    for (u32 n = file[at + 1]; n && filled < PICTURE; --n)
      out[filled++] = file[at];
  }
  return true;
}

// XXH64 of a picture, seed 0: the number Aurora looks a texture up by. For whole steps of 32 bytes, as these nine
u64 TextureHash(const std::array<u8, PICTURE>& picture)
{
  static_assert(PICTURE % 32 == 0);
  constexpr u64 A = 0x9E3779B185EBCA87ull, B = 0xC2B2AE3D27D4EB4Full, C = 0x165667B19E3779F9ull, D = 0x85EBCA77C2B2AE63ull;
  const auto mix = [](u64 lane, u64 word) { return std::rotl(lane + word * B, 31) * A; };
  std::array<u64, 4> lanes = {A + B, B, 0, 0 - A};
  for (u32 at = 0; at < PICTURE; at += 8)
  {
    u64 word = 0;
    for (u32 i = 8; i--;)
      word = word << 8 | picture[at + i];
    u64& lane = lanes[at / 8 % 4];
    lane = mix(lane, word);
  }
  u64 hash = std::rotl(lanes[0], 1) + std::rotl(lanes[1], 7) + std::rotl(lanes[2], 12) + std::rotl(lanes[3], 18);
  for (const u64 lane : lanes)
    hash = (hash ^ mix(0, lane)) * A + D;
  hash += PICTURE;
  hash = (hash ^ hash >> 33) * B;
  hash = (hash ^ hash >> 29) * C;
  return hash ^ hash >> 32;
}

// The brightness, 0 to 15, of a point: 4 bits each, in blocks of 8x8
u32 Point(const std::array<u8, PICTURE>& picture, u32 x, u32 y)
{
  const u8 two = picture[(y / 8 * 3 + x / 8) * 32 + y % 8 * 4 + x % 8 / 2];
  return x & 1 ? two & 15 : two >> 4;
}

// The part of a letter's box that the game's letter fills, in points
struct Ink
{
  float left, right, top, bottom;
};
bool FindInk(const std::array<u8, PICTURE>& picture, u32 half, Ink& ink)
{
  u32 left = NARROW, right = 0, top = BOX, bottom = 0;
  for (u32 y = 0; y < BOX; ++y)
    for (u32 x = 0; x < NARROW; ++x)
      if (Point(picture, half * NARROW + x, y) > 5)
      {
        left = std::min(left, x);
        right = std::max(right, x + 1);
        top = std::min(top, y);
        bottom = std::max(bottom, y + 1);
      }
  ink = {static_cast<float>(left), static_cast<float>(right), static_cast<float>(top), static_cast<float>(bottom)};
  return right > left;
}

// The sign the game draws for a code: Windows' Western set, but for a few
int Sign(u32 code)
{
  switch (code)
  {
  case '<':
    return 0x2039;
  case '>':
    return 0x203A;
  case '[':
    return 0x201C;
  case ']':
    return 0x201D;
  case '\\':
    return 0xA5;
  default:
    break;
  }
  static constexpr std::array<u16, 32> HIGH = {0,      0,      0x201A, 0x0192, 0x201E, 0x2026, 0x2020, 0x2021, 0x02C6, 0x2030, 0x0160,
                                               0x2039, 0x0152, 0,      0,      0,      0,      0x2018, 0x2019, 0x201C, 0x201D, 0x2022,
                                               0x2013, 0x2014, 0x02DC, 0x2122, 0x0161, 0x203A, 0x0153, 0,      0,      0x0178};
  return code >= 0x80 && code < 0xA0 ? HIGH[code - 0x80] : static_cast<int>(code);
}

// The capital I, with and without an accent: a bare stroke in our font, with a bar at both ends in the game's ("Item" would begin like an l)
bool HasBars(int sign)
{
  return sign == 'I' || (sign >= 0xCC && sign <= 0xCF);
}

// One letter into its half of the picture (RGBA, `scale` pixels a point). False: the font hasn't got it
bool Draw(const stbtt_fontinfo& font, float cap_height, int glyph, bool bars, const Ink& ink, u32 half, u32 scale, std::vector<u8>& out)
{
  int x0, y0, x1, y1;
  if (!glyph || !stbtt_GetGlyphBox(&font, glyph, &x0, &y0, &x1, &y1) || x1 <= x0 || y1 <= y0)
    return false;
  const float size = static_cast<float>(scale), box = static_cast<float>(NARROW), high = static_cast<float>(BOX);
  float tall = (BASE - CAP_TOP) / cap_height, base = BASE;  // points a font unit
  const float wide = std::min(tall, (box - 2 * EDGE) / static_cast<float>(x1 - x0));
  float tail = 1.0f;  // what hangs below the line (g, p, Q, a comma) is made shorter if the box ends first: the game's hang little too
  if (y1 <= 0 || base - static_cast<float>(y1) * tall < 0.0f)
  {
    // (a capital with an accent, or a sign wholly below the line: as high as the game's)
    tall = (ink.bottom - ink.top) / static_cast<float>(y1 - y0);
    base = ink.bottom + static_cast<float>(y0) * tall;
  }
  else if (const float below = -static_cast<float>(y0) * tall; base + below > high - EDGE)
    tail = (high - EDGE - base) / below;
  const float width = static_cast<float>(x1 - x0) * wide;
  const float left = std::clamp((ink.left + ink.right - width) / 2, EDGE, std::max(EDGE, box - EDGE - width));
  const float origin = (left - static_cast<float>(x0) * wide) * size, line = base * size;
  const float shift_x = origin - std::floor(origin), shift_y = line - std::floor(line);
  stbtt_vertex* shape = nullptr;
  const int corners = stbtt_GetGlyphShape(&font, glyph, &shape);
  const auto hang = [tail](auto y) { return y < 0 ? static_cast<decltype(y)>(std::lround(static_cast<float>(y) * tail)) : y; };
  for (int i = 0; i < corners; ++i)
  {
    shape[i].y = hang(shape[i].y);
    shape[i].cy = hang(shape[i].cy);
    shape[i].cy1 = hang(shape[i].cy1);
  }
  const int left_px = static_cast<int>(std::floor(static_cast<float>(x0) * wide * size + shift_x));
  const int right_px = static_cast<int>(std::ceil(static_cast<float>(x1) * wide * size + shift_x));
  const int top_px = static_cast<int>(std::floor(-static_cast<float>(y1) * tall * size + shift_y));
  const int bottom_px = static_cast<int>(std::ceil(-static_cast<float>(hang(y0)) * tall * size + shift_y));
  const int w = right_px - left_px, h = bottom_px - top_px;
  if (corners <= 0 || w <= 0 || h <= 0)
  {
    stbtt_FreeShape(&font, shape);
    return false;
  }
  std::vector<u8> gray(static_cast<size_t>(w) * static_cast<size_t>(h));
  stbtt__bitmap bitmap{};
  bitmap.w = w;
  bitmap.h = h;
  bitmap.stride = w;
  bitmap.pixels = gray.data();
  stbtt_Rasterize(&bitmap, 0.35f, shape, corners, wide * size, tall * size, shift_x, shift_y, left_px, top_px, 1, font.userdata);
  stbtt_FreeShape(&font, shape);
  const int across = static_cast<int>(NARROW * scale), down = static_cast<int>(BOX * scale);
  const int to_x = static_cast<int>(std::floor(origin)) + left_px, to_y = static_cast<int>(std::floor(line)) + top_px;
  for (int y = 0; y < h; ++y)
    for (int x = 0; x < w; ++x)
    {
      const int px = to_x + x, py = to_y + y;
      if (px < 0 || px >= across || py < 0 || py >= down)
        continue;
      const size_t at = static_cast<size_t>(py) * static_cast<size_t>(across) * 2 + half * static_cast<size_t>(across) + static_cast<size_t>(px);
      std::fill_n(out.begin() + static_cast<std::ptrdiff_t>(at * 4), 4, gray[static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x)]);
    }
  if (bars)
  {
    // On the stroke's middle (an accent makes the letter's own box lopsided), on whole pixels
    int advance = 0, bearing = 0;
    stbtt_GetGlyphHMetrics(&font, glyph, &advance, &bearing);
    const auto pixel = [size](float points) { return static_cast<int>(std::lround(points * size)); };
    const float middle = left + (static_cast<float>(advance) / 2 - static_cast<float>(x0)) * wide;
    const int from = pixel(std::max(middle - BAR_WIDE / 2, EDGE)), to = pixel(std::min(middle + BAR_WIDE / 2, box - EDGE)), thick = pixel(BAR);
    for (const int top : {pixel(base - cap_height * tall), pixel(base) - thick})
      for (int py = std::max(top, 0); py < std::min(top + thick, down); ++py)
      {
        const size_t row = static_cast<size_t>(py) * static_cast<size_t>(across) * 2 + half * static_cast<size_t>(across);
        std::fill(out.begin() + static_cast<std::ptrdiff_t>((row + static_cast<size_t>(from)) * 4),
                  out.begin() + static_cast<std::ptrdiff_t>((row + static_cast<size_t>(to)) * 4), u8{255});
      }
  }
  return true;
}

struct Letters
{
  u32 scale = 0;
  std::vector<u64> hashes;
  std::vector<std::vector<u8>> pictures;
};

// The video thread's: what is registered, and its pictures (Aurora keeps only their addresses)
std::shared_ptr<Letters> s_shown;
aurora::texture::ReplacementGroup s_group;

void Show(std::shared_ptr<Letters> letters)
{
  aurora::texture::unregister_replacements(s_group);
  s_group = {};
  s_shown = std::move(letters);
  for (size_t i = 0; i < s_shown->pictures.size(); ++i)
    s_group.registrations.push_back(aurora::texture::register_replacement(
        aurora::texture::TextureSourceKey{.textureHash = s_shown->hashes[i], .width = BOX, .height = BOX, .format = FORMAT_I4},
        {.bytes = s_shown->pictures[i],
         .width = BOX * s_shown->scale,
         .height = BOX * s_shown->scale,
         .mipCount = 1,
         .gxFormat = FORMAT_RGBA8,
         .label = "Sharp letters"},
        {.priority = -1}));
}

std::shared_ptr<Letters> Make(u32 scale)
{
  const auto begun = std::chrono::steady_clock::now();
  std::vector<u8> file;
  const KnownFont* known = nullptr;
  for (const KnownFont& one : KNOWN)
    if (!known && DiscFile(one.file, file))
    {
      u64 hash = 0xcbf29ce484222325ull;
      for (const u8 byte : file)
        hash = (hash ^ byte) * 0x100000001b3ull;
      if (hash == one.hash)
        known = &one;
    }
  const auto data = moderngekko::frontend::UiFont(false);
  stbtt_fontinfo font{};
  int x0, y0, x1, cap = 0;
  if (!known || !stbtt_InitFont(&font, static_cast<const unsigned char*>(data.data), 0) ||
      !stbtt_GetCodepointBox(&font, 'H', &x0, &y0, &x1, &cap) || cap <= 0)
  {
    Log("[letters] no sharp letters: %s\n", known ? "the font can't be read" : "the game's FontData isn't one known here");
    return nullptr;
  }
  auto letters = std::make_shared<Letters>();
  letters->scale = scale;
  u32 drawn = 0;
  for (u32 pair = 0; pair < known->pairs; ++pair)
  {
    std::array<u8, PICTURE> picture;
    if (!Unpack(file, pair, picture))
      break;
    std::vector<u8> pixels(size_t{BOX} * scale * BOX * scale * 4);
    u32 signs = 0;
    bool whole = true;  // both letters: else the game's own picture stays
    for (u32 half = 0; half < 2; ++half)
    {
      Ink ink;
      if (!FindInk(picture, half, ink))
        continue;
      const int sign = Sign(0x20 + pair * 2 + half);
      whole = whole && sign && Draw(font, static_cast<float>(cap), stbtt_FindGlyphIndex(&font, sign), HasBars(sign), ink, half, scale, pixels);
      ++signs;
    }
    if (!whole || !signs)
      continue;
    letters->hashes.push_back(TextureHash(picture));
    letters->pictures.push_back(std::move(pixels));
    drawn += signs;
  }
  Log("[letters] %u sharp letters in %zu of %u pictures of %ux%u, from %s, in %.0f ms\n", drawn, letters->pictures.size(), known->pairs,
      BOX * scale, BOX * scale, known->file,
      std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - begun).count());
  return letters;
}
}  // namespace

void SharpText(u32 picture_height)
{
  static const int s_wish = [] {
    const char* env = std::getenv("SKIES_SHARP_TEXT");
    return env ? std::atoi(env) : 0;
  }();
  static u32 s_scale = 0;
  if (s_wish <= 0 || !picture_height)
    return;
  const u32 scale = s_wish > 1 ? std::min<u32>(static_cast<u32>(s_wish), 10) : std::clamp<u32>((picture_height + 479) / 480, 2, 10);
  if (scale == s_scale)
    return;
  s_scale = scale;
  if (auto letters = Make(scale))
    VideoPost([letters] { Show(letters); });
}
}  // namespace host
