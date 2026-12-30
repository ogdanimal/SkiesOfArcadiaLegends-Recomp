// Unit tests for standalone/src/settings.cpp (no game data, no GPU/SDL).
// SPDX-License-Identifier: GPL-3.0-or-later
#include "host.h"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>

namespace fs = std::filesystem;

namespace host
{
void Log(const char* /*fmt*/, ...) {}
void MenuMessage(const std::string& /*text*/, int /*milliseconds*/) {}
}  // namespace host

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
    path = fs::temp_directory_path() / ("skies_test_settings_" + std::to_string(stamp));
    fs::create_directories(path);
  }
  ~TempDir()
  {
    std::error_code ec;
    fs::remove_all(path, ec);
  }
};

void WriteText(const fs::path& p, const std::string& text)
{
  fs::create_directories(p.parent_path());
  std::ofstream out(p, std::ios::binary | std::ios::trunc);
  out << text;
}

std::string ReadText(const fs::path& p)
{
  std::ifstream in(p, std::ios::binary);
  return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}
}  // namespace

int main()
{
  using host::SettingFile;
  TempDir tmp;

  // Seed Dolphin.ini with CRLF endings, an untouched section, booleans, and hex MSAA-style value.
  const fs::path config = tmp.path / "Config";
  WriteText(config / "Dolphin.ini",
            "; comment line\r\n"
            "[Core]\r\n"
            "KeepMe = yes\r\n"
            "\r\n"
            "[Skies]\r\n"
            "FrameMode = 1\r\n"
            "BoolLower = true\r\n"
            "BoolUpper = False\r\n"
            "EmptyKey =\r\n"
            "BadInt = abc\r\n");
  WriteText(config / "GFX.ini",
            "[Settings]\r\n"
            "MSAA = 0x4\r\n"
            "ShowFPS = True\r\n");

  host::SettingsInit(tmp.path.string());

  CHECK(host::SettingsUserDir() == tmp.path.string());
  CHECK(host::SettingsConfigDir() == config.string());

  // Existing values and parsing rules.
  CHECK(host::SettingGet(SettingFile::Main, "Skies", "FrameMode", -1) == 1);
  CHECK(host::SettingGet(SettingFile::Main, "Skies", "BoolLower", 0) == 1);
  CHECK(host::SettingGet(SettingFile::Main, "Skies", "BoolUpper", 1) == 0);
  CHECK(host::SettingGet(SettingFile::Main, "Skies", "EmptyKey", 42) == 42);
  CHECK(host::SettingGet(SettingFile::Main, "Skies", "BadInt", 99) == 99);
  CHECK(host::SettingGet(SettingFile::Main, "Skies", "Missing", 7) == 7);
  CHECK(host::SettingGet(SettingFile::Gfx, "Settings", "MSAA", 0) == 4);
  CHECK(host::SettingGet(SettingFile::Gfx, "Settings", "ShowFPS", 0) == 1);
  CHECK(host::SettingGetString(SettingFile::Main, "Core", "KeepMe") == "yes");

  // Updates + new key in existing section + new section.
  host::SettingSet(SettingFile::Main, "Skies", "FrameMode", 2, false);
  host::SettingSet(SettingFile::Main, "Skies", "Language", 2, false);
  host::SettingSet(SettingFile::Main, "DSP", "Volume", 80, false);
  host::SettingSet(SettingFile::Gfx, "Settings", "HiresTextures", 1, true);
  host::SettingSetString(SettingFile::Gfx, "Settings", "Renderer", "Vulkan");
  host::SettingsSave();

  // Reload and confirm persistence + untouched lines preserved.
  host::SettingsInit(tmp.path.string());
  CHECK(host::SettingGet(SettingFile::Main, "Skies", "FrameMode", -1) == 2);
  CHECK(host::SettingGet(SettingFile::Main, "Skies", "Language", -1) == 2);
  CHECK(host::SettingGet(SettingFile::Main, "DSP", "Volume", -1) == 80);
  CHECK(host::SettingGet(SettingFile::Gfx, "Settings", "HiresTextures", 0) == 1);
  CHECK(host::SettingGetString(SettingFile::Gfx, "Settings", "Renderer") == "Vulkan");

  const std::string saved_dolphin = ReadText(config / "Dolphin.ini");
  CHECK(saved_dolphin.find("; comment line") != std::string::npos);
  CHECK(saved_dolphin.find("KeepMe = yes") != std::string::npos);

  // Without a user dir, settings stay in memory only.
  host::SettingsInit("");
  CHECK(host::SettingsUserDir().empty());
  CHECK(host::SettingGet(SettingFile::Main, "Skies", "FrameMode", 5) == 5);
  host::SettingSet(SettingFile::Main, "Skies", "FrameMode", 1, false);
  CHECK(host::SettingGet(SettingFile::Main, "Skies", "FrameMode", 5) == 1);
  host::SettingsSave();

  if (g_failures == 0)
  {
    std::printf("test_settings: all checks passed\n");
    return 0;
  }
  std::fprintf(stderr, "test_settings: %d failure(s)\n", g_failures);
  return 1;
}
