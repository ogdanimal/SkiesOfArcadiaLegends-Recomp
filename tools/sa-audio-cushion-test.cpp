// SPDX-License-Identifier: GPL-3.0-or-later
// How much sound is kept ready (GXRuntime/backends/aurora/audio_cushion.h). G = the folder GXRuntime:
//   g++ -std=c++20 -I$G/backends/aurora tools/sa-audio-cushion-test.cpp -o /tmp/t && /tmp/t
#include <cstdio>

#include "audio_cushion.h"

namespace
{
gx_aurora::AudioCushion c;
std::int64_t now = 1000;
int bad = 0;

int Play(std::int64_t ms)  // a packet every 16 ms, never empty
{
  int extra = c.extra;
  for (std::int64_t end = now + ms; now < end;)
    extra = c.Push(false, now += 16);
  return extra;
}
int Stop(std::int64_t late_ms)  // one late packet
{
  return c.Push(true, now += late_ms);
}
void Expect(const char* what, int got, int want)
{
  bad += got != want;
  std::printf("%s %s: %d (want %d)\n", got == want ? "ok  " : "FAIL", what, got, want);
}
}  // namespace

int main()
{
  Expect("quiet", Play(10000), 0);
  Expect("a lone stop", Stop(70), 0);
  Expect("empty again at once: the same stop", Stop(16), 0);
  Expect("three minutes later: lone again", (Play(180000), Stop(70)), 0);
  Expect("a second one soon", (Play(20000), Stop(70)), 20);
  Expect("a third", (Play(5000), Stop(90)), 40);
  Expect("a fourth", (Play(5000), Stop(90)), 60);
  Expect("never more", (Play(5000), Stop(90)), 60);
  Expect("four quiet minutes", Play(240000), 60);
  Expect("over five", Play(70000), 40);
  Expect("over ten", Play(300000), 20);
  Expect("over fifteen", Play(300000), 0);
  Expect("a long stand-still is no stop", (Stop(70), Play(1000), Stop(3000)), 0);
  Expect("nor what follows at once", Stop(16), 0);
  Expect("a stop after it counts again", (Play(1000), Stop(70)), 20);
  std::printf("%s\n", bad ? "BAD" : "all good");
  return bad != 0;
}
