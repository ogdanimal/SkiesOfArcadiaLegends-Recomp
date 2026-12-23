// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <cstdint>

namespace host
{
// Game thread only. Sample the queue just before each push. A single frame can
// produce two packets together, so the last sample alone can hide an empty queue.
struct AudioPressure
{
  bool limited = false;
  unsigned hold = 0;
  unsigned healthy = 0;
  std::int64_t last_us = 0;
  std::int64_t last_idle_us = 0;
  std::int64_t spare_us = 0;
  unsigned age = 0;
  bool fresh = false;
  bool low = false;
  bool previous_low = false;
  bool recovered = true;

  void Push(int queue_ms, std::int64_t late_us, std::int64_t now_us)
  {
    if (queue_ms < 0)
    {
      *this = {};
      return;
    }
    if (last_us && (now_us < last_us || now_us - last_us > 100000))
      *this = {};
    last_us = now_us;
    fresh = true;
    // A lone low reading is common just before a pair of pushes. Act on
    // consecutive pressure or one critical miss without waiting another frame.
    const bool pressure = queue_ms <= 24 && late_us >= 12000;
    low |= (previous_low && pressure) || (queue_ms <= 12 && late_us >= 20000);
    previous_low = pressure;
    recovered &= queue_ms >= 24 && (late_us < 16000 || queue_ms >= 36);
  }

  bool Frame(std::int64_t now_us, std::int64_t idle_us)
  {
    if (!last_us || now_us < last_us || now_us - last_us > 100000)
    {
      *this = {};
      return false;
    }
    // Smooth time voluntarily left over at the field throttle. A healthy
    // queue alone can mean that native rendering just barely fits.
    const auto spare = idle_us - last_idle_us;
    last_idle_us = idle_us;
    if (limited)
    {
      ++age;
      spare_us += ((spare > 0 && spare < 34000 ? spare : 0) - spare_us) / 12;
    }
    if (low)
    {
      if (!limited)
      {
        spare_us = 0;
        age = 0;
      }
      limited = true;
      hold = 12;
      healthy = 0;
    }
    else if (limited)
    {
      if (hold)
        --hold;
      healthy = fresh && recovered ? healthy + 1 : 0;
      // Permit a retry after three seconds of native frames even on a busy core.
      if (!hold && healthy >= 5 && (spare_us >= 4000 || age >= 90))
        limited = false;
    }
    low = fresh = false;
    recovered = true;
    return limited;
  }
};
}  // namespace host
