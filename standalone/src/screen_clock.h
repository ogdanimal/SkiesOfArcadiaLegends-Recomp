// The refreshes of the screen the window is on, for the systems whose clock is ours to ask (Windows so far;
// Android's comes from Choreographer, video.cpp). SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "refresh_grid.h"

extern RefreshGrid g_screen_grid;

// Asked again every half second by the video thread: the window (an HWND) and the Hz its screen's mode says.
// null or 0: nobody needs it, the thread sleeps and the grid isn't usable.
void ScreenClockFollow(void* window, double hz);
