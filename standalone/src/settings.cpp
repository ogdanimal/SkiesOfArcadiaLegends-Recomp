// Player settings in the Dolphin build's files, so both builds share one set of choices: the user
// folder's Config/Dolphin.ini ([Skies] as Core/Config/SkiesSettings.cpp names them, [DSP] Volume)
// and Config/GFX.ini ([Settings] InternalResolution / ShowFPS, [Hardware] VSync), and controller 1's
// bindings in Config/GCPadNew.ini (input.cpp, as the launchers' Controls pages). Only the lines
// that change are rewritten; everything else in the files stays as it was. Without a user folder
// the settings live for the run only.
// SPDX-License-Identifier: GPL-3.0-or-later
#include "host.h"

#include <algorithm>
#include <atomic>
#include <cctype>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

namespace host
{
namespace
{
std::atomic<u32> s_edition{1};  // another one after each change of a file's lines
int s_held_mode = 1;             // SKIES_SETTINGS_HELD: 0 off, 1 on, 2 verify

struct IniFile
{
  std::filesystem::path path;
  std::vector<std::string> lines;
  bool dirty = false;

  void Load()
  {
    lines.clear();
    std::ifstream in(path, std::ios::binary);
    for (std::string line; std::getline(in, line);)
    {
      if (!line.empty() && line.back() == '\r')
        line.pop_back();
      lines.push_back(line);
    }
    s_edition.fetch_add(1, std::memory_order_release);
  }

  static std::string Trim(const std::string& s)
  {
    size_t a = 0, b = s.size();
    while (a < b && std::isspace(static_cast<unsigned char>(s[a])))
      ++a;
    while (b > a && std::isspace(static_cast<unsigned char>(s[b - 1])))
      --b;
    return s.substr(a, b - a);
  }

  static bool IsSection(const std::string& line, std::string* name)
  {
    const std::string t = Trim(line);
    if (t.size() < 2 || t.front() != '[' || t.back() != ']')
      return false;
    if (name)
      *name = t.substr(1, t.size() - 2);
    return true;
  }

  // The line index of section/key, or -1; *insert_at: where a new key of that section goes (-1:
  // the section isn't there).
  int Find(const std::string& section, const std::string& key, int* insert_at) const
  {
    bool in_section = false;
    if (insert_at)
      *insert_at = -1;
    for (int i = 0; i < static_cast<int>(lines.size()); ++i)
    {
      std::string name;
      if (IsSection(lines[i], &name))
      {
        in_section = name == section;
        if (in_section && insert_at)
          *insert_at = i + 1;
        continue;
      }
      if (!in_section)
        continue;
      const size_t eq = lines[i].find('=');
      if (eq != std::string::npos && Trim(lines[i].substr(0, eq)) == key)
        return i;
      if (insert_at && !Trim(lines[i]).empty())
        *insert_at = i + 1;
    }
    return -1;
  }

  bool Get(const std::string& section, const std::string& key, std::string* value) const
  {
    const int i = Find(section, key, nullptr);
    if (i < 0)
      return false;
    *value = Trim(lines[i].substr(lines[i].find('=') + 1));
    return true;
  }

  void Set(const std::string& section, const std::string& key, const std::string& value)
  {
    int insert_at;
    const int i = Find(section, key, &insert_at);
    const std::string line = key + " = " + value;
    if (i >= 0)
    {
      if (lines[i] == line)
        return;
      lines[i] = line;
    }
    else if (insert_at >= 0)
    {
      lines.insert(lines.begin() + insert_at, line);
    }
    else
    {
      if (!lines.empty() && !Trim(lines.back()).empty())
        lines.push_back("");
      lines.push_back("[" + section + "]");
      lines.push_back(line);
    }
    dirty = true;
    s_edition.fetch_add(1, std::memory_order_release);
  }

  // False: the file keeps what it had, and the next save tries again
  bool Save()
  {
    if (!dirty || path.empty())
      return true;
    std::error_code ec;
    std::filesystem::create_directories(path.parent_path(), ec);
    std::filesystem::path tmp = path;
    tmp += ".tmp";
    bool wrote = false;
    {
      std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
      for (const std::string& line : lines)
        out << line << '\n';
      out.close();  // a full disk shows only once the buffer is written: the good file must stay then
      wrote = static_cast<bool>(out);
    }
    if (!wrote)
    {
      Log("[settings] cannot write %s\n", tmp.string().c_str());
      std::filesystem::remove(tmp, ec);
      return false;
    }
    std::filesystem::rename(tmp, path, ec);
    if (ec)
    {
      Log("[settings] cannot replace %s: %s\n", path.string().c_str(), ec.message().c_str());
      return false;
    }
    dirty = false;
    return true;
  }
};

IniFile s_files[3];  // SettingFile::Main, SettingFile::Gfx, SettingFile::Pad
std::string s_config_dir;
std::string s_user_dir;

// The settings a run's result can depend on, as "Section/Key=value" in the files' order. A folder's name stays out.
std::vector<std::pair<std::string, std::string>> Listed()
{
  std::vector<std::pair<std::string, std::string>> all;
  for (const SettingFile file : {SettingFile::Main, SettingFile::Gfx})
  {
    std::string section;
    for (const std::string& line : s_files[static_cast<int>(file)].lines)
    {
      if (IniFile::IsSection(line, &section))
        continue;
      const size_t eq = line.find('=');
      if (eq == std::string::npos)
        continue;
      const std::string key = IniFile::Trim(line.substr(0, eq));
      std::string value = IniFile::Trim(line.substr(eq + 1));
      const bool ours = file == SettingFile::Main ?
                            section == "Skies" || section == "DSP" || (section == "Core" && key == "GFXBackend") :
                            section == "Settings" || section == "Hardware" || section == "Enhancements";
      if (!ours || key.empty() || key[0] == '#' || key[0] == ';')
        continue;
      if (value.find_first_of("/\\") != std::string::npos)
        value = "(a path)";
      else if (value.size() > 80)
        value = value.substr(0, 77) + "...";
      all.emplace_back(section + "/" + key, std::move(value));
    }
  }
  return all;
}
bool s_listed = false;  // LogRunSettings was here: from now on each change gets a line
std::vector<std::pair<std::string, std::string>> s_logged;
}  // namespace

void SettingsInit(const std::string& user_dir)
{
  const char* held = std::getenv("SKIES_SETTINGS_HELD");
  s_held_mode = held && held[0] == '0' ? 0 : held && !std::strcmp(held, "verify") ? 2 : 1;
  for (IniFile& f : s_files)
    f = {};
  s_edition.fetch_add(1, std::memory_order_release);
  s_config_dir.clear();
  s_user_dir = user_dir;
  if (user_dir.empty())
    return;
  const std::filesystem::path config = std::filesystem::path(user_dir) / "Config";
  s_config_dir = config.string();
  s_files[0].path = config / "Dolphin.ini";
  s_files[1].path = config / "GFX.ini";
  s_files[2].path = config / "GCPadNew.ini";
  for (IniFile& f : s_files)
    f.Load();
}

const std::string& SettingsConfigDir()
{
  return s_config_dir;
}

const std::string& SettingsUserDir()
{
  return s_user_dir;
}

int SettingGet(SettingFile file, const char* section, const char* key, int fallback)
{
  std::string value;
  if (!s_files[static_cast<int>(file)].Get(section, key, &value) || value.empty())
    return fallback;
  if (value == "True" || value == "true")
    return 1;
  if (value == "False" || value == "false")
    return 0;
  char* end = nullptr;
  // Base 0 as Dolphin's TryParse: it writes u32 settings (MSAA) as 0x hex
  const long v = std::strtol(value.c_str(), &end, 0);
  return end && end != value.c_str() ? static_cast<int>(v) : fallback;
}

int SettingGet(SettingFile file, const char* section, const char* key, int fallback, const SettingHeld& held)
{
  // The edition first: a change while the lines are read leaves an old edition here, and the next call reads again
  const u32 edition = s_edition.load(std::memory_order_acquire);
  const u64 was = held.at.load(std::memory_order_relaxed);
  const bool kept = (was >> 32) == edition && s_held_mode != 0;
  if (kept && s_held_mode == 1)
    return static_cast<int>(static_cast<u32>(was));
  const int value = SettingGet(file, section, key, fallback);
  if (kept)
  {
    static std::atomic<u64> s_checked{0}, s_differ{0};
    if (value != static_cast<int>(static_cast<u32>(was)) && s_edition.load(std::memory_order_acquire) == edition && ++s_differ <= 10)
      Log("[settings] %s/%s: kept %d, in the file %d\n", section, key, static_cast<int>(static_cast<u32>(was)), value);
    if (const u64 checked = ++s_checked; checked % 100000 == 0)
      Log("[settings] %llu kept numbers compared, %llu differ\n", static_cast<unsigned long long>(checked),
          static_cast<unsigned long long>(s_differ.load()));
  }
  held.at.store(u64{edition} << 32 | static_cast<u32>(value), std::memory_order_relaxed);
  return value;
}

void SettingSet(SettingFile file, const char* section, const char* key, int value, bool boolean)
{
  s_files[static_cast<int>(file)].Set(section, key,
                                      boolean ? (value ? "True" : "False") : std::to_string(value));
}

std::string SettingGetString(SettingFile file, const char* section, const char* key)
{
  std::string value;
  s_files[static_cast<int>(file)].Get(section, key, &value);
  return value;
}

void SettingSetString(SettingFile file, const char* section, const char* key, const std::string& value)
{
  s_files[static_cast<int>(file)].Set(section, key, value);
}

// For tools/check-runs.py, beside run_id.cpp's lines
void LogRunSettings()
{
  s_logged = Listed();
  s_listed = true;
  for (const auto& [name, value] : s_logged)
    Log("[run] setting %s=%s\n", name.c_str(), value.c_str());
  Log("[run] settings: %u\n", static_cast<unsigned>(s_logged.size()));
}

void SettingsSave()
{
  if (s_listed && (s_files[0].dirty || s_files[1].dirty))
  {
    auto now = Listed();
    for (const auto& one : now)
      if (std::find(s_logged.begin(), s_logged.end(), one) == s_logged.end())
        Log("[run] setting now %s=%s\n", one.first.c_str(), one.second.c_str());
    s_logged = std::move(now);
  }
  bool saved = true;
  for (IniFile& f : s_files)
    saved = f.Save() && saved;
  static bool s_told = false;  // once, until a save works again
  if (!saved && !s_told)
    MenuMessage("Settings can't be saved. Is the disk full?", 5000);
  s_told = !saved;
}
}  // namespace host
