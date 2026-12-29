// The times a screen starts a new picture, measured: the last one and the time between two. One thread writes, any
// thread reads. SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <atomic>
#include <cmath>
#include <cstdint>

class RefreshGrid
{
public:
  std::int64_t Last() const { return m_seen.load(std::memory_order_relaxed); }
  // 0 until it is known
  std::int64_t Period() const { return m_usable.load(std::memory_order_relaxed); }

  // The system's own time of a refresh (Android's Choreographer). The span since the first over the refreshes in
  // it; a time off the grid (a new refresh rate, a long gap) starts the measurement again.
  void Seen(std::int64_t now)
  {
    const std::int64_t since = now - m_last;
    if (m_last == 0 || since <= 0 || since > GAP)
    {
      m_first = now;
      m_period = 0;
    }
    else if (m_period == 0)
    {
      m_period = since;  // a first guess: one refresh, or a few when the thread was late
    }
    else
    {
      const double refreshes = static_cast<double>(since) / static_cast<double>(m_period);
      if (std::abs(refreshes - std::round(refreshes)) > 0.15 || std::round(refreshes) < 1)
      {
        m_first = now;  // off the grid: measure again
        m_period = since;
      }
      else
      {
        Measure(now);
      }
    }
    m_last = now;
    m_seen.store(now, std::memory_order_relaxed);
    // Usable once it has a second of refreshes behind it
    m_usable.store(now - m_first >= 1'000'000'000 ? m_period : 0, std::memory_order_relaxed);
  }

  // The time a thread woke that waited for the refresh: now and then late. `mode`: the period the screen's mode
  // says, in whole Hz mostly. Each wake moves the line only a little, a few late ones are left out, more start
  // again. A screen that waits for the pictures (variable refresh rate) skips refreshes or leaves the grid; only
  // one that happens to run in step with us passes (video.cpp has the way back).
  void Woke(std::int64_t now, std::int64_t mode)
  {
    const std::int64_t since = now - m_last;
    if (m_last == 0 || mode != m_mode || since <= 0 || since > GAP)
      return Begin(now, mode);
    const std::int64_t refreshes = (since + m_period / 2) / m_period;
    const std::int64_t off = since - refreshes * m_period;
    if (refreshes < 1 || off > LATE || off < -LATE)
    {
      if (++m_missed >= 8)
        Begin(now, mode);
      return;
    }
    m_missed = 0;
    if (++m_wakes == 32)
    {
      if (now - m_window > 40 * m_period)
        return Begin(now, mode);
      m_window = now;
      m_wakes = 0;
    }
    m_last = now - off + off / 16;
    Measure(m_last);
    const bool near_mode = std::abs(static_cast<double>(m_period - mode)) < 0.005 * static_cast<double>(mode);
    m_seen.store(m_last, std::memory_order_relaxed);
    m_usable.store(m_last - m_first >= 2'000'000'000 && near_mode ? m_period : 0, std::memory_order_relaxed);
  }

  void Lost()
  {
    m_last = 0;
    m_usable.store(0, std::memory_order_relaxed);
  }

private:
  static constexpr std::int64_t GAP = 200'000'000;
  static constexpr std::int64_t LATE = 1'000'000;

  void Measure(std::int64_t now)
  {
    const std::int64_t span = now - m_first;
    const double n = std::round(static_cast<double>(span) / static_cast<double>(m_period));
    if (n >= 1)
      m_period = static_cast<std::int64_t>(static_cast<double>(span) / n);
  }

  void Begin(std::int64_t now, std::int64_t mode)
  {
    m_first = m_last = m_window = now;
    m_mode = m_period = mode;
    m_missed = m_wakes = 0;
    m_usable.store(0, std::memory_order_relaxed);
  }

  std::int64_t m_first = 0, m_last = 0, m_period = 0;
  std::int64_t m_mode = 0, m_window = 0;
  int m_missed = 0, m_wakes = 0;
  std::atomic<std::int64_t> m_seen{0}, m_usable{0};
};
