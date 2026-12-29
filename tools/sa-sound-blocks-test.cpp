// SPDX-License-Identifier: GPL-3.0-or-later
// Sounds decoded in pieces (standalone/src/dsphle/sound_blocks.h) against one sample at a time: voices made up here, 20 milliseconds each, the
// samples, the voice and the decoder's state compared after every one. No game data.
//   c++ -std=c++20 -O2 -Wall -Wextra -Wno-unused-function -Istandalone/src -Ilib/ModernGekko/vendor/dolphin/GXRuntime/include
//     tools/sa-sound-blocks-test.cpp -o t && ./t
// (once more with -fsanitize=address,undefined)
#include "../standalone/src/dsphle/accelerator.cpp"
#define AX_GC
#include "dsphle/ax_voice.h"

#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <random>
#include <vector>

namespace
{
std::vector<u8> memory(0x10000);  // the made-up sound memory: from the heap, so that a look past its end is found
std::mt19937 rng(20261229);
u32 Pick(u32 below)
{
  return static_cast<u32>(rng() % below);
}
}  // namespace

namespace host
{
void Log(const char* fmt, ...)
{
  va_list args;
  va_start(args, fmt);
  std::vprintf(fmt, args);
  va_end(args);
}
namespace dsphle
{
u8* HostRam()
{
  return nullptr;
}
u32 HostRamSize()
{
  return 0;
}
u8* HostAram()
{
  return memory.data();
}
u32 HostAramSize()
{
  return static_cast<u32>(memory.size());
}
}  // namespace dsphle
}  // namespace host

using namespace host::dsphle;

namespace
{
constexpr u16 COUNT = 32;  // samples heard in a millisecond

struct Seen
{
  u32 ends = 0, loops = 0, rounds = 0, odd_ends = 0, outside = 0, behind = 0, other_formats = 0, fast_rates = 0;
};

void SetPlace(u16& hi, u16& lo, u32 place)
{
  hi = static_cast<u16>(place >> 16);
  lo = static_cast<u16>(place);
}

// A place inside a block, as the game's driver gives them: never on its first two half bytes
u32 InBlock(u32 blocks)
{
  return Pick(blocks) * 16 + 2 + Pick(14);
}

AXPB MakeVoice(u32 number, Seen& seen)
{
  AXPB pb{};
  const u32 half_bytes = HostAramSize() * 2;
  u32 loop = 0, end = 0, now = 0;
  switch (number % 6)
  {
  case 0:
  case 1:  // as in the game
    loop = InBlock(3000);
    end = loop + 200 + Pick(2000);
    now = Pick(2) ? loop : loop + Pick(end - loop);
    break;
  case 2:  // a short loop, several times round in one go
    loop = InBlock(3000);
    end = loop + Pick(40);
    now = Pick(2) ? loop : loop + Pick(end - loop + 1);
    break;
  case 3:  // any places: on a block's first two half bytes, the end before the loop or behind the voice
    loop = Pick(600);
    end = Pick(600);
    now = Pick(600);
    break;
  case 4:  // the end on a block's first two half bytes, soon
    end = (1 + Pick(3000)) * 16 + Pick(2);
    now = end - Pick(std::min<u32>(end, 40));
    loop = Pick(2) ? end - Pick(std::min<u32>(end, 40)) : Pick(half_bytes);
    break;
  default:  // round the end of the memory, and outside it
    end = half_bytes - 60 + Pick(120);
    now = Pick(3) ? half_bytes - 60 + Pick(120) : static_cast<u32>(rng());
    loop = half_bytes - 60 + Pick(120);
    break;
  }
  if ((end & 15) < 2)
    ++seen.odd_ends;
  if (now > end)
    ++seen.behind;
  if (now >= half_bytes)
    ++seen.outside;
  SetPlace(pb.audio_addr.loop_addr_hi, pb.audio_addr.loop_addr_lo, loop);
  SetPlace(pb.audio_addr.end_addr_hi, pb.audio_addr.end_addr_lo, end);
  SetPlace(pb.audio_addr.cur_addr_hi, pb.audio_addr.cur_addr_lo, now);
  pb.audio_addr.looping = Pick(3) != 0;
  pb.running = 1;
  pb.is_stream = Pick(4) == 0;
  pb.loop_counter = static_cast<u16>(rng());
  if (Pick(12) == 0)
  {
    const u16 formats[] = {0x19, 0x0A, 0x05, 0x01, 0x03, 0x10, 0x40};
    pb.audio_addr.sample_format = formats[Pick(7)];
    ++seen.other_formats;
  }

  for (s16& coef : pb.adpcm.coefs)  // (small enough that no sum overflows)
    coef = static_cast<s16>(static_cast<int>(Pick(8192)) - 4096);
  pb.adpcm.gain = static_cast<u16>(Pick(0x1000));
  pb.adpcm.pred_scale = static_cast<u16>(rng());
  pb.adpcm.yn1 = static_cast<s16>(rng());
  pb.adpcm.yn2 = static_cast<s16>(rng());
  pb.adpcm_loop_info.pred_scale = static_cast<u16>(rng());
  pb.adpcm_loop_info.yn1 = static_cast<u16>(rng());
  pb.adpcm_loop_info.yn2 = static_cast<u16>(rng());

  pb.src_type = static_cast<u16>(Pick(4));
  pb.coef_select = static_cast<u16>(Pick(4));
  const u32 limits[] = {0x4000, 0x20000, 0x100001, 0x400000};
  u32 ratio = Pick(limits[Pick(4)]);
  if (Pick(20) == 0)
    ratio = 0x100000 + Pick(2);  // the most that is read ahead, and one more
  if (ratio > 0x100000)
    ++seen.fast_rates;
  SetPlace(pb.src.ratio_hi, pb.src.ratio_lo, ratio);
  pb.src.cur_addr_frac = Pick(4) ? static_cast<u16>(rng()) : 0xFFFF;
  for (s16& sample : pb.src.last_samples)
    sample = static_cast<s16>(rng());
  return pb;
}

[[noreturn]] void Differ(const char* what, u32 voice, u32 ms, const AXPB& start)
{
  std::printf("FAILED: %s differ, voice %u, millisecond %u; from %04x%04x, loop %04x%04x, end %04x%04x, ratio %04x%04x, kind %u, format %x\n",
              what, voice, ms, start.audio_addr.cur_addr_hi, start.audio_addr.cur_addr_lo, start.audio_addr.loop_addr_hi,
              start.audio_addr.loop_addr_lo, start.audio_addr.end_addr_hi, start.audio_addr.end_addr_lo, start.src.ratio_hi,
              start.src.ratio_lo, start.src_type, start.audio_addr.sample_format);
  std::exit(1);
}
}  // namespace

int main()
{
  for (u8& byte : memory)
    byte = static_cast<u8>(rng());
  std::vector<s16> table(0x800);
  for (s16& value : table)
    value = static_cast<s16>(rng());

  constexpr u32 VOICES = 200000, MILLISECONDS = 20;
  Seen seen;
  const auto one = std::make_unique<HLEAccelerator>(), ahead = std::make_unique<HLEAccelerator>();
  for (u32 voice = 0; voice < VOICES; ++voice)
  {
    if (voice % 1000 == 0)  // other sounds
      for (u32 i = 0; i < 4096; ++i)
        memory[Pick(HostAramSize())] = static_cast<u8>(rng());
    AXPB a = MakeVoice(voice, seen);
    AXPB b = a;
    const u16 input = static_cast<u16>(rng());
    one->SetInput(input);
    ahead->SetInput(input);
    const s16* coeffs = Pick(2) ? table.data() : nullptr;
    for (u32 ms = 0; ms < MILLISECONDS; ++ms)
    {
      const AXPB start = a;
      s16 want[COUNT], got[COUNT];
      soundblocks::mode = 0;
      GetInputSamples(one.get(), a, want, COUNT, coeffs);
      soundblocks::mode = 1;
      GetInputSamples(ahead.get(), b, got, COUNT, coeffs);
      if (std::memcmp(want, got, sizeof(want)) != 0)
        Differ("samples", voice, ms, start);
      if (std::memcmp(&a, &b, sizeof(a)) != 0)
        Differ("voices", voice, ms, start);
      if (!one->SameState(*ahead))
        Differ("states", voice, ms, start);

      const u32 rounds = static_cast<u16>(a.loop_counter - start.loop_counter);
      seen.loops += rounds != 0;
      seen.rounds += rounds > 1;
      if (a.running != 1)
      {
        ++seen.ends;
        break;
      }
      if (Pick(10) == 0)  // the game may change a voice between two milliseconds
      {
        a.src.ratio_lo = b.src.ratio_lo = static_cast<u16>(rng());
        a.audio_addr.looping = b.audio_addr.looping = Pick(2);
      }
    }
  }

  // The program's own comparison: right voices pass it, and it sees a state that isn't the same
  const u64 pieces = soundblocks::pieces, samples = soundblocks::samples, singles = soundblocks::singles;
  soundblocks::mode = 2;
  Seen unused;
  for (u32 voice = 0; voice < 2000; ++voice)
  {
    AXPB pb = MakeVoice(voice, unused);
    s16 out[COUNT];
    GetInputSamples(one.get(), pb, out, COUNT, table.data());
  }
  const bool alike = one->SameState(*one);
  ahead->SetInput(static_cast<u16>(one->GetInput() + 1));
  const bool sees = alike && !one->SameState(*ahead);

  std::printf("%u voices the same; %llu pieces with %llu samples, %llu alone\n", VOICES, static_cast<unsigned long long>(pieces),
              static_cast<unsigned long long>(samples), static_cast<unsigned long long>(singles));
  std::printf("seen: %u ends, %u milliseconds of a stream with a loop, %u with several, %u ends on a block's head, %u behind the end, "
              "%u outside, %u other formats, %u too fast\n",
              seen.ends, seen.loops, seen.rounds, seen.odd_ends, seen.behind, seen.outside, seen.other_formats, seen.fast_rates);
  std::printf("the program's comparison: %llu checked, %llu differ\n", static_cast<unsigned long long>(soundblocks::checked),
              static_cast<unsigned long long>(soundblocks::errors));
  const bool all_seen = seen.ends && seen.loops && seen.rounds && seen.odd_ends && seen.behind && seen.outside && seen.other_formats &&
                        seen.fast_rates && pieces && singles;
  if (!all_seen || !sees || soundblocks::checked == 0 || soundblocks::errors != 0)
  {
    std::printf("FAILED\n");
    return 1;
  }
  std::printf("PASS\n");
  return 0;
}
