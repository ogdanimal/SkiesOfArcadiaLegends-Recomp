// SPDX-License-Identifier: GPL-3.0-or-later
// The sound guard of 60 fps (standalone/src/audio_pressure.h):
//   g++ -std=c++20 -Istandalone/src tools/sa-audio-pressure-test.cpp -o /tmp/t && /tmp/t
#include <cstdio>

#include "audio_pressure.h"

namespace
{
host::AudioPressure g;
std::int64_t now = 1000000, idle = 0;
int bad = 0;

// One 33 ms frame: its push, then its end. Returns whether the in-betweens are off.
bool Step(int queue_ms, std::int64_t late_us, std::int64_t spare_us)
{
  now += 33333;
  idle += spare_us;
  g.Push(queue_ms, late_us, now);
  return g.Frame(now, idle);
}
bool Good(std::int64_t spare = 1000) { return Step(45, 0, spare); }
bool Miss() { return Step(5, 25000, 0); }
int FramesOff(std::int64_t spare = 1000)
{
  int n = 1;
  while (n < 500 && Good(spare))
    ++n;
  return n;
}
void Expect(const char* what, long long got, long long want)
{
  if (got != want)
    ++bad;
  std::printf("%s %s: %lld (want %lld)\n", got == want ? "ok  " : "FAIL", what, got, want);
}
}  // namespace

int main()
{
  for (int i = 0; i < 10; ++i)
    Expect("healthy stays on", Good(), 0);
  Expect("a miss turns it off", Miss(), 1);
  Expect("first try, busy core", FramesOff(), 30);
  Expect("a second miss soon after", Miss(), 1);
  Expect("the full wait then", FramesOff(), 90);
  for (int i = 0; i < 310; ++i)
    Good();
  Expect("a miss much later", Miss(), 1);
  Expect("the short wait again", FramesOff(), 30);
  for (int i = 0; i < 310; ++i)
    Good();
  Miss();
  Expect("room to spare comes back sooner", FramesOff(12000) < 30, 1);
  Expect("a miss soon after that", Miss(), 1);
  Expect("still the short wait", FramesOff(), 30);
  Expect("a miss soon after the try", Miss(), 1);
  for (int i = 0; i < 60; ++i)
    Expect("a low queue keeps it off", Step(10, 25000, 0), 1);
  now += 400000;  // a hitch resets it, but not the memory of the try
  Good();
  Expect("off again after a hitch", Miss(), 1);
  Expect("the full wait after a hitch", FramesOff(), 90);
  // The hold: short after a lone stop with time to spare, full after a second one within ten seconds
  g = {};
  for (int i = 0; i < 10; ++i)
    Good(12000);
  Expect("a lone stop", Miss(), 1);
  Expect("the short hold", FramesOff(12000), 5);
  for (int i = 0; i < 150; ++i)
    Good(12000);
  Expect("a second stop after five seconds", Miss(), 1);
  Expect("the full hold", FramesOff(12000), 12);
  for (int i = 0; i < 310; ++i)
    Good(12000);
  Miss();
  Expect("the same stop, one frame on", Miss(), 1);
  Expect("still the short hold", FramesOff(12000), 5);
  for (int i = 0; i < 310; ++i)
    Good(12000);
  Miss();
  for (int i = 0; i < 4; ++i)
    Good(12000);
  Expect("a second stop while they are off", Miss(), 1);
  Expect("the full hold then", FramesOff(12000), 12);
  g = {};
  g.lone_hold = 12;
  Good(12000);
  Miss();
  Expect("SKIES_INTERP_LONE_HOLD=12", FramesOff(12000), 12);
  g = {};
  g.first_wait = 90;
  Good();
  Miss();
  Expect("as in v0.95", FramesOff(), 90);
  // SKIES_INTERP_AUDIO=2: not where there is time to spare, but once off they come back by the same rule
  g = {};
  g.allowed = false;
  Good();
  Expect("time to spare: stays on", Miss(), 0);
  g.allowed = true;
  Expect("nothing left over from that miss", Good(), 0);
  Expect("little time: off", Miss(), 1);
  g.allowed = false;
  Expect("a miss while off still counts", Miss(), 1);
  Expect("and they come back", FramesOff(12000) < 30, 1);
  std::printf(bad ? "%d FAILED\n" : "all passed\n", bad);
  return bad != 0;
}
