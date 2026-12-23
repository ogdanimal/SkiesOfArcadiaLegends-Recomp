// SPDX-License-Identifier: GPL-3.0-or-later
#include "../lib/ModernGekko/vendor/dolphin/GXRuntime/backends/aurora/aurora_backend_private.h"

#include <array>
#include <cassert>
#include <cstdlib>
#include <iostream>

// Use a real SDL queue without a playback device so no data drains between checks.
void CheckOnePushReserve()
{
  using namespace gx_aurora;
  assert(!g_audio_stream && !g_audio_playing);
  const SDL_AudioSpec spec{SDL_AUDIO_S16, 2, 32000};
  g_audio_stream = SDL_CreateAudioStream(&spec, &spec);
  assert(g_audio_stream);
  g_audio_playing = true;
  assert(setenv("DOL_AUDIO_RECOVERY", "1", 1) == 0);
  const std::array<s16, 2048> silence{};
  auto push = [&] {
    assert(SDL_ClearAudioStream(g_audio_stream));
    // 32 ms queued is above the ordinary trigger and below the return trigger.
    assert(SDL_PutAudioStreamData(g_audio_stream, silence.data(), 4096));
    aurora_backend_audio_push(silence.data(), 512);
    return SDL_GetAudioStreamQueued(g_audio_stream);
  };
  assert(push() == 6144);
  aurora_backend_audio_reserve_next_push();
  assert(push() == 7168);
  assert(push() == 6144);
  aurora_backend_audio_reserve_next_push();
  aurora_backend_audio_push(nullptr, 0);
  assert(push() == 6144);
  assert(g_audio_target_ms == 40 && g_audio_prebuffer_ms == 40);
  SDL_DestroyAudioStream(g_audio_stream);
  g_audio_stream = nullptr;
  g_audio_playing = false;
  std::cout << "One-push audio reserve and reset passed\n";
}
