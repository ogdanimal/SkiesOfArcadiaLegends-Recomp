// Windows: a timer on the window's thread that also runs while Windows itself reads the messages (video.cpp).
// In a file of its own for windows.h.
// SPDX-License-Identifier: GPL-3.0-or-later
#if defined(_WIN32)
#define NOMINMAX
#include <windows.h>

#include "host.h"

#ifndef UOI_TIMERPROC_EXCEPTION_SUPPRESSION
#define UOI_TIMERPROC_EXCEPTION_SUPPRESSION 7
#endif

namespace host
{
namespace
{
constexpr UINT_PTR TIMER = 0x534B;  // any number that isn't SDL's (the address of one of its functions)
constexpr UINT EVERY_MS = 15;
void (*s_tick)() = nullptr;

void CALLBACK Tick(HWND, UINT, UINT_PTR, DWORD)
{
  if (s_tick)
    s_tick();
}
}  // namespace

bool WindowTimerStart(void* window, void (*tick)())
{
  // Windows would swallow a crash inside a timer's function, and the program would go on broken, without a crash report
  BOOL suppress = FALSE;
  SetUserObjectInformationW(GetCurrentProcess(), UOI_TIMERPROC_EXCEPTION_SUPPRESSION, &suppress, sizeof(suppress));
  s_tick = tick;
  return SetTimer(static_cast<HWND>(window), TIMER, EVERY_MS, Tick) != 0;
}

void WindowTimerStop(void* window)
{
  KillTimer(static_cast<HWND>(window), TIMER);
  s_tick = nullptr;
}
}  // namespace host
#endif
