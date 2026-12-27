// SPDX-License-Identifier: GPL-3.0-or-later
// The rule that steers the field's and battles' speed (standalone/src/speed_rule.h) on a small model of a device:
//   c++ -std=c++20 -Wall -Wextra -Istandalone/src tools/sa-speed-rule-test.cpp -o t && ./t
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <random>

#include "speed_rule.h"

using host::SpeedRule;
namespace
{
constexpr double FIELD = 1000 / 59.94, FIXED = 2.0;
struct Result
{
  double missing = 0, mean = 0, tail = 0;
  int gaps = 0, changes = 0, tail_changes = 0, downs = 0, last = 0, low = 99, tail_low = 99, tail_high = 0;
  double settled = 0;
};
constexpr double WALL_WORK = 2.5;
struct Scene
{
  int wanted = 8;
  double seconds = 300;
  // ms of work for one field at 2x, at a second of the run
  std::function<double(double)> work = [](double) { return 10.0; };
  std::function<SpeedRule::Kind(double)> kind = [](double) { return SpeedRule::Field; };
  std::function<bool(double)> settle = [](double) { return false; };
  bool saves_power = false;  // the clock follows the work: nothing to spare to be seen
  double noise = 0;
  int wall = 99;  // from this speed on (quarters) the graphics chip needs WALL_WORK times as long
  double wall_until = 1e9;  // seconds
  double wall_work = WALL_WORK;
};
Result Run(SpeedRule& rule, const Scene& s)
{
  Result r;
  std::mt19937 rng(1);
  std::uniform_real_distribution<double> d(-1, 1);
  double wall = 0, start = 0, sound = 40, last_wall = 0, polled = 0, late0 = 0, late1 = 0, slept = 0.5, phase = 0, sum = 0, tail = 0;
  const int fields = static_cast<int>(s.seconds * 1000 / FIELD);
  int before = 0;
  for (int f = 0; f < fields; ++f)
  {
    const double t = f * FIELD / 1000;
    // (as in the game: the time that really passed, so catching up counts for little)
    const double passed = (wall - polled) / 1000;
    polled = wall;
    const int q = rule.Step({s.kind(t), s.wanted, std::min(late0, late1), slept, passed, s.settle(t) || passed > 0.25, false});
    if (rule.stepped_down)
      ++r.downs;
    if (f && q != before)
    {
      ++r.changes;
      r.settled = t;
      if (t > s.seconds / 2)
        ++r.tail_changes;
    }
    before = r.last = q;
    r.low = std::min(r.low, q);
    sum += q / 4.0;
    if (t > s.seconds / 2)
    {
      tail += q / 4.0;
      r.tail_low = std::min(r.tail_low, q);
      r.tail_high = std::max(r.tail_high, q);
    }
    phase += q;
    const int pictures = static_cast<int>(phase / 8);
    phase -= pictures * 8;
    double work = FIXED + pictures * (s.work(t) - FIXED + s.noise * d(rng)) * (q >= s.wall && t < s.wall_until ? s.wall_work : 1);
    work = std::max(0.5, work);
    wall += work;
    const double deadline = start + (f + 1) * FIELD;
    const double late = std::max(0.0, wall - deadline);
    late0 = late1;
    late1 = late;
    double idle = 0;
    if (wall < deadline - 1)
    {
      idle = deadline - wall;
      wall = deadline;
    }
    else if (late > 200)
      start += late - 200;
    slept += ((s.saves_power ? idle * 0.2 : idle) / FIELD - slept) / 30;
    sound -= wall - last_wall;
    last_wall = wall;
    if (sound < 0)
    {
      ++r.gaps;
      r.missing -= sound;
      sound = 0;
    }
    sound = std::min(70.0, sound + FIELD);
    sound += FIELD * 0.005 * std::clamp((40 - sound) / 40, -1.0, 1.0);
  }
  r.mean = sum / fields;
  r.tail = tail / (fields / 2);
  return r;
}
int s_failed = 0;
void Check(const char* what, bool ok, const Result& r)
{
  std::printf("%s %-58s gaps %d (%.0f ms), mean %.2fx, later %.2fx, changes %d (later %d, %d to %d quarters), downs %d\n", ok ? "ok  " : "FAIL", what,
              r.gaps, r.missing, r.mean, r.tail, r.changes, r.tail_changes, r.tail_low, r.tail_high, r.downs);
  s_failed += !ok;
}
auto Steady(double percent, int wanted = 8)
{
  // percent of the time there is, at the wanted speed
  const double work = FIXED + (FIELD * percent / 100 - FIXED) * 8 / wanted;
  return [work](double) { return work; };
}
}  // namespace

int main()
{
  for (const auto kind : {SpeedRule::Field, SpeedRule::WorldMap, SpeedRule::Battle})
    for (const int wanted : {6, 8, 12, 16})
      for (const double percent : {30.0, 60.0, 90.0, 97.0})
      {
        SpeedRule rule;
        Scene s{.wanted = wanted, .seconds = 60, .work = Steady(percent, wanted), .kind = [kind](double) { return kind; }};
        const Result r = Run(rule, s);
        if (r.changes || r.last != wanted || r.gaps)
          Check("keeps up: never touched", false, r);
      }
  for (const int wanted : {6, 8, 12, 16})
    for (const double percent : {100.5, 101.0, 102.0, 105.0, 110.0, 125.0, 150.0})
    {
      SpeedRule rule;
      Scene s{.wanted = wanted, .work = Steady(percent, wanted)};
      const Result r = Run(rule, s);
      char name[80];
      std::snprintf(name, sizeof name, "%.2gx, work %.4g %% of the time", wanted / 4.0, percent);
      const double could = FIELD > 0 ? wanted / 4.0 * std::min(1.0, (FIELD - FIXED) / (FIELD * percent / 100 - FIXED)) : 0;
      if (could < 1.05)
        continue;  // not even normal speed: no rule helps
      // Settled = within two quarters (four at 4x, for its tries): a quarter up and down only makes the uneven pattern such speeds have anyway
      Check(name, r.missing < 60 && r.tail_high - r.tail_low <= std::max(2, wanted / 4) && r.tail > std::max(1.0, could - 0.35), r);
    }
  {
    SpeedRule rule;  // the laptop: 97 %, hot at 45 s, hotter at 60 s
    const Result r = Run(rule, {.work = [](double t) { return FIELD * .97 * (t < 45 ? 1 : t < 60 ? 1.19 : 1.45); }});
    Check("heat at 45 and 60 s", r.missing < 60 && r.last < 8, r);
  }
  {
    SpeedRule rule;  // too much for 20 s, then easy again
    const Result r = Run(rule, {.seconds = 60, .work = [](double t) { return FIELD * (t > 10 && t < 30 ? 1.3 : .6); }});
    Check("a hard stretch, then back up", r.missing < 60 && r.last == 8 && r.settled < 36, r);
  }
  {
    SpeedRule rule;  // saving power: no time to spare to be seen, a try finds out
    const Result r = Run(rule, {.seconds = 200, .work = [](double t) { return FIELD * (t > 10 && t < 30 ? 1.3 : .6); }, .saves_power = true});
    Check("the same on a device saving power", r.missing < 60 && r.last == 8, r);
  }
  {
    SpeedRule rule;  // a door every 15 s, on a device that holds 1.5x
    const Result r = Run(rule, {.work = Steady(130), .settle = [](double t) { return std::fmod(t, 15) < 0.02; }});
    Check("a door every 15 s", r.missing < 60 && r.downs <= 3, r);
  }
  {
    SpeedRule rule;  // the world map holds 1.25x, the towns 2x: 60 s each
    const auto map = [](double t) { return std::fmod(t, 120) < 60; };
    const Result r = Run(rule, {.seconds = 600, .work = [map](double t) { return FIELD * (map(t) ? 1.5 : .7); },
                                .kind = [map](double t) { return map(t) ? SpeedRule::WorldMap : SpeedRule::Field; }});
    Check("the world map's cap doesn't slow a town", r.missing < 120 && rule.caps[SpeedRule::Field].cap == 8 &&
              rule.caps[SpeedRule::WorldMap].cap < 7, r);
  }
  {
    SpeedRule rule;  // single late moments of 30 ms every 5 s, otherwise easy
    const Result r = Run(rule, {.work = [](double t) { return std::fmod(t, 5) < 0.016 ? 47.0 : 12.0; }});
    Check("a late moment every 5 s doesn't lower the cap", rule.caps[SpeedRule::Field].cap == 8 && r.downs == 0, r);
  }
  for (const int wanted : {8, 12, 16})
  {
    SpeedRule rule;  // one stop of 200 ms, of an effect's first time or the disc, on a device with a fifth to spare
    const auto easy = Steady(80, wanted);
    const Result r = Run(rule, {.wanted = wanted, .seconds = 60, .work = [easy](double t) { return easy(t) + (t >= 20 && t < 20.016 ? 200.0 : 0.0); },
                                .kind = [](double) { return SpeedRule::Battle; }});
    Check("one stop of 200 ms doesn't lower the cap", rule.caps[SpeedRule::Battle].cap == wanted && r.downs == 0 && r.settled < 21, r);
  }
  {
    SpeedRule rule;  // a ship battle far too heavy for 4x, then an easy fight
    const auto heavy = Steady(150, 16), easy = Steady(60, 16);
    const Result r = Run(rule, {.wanted = 16, .seconds = 120, .work = [heavy, easy](double t) { return t < 60 ? heavy(t) : easy(t); },
                                .kind = [](double t) { return t < 60 ? SpeedRule::ShipBattle : SpeedRule::Battle; }});
    Check("a ship battle doesn't slow the fight after it", r.last == 16 && r.settled < 61, r);
  }
  for (const int wanted : {8, 16})
  {
    SpeedRule rule;  // easy at normal speed, the graphics chip far too slow above it
    const Result r = Run(rule, {.wanted = wanted, .work = [](double) { return 14.0; }, .wall = 5});
    Check("a graphics chip that only holds normal speed", r.missing < 500 && r.tail_changes < 80 && r.tail < 1.1 && r.downs <= 6, r);
  }
  {
    SpeedRule rule;  // two minutes in a fight that not even the lowest cap holds, then an easy one with one stop
    const auto heavy = Steady(190), easy = Steady(80);
    int before = 0, low = 99;
    const Result r = Run(rule, {.seconds = 200, .work = [&, heavy, easy](double t) {
                                  const int cap = rule.caps[SpeedRule::Battle].cap;
                                  if (t < 150)
                                    before = cap;
                                  else
                                    low = std::min(low, cap);
                                  return (t < 120 ? heavy(t) : easy(t)) + (t >= 150 && t < 150.016 ? 200.0 : 0.0);
                                },
                                .kind = [](double) { return SpeedRule::Battle; }, .settle = [](double t) { return t >= 120 && t < 120.02; }});
    Check("a stop long after a fight far too heavy", before == 8 && low == 8, r);
  }
  {
    SpeedRule rule;  // the graphics chip holds only normal speed for five minutes, then a door to an easy place
    double back = 0;
    const Result r = Run(rule, {.seconds = 900, .work = [&, easy = Steady(60)](double t) {
                                  if (t > 300 && back == 0 && rule.caps[SpeedRule::Field].cap == 8)
                                    back = t;
                                  return easy(t);
                                },
                                .settle = [](double t) { return t >= 300 && t < 300.02; }, .wall = 5, .wall_until = 300, .wall_work = 6});
    Check("tries that failed don't hold back a new place", back > 0 && back < 310, r);
  }
  {
    SpeedRule rule;  // heavy and light parts of one place, 15 s each
    const auto heavy = Steady(125), light = Steady(60);
    const Result r = Run(rule, {.seconds = 600, .work = [heavy, light](double t) { return std::fmod(t, 30) < 15 ? heavy(t) : light(t); }});
    Check("the same step down again and again is said once", r.downs <= 2, r);
  }
  {
    SpeedRule rule;
    const Result r = Run(rule, {.work = Steady(98), .noise = 3});
    Check("just enough, uneven", r.missing < 60 && r.tail > 1.6, r);
  }
  {
    SpeedRule rule;
    Scene s{.wanted = 8, .work = Steady(110), .kind = [](double) { return SpeedRule::Battle; }};
    const Result r = Run(rule, s);
    Check("a battle at 2x, 10 % too slow, doesn't hunt", r.missing < 60 && r.changes < 300, r);
    s.wanted = 16;
    s.work = [](double) { return 2.0; };
    const Result fast = Run(rule, s);
    Check("chosen again: starts anew", fast.last == 16 && fast.changes == 0, fast);
  }
  std::puts(s_failed ? "FAILED" : "all right");
  return s_failed != 0;
}
