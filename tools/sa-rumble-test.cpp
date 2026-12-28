// SPDX-License-Identifier: GPL-3.0-or-later
// Rumble from the game's motor command to SDL's call, on controllers made up in SDL. No real controller is opened.
// Linked in place of video.cpp by sa-rumble-test.py. Takes about 20 seconds: SDL's times are real ones.
#include "../standalone/src/video.cpp"
#include "../standalone/src/state.h"

#include <SDL3/SDL.h>

#include <cstring>
#include <atomic>
#include <iostream>
#include <thread>

namespace aurora
{
extern AuroraConfig g_config;
namespace input
{
SDL_JoystickID add_controller(SDL_JoystickID which) noexcept;
}
}  // namespace aurora
namespace gx_aurora
{
void install_platform_ops();
}

using namespace host;

namespace
{
struct Motor
{
  int calls = 0;  // what reached the controller: SDL keeps a repeat with the same strength to itself
  bool on = false;
  Uint64 since = 0;  // ms, the last change
};
Motor s_pad[2];
int s_failed = 0;
int s_on_at_close = -1;

bool SDLCALL OnRumble(void* user, Uint16 low, Uint16 high)
{
  Motor& m = *static_cast<Motor*>(user);
  const bool on = low != 0 || high != 0;
  ++m.calls;
  if (on != m.on)
    m.since = SDL_GetTicks();
  m.on = on;
  return true;
}

SDL_JoystickID Attach(Motor& motor)
{
  SDL_VirtualJoystickDesc desc{};
  SDL_INIT_INTERFACE(&desc);
  desc.type = SDL_JOYSTICK_TYPE_GAMEPAD;
  desc.vendor_id = 0x5A5A;
  desc.product_id = 0x0360;
  desc.naxes = SDL_GAMEPAD_AXIS_COUNT;
  desc.nbuttons = SDL_GAMEPAD_BUTTON_COUNT;
  desc.name = "Rumble test";
  desc.userdata = &motor;
  desc.Rumble = OnRumble;
  return SDL_AttachVirtualJoystick(&desc);
}

void Check(const char* what, bool good)
{
  std::cout << (good ? "ok    " : "FAIL  ") << what << std::endl;
  s_failed += !good;
}

// The game's command for controller 1, as PADControlMotor writes it: 0x40, the poll mode, the motor
void Command(u32 motor)
{
  SiWrite32(0x00, 0x00400300u | motor);
  SiWrite32(0x38, 0x80000000u);
}

// Fields of the game with the window's events between them; game false: only the events go on
void Run(double seconds, bool game = true)
{
  const Uint64 end = SDL_GetTicks() + static_cast<Uint64>(seconds * 1000);
  while (SDL_GetTicks() < end)
  {
    if (game)
      SiPollDevices();
    SDL_PumpEvents();
    SDL_FlushEvents(SDL_EVENT_FIRST, SDL_EVENT_LAST);
    SDL_Delay(16);
  }
}

void Start()
{
  Command(1);
  Run(0.2);
}
}  // namespace

// The graphics aren't up here: only whether the controllers were still by the time they would close
extern "C" void __wrap_dol_aurora_shutdown()
{
  s_on_at_close = s_pad[0].on || s_pad[1].on;
}

// The menu and the music ask which disc this is at each poll: there is none here, so only its name
extern "C" const u8* __wrap__ZN4host10DiscHeaderEv()
{
  static const u8 s_header[0x440] = "GEAE8P";
  return s_header;
}

int main(int argc, char** argv)
{
  if (argc != 3)
    return 2;
  const bool script = std::strcmp(argv[2], "script") == 0;
  // Leaves out every other controller, plugged in or Steam's
  SDL_SetHintWithPriority(SDL_HINT_GAMECONTROLLER_IGNORE_DEVICES_EXCEPT, "0x5a5a/0x0360", SDL_HINT_OVERRIDE);
  if (!SDL_Init(SDL_INIT_GAMEPAD | SDL_INIT_EVENTS))
    return 2;
  const SDL_JoystickID first = Attach(s_pad[0]);
  int count = 0;
  SDL_free(SDL_GetGamepads(&count));
  if (first == 0 || count != 1)
  {
    std::cout << "stopped before any rumble: " << count << " controllers instead of the made-up one\n";
    return 2;
  }
  aurora::g_config.userPath = argv[1];
  SettingsInit(argv[1]);
  SchedInit();
  CpuInit();
  gx_aurora::install_platform_ops();
  dol_platform_pad_init();
  aurora::input::add_controller(first);
  s_active = true;  // as after VideoInit, without a window
#ifndef SKIES_RUMBLE_OLD
  SDL_AddEventWatch(NoteBackground, nullptr);
#endif

  Run(0.2);
  Start();
  if (script)
  {
    Check("a press script's run sends nothing", s_pad[0].calls == 0);
    return s_failed != 0;
  }
  Check("starts", s_pad[0].on);
  Run(5);
  Check("goes on past 3 seconds without a gap", s_pad[0].on && SDL_GetTicks() - s_pad[0].since > 4900);
  Command(0);
  Run(0.2);
  Check("stops with the game's stop", !s_pad[0].on);

  Start();
  const Uint64 last_poll = SDL_GetTicks();
  Run(4, false);
  const Uint64 after = s_pad[0].since - last_poll;
  Check("ends by itself within 3 seconds when nothing sends it again", !s_pad[0].on && after > 1500 && after < 3300);
  Command(0);
  Run(0.2);

  Start();
  MenuRequestBack();
  Run(0.2);
  Check("stops when the menu opens", !s_pad[0].on);
  MenuRequestBack();
  Run(0.4);
  Check("comes back when the menu closes", s_pad[0].on);

  std::vector<u8> bytes;
  StateIO write(&bytes, false);
  SiDoState(write);
  StateIO read(&bytes, true);
  SiDoState(read);
  Run(0.2);
  Check("stops when a state is loaded", read.Ok() && !s_pad[0].on);

  Start();
  SDL_Event event{};
  event.type = SDL_EVENT_WILL_ENTER_BACKGROUND;
  // Android's input thread meanwhile, as a stick moves: it holds the controllers' lock and sends an event
  std::atomic<int> step{0};
  std::thread stick([&step] {
    SDL_LockJoysticks();
    step = 1;
    SDL_Delay(100);
    SDL_Event moved{};
    moved.type = SDL_EVENT_USER;
    SDL_PushEvent(&moved);
    SDL_UnlockJoysticks();
  });
  std::thread([&step] {
    SDL_Delay(10000);
    if (step != 2)
    {
      std::cout << "FAIL  the way to the background and a moving stick wait for each other for ever" << std::endl;
      std::_Exit(1);
    }
  }).detach();
  while (step == 0)
    SDL_Delay(1);
  SDL_PushEvent(&event);
  stick.join();
  step = 2;
#ifndef SKIES_RUMBLE_OLD
  StillInBackground();  // as PollEvents, before the poll that blocks
#endif
  Check("stops on the way to the background", !s_pad[0].on);
  event.type = SDL_EVENT_DID_ENTER_FOREGROUND;
  SDL_PushEvent(&event);
  Run(1.5);
  Check("comes back after it", s_pad[0].on);

  // Another controller takes port 1 during a rumble
  const SDL_JoystickID second = Attach(s_pad[1]);
  aurora::input::add_controller(second);
  SDL_SetGamepadPlayerIndex(SDL_GetGamepadFromID(first), -1);
  SDL_SetGamepadPlayerIndex(SDL_GetGamepadFromID(second), 0);
  Run(4);
  Check("the controller that lost port 1 ends by itself", !s_pad[0].on);
  Check("the new one shakes", s_pad[1].on);

  Command(1);
  Run(0.2);
  VideoShutdown();
  Check("is still before the graphics close", s_on_at_close == 0);
  std::cout << (s_failed ? "FAILED\n" : "Rumble passed\n");
  std::cout.flush();
  std::_Exit(s_failed != 0);  // the game's threads and exit handlers were never set up
}
