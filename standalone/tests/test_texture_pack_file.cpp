// Unit tests for standalone/src/texture_pack_file.h helpers (no game data, no GPU/SDL).
// SPDX-License-Identifier: GPL-3.0-or-later
#include "texture_pack_file.h"

#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>

namespace fs = std::filesystem;

namespace
{
int g_failures = 0;

void Check(bool cond, const char* expr, int line)
{
  if (!cond)
  {
    std::fprintf(stderr, "FAIL line %d: %s\n", line, expr);
    ++g_failures;
  }
}

#define CHECK(expr) Check((expr), #expr, __LINE__)

struct TempDir
{
  fs::path path;
  TempDir()
  {
    const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
    path = fs::temp_directory_path() / ("skies_test_tpfile_" + std::to_string(stamp));
    fs::create_directories(path);
  }
  ~TempDir()
  {
    std::error_code ec;
    fs::remove_all(path, ec);
  }
};
}  // namespace

int main()
{
  // UTF16ToUTF8: ASCII, 2-byte (é), 3-byte (€), surrogate pair (U+1F600).
  CHECK(UTF16ToUTF8(u"Skies") == "Skies");
  CHECK(UTF16ToUTF8(u"\u00E9") == "\xC3\xA9");
  CHECK(UTF16ToUTF8(u"\u20AC") == "\xE2\x82\xAC");
  CHECK(UTF16ToUTF8(u"\U0001F600") == "\xF0\x9F\x98\x80");
  CHECK(UTF16ToUTF8(u"").empty());

  // Path round-trip.
  const std::string utf8_name = "GEA/caf\xC3\xA9.png";
  CHECK(PathToString(StringToPath(utf8_name)) == utf8_name);

  // ScopeGuard executes on scope exit.
  bool ran = false;
  {
    Common::ScopeGuard guard([&] { ran = true; });
    CHECK(!ran);
  }
  CHECK(ran);

  // ScanDirectoryTree finds files and subdirectories.
  TempDir tmp;
  const fs::path sub = tmp.path / "GEA";
  fs::create_directories(sub);
  {
    std::ofstream(sub / "tex1_24x24_test.png") << "x";
  }
  const File::FSTEntry tree = File::ScanDirectoryTree(PathToString(tmp.path), true);
  CHECK(tree.isDirectory);
  CHECK(tree.children.size() == 1);
  if (tree.children.size() == 1)
  {
    CHECK(tree.children[0].isDirectory);
    CHECK(tree.children[0].virtualName == "GEA");
    CHECK(tree.children[0].children.size() == 1);
    if (tree.children[0].children.size() == 1)
      CHECK(tree.children[0].children[0].virtualName == "tex1_24x24_test.png");
  }

  if (g_failures == 0)
  {
    std::printf("test_texture_pack_file: all checks passed\n");
    return 0;
  }
  std::fprintf(stderr, "test_texture_pack_file: %d failure(s)\n", g_failures);
  return 1;
}
