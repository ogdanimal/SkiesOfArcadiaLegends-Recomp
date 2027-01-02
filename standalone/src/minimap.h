// The world map's minimap and fast travel (minimap.cpp), for the in-game menu (menu.cpp). The game's thread.
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "host.h"

struct ImFont;

namespace host
{
// Once a frame: reads the game; true when there is something to draw
bool MinimapUpdate(bool visible);
#ifdef __ANDROID__
bool MinimapThor();
#endif
// Inside the overlay's ImGui frame, under the messages: what MinimapUpdate found. below_fps: the FPS counter
// is in the corner
void MinimapDraw(ImFont* font, bool below_fps);
// Controller 1 at each poll with the menu closed: Y on a known place in the world map's map view
void MinimapFilterPad(PadStatus& pad);
}  // namespace host
