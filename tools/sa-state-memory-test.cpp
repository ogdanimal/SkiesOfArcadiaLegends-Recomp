// Native restore can reuse the serialized memory sections as undo storage.
// SPDX-License-Identifier: GPL-3.0-or-later
#include "state.h"

#include <algorithm>
#include <array>
#include <cassert>
#include <cstdio>

using host::StateIO;
using Mode = StateIO::MemoryMode;

int main()
{
  // Include whole equal pages, changes on both sides of a page boundary,
  // and a short final page. Values in the original VM must survive a late failure.
  using Bytes = std::vector<u8>;
  const std::array<Bytes, 3> before{Bytes(12290, 9), Bytes(4096, 1), Bytes(16384, 0xff)};
  auto after = before;
  after[0][4095] = 33;
  after[0][4096] = 22;
  after[0].back() = 11;
  after[2][8193] = 7;

  Bytes ordinary, encoded;
  StateIO old(&ordinary, false), writer(&encoded, false);
  for (size_t i = 0; i < after.size(); ++i)
  {
    if (i == 2)
    {
      old.Do(after[i]);  // original card vector format
      u64 count = after[i].size();
      writer.Do(count);
    }
    else
      old.DoArray(after[i].data(), after[i].size());
    writer.DoMemory(after[i].data(), after[i].size());
  }
  assert(encoded == ordinary);

  for (size_t cut : {size_t(0), size_t(1), size_t(12290), size_t(16383), size_t(16388),
                     encoded.size() - 1, encoded.size()})
  {
    auto live = before;
    Bytes input(encoded.begin(), encoded.begin() + cut);
    StateIO read(&input, true);
    read.memory_mode = Mode::Exchange;
    read.DoMemory(live[0].data(), live[0].size());
    read.DoMemory(live[1].data(), live[1].size());
    u64 length = 0;
    read.Do(length);
    if (length == live[2].size())
      read.DoMemory(live[2].data(), live[2].size());
    assert(read.Ok() == (cut == encoded.size()));
    if (read.Ok())
    {
      assert(live == after);
      read.Marker("end");  // missing after all exchanges
      assert(!read.Ok());
    }
    read.UndoMemory();
    assert(live == before);
    read.UndoMemory();
    assert(live == before);
  }

  Bytes backup;
  StateIO save(&backup, false);
  save.memory_mode = Mode::Omit;
  save.DoMemory(after[0].data(), after[0].size());
  u32 device = 123;
  save.Do(device);
  assert(backup.size() == sizeof(device));
  StateIO rollback(&backup, true);
  rollback.memory_mode = Mode::Omit;
  rollback.DoMemory(after[0].data(), after[0].size());
  device = 0;
  rollback.Do(device);
  assert(rollback.Ok() && device == 123 && after[0][4095] == 33);
  std::puts("State memory format, boundaries, omission and undo passed");
}
