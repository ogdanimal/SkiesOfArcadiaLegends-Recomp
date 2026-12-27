// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <algorithm>
#include <cmath>

namespace host
{
// How fast the field and the battles play, in quarters (4 = normal, 8 = 2x), when a speed above normal is chosen.
// One rule for both, called once per pad poll (60 a second):
// - The fast part gives way as the game falls behind the clock, before the sound in hand (40 ms, 60 on Android) runs
//   out, and in proportion to the speed: 2x starts to give way as early as 4x.
// - The slow part (the cap) follows what was really given over about a second, so the speed settles instead of hunting.
// - Up again as far as the time the game's thread has to spare allows. That can be wrong: a slow graphics chip may keep
//   up at normal speed and not at all above it. So a try that fails goes straight back to where it came from, and the
//   speed it failed at is only reached a quarter at a time then, with longer and longer waits.
// - A device saving power shows no time to spare (its clock follows the work): a quarter more is tried now and then.
// The world map, the other maps, the battles and the ship battles each keep a cap of their own, through doors and
// fights: they cost very different amounts.
struct SpeedRule
{
  enum Kind
  {
    Field,
    WorldMap,
    Battle,
    ShipBattle,
    Kinds,
  };

  struct Input
  {
    Kind kind = Field;
    int wanted = 4;      // the chosen speed
    double late = 0;     // ms behind the clock
    double slept = 0;    // the share of the last half second or so the game's thread had to spare
    double seconds = 0;  // since the last call
    bool settle = false; // a new place, a load: what it holds now says nothing about what it can hold
    bool normal = false; // plays at normal speed for now (commands, a special attack): nothing to learn
  };

  static constexpr double GIVE_FROM_MS = 8, GIVE_ALL_MS = 24;
  static constexpr double SETTLE = 3;            // seconds
  static constexpr double ROOM_WAIT = 2;         // seconds of time to spare before it goes up
  static constexpr double HELD = 10;             // seconds a try has to hold
  static constexpr double MOST_BUSY = 0.85;      // of the time, at the speed it goes up to
  static constexpr double LATE = 0.2;            // seconds behind before the cap falls: a single stop isn't the device
  static constexpr double FORGET = 300;          // seconds until a failed speed may be tried in one step again
  static constexpr double NEW_PLACE = 60;        // the same, in a new place
  static constexpr double SAY_AGAIN = 300;       // seconds until the same step down is worth the same message again
  static constexpr double TRY_FIRST = 30, TRY_MOST = 600;  // seconds without time to spare before a try

  struct Cap
  {
    int cap = 16;
    int wanted = 0;
    double given = 16;       // the speed really given, over about a second
    double calm = 0;         // seconds it has kept up at the cap
    double room = 0;         // seconds it had time for more
    double wait = TRY_FIRST;
    int from = 0;            // a try: the cap before it (0: none is on)
    int failed = 99;         // the speed a try failed at: only below it are there big steps
    double failed_for = 0;   // seconds of play since then
    double late_for = 0;     // seconds it has been behind, the time it kept up taken off again
    double held = 0;         // seconds of play since the try
    double since_down = 1e9;
    bool tell = false;       // stepped down, not said yet
    int told = 99;           // the lowest cap said lately
    double told_for = 0;     // seconds of play since then
  };
  Cap caps[Kinds];
  double settling = SETTLE;
  int kind = -1;
  bool stepped_down = false;  // it has settled lower, and not after a try that failed: worth a message, once

  // The most this kind of place plays at now
  int Allowed(Kind k, int wanted) const { return std::min(wanted, caps[k].wanted == wanted ? caps[k].cap : 16); }

  int Step(const Input& in)
  {
    stepped_down = false;
    Cap& c = caps[in.kind];
    if (c.wanted != in.wanted)  // the player chose again
    {
      c = Cap{};
      c.wanted = in.wanted;
      c.cap = in.wanted;
      c.given = in.wanted;
    }
    if (in.kind != kind || in.settle)
    {
      kind = in.kind;
      settling = SETTLE;
      c.given = c.cap;
      c.calm = c.room = c.late_for = 0;
      // What failed there may hold here: tried anew, but once a minute at most (a door every few seconds)
      if (c.failed_for > NEW_PLACE)
      {
        c.failed = 99;
        c.failed_for = 0;
        c.wait = TRY_FIRST;
      }
    }
    if (in.wanted <= 4)
      return in.wanted;
    const double dt = std::clamp(in.seconds, 0.0, 0.05);
    const double behind = std::clamp((in.late - GIVE_FROM_MS) / (GIVE_ALL_MS - GIVE_FROM_MS), 0.0, 1.0);
    const int gives = c.cap - static_cast<int>(behind * (c.cap - 4) + 0.5);
    if (in.normal)
      return gives;
    settling = std::max(0.0, settling - dt);
    c.since_down += dt;
    if (c.told != 99 && (c.told_for += dt) > SAY_AGAIN)
      c.told = 99;
    if (c.tell && c.since_down > 2)
    {
      c.tell = false;
      // Between a heavy and a light part of one place the same step down comes back every time: said once
      stepped_down = c.cap < c.told;
      if (stepped_down)
        c.told = c.cap, c.told_for = 0;
    }
    if (settling > 0)
      return gives;
    c.given += (gives - c.given) * dt;
    // (no further than it matters: minutes behind at the lowest cap would make the next single stop count, much later)
    c.late_for = in.late > GIVE_FROM_MS ? std::min(c.late_for + dt, 2 * LATE) : std::max(0.0, c.late_for - dt);
    if (c.failed != 99 && (c.failed_for += dt) > FORGET)
      c.failed = 99;
    const int least = in.kind >= Battle ? 5 : 4;  // a battle doesn't switch 60 fps on and off
    if (c.cap > least && c.given < c.cap - 0.4 && c.late_for > LATE)
    {
      if (c.from)
      {
        c.failed = c.cap;
        c.failed_for = 0;
        c.cap = std::max(least, c.from);
        c.wait = std::min(c.wait * 2, TRY_MOST);
      }
      else
      {
        // Far too fast: bigger steps
        const int step = c.since_down < 2 && in.late > GIVE_ALL_MS ? 3 : 1;
        c.cap = std::max(least, std::min(c.cap - step, static_cast<int>(std::floor(c.given + 0.1))));
        c.tell = true;
      }
      c.given = c.cap;
      c.calm = c.room = c.since_down = 0;
      c.from = 0;
      return std::min(gives, c.cap);
    }
    if (c.from && (c.held += dt) > HELD)
    {
      c.from = 0;
      c.wait = TRY_FIRST;
      if (c.cap >= c.failed)
        c.failed = 99;
    }
    if (c.cap >= c.wanted)
      return gives;
    if (in.late > GIVE_FROM_MS)
    {
      c.calm = c.room = 0;
      return gives;
    }
    c.calm += dt;
    // Work grows with the speed at most in proportion
    const double busy = std::clamp(1.0 - in.slept, 0.05, 1.0);
    const int holds = std::min(static_cast<int>(c.cap * MOST_BUSY / busy), c.failed - 1);
    c.room = holds > c.cap ? c.room + dt : 0;
    const bool room = c.room > ROOM_WAIT;
    if (room || (c.calm > c.wait && !c.from))
    {
      c.from = c.cap;
      c.cap = std::min(c.wanted, room ? holds : c.cap + 1);
      c.given = c.cap;
      c.calm = c.room = c.held = 0;
    }
    return gives;
  }
};
}  // namespace host
