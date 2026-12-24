// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <string_view>

#include "tuning_disc.h"

// Rev 0 of each disc (tuning_disc.h). Game thread only. The drive owns completion and IRQ timing.
// Forget the optimization on any restore. Never serialize the optimization state.
namespace musicwait
{
using U = std::uint64_t;
inline U deadline{}, last{}, entry_skips{}, voice_skips{}, return_skips{};
inline bool entry{}, voice{};
inline U voice_dispatch{}, voice_next{}, voice_step{};

inline unsigned site{}, stack{};

inline void reset()
{
  entry = voice = false;
  voice_dispatch = voice_next = voice_step = 0;
  deadline = last = 0;
  site = stack = 0;
}

inline void arm(bool ok, std::string_view file, U at, unsigned length, U until)
{
  reset();
  static const bool enabled = [] {
    const char* value = std::getenv("SKIES_MUSIC_WAIT");
    return value && std::strcmp(value, "1") == 0;
  }();
  if (!enabled || !ok)
    return;

  // The five observed requests for m5980000 and k8000002 on the map-99 return, the same on every disc.
  static constexpr struct Request { const char* name; U at; unsigned size; } requests[] = {
      {"m5980000.info", 0, 0x6080}, {"m5980000.samp", 0, 0x80000}, {"m5980000.samp", 0x80000, 0x2ba0},
      {"k8000002.info", 0, 0x6c0}, {"k8000002.samp", 0, 0xf940}};
  for (const auto& request : requests)
    if (request.at == at && request.size == length && file == request.name)
      deadline = until;
}

// Called only after wait() validates the deadline and room for a full trip.
// Leave the dispatch that crosses the event to the regular interpreter.
inline U target(U now, U next, const host::TuningDisc& disc)
{
  return voice ? now + ((next - now - 1) / disc.voice_cycles) * disc.voice_cycles : next;
}

template <class CPU, class Read>
inline bool wait(const host::TuningDisc& disc, const CPU& c, unsigned pc, U now, U next, Read read, U dispatch = 0)
{
  const auto& at = disc.music_wait;
  if (!deadline || (entry ? pc != at[0] : (pc != at[1] && pc != at[2])) || c.lr != pc || c.gpr[3] != 0xffffffffu)
    return false;
  const auto sp = c.gpr[1], base = c.gpr[13];
  const bool again = last && now > last && now - last < 12000 && site == pc && stack == sp;
  // stv00.info only. Require two consecutive full five-block trips
  // with the same next event. A restore, IRQ detour or a different cost
  // must requalify. Other music waits retain their original behavior.
  if (voice)
  {
    const bool stable = again && now - last == disc.voice_cycles && dispatch - voice_dispatch == disc.voice_runs &&
                        voice_next == next;
    const bool ready = stable && voice_step == disc.voice_cycles;
    voice_step = stable ? disc.voice_cycles : 0;
    voice_dispatch = dispatch;
    voice_next = next;
    if (!ready || next <= now || next - now <= disc.voice_cycles)
    {
      last = now;
      site = pc;
      stack = sp;
      return false;
    }
  }
  last = now;
  site = pc;
  stack = sp;

  // Only while external interrupts are enabled. Stop at the very next event, at most 250 us.
  if (!again || !(c.msr & 0x8000) || next <= now || next > deadline || next - now > 121500 ||
      base < 0x80008000 || base >= 0x81800000 || (base & 3))
    return false;
  const auto obj = read(base + disc.job), cmd = read(base + disc.command);
  auto valid = [](unsigned v) { return v >= 0x80003000 && v < 0x817fffc0 && (v & 3) == 0; };
  // SDK command must be busy and the audio job incomplete. Exclude drive errors and pauses.
  if (!valid(obj) || !valid(cmd) || cmd == disc.idle_command || read(base + disc.fatal) || read(base + disc.pause) ||
      read(cmd + 12) != 1 || (read(obj + 52) & 3) == 3 ||
      read(pc - 4) != disc.music_call[entry ? 0 : (pc == at[1] ? 1 : 2)] ||
      (entry && (read(pc) != 0x2c03ffffU || read(pc + 4) != 0x41820008U)))
    return false;
  ++(entry ? entry_skips : return_skips);
  if (voice)
    ++voice_skips;
  last = 0;
  return true;
}
}
