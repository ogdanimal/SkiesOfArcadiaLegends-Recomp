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
  // Frames until a busy core may try again. One slow moment (a map loading) shouldn't cost three seconds of
  // 60 fps, so the first try comes sooner; pressure again within ten seconds of such a try waits the full
  // three. Coming back because there was time to spare is no try.
  static constexpr unsigned FULL_WAIT = 90;
  static constexpr std::int64_t AGAIN_US = 10000000;
  unsigned first_wait = 30;
  unsigned wait = FULL_WAIT;
  std::int64_t try_us = 0;  // the last try
  // Frames without in-betweens at least. A lone stop (none in the ten seconds before) is made up within two frames
  // where there is time to spare, so it gets the short hold; a second one soon after gets the full one.
  static constexpr unsigned FULL_HOLD = 12;
  static constexpr unsigned SAME_STOP = 3;  // still the same stop this many frames later
  unsigned lone_hold = 4;
  bool lone = false;
  std::int64_t stop_us = 0;  // the last frame with pressure
  bool allowed = true;  // may turn them off now (interp60.cpp sets it before each Frame)
  int low_queue_ms = 0;  // what set the pressure off, for the log
  std::int64_t low_late_us = 0;

  void Reset()
  {
    AudioPressure next;
    next.first_wait = first_wait;
    next.try_us = try_us;
    next.lone_hold = lone_hold;
    next.stop_us = stop_us;
    next.allowed = allowed;
    *this = next;
  }

  void Push(int queue_ms, std::int64_t late_us, std::int64_t now_us)
  {
    if (queue_ms < 0)
    {
      Reset();
      return;
    }
    if (last_us && (now_us < last_us || now_us - last_us > 100000))
      Reset();
    last_us = now_us;
    fresh = true;
    // A lone low reading is common just before a pair of pushes. Act on
    // consecutive pressure or one critical miss without waiting another frame.
    const bool pressure = queue_ms <= 24 && late_us >= 12000;
    if (!low && ((previous_low && pressure) || (queue_ms <= 12 && late_us >= 20000)))
    {
      low = true;
      low_queue_ms = queue_ms;
      low_late_us = late_us;
    }
    previous_low = pressure;
    recovered &= queue_ms >= 24 && (late_us < 16000 || queue_ms >= 36);
  }

  bool Frame(std::int64_t now_us, std::int64_t idle_us)
  {
    if (!last_us || now_us < last_us || now_us - last_us > 100000)
    {
      Reset();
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
    if (low && (limited || allowed))
    {
      if (!limited)
      {
        spare_us = 0;
        age = 0;
        wait = try_us && now_us - try_us < AGAIN_US ? FULL_WAIT : first_wait;
        lone = !stop_us || now_us - stop_us >= AGAIN_US;
      }
      else if (age > SAME_STOP)
        lone = false;
      limited = true;
      stop_us = now_us;
      hold = lone && lone_hold < FULL_HOLD ? lone_hold : FULL_HOLD;
      healthy = 0;
    }
    else if (limited)
    {
      if (hold)
        --hold;
      healthy = fresh && recovered ? healthy + 1 : 0;
      // Permit a retry after a while of native frames even on a busy core.
      if (!hold && healthy >= 5 && (spare_us >= 4000 || age >= wait))
      {
        limited = false;
        if (spare_us < 4000)
          try_us = now_us;
      }
    }
    low = fresh = false;
    recovered = true;
    return limited;
  }
};
}  // namespace host
