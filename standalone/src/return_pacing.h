// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <algorithm>
#include <chrono>

namespace host
{
// Called once per VI field. Build one 16 ms audio block of lead over eight
// fields. Give it back over 80 fields instead of one long post-load sleep.
struct ReturnPacing
{
  std::chrono::microseconds lead{};

  std::chrono::microseconds Step(bool returning)
  {
    using namespace std::chrono;
    lead = returning ? std::min(lead + microseconds(2000), microseconds(16000)) :
                       std::max(lead - microseconds(200), microseconds(0));
    return lead;
  }
};
}  // namespace host
