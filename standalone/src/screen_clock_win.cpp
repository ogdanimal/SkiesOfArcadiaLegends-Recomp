// Windows: a small thread that waits for each vertical blank of the screen the window is on.
// Of the clocks there are, this one belongs to one screen: DwmGetCompositionTimingInfo's belongs to the desktop's
// composition (the first or the fastest screen, by the Windows version), and a swap chain's statistics are Dawn's.
// The wait is gdi32's; its declarations come with the driver kit only, so they are looked up by name here.
// SPDX-License-Identifier: GPL-3.0-or-later
#include "screen_clock.h"

RefreshGrid g_screen_grid;

#if defined(_WIN32)
#define NOMINMAX
#include <windows.h>

#include <chrono>
#include <condition_variable>
#include <cwchar>
#include <mutex>
#include <thread>

namespace
{
using Clock = std::chrono::steady_clock;

struct OpenByName
{
  WCHAR name[32];
  UINT adapter;
  LUID luid;
  UINT source;
};
struct WaitForBlank
{
  UINT adapter;
  UINT device;
  UINT source;
};
struct CloseIt
{
  UINT adapter;
};

struct Gdi
{
  LONG(APIENTRY* open)(OpenByName*) = nullptr;
  LONG(APIENTRY* wait)(const WaitForBlank*) = nullptr;
  LONG(APIENTRY* close)(const CloseIt*) = nullptr;

  Gdi()
  {
    HMODULE gdi = LoadLibraryW(L"gdi32.dll");
    if (!gdi)
      return;
    const auto find = [gdi](const char* name) { return reinterpret_cast<void*>(GetProcAddress(gdi, name)); };
    open = reinterpret_cast<decltype(open)>(find("D3DKMTOpenAdapterFromGdiDisplayName"));
    wait = reinterpret_cast<decltype(wait)>(find("D3DKMTWaitForVerticalBlankEvent"));
    close = reinterpret_cast<decltype(close)>(find("D3DKMTCloseAdapter"));
  }
  bool Usable() const { return open && wait && close; }
};

// Never freed: the thread may still wait for a screen while the program ends
struct Shared
{
  std::mutex mutex;
  std::condition_variable changed;
  WCHAR name[32] = {};
  double hz = 0.0;  // 0: sleep
  unsigned asked = 0;
};

void Loop(Shared& shared, const Gdi& gdi)
{
  SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_HIGHEST);
  WaitForBlank screen{};
  bool opened = false;
  unsigned asked = 0;
  std::int64_t mode = 0;
  OpenByName by_name{};
  int at_once = 0;
  const auto close = [&] {
    if (opened)
    {
      const CloseIt it{screen.adapter};
      gdi.close(&it);
    }
    opened = false;
    g_screen_grid.Lost();
  };
  for (;;)
  {
    {
      std::unique_lock lock(shared.mutex);
      if (shared.hz <= 0.0)
      {
        close();
        shared.changed.wait(lock, [&] { return shared.hz > 0.0; });
      }
      if (asked != shared.asked)
      {
        close();
        asked = shared.asked;
        mode = static_cast<std::int64_t>(1e9 / shared.hz);
        std::wmemcpy(by_name.name, shared.name, 32);
      }
    }
    if (!opened)
    {
      if (gdi.open(&by_name) != 0)
      {
        std::this_thread::sleep_for(std::chrono::milliseconds(500));
        continue;
      }
      screen = {by_name.adapter, 0, by_name.source};
      opened = true;
    }
    const auto before = Clock::now();
    const LONG status = gdi.wait(&screen);
    const auto now = Clock::now();
    if (status != 0)  // the driver was started again, or the screen is gone
    {
      close();
      std::this_thread::sleep_for(std::chrono::milliseconds(100));
      continue;
    }
    // A screen that is asleep doesn't make the wait wait
    if (now - before < std::chrono::microseconds(500))
    {
      if (++at_once >= 4)
      {
        g_screen_grid.Lost();
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
      }
      continue;
    }
    at_once = 0;
    g_screen_grid.Woke(std::chrono::duration_cast<std::chrono::nanoseconds>(now.time_since_epoch()).count(), mode);
  }
}
}  // namespace

void ScreenClockFollow(void* window, double hz)
{
  static const Gdi gdi;
  if (!gdi.Usable())
    return;
  MONITORINFOEXW info{};
  info.cbSize = sizeof(info);
  const bool wanted = window && hz > 1.0 &&
                      GetMonitorInfoW(MonitorFromWindow(static_cast<HWND>(window), MONITOR_DEFAULTTONEAREST), &info);
  static Shared* s_shared = nullptr;
  if (!s_shared)
  {
    if (!wanted)
      return;
    s_shared = new Shared;
    std::thread([] { Loop(*s_shared, gdi); }).detach();
  }
  const double asked = wanted ? hz : 0.0;
  {
    std::lock_guard lock(s_shared->mutex);
    if (s_shared->hz == asked && (!wanted || std::wmemcmp(s_shared->name, info.szDevice, 32) == 0))
      return;
    s_shared->hz = asked;
    if (wanted)
      std::wmemcpy(s_shared->name, info.szDevice, 32);
    ++s_shared->asked;
  }
  s_shared->changed.notify_one();
}
#else
void ScreenClockFollow(void*, double) {}
#endif
