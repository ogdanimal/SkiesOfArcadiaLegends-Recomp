// The Steam Deck tuning (issue #43): the timing and audio switches tested together on a Deck, set
// at the start when the game runs on one. Each is an environment variable its own code reads on first use; one
// that's already set is left alone. Off: the in-game menu's Sound tab ([Skies] DeckTuning = 0) or
// SKIES_DECK_TUNING=0; SKIES_DECK_TUNING=1 turns it on elsewhere, for tests.
// SPDX-License-Identifier: GPL-3.0-or-later
#include "host.h"
#include "tuning_disc.h"

#include <cstdio>
#include <cstdlib>
#include <string>
#include <string_view>

namespace host
{
#if defined(__linux__) && !defined(__ANDROID__) && defined(__x86_64__)
namespace
{
struct Switch
{
  const char* name;
  const char* value;
};
constexpr Switch SWITCHES[] = {
    // Loading into and out of a battle on the world map
    {"SKIES_DI_BATTLE", "1"}, {"SKIES_MAP_DECODE", "1"}, {"SKIES_MODEL_TRIAL", "1"}, {"SKIES_MODEL_FOLD", "1"},
    {"SKIES_ANTONIO_ENTRY", "1"}, {"SKIES_AFFINE", "1"}, {"SKIES_COPY", "1"},
    // Waits for the music and the voices jump to the drive's next event
    {"SKIES_MUSIC_WAIT", "1"}, {"SKIES_ENTRY_MUSIC_WAIT", "1"}, {"SKIES_VOICE_WAIT", "1"}, {"SKIES_DSP_WAIT", "1"},
    {"SKIES_LOAD_WAIT", "1"}, {"SKIES_ENTRY_INFO", "1"},
    // Attacks and victory poses start without a pause for their effects and voices
    {"SKIES_BATTLE_FILES", "1"},
    {"SKIES_VI_CARRY", "1"},
    // After a state load
    {"SKIES_RESTORE_LIMIT", "1"}, {"SKIES_RESTORE_LEAD", "1"}, {"SKIES_RESTORE_RETURN", "1"},
    {"SKIES_RESTORE_RESERVE_MS", "9"}, {"SKIES_RECENT_STATE", "1"},
    // 60 fps gives way while the sound runs low, and comes back after
    {"SKIES_INTERP_AUDIO", "1"}, {"SKIES_INTERP_RECOVER_FIELD", "1"},
    {"SKIES_GX_LIST_BUDGET", "1"}, {"SKIES_SHADER_PAIR", "1"},
    {"DOL_AUDIO_TARGET_MS", "40"}, {"DOL_AUDIO_PREBUFFER_MS", "40"},
};
// The switches this process set: the menu's restart runs the program again with the same environment, and the
// setting may have changed since
constexpr const char* SET_BY_US = "SKIES_DECK_TUNING_SET";

std::string ReadLine(const char* path)
{
  char line[64] = {};
  if (std::FILE* f = std::fopen(path, "r"))
  {
    if (!std::fgets(line, sizeof(line), f))
      line[0] = 0;
    std::fclose(f);
  }
  std::string text = line;
  while (!text.empty() && (text.back() == '\n' || text.back() == ' '))
    text.pop_back();
  return text;
}

// Valve's names for the LCD and the OLED model; the same in Gaming Mode, the desktop and an AppImage
bool IsSteamDeck()
{
  static const bool deck = [] {
    const std::string product = ReadLine("/sys/class/dmi/id/product_name");
    return ReadLine("/sys/class/dmi/id/sys_vendor") == "Valve" && (product == "Jupiter" || product == "Galileo");
  }();
  return deck;
}

bool s_offered = false;
}  // namespace

void DeckTuningApply(std::string_view disc_id)
{
  if (const char* list = std::getenv(SET_BY_US))
  {
    const std::string names = list;
    for (const Switch& s : SWITCHES)
      if (names.find(std::string(",") + s.name + ",") != std::string::npos)
        unsetenv(s.name);
    unsetenv(SET_BY_US);
  }
  const char* const force = std::getenv("SKIES_DECK_TUNING");
  const bool forced_on = force && std::string_view(force) == "1";
  s_offered = FindTuningDisc(disc_id) && (forced_on || IsSteamDeck());
  if (!s_offered)
    return;
  if (force ? !forced_on : SettingGet(SettingFile::Main, "Skies", "DeckTuning", 1) == 0)
  {
    Log("[host] Steam Deck tuning: off\n");
    return;
  }
  std::string set = ",";
  int kept = 0;
  for (const Switch& s : SWITCHES)
  {
    if (std::getenv(s.name))
    {
      ++kept;
      continue;
    }
    setenv(s.name, s.value, 1);
    set += std::string(s.name) + ",";
  }
  setenv(SET_BY_US, set.c_str(), 1);
  Log("[host] Steam Deck tuning: on%s\n",
      kept ? (" (" + std::to_string(kept) + " switches set outside kept)").c_str() : "");
}

bool DeckTuningOffered()
{
  return s_offered;
}
#else
void DeckTuningApply(std::string_view) {}
bool DeckTuningOffered()
{
  return false;
}
#endif
}  // namespace host
