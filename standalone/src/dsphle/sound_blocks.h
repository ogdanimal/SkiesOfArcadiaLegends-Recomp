// The game's sounds are 4-bit ones, 14 samples to a block of 8 bytes. One call for each sample, with its questions about formats and ends, was
// 2.1 % of the game's thread on the Thor. Accelerator::ReadSamples reads ahead what a voice needs for its millisecond, a piece at a time: up to
// the sample before a block's last or the sound's last. That one goes through ReadSample as before, with all that can happen there (the next
// block's scale, the loop, the end), so nothing of that is written twice. The same samples and the same state after each millisecond.
// SKIES_SOUND_BLOCKS=0 turns it off, =verify does each voice's millisecond both ways and compares (the game gets the old way's).
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdlib>
#include <cstring>

#include "core/types.h"

namespace host::dsphle::soundblocks
{
constexpr u32 MOST_RATIO = 16;  // samples read for one that is heard; the game's driver stays below. More: the old way
inline int mode = 0;            // 0 off, 1 on, 2 verify
inline u64 pieces = 0, samples = 0, singles = 0, checked = 0, errors = 0;

inline void Setup()
{
  const char* env = std::getenv("SKIES_SOUND_BLOCKS");
  mode = env && env[0] == '0' ? 0 : env && !std::strcmp(env, "verify") ? 2 : 1;
}
}  // namespace host::dsphle::soundblocks
