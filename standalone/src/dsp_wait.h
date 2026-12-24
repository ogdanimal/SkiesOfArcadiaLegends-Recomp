// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <string_view>

#include "tuning_disc.h"

// Rev 0 of each disc (tuning_disc.h), game thread only. Wait for one scheduled event during stereo header polling.
// The drive retains its ordinary deadline, completion and interrupt behavior.
namespace dspwait
{
using U = std::uint64_t;
inline U deadline{}, last{}, skips{};
inline unsigned site{}, stack{};

inline void reset()
{
  deadline = last = 0;
  stack = site = 0;
}

inline bool header(std::string_view path)
{
  // Some are spelled in lower case, on the European disc all of them
  return path.ends_with("_L.dsp") || path.ends_with("_R.dsp") || path.ends_with("_l.dsp") || path.ends_with("_r.dsp");
}

inline bool enabled()
{
  static const bool on = [] {
    const char* value = std::getenv("SKIES_DSP_WAIT");
    return value && std::strcmp(value, "1") == 0;
  }();
  return on;
}

template <class CPU, class Read>
inline bool wait(const host::TuningDisc& disc, const CPU& c, unsigned pc, U now, U next, Read read)
{
  if (!deadline || now >= deadline || (pc != disc.dsp_wait[0] && pc != disc.dsp_wait[1]) ||
      c.lr != pc || c.gpr[3] != 0xffffffffu)
    return false;

  const auto sp = c.gpr[1], base = c.gpr[13];
  const bool repeated = last && now > last && now - last < 12000 && site == pc && stack == sp;
  last = now;
  site = pc;
  stack = sp;
  if (!repeated || !(c.msr & 0x8000) || next <= now || next > deadline || next - now > 121500 ||
      sp < 0x80003000 || sp >= 0x817fff00 || (sp & 3) ||
      base < 0x80008000 || base >= 0x81800000 || (base & 3))
    return false;

  // Only while the busy SDK command is exactly the stack-local command we are polling.
  if (read(base + disc.command) != sp + 8 || read(sp + 20) != 1 ||
      read(base + disc.fatal) || read(base + disc.pause) ||
      read(pc - 4) != disc.dsp_call[pc == disc.dsp_wait[0] ? 0 : 1] ||
      read(pc) != 0x2c03ffffU || read(pc + 4) != 0x41820008U)
    return false;

  last = 0;
  ++skips;
  return true;
}
}
