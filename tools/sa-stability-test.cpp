// SPDX-License-Identifier: GPL-3.0-or-later
// Linked in place of input.cpp by sa-stability-test.py. Uses a temporary user directory.
#include "../standalone/src/input.cpp"
#include "../standalone/src/renderer_recovery.h"
#include "../standalone/src/return_pacing.h"
#include "../lib/ModernGekko/vendor/dolphin/GXRuntime/backends/aurora/audio_recovery.h"

#include <cassert>
#include <fstream>
#include <iostream>

using namespace host;

// Let the normal menu install its SDL event watch without opening a game window.
extern "C" bool __wrap__ZN4host16VideoSurfaceSizeEPjS0_(unsigned* width, unsigned* height)
{
  if (width)
    *width = 640;
  if (height)
    *height = 480;
  return true;
}

// The menu reads the region byte even without a loaded game.
extern "C" const u8* __wrap__ZN4host10DiscHeaderEv()
{
  static const u8 boot[0x440] = {'G', 'E', 'A', 'E', '8', 'P'};
  return boot;
}

static void CheckRecovery(const std::filesystem::path& root)
{
  using Guard = RendererRecovery;
  const auto marker = root / "Cache" / "renderer-start-pending";
  std::filesystem::create_directories(marker.parent_path());
  unsigned cases = 0;
  for (unsigned mask : {Guard::Linux, Guard::Windows})
  {
    for (unsigned pref = 0; pref <= 4; ++pref)
    {
      if (pref && !(mask & Guard::Bit(pref)))
        continue;
      for (const char* record : {static_cast<const char*>(nullptr), "", "invalid", "Direct3D 12", "Vulkan", "Direct3D 11", "OpenGL ES",
                                 "v2 2 4 2 done", "v3 2 4 2 1", "v3 2 4 2 1 done corrupt", "v3 0 255 1 1 done"})
      {
        std::filesystem::remove(marker);
        if (record)
          std::ofstream(marker) << record;
        Guard guard;
        assert(guard.Begin(root, pref, mask));
        const unsigned old = record ? Guard::Id(record) : 0;
        for (auto name : {"Vulkan", "Direct3D 12", "OpenGL ES", "Direct3D 11"})
        {
          const unsigned id = Guard::Id(name);
          if (!(mask & Guard::Bit(id)))
            continue;
          const bool skip = old == id && (pref == 0 || pref == id);
          assert(guard.Try(name) == !skip);
          assert(!guard.Try(name));
        }
        // No backend left on the next invocation. Changing the preference reopens recovery.
        Guard next;
        assert(!next.Begin(root, pref, mask));
        assert(next.Begin(root, pref == 2 ? 0 : 2, mask));
        assert(next.Try("Vulkan"));
        next.Confirm("Vulkan");
        // Ended from outside with pictures on the screen: Vulkan stays, and ten times more
        for (int i = 0; i < 10; ++i)
        {
          Guard again;
          assert(again.Begin(root, pref == 2 ? 0 : 2, mask));
          assert(again.Try("Vulkan"));
          again.Confirm("Vulkan");
        }
        {  // the shaders' bar was there, but the game's own pictures never came
          Guard black;
          assert(black.Begin(root, pref == 2 ? 0 : 2, mask));
          assert(black.Try("Vulkan"));
          black.Confirm("Vulkan");
          black.Confirm("Vulkan", false);
          Guard after;
          assert(after.Begin(root, pref == 2 ? 0 : 2, mask));
          assert(!after.Try("Vulkan"));
          after.Clear();
          assert(next.Begin(root, pref == 2 ? 0 : 2, mask));
          assert(next.Try("Vulkan"));
          next.Confirm("Vulkan");
        }
        std::ofstream(root / "Cache" / "renderer-start-crashed").flush();  // and now a crash
        Guard retry;
        assert(retry.Begin(root, pref == 2 ? 0 : 2, mask));
        assert(!retry.Try("Vulkan"));
        assert(retry.Try(mask == Guard::Linux ? "OpenGL ES" : "Direct3D 12"));
        assert(!std::filesystem::exists(root / "Cache" / "renderer-start-crashed"));
        retry.Clear();
        assert(!std::filesystem::exists(marker));
        assert(retry.Mark().empty());
        ++cases;
      }
    }
  }
  std::cout << cases << " recovery sequences passed\n";
}

// Open a fresh SDL device each time, including after a settings reload.
static void CheckStickClicks(bool left, bool right)
{
  SDL_VirtualJoystickDesc desc{};
  SDL_INIT_INTERFACE(&desc);
  desc.type = SDL_JOYSTICK_TYPE_GAMEPAD;
  desc.naxes = SDL_GAMEPAD_AXIS_COUNT;
  desc.nbuttons = SDL_GAMEPAD_BUTTON_COUNT;
  const auto id = SDL_AttachVirtualJoystick(&desc);
  assert(id != 0);
  SDL_Gamepad* pad = SDL_OpenGamepad(id);
  assert(pad);
  auto* joystick = SDL_GetGamepadJoystick(pad);
  assert(!InputHotkeyHeld(pad, 1));
  for (auto button : {SDL_GAMEPAD_BUTTON_LEFT_STICK, SDL_GAMEPAD_BUTTON_RIGHT_STICK})
  {
    assert(SDL_SetJoystickVirtualButton(joystick, button, true));
    SDL_UpdateGamepads();
    assert(SDL_GetGamepadButton(pad, button));
    assert(InputHotkeyHeld(pad, 1) == (button == SDL_GAMEPAD_BUTTON_LEFT_STICK ? left : right));
    assert(SDL_SetJoystickVirtualButton(joystick, button, false));
    SDL_UpdateGamepads();
    assert(!InputHotkeyHeld(pad, 1));
  }
  SDL_CloseGamepad(pad);
  assert(SDL_DetachVirtualJoystick(id));
}

static void CheckAudioRecovery()
{
  using namespace gx_aurora;
  std::array<int16_t, 1024> in{};
  RecoveryBlock out{};
  assert(recover_audio(in.data(), out, 32 * 30, 40) == 0);
  assert(recover_audio(in.data(), out, 32 * 24, 40) == 0);
  assert(recover_audio(in.data(), out, 0, 40) == 256);
  assert(std::all_of(out.begin(), out.end(), [](auto x) { return x == 0; }));

  // A periodic stereo signal should extend by a whole period with no change
  // in phase, including at full amplitude and with different channel content.
  for (int i = 0; i < 512; ++i)
  {
    in[2 * i] = i % 64 == 0 ? INT16_MIN : INT16_MAX;
    in[2 * i + 1] = (i % 64) * 400 - 12700;
  }
  const auto original = in;
  for (int queued = 0; queued <= 1280; queued += 32)
  {
    const int added = recover_audio(in.data(), out, queued, 40);
    assert(in == original);
    if (!added)
      continue;
    assert(added >= 64 && added <= 256 && queued + added <= 832);
    for (int i = 0; i < (512 + added) * 2; ++i)
      assert(out[i] == in[i % 128]);
  }

  // With nonperiodic audio both block edges remain sample-exact.
  for (int i = 0; i < 1024; ++i)
    in[i] = static_cast<int16_t>((i * 19783) & 0xffff);
  for (int queued = 0; queued < 750; ++queued)
  {
    const int added = recover_audio(in.data(), out, queued, 40);
    if (added)
    {
      assert(std::equal(in.begin(), in.begin() + 576, out.begin()));
      assert(std::equal(in.end() - 128, in.end(), out.begin() + 896 + 2 * added));
    }
  }
  std::cout << "Stereo low-queue recovery passed\n";
}

void CheckOnePushReserve();

int main(int argc, char** argv)
{
  assert(argc == 2);
  ReturnPacing pacing;
  assert(pacing.Step(false).count() == 0);
  for (int i = 1; i <= 8; ++i)
    assert(pacing.Step(true).count() == i * 2000);
  assert(pacing.Step(true).count() == 16000);
  for (int i = 1; i <= 80; ++i)
    assert(pacing.Step(false).count() == 16000 - i * 200);
  assert(pacing.Step(false).count() == 0);
  pacing.Step(true);
  pacing = {};
  assert(pacing.Step(false).count() == 0);
  std::cout << "Return pacing ramp, cap, release and reset passed\n";
  CheckRecovery(argv[1]);
  CheckAudioRecovery();
  assert(SDL_Init(SDL_INIT_GAMEPAD | SDL_INIT_EVENTS));
  CheckOnePushReserve();
  SettingsInit(argv[1]);
  const auto controller = InputSlot::Controller;
  const int row = InputMappingRows() - 1;
  assert(HotkeyRow(row) == 1);
  assert(Hotkey(1).buttons.size() == 2);
  CheckStickClicks(true, true);
  const auto menu = Hotkey(0).buttons;
  assert(!menu.empty());
  WriteHotkey(1, SkiesBindings::Slot::Keyboard, "F6");
  assert(InputHotkeyKey(1) == SDL_SCANCODE_F6);
  InputClear(row, controller);
  assert(Hotkey(1).buttons.empty());
  assert(InputBindingLabel(row, controller) == "Unbound");
  CheckStickClicks(false, false);
  SettingsInit(argv[1]);
  InputHotkeysReload();
  assert(Hotkey(1).buttons.empty() && InputHotkeyKey(1) == SDL_SCANCODE_F6);
  CheckStickClicks(false, false);
  InputClear(row - 1, controller);
  assert(Hotkey(0).buttons == menu);
  WriteHotkey(1, SkiesBindings::Slot::Controller, "Thumb L");
  assert(Hotkey(1).buttons.size() == 1);
  CheckStickClicks(true, false);
  InputClear(row, controller);
  WriteHotkey(1, SkiesBindings::Slot::Controller, ""); // Controller reset uses the same writer.
  assert(Hotkey(1).buttons.size() == 2);
  assert(InputHotkeyKey(1) == SDL_SCANCODE_F6);
  CheckStickClicks(true, true);
  std::cout << "Controller clear, reconnect, reload, keyboard binding, menu fallback and reset passed\n";

  SchedInit();
  CpuInit();
  Write32(0x800C207C, 0x48000001); // US QoL hook present in the test RAM.
  auto poll = [](u16 buttons) {
    PadStatus pad{};
    pad.connected = true;
    pad.buttons = buttons;
    MenuFilterPad(pad);
    return pad.buttons;
  };
  for (int enabled : {0, 1})
  {
    SettingSet(SettingFile::Main, "Skies", "SpeedShortcuts", enabled);
    Write32(0x803475CC, 6);
    const u16 field = poll(0x410);
    assert(bool(field & 0x400) == !enabled);
    poll(0);
    assert((SettingGet(SettingFile::Main, "Skies", "FieldSpeed", 100) != 100) == bool(enabled));
    for (int i = 0; i < 5; ++i)
      poll(0);
    Write32(0x803475CC, 7);
    poll(0x10);
    assert(bool(poll(0) & 0x10) == !enabled);
    assert((SettingGet(SettingFile::Main, "Skies", "BattleSpeed", 1) != 1) == bool(enabled));
  }
  std::cout << "Field and battle speed shortcuts passed\n";
  StateSetUserDir(argv[1]);
  assert(!StateDirectory().empty() && !g_state_request);
  SDL_Event event{};
  event.type = SDL_EVENT_KEY_DOWN;
  event.key.scancode = SDL_SCANCODE_F1;
  event.key.down = true;
  event.key.repeat = true;
  assert(SDL_PushEvent(&event));
  poll(0);
  assert(!g_state_request);
  event.key.repeat = false;
  assert(SDL_PushEvent(&event));
  poll(0);
  assert(g_state_request);
  std::cout << "F1 save request and ignored repeat passed\n";
  SDL_Quit();
}
