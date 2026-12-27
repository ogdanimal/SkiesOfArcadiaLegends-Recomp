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
//   up at normal speed and not at all above it. So a try that fails goes straight back to where it came from, and from
//   then on it is a quarter at a time, with longer and longer waits.
// - A device saving power shows no time to spare (its clock follows the work): a quarter more is tried now and then.
// The world map, the other maps and the battles each keep a cap of their own, through doors and fights: they cost
// very different amounts.
struct SpeedRule
{
  enum Kind
  {
    Field,
    WorldMap,
    Battle,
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
    bool careful = false;    // a try has failed: a quarter at a time
    double held = 0;         // seconds of play since the try
    double since_down = 1e9;
  };
  Cap caps[Kinds];
  double settling = SETTLE;
  int kind = -1;
  bool stepped_down = false;  // in this call, and not a try that failed: worth a message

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
      c.calm = c.room = 0;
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
    if (settling > 0)
      return gives;
    c.given += (gives - c.given) * dt;
    const int least = in.kind == Battle ? 5 : 4;  // a battle doesn't switch 60 fps on and off
    if (c.cap > least && c.given < c.cap - 0.4)
    {
      if (c.from)
      {
        c.cap = std::max(least, c.from);
        c.careful = true;
        c.wait = std::min(c.wait * 2, TRY_MOST);
      }
      else
      {
        // Far too fast: bigger steps
        const int step = c.since_down < 2 && in.late > GIVE_ALL_MS ? 3 : 1;
        c.cap = std::max(least, std::min(c.cap - step, static_cast<int>(std::floor(c.given + 0.1))));
        stepped_down = true;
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
    const int holds = static_cast<int>(c.cap * MOST_BUSY / busy);
    c.room = holds > c.cap ? c.room + dt : 0;
    const bool room = c.room > ROOM_WAIT && !c.careful;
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
