// The refreshes of the screen the window is on, for the systems whose clock is ours to ask (Windows and Linux;
// Android's comes from Choreographer, video.cpp). SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "refresh_grid.h"

extern RefreshGrid g_screen_grid;

// Asked again every half second by the video thread: the window (an HWND) and the Hz its screen's mode says.
// null or 0: nobody needs it, the thread sleeps and the grid isn't usable.
void ScreenClockFollow(void* window, double hz);

#if defined(__linux__) && !defined(__ANDROID__)
// The same for Linux (screen_clock_linux.cpp): how many screens the system has on, and the window's one in pixels, as SDL
// tells it. 0 screens: nobody needs it.
struct ScreenLooks
{
  int screens = 0, width = 0, height = 0;
  double hz = 0.0;
};
void ScreenClockFollowLinux(const ScreenLooks& looks);
#endif
