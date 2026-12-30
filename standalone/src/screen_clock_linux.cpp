// Linux: a small thread that asks the kernel for the time of each refresh of the screen the window is on. The kernel
// tells it the same way under X11, Wayland and Gamescope, and the time is the refresh's own: a late wake does no harm.
// No answer (NVIDIA's own driver as it comes, no right to open the card, two screens alike): no clock, and the pictures
// go as without one. SPDX-License-Identifier: GPL-3.0-or-later
#include "screen_clock.h"

#if defined(__linux__) && !defined(__ANDROID__)
#include "host.h"

#include <drm/drm.h>
#include <drm/drm_mode.h>
#include <fcntl.h>
#include <sys/ioctl.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace
{
using Clock = std::chrono::steady_clock;

// A signal ends a call early. The wait goes on with the same request: the kernel has put the refresh it waits for into it
int Ask(int card, unsigned long request, void* data)
{
  int result;
  do
    result = ioctl(card, request, data);
  while (result < 0 && errno == EINTR);
  return result;
}

// Whoever opens a card that nobody controls gets the control, and a desktop that wants it back (after a text console)
// would stay black. So it is given back at once. Then the kernel is asked with an empty key: only who has the control may
// ask that, all others hear EACCES. A kernel that doesn't let us give it back (before 5.8): closed, no clock.
int OpenCard(int number)
{
  char path[32];
  std::snprintf(path, sizeof(path), "/dev/dri/card%d", number);
  const int card = open(path, O_RDWR | O_CLOEXEC);
  if (card < 0)
    return -1;
  ioctl(card, DRM_IOCTL_DROP_MASTER, 0);
  drm_auth nobody{};
  if (ioctl(card, DRM_IOCTL_AUTH_MAGIC, &nobody) < 0 && errno == EACCES)
    return card;
  close(card);
  return -1;
}

struct Output
{
  int card;
  unsigned pipe;  // its place in the card's list, which is what the wait goes by
  int width, height;
  double hz;
};

void OutputsOf(int card, std::vector<Output>& outputs)
{
  drm_mode_card_res sizes{};
  if (Ask(card, DRM_IOCTL_MODE_GETRESOURCES, &sizes) < 0 || sizes.count_crtcs == 0)
    return;
  std::vector<__u32> ids(sizes.count_crtcs);
  drm_mode_card_res list{};
  list.crtc_id_ptr = reinterpret_cast<std::uintptr_t>(ids.data());
  list.count_crtcs = static_cast<__u32>(ids.size());
  if (Ask(card, DRM_IOCTL_MODE_GETRESOURCES, &list) < 0)
    return;
  const size_t count = std::min<size_t>(ids.size(), list.count_crtcs);
  for (size_t i = 0; i < count; ++i)
  {
    drm_mode_crtc crtc{};
    crtc.crtc_id = ids[i];
    if (Ask(card, DRM_IOCTL_MODE_GETCRTC, &crtc) < 0 || !crtc.mode_valid || crtc.mode.htotal == 0 ||
        crtc.mode.vtotal == 0)
      continue;
    double hz = crtc.mode.clock * 1000.0 / (static_cast<double>(crtc.mode.htotal) * crtc.mode.vtotal);
    if (crtc.mode.flags & DRM_MODE_FLAG_INTERLACE)
      hz *= 2.0;
    if (crtc.mode.flags & DRM_MODE_FLAG_DBLSCAN)
      hz /= 2.0;
    if (crtc.mode.vscan > 1)
      hz /= crtc.mode.vscan;
    outputs.push_back({card, static_cast<unsigned>(i), crtc.mode.hdisplay, crtc.mode.vdisplay, hz});
  }
}

// By its size, upright or not (the Steam Deck's panel is an upright 800x1280), and its rate
bool Fits(const Output& output, const ScreenLooks& looks)
{
  const auto same = [](int a, int b) { return std::abs(a - b) <= 2; };
  return ((same(output.width, looks.width) && same(output.height, looks.height)) ||
          (same(output.width, looks.height) && same(output.height, looks.width))) &&
         std::abs(output.hz - looks.hz) < 1.0;
}

// The card's file, or -1 and why. With one screen on, that is the one, whatever SDL calls it: under Gamescope and
// Xwayland the size and the rate are made up (the Deck's reads 59.81 Hz). With more, exactly one may fit.
int FindOutput(const ScreenLooks& looks, unsigned* pipe, std::string* said)
{
  std::vector<int> cards;
  std::vector<Output> outputs;
  for (int number = 0; number < 16; ++number)
  {
    const int card = OpenCard(number);
    if (card < 0)
      continue;
    cards.push_back(card);
    OutputsOf(card, outputs);
  }
  char text[160];
  const Output* found = nullptr;
  if (cards.empty())
  {
    std::snprintf(text, sizeof(text), "no graphics card may be asked");
  }
  else if (outputs.size() != static_cast<size_t>(looks.screens))
  {
    // Another card's screens can't be seen, or two show the same: the window may be on one we don't know
    std::snprintf(text, sizeof(text), "the system has %d screens on, the cards %zu", looks.screens, outputs.size());
  }
  else if (outputs.size() == 1)
  {
    found = &outputs.front();
  }
  else
  {
    size_t fits = 0;
    for (const Output& output : outputs)
      if (Fits(output, looks))
      {
        found = &output;
        ++fits;
      }
    if (fits != 1)
      found = nullptr;
    std::snprintf(text, sizeof(text), "%zu of %zu screens look like the window's", fits, outputs.size());
  }
  int chosen = -1;
  if (found && found->hz > 130.0)
  {
    std::snprintf(text, sizeof(text), "%.0f Hz, one refresh more or less can't be seen", found->hz);
  }
  else if (found)
  {
    chosen = found->card;
    *pipe = found->pipe;
    std::snprintf(text, sizeof(text), "%dx%d, by its mode %.3f Hz", found->width, found->height, found->hz);
  }
  for (const int card : cards)
    if (card != chosen)
      close(card);
  *said = text;
  return chosen;
}

// Never freed: the thread may still wait for a screen while the program ends
struct Shared
{
  std::mutex mutex;
  std::condition_variable changed;
  ScreenLooks looks{};  // no screens: sleep
  unsigned asked = 0;
};

void Loop(Shared& shared)
{
  constexpr int TRIES = 3;
  ScreenLooks looks{};
  unsigned asked = 0;
  int card = -1;
  unsigned pipe = 0;
  bool answered = false;  // this screen has given its time once: worth waiting for when it sleeps
  int tries = 0;          // in vain, before it has
  int errors = 0, again = 0;
  std::int64_t last = 0;
  std::string logged;
  const auto say = [&](const char* what, const std::string& why) {
    const std::string line = std::string(what) + why;
    if (line != logged)
      host::Log("[video] %s\n", line.c_str());
    logged = line;
  };
  const auto stop = [&] {
    if (card >= 0)
      close(card);
    card = -1;
    last = 0;
    errors = again = 0;
    g_screen_grid.Lost();
  };
  for (;;)
  {
    {
      std::unique_lock lock(shared.mutex);
      const auto work = [&] { return shared.looks.screens > 0 && (tries < TRIES || asked != shared.asked); };
      if (!work())
      {
        stop();
        shared.changed.wait(lock, work);
      }
      if (asked != shared.asked)
      {
        stop();
        asked = shared.asked;
        looks = shared.looks;
        answered = false;
        tries = 0;
      }
    }
    if (card < 0)
    {
      std::string said;
      card = FindOutput(looks, &pipe, &said);
      if (card < 0)
      {
        if (!answered)
          ++tries;
        say("no clock from the screen: ", said);
        std::this_thread::sleep_for(std::chrono::seconds(answered ? 5 : 2));
        continue;
      }
      say("the screen's clock: ", said);
    }
    drm_wait_vblank refresh{};
    refresh.request.type = static_cast<drm_vblank_seq_type>(
        _DRM_VBLANK_RELATIVE | ((pipe << _DRM_VBLANK_HIGH_CRTC_SHIFT) & _DRM_VBLANK_HIGH_CRTC_MASK));
    refresh.request.sequence = 1;
    if (Ask(card, DRM_IOCTL_WAIT_VBLANK, &refresh) < 0)
    {
      const int error = errno;
      g_screen_grid.Lost();
      last = 0;
      if (!answered)
      {
        stop();
        ++tries;
        say("no clock from the screen: ", std::strerror(error));
        std::this_thread::sleep_for(std::chrono::seconds(2));
        continue;
      }
      // The screen sleeps (the kernel gives up after 3 seconds, or at once), or the picture goes another way out now
      if (++errors >= 10)
        stop();
      std::this_thread::sleep_for(std::chrono::seconds(1));
      continue;
    }
    errors = 0;
    const std::int64_t time = std::int64_t{refresh.reply.tval_sec} * 1'000'000'000 +
                              std::int64_t{refresh.reply.tval_usec} * 1'000;
    const std::int64_t now =
        std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now().time_since_epoch()).count();
    // The wait ends at once when the screen is switched off meanwhile; and only a time on our own clock is of use
    if (time == last || time > now + 1'000'000'000 || time < now - 1'000'000'000)
    {
      if (++again >= 4)
      {
        g_screen_grid.Lost();
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
      }
      continue;
    }
    again = 0;
    last = time;
    answered = true;
    g_screen_grid.Seen(time);
  }
}
}  // namespace

void ScreenClockFollowLinux(const ScreenLooks& looks)
{
  static Shared* s_shared = nullptr;
  if (!s_shared)
  {
    if (looks.screens <= 0)
      return;
    s_shared = new Shared;
    std::thread([] { Loop(*s_shared); }).detach();
  }
  {
    std::lock_guard lock(s_shared->mutex);
    const ScreenLooks& had = s_shared->looks;
    if (had.screens == looks.screens && had.width == looks.width && had.height == looks.height && had.hz == looks.hz)
      return;
    s_shared->looks = looks;
    ++s_shared->asked;
  }
  s_shared->changed.notify_one();
}
#endif
