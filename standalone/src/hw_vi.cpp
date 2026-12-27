// Video interface: the register file, the half-line beam clock and its display interrupts
// (VideoInterface.cpp: Preset, UpdateParameters, Update, UpdateInterrupts).
// SPDX-License-Identifier: GPL-3.0-or-later
#include "dolphin_state.h"
#include "host.h"
#include "state.h"

#include <algorithm>
#include <cstdlib>
#include <cstring>

namespace host
{
void Throttle();  // main.cpp

namespace
{
u16 s_regs[0x40];  // 16-bit registers, offset / 2
u32 s_half_line = 0;
u64 s_line_start = 0;
u32 s_odd_first = 0, s_odd_last = 0, s_even_first = 0, s_even_last = 0;
bool s_pal = false;
u64 s_late_debt = 0;

u16& Reg(u32 offset)
{
  return s_regs[(offset >> 1) & 0x3F];
}
u32 Reg32(u32 hi_offset)
{
  return (u32(Reg(hi_offset)) << 16) | Reg(hi_offset + 2);
}

u32 Equ() { return Reg(0x00) & 0xF; }
u32 Acv() { return (Reg(0x00) >> 4) & 0x3FF; }
u32 Hlw() { return Reg(0x06) & 0x3FF; }
u32 PrbOdd() { return Reg(0x0E) & 0x3FF; }
u32 PsbOdd() { return Reg(0x0C) & 0x3FF; }
u32 PrbEven() { return Reg(0x12) & 0x3FF; }
u32 PsbEven() { return Reg(0x10) & 0x3FF; }

u32 HalfLinesOdd() { return 3 * Equ() + PrbOdd() + 2 * Acv() + PsbOdd(); }
u32 HalfLinesEven() { return 3 * Equ() + PrbEven() + 2 * Acv() + PsbEven(); }

u64 TicksPerHalfLine()
{
  const u64 clock = (Reg(0x6C) & 1) ? 54000000 : 27000000;
  const u64 per_sample = 2 * CPU_HZ / clock;
  const u32 hlw = Hlw() ? Hlw() : 429;
  return per_sample * hlw;
}

void UpdateParameters()
{
  const u32 equ_hl = 3 * Equ();
  const u32 acv_hl = 2 * Acv();
  s_odd_first = equ_hl + PrbOdd();
  const u32 odd_end = s_odd_first + acv_hl;
  s_odd_last = odd_end - 1;
  const s32 psb_diff = static_cast<s32>(PsbOdd()) - static_cast<s32>(PsbEven());
  s_even_first = odd_end + PsbOdd() + equ_hl + PrbEven() - psb_diff;
  s_even_last = s_even_first + acv_hl - 1;
}

void UpdateInterrupts()
{
  bool any = false;
  for (u32 i = 0; i < 4; ++i)
  {
    const u16 hi = Reg(0x30 + 4 * i);
    if ((hi & 0x8000) && (hi & 0x1000))
      any = true;
  }
  PiSetInterrupt(PI_INT_VI, any);
}

void HalfLine(u64 late)
{
  const u32 total = HalfLinesOdd() + HalfLinesEven();
  const bool field_boundary = s_half_line == 0 || s_half_line == HalfLinesOdd();
  if (field_boundary)
  {
    SiPollDevices();
    VideoRetrace();
    Throttle();
  }

  ++s_half_line;
  if (s_half_line >= total)
    s_half_line = 0;
  if (!(s_half_line & 1))
    s_line_start = Now() - late;

  for (u32 i = 0; i < 4; ++i)
  {
    u16& hi = Reg(0x30 + 4 * i);
    const u16 lo = Reg(0x32 + 4 * i);
    const u32 vct = hi & 0x7FF;
    const u32 hct = lo & 0x7FF;
    const u32 target_halfline = hct > Hlw() ? 1 : 0;
    if (1 + s_half_line / 2 == vct && (s_half_line & 1) == target_halfline)
      hi |= 0x8000;
  }
  UpdateInterrupts();

  const u64 period = TicksPerHalfLine();
  u64 delay = period > late ? period - late : 1;
  // Carry at most eight half-lines of lateness. Never skip a VI event. Without it a busy scene has fewer fields than the
  // console (59.4 for 59.94 a second on the world map). SKIES_VI_CARRY=0 turns it off.
  static const bool carry = [] {
    const char* value = std::getenv("SKIES_VI_CARRY");
    return !value || std::strcmp(value, "0") != 0;
  }();
  if (carry)
  {
    if (late >= period)
    {
      const u64 room = 8 * period > s_late_debt ? 8 * period - s_late_debt : 0;
      s_late_debt += std::min(late - period + 1, room);
    }
    else if (s_late_debt && delay > period / 2)
    {
      const u64 take = std::min({s_late_debt, period / 4, delay - period / 2});
      s_late_debt -= take;
      delay -= take;
    }
  }
  Schedule(EV_VI, delay, HalfLine);
}
}  // namespace

void ViDoState(StateIO& p)
{
  p.DoArray(s_regs, 0x40);
  p.Do(s_half_line);
  p.Do(s_line_start);
  if (p.Reading())
  {
    s_late_debt = 0;
    UpdateParameters();
  }
}

// A Dolphin state's VI: its register structs back into the 16-bit register file (VideoInterface.h's
// offsets; a 32-bit register's high half first), the beam where it was
void ViFromDolphin(const DolphinState& d)
{
  s_late_debt = 0;
  std::memset(s_regs, 0, sizeof(s_regs));
  const auto r16 = [&](u32 offset, const char* field) {
    Reg(offset) = static_cast<u16>(d.U(std::string("hw/vi/") + field));
  };
  const auto r32 = [&](u32 offset, u32 value) {
    Reg(offset) = static_cast<u16>(value >> 16);
    Reg(offset + 2) = static_cast<u16>(value);
  };
  const auto f32 = [&](u32 offset, const char* field) {
    r32(offset, static_cast<u32>(d.U(std::string("hw/vi/") + field)));
  };
  r16(0x00, "vertical_timing_register");
  r16(0x02, "display_control_register");
  f32(0x04, "h_timing_0");
  f32(0x08, "h_timing_1");
  f32(0x0C, "vblank_timing_odd");
  f32(0x10, "vblank_timing_even");
  f32(0x14, "burst_blanking_odd");
  f32(0x18, "burst_blanking_even");
  f32(0x1C, "xfb_info_top");
  f32(0x20, "xfb_3d_info_top");
  f32(0x24, "xfb_info_bottom");
  f32(0x28, "xfb_3d_info_bottom");
  u32 words[4];
  d.Array("hw/vi/interrupt_register", words, 4);
  for (u32 i = 0; i < 4; ++i)
    r32(0x30 + 4 * i, words[i]);
  d.Array("hw/vi/latch_register", words, 2);
  for (u32 i = 0; i < 2; ++i)
    r32(0x40 + 4 * i, words[i]);
  r16(0x48, "picture_configuration");
  r16(0x4A, "horizontal_scaling");
  d.Array("hw/vi/filter_coef_tables_02", words, 3);
  for (u32 i = 0; i < 3; ++i)
    r32(0x4C + 4 * i, words[i]);
  d.Array("hw/vi/filter_coef_tables_36", words, 4);
  for (u32 i = 0; i < 4; ++i)
    r32(0x58 + 4 * i, words[i]);
  f32(0x68, "unknown_aa_register");
  r16(0x6C, "clock");
  r16(0x6E, "dtv_status");
  r16(0x70, "fb_width");
  const u32 border = static_cast<u32>(d.U("hw/vi/border_hblank"));
  Reg(0x72) = static_cast<u16>(border);
  Reg(0x74) = static_cast<u16>(border >> 16);
  s_half_line = static_cast<u32>(d.U("hw/vi/half_line_count"));
  s_line_start = d.U("hw/vi/ticks_last_line_start");
  UpdateParameters();
}

bool ViIsPal()
{
  return s_pal;
}

u64 ViFrameCycles()
{
  // Before the game sets its picture up (no active lines yet) the start values say 119.88 fields a second
  if (Acv() == 0)
    return 0;
  return static_cast<u64>(HalfLinesOdd() + HalfLinesEven()) * TicksPerHalfLine();
}

void ViInit()
{
  s_late_debt = 0;
  std::memset(s_regs, 0, sizeof(s_regs));
  s_pal = !DiscRunsAsNtsc();
  // Preset(): what the IPL leaves
  Reg(0x00) = 6;                    // EQU 6, ACV 0
  Reg(0x02) = s_pal ? 0x0101 : 1;   // ENB, FMT
  Reg(0x04) = (71 << 8) | 105;      // HCS, HCE
  Reg(0x06) = 429;                  // HLW
  Reg(0x08) = (373 >> 1) << 0;      // HTR1: kept approximate (not used for timing)
  Reg(0x0E) = 502;
  Reg(0x0C) = 5;
  Reg(0x12) = 503;
  Reg(0x10) = 4;
  Reg(0x30) = 0x1000 | 263;  // DI0: line 263, enabled
  Reg(0x32) = 430;
  Reg(0x34) = 0x1000 | 1;  // DI1: line 1, enabled
  Reg(0x36) = 1;
  Reg(0x6C) = s_pal ? 0 : 1;  // 54 MHz on NTSC (progressive capable)
  s_half_line = 0;
  s_line_start = 0;
  UpdateParameters();
  Schedule(EV_VI, TicksPerHalfLine(), HalfLine);
}

u16 ViRead16(u32 offset)
{
  switch (offset)
  {
  case 0x2C:  // vertical beam position
    return static_cast<u16>(1 + s_half_line / 2);
  case 0x2E:  // horizontal beam position
  {
    const u64 per_half = TicksPerHalfLine();
    u64 into = Now() - s_line_start;
    u32 h = static_cast<u32>(1 + Hlw() * into / (per_half ? per_half : 1));
    if (h > 2 * Hlw())
      h = 2 * Hlw();
    return static_cast<u16>(h);
  }
  case 0x6E:  // DTV status: no component cable; bit 1 a Japanese console (the SDK's OSGetFontEncode:
              // Shift-JIS, which the card's header must match or the Japanese game can't mount it)
    return DiscHeader()[3] == 'J' ? 2 : 0;
  default:
    return Reg(offset);
  }
}

void ViWrite16(u32 offset, u16 value)
{
  Reg(offset) = value;
  switch (offset)
  {
  case 0x00:
  case 0x0C:
  case 0x0E:
  case 0x10:
  case 0x12:
  case 0x06:
  case 0x6C:
    UpdateParameters();
    break;
  case 0x02:
    if (value & 2)  // RST: the interrupt registers go back to zero
    {
      for (u32 i = 0; i < 4; ++i)
        Reg(0x30 + 4 * i) = Reg(0x32 + 4 * i) = 0;
    }
    UpdateInterrupts();
    break;
  case 0x30:
  case 0x34:
  case 0x38:
  case 0x3C:
    UpdateInterrupts();
    break;
  default:
    break;
  }
}

// The frame buffer the VI scans out (top field), for presentation diagnostics.
u32 ViXfbAddress()
{
  const u32 top = Reg32(0x1C);
  const u32 fbb = top & 0x00FFFFFF;
  return (top & 0x10000000) ? fbb << 5 : fbb;
}
}  // namespace host
