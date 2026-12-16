// The game's discoveries (discoveries.cpp): which are made, where they are, and making one from the in-game
// menu. The game's thread.
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <string>

#include "host.h"

namespace host
{
constexpr int DISCOVERIES = 88;

// Whether the running game's discovery flags can be read (on the USA and Japanese discs they're checked, so not
// before the first discovery)
bool DiscoveriesReadable();
// And whether one can be made now: in the field or on the world map
bool DiscoveriesCanMake();
bool DiscoveryMade(int index);
int DiscoveriesMadeCount();
// The name in the game's own language where its table has it
std::string DiscoveryName(int index);
// Where it is on the world map, in world units; false for the four without a place there
bool DiscoveryPosition(int index, float* x, float* z);
// Marks it as made, as the game does when the player finds it. False when it can't now
// or it's made already.
bool DiscoveryMake(int index);
int DiscoveryMakeAll();
}  // namespace host
