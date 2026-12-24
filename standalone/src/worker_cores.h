// Background threads and the game's core (Linux, Android).
//
// The emulation thread is kept on the fastest core on phones (main.cpp, PinThread), and a thread inherits its
// parent's cores. So background work started by the game's thread ran on the game's core: on the first start of
// the European disc the 60 Hz sounds are made (SkiesStreams.cpp, BuildPal60) and the game ran at 0.82x for 5 s
// (AYN Thor). LeaveGameCores moves such a thread to the process's other cores.
// Where the game's thread isn't pinned (desktops) it does nothing. SKIES_WORKER_CORES=0 turns it off.
#pragma once

#if defined(__linux__)
#include <cstdlib>
#include <mutex>
#include <sched.h>

namespace skies::worker_cores
{
struct Cores
{
  std::mutex lock;
  bool pinned = false;
  cpu_set_t others;
};
inline Cores g_cores;

// The game's thread, before it is kept on `game`: what is left of its cores now is for the others
inline void NoteGameCores(const cpu_set_t& game)
{
  cpu_set_t all;
  CPU_ZERO(&all);
  if (sched_getaffinity(0, sizeof(all), &all) != 0)
    return;
  cpu_set_t others;
  CPU_ZERO(&others);
  for (int cpu = 0; cpu < CPU_SETSIZE; ++cpu)
    if (CPU_ISSET(cpu, &all) && !CPU_ISSET(cpu, &game))
      CPU_SET(cpu, &others);
  if (CPU_COUNT(&others) == 0)
    return;
  std::lock_guard lk(g_cores.lock);
  g_cores.others = others;
  g_cores.pinned = true;
}

// First thing in a thread that the game's thread starts
inline void LeaveGameCores()
{
  static const bool enabled = [] {
    const char* env = std::getenv("SKIES_WORKER_CORES");
    return env == nullptr || env[0] != '0';
  }();
  std::lock_guard lk(g_cores.lock);
  if (enabled && g_cores.pinned)
    sched_setaffinity(0, sizeof(g_cores.others), &g_cores.others);
}
}  // namespace skies::worker_cores
#else
namespace skies::worker_cores
{
inline void LeaveGameCores() {}
}  // namespace skies::worker_cores
#endif
