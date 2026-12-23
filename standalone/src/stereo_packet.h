// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <algorithm>
#include <array>
#include <cstdint>

namespace host
{
// Single producer. Only a successful prefix changes the offset. The backend
// retains no pointer or credit that could carry over into the next packet.
struct StereoPacket
{
  using Sample = std::int16_t;
  std::array<Sample, 1024> data{};
  unsigned used = 0;
  unsigned accepted = 0;
  unsigned generation = 0;
  bool silent = false;

  void Reset() { used = accepted = 0; }

  template<class Prefix, class Finish>
  void Feed(const Sample* src, unsigned frames, int volume, unsigned stream,
            Prefix prefix, Finish finish)
  {
    if (generation != stream || silent != (volume == 0))
      Reset();
    generation = stream;
    silent = volume == 0;
    while (frames)
    {
      const unsigned take = std::min(frames, (used < 256 ? 256u : 512u) - used);
      Sample* dst = data.data() + 2 * used;
      for (unsigned i = 0; i < 2 * take; ++i)
        dst[i] = volume >= 100 ? src[i] : static_cast<Sample>(src[i] * volume / 100);
      src += take * 2;
      used += take;
      frames -= take;
      if (used == 256 && !silent && prefix(data.data()))
        accepted = 256;
      if (used == 512)
      {
        finish(data.data() + 2 * accepted, 512 - accepted, accepted);
        Reset();
      }
    }
  }
};
}  // namespace host
