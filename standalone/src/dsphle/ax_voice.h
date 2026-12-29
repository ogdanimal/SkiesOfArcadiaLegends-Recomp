// Ported from Dolphin Core/HW/DSPHLE/UCodes/AXVoice.h
// Copyright 2008 Dolphin Emulator Project
// SPDX-License-Identifier: GPL-2.0-or-later
// (this port: GPL-3.0-or-later; GameCube AX only, no Wii, no savestates)

// This file is UGLY (full of #ifdef) so that it can be used with both GC and
// Wii version of AX. Maybe it would be better to abstract away the parts that
// can be made common.

#pragma once

#if !defined(AX_GC) && !defined(AX_WII)
#error AXVoice.h included without specifying version
#endif

#include <algorithm>
#include <array>
#include <bit>
#include <functional>
#include <memory>

#include "core/types.h"
#include "dsphle/accelerator.h"
#include "dsphle/ax.h"
#include "dsphle/ax_structs.h"
#include "dsphle/hle_common.h"
#include "dsphle/sound_blocks.h"

namespace host::dsphle
{
#ifdef AX_GC
#define PB_TYPE AXPB
#define MAX_SAMPLES_PER_FRAME 32
#else
#define PB_TYPE AXPBWii
#define MAX_SAMPLES_PER_FRAME 96
#endif

// Use an inline namespace to prevent stupid compilers and debuggers from merging
// functions from AX GC and AX Wii.
#ifdef AX_GC
inline namespace AXGC
#else
inline namespace AXWii
#endif
{
namespace
{
// Useful macro to convert xxx_hi + xxx_lo to xxx for 32 bits.
#define HILO_TO_32(name) ((u32(name##_hi) << 16) | name##_lo)

PBUpdateData LoadPBUpdates(MemoryManager& memory, const PB_TYPE& pb)
{
  PBUpdateData updates;
  u32 updates_addr = HILO_TO_32(pb.updates.data);
  memory.CopyFromEmuSwapped((u16*)updates.data(), updates_addr, sizeof(updates));
  return updates;
}

// Apply updates to a PB.
void ApplyUpdatesForMs(int curr_ms, PB_TYPE& pb, u16* num_updates, const PBUpdateData& updates)
{
  auto pb_mem = std::bit_cast<std::array<u16, sizeof(PB_TYPE) / sizeof(u16)>>(pb);

  u32 start_idx = 0;
  for (int i = 0; i < curr_ms; ++i)
    start_idx += num_updates[i];

  for (u32 i = start_idx; i < start_idx + num_updates[curr_ms]; ++i)
  {
    u16 update_off = updates[i].pb_offset;
    u16 update_val = updates[i].new_value;

    pb_mem[update_off] = update_val;
  }

  pb = std::bit_cast<PB_TYPE>(pb_mem);
}

// Used to pass a large amount of buffers to the mixing function.
union AXBuffers
{
  struct
  {
    int* main_left;
    int* main_right;
    int* main_surround;

    int* auxA_left;
    int* auxA_right;
    int* auxA_surround;

    int* auxB_left;
    int* auxB_right;
    int* auxB_surround;

#ifdef AX_WII
    int* auxC_left;
    int* auxC_right;
    int* auxC_surround;

    int* wm_main0;
    int* wm_aux0;
    int* wm_main1;
    int* wm_aux1;
    int* wm_main2;
    int* wm_aux2;
    int* wm_main3;
    int* wm_aux3;
#endif
  };

#ifdef AX_GC
  int* ptrs[9];
#else
  struct
  {
    int* regular_ptrs[12];
    int* wiimote_ptrs[8];
  };
#endif
};

// Simulated accelerator state.
class HLEAccelerator final : public Accelerator
{
public:
  HLEAccelerator() = default;
  HLEAccelerator(const HLEAccelerator&) = delete;
  HLEAccelerator(HLEAccelerator&&) = delete;
  HLEAccelerator& operator=(const HLEAccelerator&) = delete;
  HLEAccelerator& operator=(HLEAccelerator&&) = delete;
  ~HLEAccelerator() override = default;

  PB_TYPE* acc_pb = nullptr;

protected:
  void OnRawReadEndException() override {}
  void OnRawWriteEndException() override {}
  void OnSampleReadEndException() override
  {
    if (acc_pb->audio_addr.looping)
    {
      // Set the ADPCM info to continue processing at loop_addr.
      SetPredScale(acc_pb->adpcm_loop_info.pred_scale);
      if (acc_pb->is_stream != 1)
      {
        SetYn1(acc_pb->adpcm_loop_info.yn1);
        SetYn2(acc_pb->adpcm_loop_info.yn2);
      }
      else
      {
        // Refresh YN1 and YN2. This indirectly causes the accelerator to resume reads.
        SetYn1(GetYn1());
        SetYn2(GetYn2());
#ifdef AX_GC
        // If we're streaming, increment the loop counter.
        acc_pb->loop_counter++;
#endif
      }
    }
    else
    {
      // Non looping voice reached the end -> running = 0.
      acc_pb->running = 0;
    }
  }

  // DSPManager::ReadARAM / WriteARAM: ARAM address masked with the ARAM size - 1.
  u8 ReadMemory(u32 address) override
  {
    u8* aram = HostAram();
    return aram ? aram[address & (HostAramSize() - 1)] : 0;
  }

  void WriteMemory(u32 address, u8 value) override
  {
    u8* aram = HostAram();
    if (aram)
      aram[address & (HostAramSize() - 1)] = value;
  }
};

// Sets up the simulated accelerator.
void AcceleratorSetup(HLEAccelerator* accelerator, PB_TYPE* pb)
{
  accelerator->acc_pb = pb;
  accelerator->SetStartAddress(HILO_TO_32(pb->audio_addr.loop_addr));
  accelerator->SetEndAddress(HILO_TO_32(pb->audio_addr.end_addr));
  accelerator->SetCurrentAddress(HILO_TO_32(pb->audio_addr.cur_addr));
  accelerator->SetSampleFormat(pb->audio_addr.sample_format);
  accelerator->SetYn1(pb->adpcm.yn1);
  accelerator->SetYn2(pb->adpcm.yn2);
  accelerator->SetGain(pb->adpcm.gain);
  accelerator->SetPredScale(pb->adpcm.pred_scale);
}

// Reads a sample from the accelerator. Also handles looping and
// disabling streams that reached the end (this is done by an exception raised
// by the accelerator on real hardware).
u16 AcceleratorGetSample(HLEAccelerator* accelerator)
{
  return accelerator->ReadSample(accelerator->acc_pb->adpcm.coefs);
}

// Reads samples from the input callback, resamples them to <count> samples at
// the wanted sample rate (computed from the ratio, see below).
//
// If srctype is SRCTYPE_POLYPHASE, coefficients need to be provided as well
// (or the srctype will automatically be changed to LINEAR).
//
// Returns the current position after resampling (including fractional part).
//
// The input to output ratio is set in <ratio>, which is a floating point num
// stored as a 32b integer:
//  * Upper 16 bits of the ratio are the integer part
//  * Lower 16 bits are the decimal part
//
// <curr_pos> is a 32b integer structured in the same way as the ratio: the
// upper 16 bits are the integer part of the current position in the input
// stream, and the lower 16 bits are the decimal part.
//
// We start getting samples not from sample 0, but 0.<curr_pos_frac>. This
// avoids discontinuities in the audio stream, especially with very low ratios
// which interpolate a lot of values between two "real" samples.
// (A template over the callback: it runs per input sample, and a std::function there cost a call
// through a pointer each time.)
template <typename InputCallback>
u32 ResampleAudio(InputCallback&& input_callback, s16* output, u32 count, s16* last_samples,
                  u32 curr_pos, u32 ratio, int srctype, const s16* coeffs)
{
  int read_samples_count = 0;

  // If DSP DROM coefficients are available, support polyphase resampling.
  if (coeffs && srctype == SRCTYPE_POLYPHASE)
  {
    s16 temp[4];
    u32 idx = 0;

    temp[idx++ & 3] = last_samples[0];
    temp[idx++ & 3] = last_samples[1];
    temp[idx++ & 3] = last_samples[2];
    temp[idx++ & 3] = last_samples[3];

    for (u32 i = 0; i < count; ++i)
    {
      curr_pos += ratio;
      while (curr_pos >= 0x10000)
      {
        temp[idx++ & 3] = input_callback(read_samples_count++);
        curr_pos -= 0x10000;
      }

      u16 curr_pos_frac = ((curr_pos & 0xFFFF) >> 9) << 2;
      const s16* c = &coeffs[curr_pos_frac];

      s64 t0 = temp[idx++ & 3];
      s64 t1 = temp[idx++ & 3];
      s64 t2 = temp[idx++ & 3];
      s64 t3 = temp[idx++ & 3];

      s64 samp = (t0 * c[0] + t1 * c[1] + t2 * c[2] + t3 * c[3]) >> 15;

      output[i] = static_cast<s16>(std::clamp<s64>(samp, -0x8000, 0x7FFF));  // MathUtil::SaturatingCast
    }

    last_samples[3] = temp[--idx & 3];
    last_samples[2] = temp[--idx & 3];
    last_samples[1] = temp[--idx & 3];
    last_samples[0] = temp[--idx & 3];
  }
  else if (srctype == SRCTYPE_LINEAR || srctype == SRCTYPE_POLYPHASE)
  {
    // This is the circular buffer containing samples to use for the
    // interpolation. It is initialized with the values from the PB, and it
    // will be stored back to the PB at the end.
    s16 temp[4];
    u32 idx = 0;

    temp[idx++ & 3] = last_samples[0];
    temp[idx++ & 3] = last_samples[1];
    temp[idx++ & 3] = last_samples[2];
    temp[idx++ & 3] = last_samples[3];

    for (u32 i = 0; i < count; ++i)
    {
      curr_pos += ratio;

      // While our current position is >= 1.0, push new samples to the
      // circular buffer.
      while (curr_pos >= 0x10000)
      {
        temp[idx++ & 3] = input_callback(read_samples_count++);
        curr_pos -= 0x10000;
      }

      // Get our current fractional position, used to know how much of
      // curr0 and how much of curr1 the output sample should be.
      u16 curr_frac = curr_pos & 0xFFFF;
      u16 inv_curr_frac = -curr_frac;

      // Interpolate! If curr_frac is 0, we can simply take the last
      // sample without any multiplying.
      s16 sample;
      if (curr_frac)
      {
        s32 s0 = temp[idx++ & 3];
        s32 s1 = temp[idx++ & 3];

        sample = ((s0 * inv_curr_frac) + (s1 * curr_frac)) >> 16;
        idx += 2;
      }
      else
      {
        sample = temp[idx++ & 3];
        idx += 3;
      }

      output[i] = sample;
    }

    // Update the four last_samples values.
    last_samples[3] = temp[--idx & 3];
    last_samples[2] = temp[--idx & 3];
    last_samples[1] = temp[--idx & 3];
    last_samples[0] = temp[--idx & 3];
  }
  else  // SRCTYPE_NEAREST
  {
    // No sample rate conversion here: simply read samples from the
    // accelerator to the output buffer.
    for (u32 i = 0; i < count; ++i)
      output[i] = input_callback(i);

    memcpy(last_samples, output + count - 4, 4 * sizeof(u16));
  }

  return curr_pos;
}

// The rest of GetInputSamples, over what gives the input samples
template <typename InputCallback>
void ConvertInputSamples(HLEAccelerator* accelerator, PB_TYPE& pb, s16* samples, u16 count,
                         const s16* coeffs, InputCallback&& input_callback)
{
  if (coeffs)
    coeffs += pb.coef_select * 0x200;
  u32 curr_pos = ResampleAudio(input_callback, samples, count, pb.src.last_samples,
                               pb.src.cur_addr_frac, HILO_TO_32(pb.src.ratio), pb.src_type, coeffs);
  pb.src.cur_addr_frac = (curr_pos & 0xFFFF);

  // Update current position, YN1, YN2 and pred scale in the PB.
  pb.audio_addr.cur_addr_hi = static_cast<u16>(accelerator->GetCurrentAddress() >> 16);
  pb.audio_addr.cur_addr_lo = static_cast<u16>(accelerator->GetCurrentAddress());
  pb.adpcm.yn1 = accelerator->GetYn1();
  pb.adpcm.yn2 = accelerator->GetYn2();
  pb.adpcm.pred_scale = accelerator->GetPredScale();
}

// [sound_blocks.h] How many input samples ResampleAudio will ask for: exactly those are read ahead, as the voice's place goes back to the
// game. 0: none, or a voice for the old way.
u32 SamplesToReadAhead(const PB_TYPE& pb, u16 count)
{
  if (soundblocks::mode == 0 || pb.audio_addr.sample_format != 0 || count > MAX_SAMPLES_PER_FRAME || !HostAram())
    return 0;
  if (pb.src_type != SRCTYPE_POLYPHASE && pb.src_type != SRCTYPE_LINEAR)
    return count;
  const u32 ratio = HILO_TO_32(pb.src.ratio);
  return ratio > soundblocks::MOST_RATIO << 16 ? 0 : (pb.src.cur_addr_frac + ratio * count) >> 16;
}

void GetInputSamplesOneByOne(HLEAccelerator* accelerator, PB_TYPE& pb, s16* samples, u16 count,
                             const s16* coeffs)
{
  AcceleratorSetup(accelerator, &pb);
  ConvertInputSamples(accelerator, pb, samples, count, coeffs,
                      [accelerator](u32) { return AcceleratorGetSample(accelerator); });
}

void GetInputSamplesAhead(HLEAccelerator* accelerator, PB_TYPE& pb, s16* samples, u16 count,
                          const s16* coeffs, u32 wanted)
{
  AcceleratorSetup(accelerator, &pb);
  s16 ahead[MAX_SAMPLES_PER_FRAME * soundblocks::MOST_RATIO];
  accelerator->ReadSamples(pb.adpcm.coefs, HostAram(), HostAramSize(), ahead, wanted);
  ConvertInputSamples(accelerator, pb, samples, count, coeffs, [&ahead](u32 i) { return ahead[i]; });
}

// SKIES_SOUND_BLOCKS=verify: ahead on a copy of the voice, then the old way on the voice itself
void CheckInputSamples(HLEAccelerator* accelerator, PB_TYPE& pb, s16* samples, u16 count,
                       const s16* coeffs, u32 wanted)
{
  static HLEAccelerator other;
  PB_TYPE copy = pb;
  s16 ahead[MAX_SAMPLES_PER_FRAME];
  const u32 place = HILO_TO_32(pb.audio_addr.cur_addr);
  other.SetInput(accelerator->GetInput());
  GetInputSamplesAhead(&other, copy, ahead, count, coeffs, wanted);
  GetInputSamplesOneByOne(accelerator, pb, samples, count, coeffs);

  ++soundblocks::checked;
  const bool same_samples = std::memcmp(ahead, samples, count * sizeof(s16)) == 0;
  const bool same_voice = std::memcmp(&copy, &pb, sizeof(pb)) == 0;
  const bool same_state = other.SameState(*accelerator);
  if ((!same_samples || !same_voice || !same_state) && ++soundblocks::errors <= 8)
    Log("[soundblocks] differs: samples %s, voice %s, state %s; from %08x, loop %08x, end %08x, %u wanted, now %08x for %08x\n",
        same_samples ? "same" : "not", same_voice ? "same" : "not", same_state ? "same" : "not", place,
        other.GetStartAddress(), other.GetEndAddress(), wanted, other.GetCurrentAddress(),
        accelerator->GetCurrentAddress());
  other.acc_pb = nullptr;
}

// Read <count> input samples from ARAM, decoding and converting rate
// if required.
void GetInputSamples(HLEAccelerator* accelerator, PB_TYPE& pb, s16* samples, u16 count,
                     const s16* coeffs)
{
  const u32 wanted = SamplesToReadAhead(pb, count);
  if (wanted == 0)
    GetInputSamplesOneByOne(accelerator, pb, samples, count, coeffs);
  else if (soundblocks::mode == 2)
    CheckInputSamples(accelerator, pb, samples, count, coeffs, wanted);
  else
    GetInputSamplesAhead(accelerator, pb, samples, count, coeffs, wanted);
}

s16 ClampS16(s64 sample)
{
  return std::clamp<s64>(sample, -0x8000, 0x7FFF);
}

// Add samples to an output buffer, with optional volume ramping.
void MixAdd(int* out, const s16* input, u32 count, VolumeData* vd, s16* dpop, bool ramp)
{
  u16& volume = vd->volume;
  u16 volume_delta = vd->volume_delta;

  // If volume ramping is disabled, set volume_delta to 0. That way, the
  // mixing loop can avoid testing if volume ramping is enabled at each step,
  // and just add volume_delta.
  if (!ramp)
    volume_delta = 0;

  for (u32 i = 0; i < count; ++i)
  {
    s64 sample = input[i];
    sample *= volume;
    sample >>= 15;
    s16 sample16 = ClampS16((s32)sample);

    out[i] += sample16;
    volume += volume_delta;

    *dpop = sample16;
  }
}

// Execute a low pass filter on the samples using one history value.
static void LowPassFilter(s16* samples, u32 count, PBLowPassFilter& f)
{
  for (u32 i = 0; i < count; ++i)
    f.yn1 = samples[i] = ClampS16((f.a0 * (s32)samples[i] + f.b0 * (s32)f.yn1) >> 15);
}

#ifdef AX_WII
static void BiquadFilter(s16* samples, u32 count, PBBiquadFilter& f)
{
  for (u32 i = 0; i < count; ++i)
  {
    s16 xn0 = samples[i];
    s64 tmp = 0;
    tmp += f.b0 * s32(xn0);
    tmp += f.b1 * s32(f.xn1);
    tmp += f.b2 * s32(f.xn2);
    tmp += f.a1 * s32(f.yn1);
    tmp += f.a2 * s32(f.yn2);
    tmp <<= 2;
    // CLRL
    if (tmp & 0x10000)
      tmp += 0x8000;
    else
      tmp += 0x7FFF;
    tmp >>= 16;
    s16 yn0 = ClampS16(tmp);
    f.xn2 = f.xn1;
    f.yn2 = f.yn1;
    f.xn1 = xn0;
    f.yn1 = yn0;
    samples[i] = yn0;
  }
}
#endif

// Process 1ms of audio (for AX GC) or 3ms of audio (for AX Wii) from a PB and
// mix it to the output buffers.
void ProcessVoice(HLEAccelerator* accelerator, PB_TYPE& pb, const AXBuffers& buffers, u16 count,
                  AXMixControl mctrl, const s16* coeffs, [[maybe_unused]] bool new_filter)
{
  // If the voice is not running, nothing to do.
  if (pb.running != 1)
    return;

  // Read input samples, performing sample rate conversion if needed.
  s16 samples[MAX_SAMPLES_PER_FRAME];
  GetInputSamples(accelerator, pb, samples, count, coeffs);

  // Apply a global volume ramp using the volume envelope parameters.
  for (u32 i = 0; i < count; ++i)
  {
#ifdef AX_GC
    // signed on GameCube
    const s32 volume = (s16)pb.vol_env.cur_volume;
#else
    // unsigned on Wii
    const s32 volume = (u16)pb.vol_env.cur_volume;
#endif
    const s32 sample = ((s32)samples[i] * volume) >> 15;
    samples[i] = ClampS16(sample);
    pb.vol_env.cur_volume += pb.vol_env.cur_volume_delta;
  }

  // Optionally, execute a low-pass and/or biquad filter.
  if (pb.lpf.on != 0)
  {
    LowPassFilter(samples, count, pb.lpf);
  }

#ifdef AX_WII
  if (new_filter && pb.biquad.on != 0)
  {
    BiquadFilter(samples, count, pb.biquad);
  }
#endif

  // Mix LRS, AUXA and AUXB depending on mixer_control
  // TODO: Handle DPL2 on AUXB.

#define MIX_ON(C) (0 != (mctrl & MIX_##C))
#define RAMP_ON(C) (0 != (mctrl & MIX_##C##_RAMP))

  if (MIX_ON(MAIN_L))
  {
    MixAdd(buffers.main_left, samples, count, &pb.mixer.main_left, &pb.dpop.main_left,
           RAMP_ON(MAIN_L));
  }
  if (MIX_ON(MAIN_R))
  {
    MixAdd(buffers.main_right, samples, count, &pb.mixer.main_right, &pb.dpop.main_right,
           RAMP_ON(MAIN_R));
  }
  if (MIX_ON(MAIN_S))
  {
    MixAdd(buffers.main_surround, samples, count, &pb.mixer.main_surround, &pb.dpop.main_surround,
           RAMP_ON(MAIN_S));
  }

  if (MIX_ON(AUXA_L))
  {
    MixAdd(buffers.auxA_left, samples, count, &pb.mixer.auxA_left, &pb.dpop.auxA_left,
           RAMP_ON(AUXA_L));
  }
  if (MIX_ON(AUXA_R))
  {
    MixAdd(buffers.auxA_right, samples, count, &pb.mixer.auxA_right, &pb.dpop.auxA_right,
           RAMP_ON(AUXA_R));
  }
  if (MIX_ON(AUXA_S))
  {
    MixAdd(buffers.auxA_surround, samples, count, &pb.mixer.auxA_surround, &pb.dpop.auxA_surround,
           RAMP_ON(AUXA_S));
  }

  if (MIX_ON(AUXB_L))
  {
    MixAdd(buffers.auxB_left, samples, count, &pb.mixer.auxB_left, &pb.dpop.auxB_left,
           RAMP_ON(AUXB_L));
  }
  if (MIX_ON(AUXB_R))
  {
    MixAdd(buffers.auxB_right, samples, count, &pb.mixer.auxB_right, &pb.dpop.auxB_right,
           RAMP_ON(AUXB_R));
  }
  if (MIX_ON(AUXB_S))
  {
    MixAdd(buffers.auxB_surround, samples, count, &pb.mixer.auxB_surround, &pb.dpop.auxB_surround,
           RAMP_ON(AUXB_S));
  }

#ifdef AX_WII
  if (MIX_ON(AUXC_L))
  {
    MixAdd(buffers.auxC_left, samples, count, &pb.mixer.auxC_left, &pb.dpop.auxC_left,
           RAMP_ON(AUXC_L));
  }
  if (MIX_ON(AUXC_R))
  {
    MixAdd(buffers.auxC_right, samples, count, &pb.mixer.auxC_right, &pb.dpop.auxC_right,
           RAMP_ON(AUXC_R));
  }
  if (MIX_ON(AUXC_S))
  {
    MixAdd(buffers.auxC_surround, samples, count, &pb.mixer.auxC_surround, &pb.dpop.auxC_surround,
           RAMP_ON(AUXC_S));
  }
#endif

#undef MIX_ON
#undef RAMP_ON

  // Optionally, phase shift left or right channel to simulate 3D sound.
  if (pb.initial_time_delay.on)
  {
    // TODO (Dolphin reports the UsesAXInitialTimeDelay quirk here)
  }

#ifdef AX_WII
  // Wiimote mixing.
  if (pb.remote)
  {
    if (new_filter && pb.remote_iir.on != 0)
    {
      // Only one filter at most for Wiimotes.
      if (pb.remote_iir.on == 2)
      {
        BiquadFilter(samples, count, pb.remote_iir.biquad);
      }
      else
      {
        LowPassFilter(samples, count, pb.remote_iir.lpf);
      }
    }

    // Old AXWii versions process ms per ms.
    u16 wm_count = count == 96 ? 18 : 6;

    // Interpolate at most 18 samples from the 96 samples we read before.
    s16 wm_samples[18];

    // We use ratio 0x55555 == (5 * 65536 + 21845) / 65536 == 5.3333 which
    // is the nearest we can get to 96/18
    u32 curr_pos = ResampleAudio([&samples](u32 i) { return samples[i]; }, wm_samples, wm_count,
                                 pb.remote_src.last_samples, pb.remote_src.cur_addr_frac, 0x55555,
                                 SRCTYPE_POLYPHASE, coeffs);
    pb.remote_src.cur_addr_frac = curr_pos & 0xFFFF;

// Mix to main[0-3] and aux[0-3]
#define WMCHAN_MIX_ON(n) (0 != ((pb.remote_mixer_control >> (2 * n)) & 3))
#define WMCHAN_MIX_RAMP(n) (0 != ((pb.remote_mixer_control >> (2 * n)) & 2))

    if (WMCHAN_MIX_ON(0))
      MixAdd(buffers.wm_main0, wm_samples, wm_count, &pb.remote_mixer.main0, &pb.remote_dpop.main0,
             WMCHAN_MIX_RAMP(0));
    if (WMCHAN_MIX_ON(1))
      MixAdd(buffers.wm_aux0, wm_samples, wm_count, &pb.remote_mixer.aux0, &pb.remote_dpop.aux0,
             WMCHAN_MIX_RAMP(1));
    if (WMCHAN_MIX_ON(2))
      MixAdd(buffers.wm_main1, wm_samples, wm_count, &pb.remote_mixer.main1, &pb.remote_dpop.main1,
             WMCHAN_MIX_RAMP(2));
    if (WMCHAN_MIX_ON(3))
      MixAdd(buffers.wm_aux1, wm_samples, wm_count, &pb.remote_mixer.aux1, &pb.remote_dpop.aux1,
             WMCHAN_MIX_RAMP(3));
    if (WMCHAN_MIX_ON(4))
      MixAdd(buffers.wm_main2, wm_samples, wm_count, &pb.remote_mixer.main2, &pb.remote_dpop.main2,
             WMCHAN_MIX_RAMP(4));
    if (WMCHAN_MIX_ON(5))
      MixAdd(buffers.wm_aux2, wm_samples, wm_count, &pb.remote_mixer.aux2, &pb.remote_dpop.aux2,
             WMCHAN_MIX_RAMP(5));
    if (WMCHAN_MIX_ON(6))
      MixAdd(buffers.wm_main3, wm_samples, wm_count, &pb.remote_mixer.main3, &pb.remote_dpop.main3,
             WMCHAN_MIX_RAMP(6));
    if (WMCHAN_MIX_ON(7))
      MixAdd(buffers.wm_aux3, wm_samples, wm_count, &pb.remote_mixer.aux3, &pb.remote_dpop.aux3,
             WMCHAN_MIX_RAMP(7));
  }
#undef WMCHAN_MIX_RAMP
#undef WMCHAN_MIX_ON
#endif
}

}  // namespace
}  // inline namespace AXGC/AXWii
}  // namespace host::dsphle
