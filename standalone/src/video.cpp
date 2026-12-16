extern "C" int restore_disposable(const void*, unsigned, void*, unsigned);
// Output through GXRuntime's Aurora backend: the GX command stream, presentation at the game's
// display copy, controllers and sound. Headless builds and --headless runs keep the same entry
// points with no window.
// SPDX-License-Identifier: GPL-3.0-or-later
#include "byte_stream.h"
#include "dc_blocker.h"
#if defined(__linux__)
#include <time.h>
#endif
#include "dolphin_state.h"
#include "host.h"
#include "refresh_grid.h"
#include "screen_clock.h"
#include "state.h"
#include "tuning_disc.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <bit>
#include <cctype>
#include <cmath>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <filesystem>
#include <memory>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#ifdef SKIES_STANDALONE_AURORA
#include "stereo_packet.h"
#include "gxruntime/aurora_backend.h"
#include "gxruntime/platform.h"

#include <SDL3/SDL_gamepad.h>
#include <SDL3/SDL_hints.h>
#include <SDL3/SDL_init.h>
#include <SDL3/SDL_keyboard.h>
#include <SDL3/SDL_thread.h>
#include <SDL3/SDL_touch.h>
#include <SDL3/SDL_video.h>
#include <aurora/aurora.h>
#include <aurora/gfx.h>
#include <aurora/texture.hpp>
#include <dolphin/gx.h>
#include <dolphin/pad.h>
#include <dolphin/vi.h>

#if defined(__ANDROID__)
#include <SDL3/SDL_system.h>
#include <android/choreographer.h>
#include <android/looper.h>
#include <android/native_window.h>
#include <dlfcn.h>
#include <jni.h>
#endif

extern bool aurora_debug_draw_log;  // GXRuntime: Aurora's per-draw log (AURORA_DRAW_LOG)

extern "C" {
void aurora_backend_present(void);
bool aurora_backend_should_quit(void);
void aurora_backend_write_raw(const void* data, u32 size);
bool aurora_backend_drain_if_over(u32 bytes);
int aurora_backend_fifo_over(u32 bytes);
void aurora_backend_set_guest_address_resolver(DolPlatformGuestAddressResolverFn resolve, void* user);
int aurora_backend_surface_size(unsigned* width, unsigned* height);
void aurora_backend_set_present_rect(int left, int top, int width, int height);
void aurora_backend_set_present_time(long long steady_ns);
void aurora_backend_set_present_may_wait(int may_wait);
void aurora_backend_ask_scene_ready(int ask);
unsigned aurora_backend_scenes_unready(void);
void aurora_backend_set_present_callback(void (*callback)(void));
void aurora_backend_set_frame_buffer_aspect_fit(int fit);
void aurora_backend_set_frame_buffer_cover_auto(int cover);
void aurora_backend_present_kept(int slot);
void aurora_backend_synchronize(void);
void aurora_backend_set_event_poller(void (*poller)(void));
void aurora_backend_poll_events(void);
}
#endif

namespace host
{
namespace
{
bool s_active = false;
u64 s_frames = 0;
std::string s_dump_dir;
u64 s_dump_every = 0;
u64 s_dump_from = 0;  // SKIES_DUMP_FROM: first frame dumped
std::vector<u64> s_dump_frames;  // SKIES_DUMP_FRAMES=N,N,...: just these
std::vector<s16> s_audio;
#ifdef SKIES_STANDALONE_AURORA
StereoPacket s_packet;
#endif
double s_drain_ms = 0;  // SKIES_PRESENT_PACING: time this frame in aurora_backend_drain_if_over

// ---- the video thread ----------------------------------------------------------------------------
// The game (the CPU, the hardware models, the throttle) runs on a thread of its own (VideoRun); this
// one, the main thread, owns the window and every Aurora call, as Dolphin's dual core has its GPU
// thread: Aurora parses the GX stream here, the frame ends replay the 60 fps blend (interp60.cpp)
// and the presents wait here, beside the game instead of in its time. The game's thread hands over
// the stream in order with the host work that belongs between its commands (VideoPost: the frame
// ends, the retrace presents, the menu's overlay and settings), staged and passed on in chunks.
//
// It waits where the game would wait for the GPU: at a token or a draw done, until the video thread
// has parsed every command before it that reads guest RAM (VideoFence). Skies sets two tokens at the
// start of each frame and rebuilds its display lists once they are passed; without the wait Aurora
// read a display list the game had already rebuilt. Host work queued in between (presents) isn't
// waited for, and work that may run behind the game (the 60 fps replay) is held back until the game
// has moved on by a chunk of commands (VideoPostDeferred): the frame's four tokens come in a row, and
// a replay posted at the first would be waited for at the next three. It also waits for what needs
// Aurora caught up (VideoSync: save states), and to stay at most a frame ahead.
//
// The guest sees none of it: its GPU interrupts happen at the same guest time as before (hw_gpu.cpp),
// so runs stay the same. SKIES_VIDEO_THREAD=0: everything on the game's thread at once, in the same
// order (frame-exact comparisons: the pictures match either way).
bool s_threaded = false;
struct VideoItem
{
  ByteStream bytes;            // GX commands
  std::function<void()> work;  // or host work
  bool stop = false;           // or the end: the game's thread is done
};
std::mutex s_queue_mutex;
std::condition_variable s_queue_items;  // the video thread waits for items
std::condition_variable s_queue_done;   // the game's thread waits for them done
std::deque<VideoItem> s_queue;
u64 s_posted = 0;                  // items posted (the game's thread)
u64 s_done = 0;                    // items done (the video thread; under the mutex)
size_t s_queued_bytes = 0;         // command bytes waiting
std::vector<ByteStream> s_spare_buffers;  // command buffers to use again
ByteStream s_stage;                // the game's thread: commands not yet posted
// Include referenced display-list bytes in the work estimate. They are absent
// from the staging buffer, which holds only the nine-byte call.
u64 s_stage_list_bytes = 0;
bool s_stage_reads_ram = false;    // some of them read guest RAM
u64 s_reads_ram_item = 0;          // the last item posted with such commands
std::vector<std::function<void()>> s_deferred;  // the game's thread: work for after the next wait
bool s_release_deferred = false;  // a wait passed: the deferred work goes after STAGE_BYTES more
size_t s_since_fence = 0;         // command bytes since
std::vector<u32> s_noted_arrays;  // read by strips whose commands come with the next VideoCommands
// For each 128 bytes of RAM the last item with a strip whose array begins there
constexpr u32 ARRAY_SHIFT = 7;
std::array<u64, (0x2000000 >> ARRAY_SHIFT)> s_array_items{};
u32 s_array_fences = 0, s_array_waits = 0;  // for SKIES_VIDEO_STATS
u64 s_previous_frame_end = 0;      // the item of the previous frame end
constexpr size_t STAGE_BYTES = 16 * 1024;
constexpr size_t MAX_QUEUED_BYTES = 8u << 20;  // a long load without frame ends
std::atomic<s64> s_busy_ns{0};  // the video thread's work so far (VideoBusy)
std::atomic<bool> s_quit{false};             // the window asked to close (from the video thread)
std::atomic<u32> s_surface_width{0}, s_surface_height{0};
std::recursive_mutex s_input_mutex;
// Held while anybody asks SDL for a controller. SDL looks for controllers under its own lock whenever one comes or goes
// (at once, and 0.3 and 2 s later), and on Windows that takes 100 to 200 ms where another device has to wake up first.
// The pad thread below holds this one meanwhile, so that the game and the pictures can leave the controllers alone
// (PadsUnlessBusy). After s_input_mutex where both are taken
std::recursive_timed_mutex s_pad_mutex;

// s_pad_mutex, or nothing (owns_lock() is false) while SDL looks for controllers. An ordinary update takes less than a
// millisecond, so the first try waits for it, the next ones don't
std::unique_lock<std::recursive_timed_mutex> PadsUnlessBusy()
{
  thread_local bool busy = false;
  std::unique_lock lock(s_pad_mutex, std::defer_lock);
  busy = busy ? !lock.try_lock() : !lock.try_lock_for(std::chrono::milliseconds(4));
  return lock;
}

// Phones clock a cluster by its cores' load, and the video thread alone, busy a quarter of the time, left
// the Pocket 5's gold cores at 1.3 of 2.4 GHz: it parsed at half the game thread's speed and the game
// waited ~2 ms a frame for it at the tokens (uncapped save point 1.64x; 1.77x with its cores at full
// clock). So while the game has no time to spare (its throttle slept under 15% of the last 30 frames,
// or it runs uncapped), the video thread polls for work instead of sleeping, which keeps its cores'
// clock up; with time to spare it sleeps (the power the full-speed game is played at).
// SKIES_VIDEO_SPIN=auto (Android's default) | 1 | 0 (the desktop's: its cores clock up on their own).
std::atomic<bool> s_spin_now{false};
std::atomic<u64> s_posted_count{0};  // s_posted, for the video thread's polling
u64 s_taken = 0;                     // the video thread: items taken

bool VideoStats();

void UpdateSpin()
{
  static const int mode = [] {
    const char* v = std::getenv("SKIES_VIDEO_SPIN");
    const std::string m = v ? v : "";
#if defined(__ANDROID__)
    const int platform = -1;
#else
    const int platform = 0;
#endif
    return m == "auto" ? -1 : m.empty() ? platform : std::atoi(m.c_str()) != 0 ? 1 : 0;
  }();
  if (mode >= 0)
  {
    s_spin_now.store(mode == 1, std::memory_order_relaxed);
    return;
  }
  static u32 frames = 0;
  static std::chrono::steady_clock::time_point since = std::chrono::steady_clock::now();
  static std::chrono::steady_clock::duration idle_since = ThrottleIdle();
  if (++frames < 30)
    return;
  const auto now = std::chrono::steady_clock::now();
  const double wall = std::chrono::duration<double>(now - since).count();
  const double idle = std::chrono::duration<double>(ThrottleIdle() - idle_since).count();
  frames = 0;
  since = now;
  idle_since = ThrottleIdle();
  const bool busy = !Throttled() || (wall > 0 && idle < 0.15 * wall);
  if (busy != s_spin_now.load(std::memory_order_relaxed))
  {
    s_spin_now.store(busy, std::memory_order_relaxed);
    if (VideoStats())
      Log("[video] video thread %s (the game slept %.0f%% of the last 30 frames)\n",
          busy ? "polls" : "sleeps", wall > 0 ? 100.0 * idle / wall : 0.0);
  }
}

u64 Push(VideoItem&& item)
{
  std::lock_guard lock(s_queue_mutex);
  s_queued_bytes += item.bytes.size();
  s_queue.push_back(std::move(item));
  s_queue_items.notify_one();
  s_posted_count.store(s_posted + 1, std::memory_order_release);
  return ++s_posted;
}

// SKIES_VIDEO_STATS=1: every 600 frames, the game's thread's waits and the video thread's work (read
// at first use: Android sets the environment in main, after static initialisation)
bool VideoStats()
{
  static const bool on = std::getenv("SKIES_VIDEO_STATS") != nullptr;
  return on;
}
std::chrono::steady_clock::duration s_waited[3]{};  // fences, frame ends, full queue (the game's thread)

// (a present that began before the wait counts whole)
void NoteVideoWait(std::chrono::steady_clock::duration took, std::chrono::steady_clock::duration presents, const char* what)
{
  WaitNote(took, "the graphics thread, %s (%.0f ms of it showing pictures)", what,
           std::chrono::duration<double, std::milli>(VideoPresentTime() - presents).count());
}

bool WaitDone(u64 item, int why)
{
  std::unique_lock lock(s_queue_mutex);
  if (s_done >= item)
    return false;
  const auto start = std::chrono::steady_clock::now();
  const auto presents = VideoPresentTime();
  s_queue_done.wait(lock, [item] { return s_done >= item; });
  const auto took = std::chrono::steady_clock::now() - start;
  s_waited[why] += took;
  lock.unlock();
  NoteVideoWait(took, presents, why == 0 ? "memory it still reads" : "the last picture");
  return true;
}

// The staged commands to the video thread
void FlushStage()
{
  if (s_stage.empty())
    return;
  VideoItem item;
  item.bytes.swap(s_stage);
  s_stage_list_bytes = 0;
  const u64 posted = Push(std::move(item));
  if (s_stage_reads_ram)
    s_reads_ram_item = posted;
  s_stage_reads_ram = false;
  std::unique_lock lock(s_queue_mutex);
  if (!s_spare_buffers.empty())
  {
    s_stage.swap(s_spare_buffers.back());
    s_spare_buffers.pop_back();
  }
  if (s_queued_bytes > MAX_QUEUED_BYTES)
  {
    const auto start = std::chrono::steady_clock::now();
    const auto presents = VideoPresentTime();
    s_queue_done.wait(lock, [] { return s_queued_bytes <= MAX_QUEUED_BYTES; });
    const auto took = std::chrono::steady_clock::now() - start;
    s_waited[2] += took;
    lock.unlock();
    NoteVideoWait(took, presents, "its queue is full");
  }
}

#ifdef SKIES_STANDALONE_AURORA
void UpdateSurfaceSize()
{
  unsigned w = 0, h = 0;
  if (!aurora_backend_surface_size(&w, &h))
    w = h = 0;
  s_surface_width.store(w, std::memory_order_relaxed);
  s_surface_height.store(h, std::memory_order_relaxed);
}

#if defined(_WIN32)
bool s_messages_due = false;  // the window's messages, read by VideoLoop (this thread only)
#endif
// The window's events, polled by the present where it would (fork 0046), under the input lock. Not waited for:
// the game's thread can hold it while it waits for room in this thread's queue (VideoFrameEnd's menu), so a busy
// lock skips this poll and the next present's takes them. The same while SDL looks for controllers: a new one is
// opened here, which would wait for it
void PollEvents()
{
#if defined(_WIN32)
  s_messages_due = true;
#endif
  std::unique_lock lock(s_input_mutex, std::try_to_lock);
  if (!lock.owns_lock())
    return;
  const auto pads = PadsUnlessBusy();
  if (!pads.owns_lock())
    return;
  aurora_backend_poll_events();
  s_quit.store(aurora_backend_should_quit(), std::memory_order_relaxed);
}

// SDL's controllers on a thread of their own, in place of SDL_PollEvent: their search then holds up neither the game nor
// the pictures. Only on Windows, where it takes long (Linux 9 ms on a Steam Deck, macOS 2 ms, Android a list in memory; and
// macOS tells only the thread that set SDL up). Not in a press script's run, which stays the same from run to run.
// SKIES_PAD_THREAD=0: as before, 1: on Linux and with a press script too (tests)
std::atomic<bool> s_pad_thread_stop{false};
std::thread* s_pad_thread = nullptr;  // (a pointer: an exit without VideoShutdown leaves it running)

void PadThread()
{
  while (!s_pad_thread_stop.load(std::memory_order_acquire))
  {
    {
      std::lock_guard lock(s_pad_mutex);
      const auto start = std::chrono::steady_clock::now();
      SDL_UpdateGamepads();
      const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
      if (ms >= 20.0)
        Log("[input] SDL looked for controllers for %.0f ms (the game goes on)\n", ms);
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(4));
  }
}

void StartPadThread()
{
#if defined(__APPLE__) || defined(__ANDROID__)
  constexpr bool possible = false;
#else
  constexpr bool possible = true;
#endif
#if defined(_WIN32)
  constexpr bool usual = true;
#else
  constexpr bool usual = false;
#endif
  const char* const option = std::getenv("SKIES_PAD_THREAD");
  const bool scripted = std::getenv("SKIES_PRESS") || std::getenv("SKIES_PRESS_FILE");
  const bool wanted = option && *option ? option[0] != '0' : usual && !scripted;
  if (!possible || !wanted || s_pad_thread || !s_threaded)
    return;
  SDL_SetHint(SDL_HINT_AUTO_UPDATE_JOYSTICKS, "0");
  s_pad_thread_stop.store(false, std::memory_order_release);
  s_pad_thread = new std::thread(PadThread);
  Log("[input] controllers on a thread of their own\n");
}

void StopPadThread()
{
  if (!s_pad_thread)
    return;
  s_pad_thread_stop.store(true, std::memory_order_release);
  s_pad_thread->join();
  delete s_pad_thread;
  s_pad_thread = nullptr;
  SDL_SetHint(SDL_HINT_AUTO_UPDATE_JOYSTICKS, "1");
}
#endif

// SKIES_DRAIN=N: let Aurora's parsing fall at most N bytes behind (debug). The game's thread lets it
// gather 64 KB at a time; the video thread parses each chunk as it comes, so the waits at the tokens
// find little left to parse.
u32 DrainBytes()
{
  static const u32 drain = [] {
    const char* v = std::getenv("SKIES_DRAIN");
    return v ? static_cast<u32>(std::strtoul(v, nullptr, 0)) : s_threaded ? 0u : 64u * 1024;
  }();
  return drain;
}

// The deferred work to the queue (or done, without a video thread)
void PostDeferred()
{
  s_release_deferred = false;
  std::vector<std::function<void()>> work;
  work.swap(s_deferred);
  for (auto& w : work)
    VideoPost(std::move(w));
}

void ParseCommands(const u8* data, u32 size);
// FrameMode 2 (the display's refresh rate): when the timeline's next picture is to be made (max: none
// waiting), and making it (below, after the frame ends)
std::chrono::steady_clock::time_point DisplayDue();
void DisplayTick();
#ifdef SKIES_STANDALONE_AURORA
SDL_Window* MainWindow();
#endif

// One turn of the video thread: the picture that is due, then the next item, waited for until UNTIL at most (max: as
// long as it takes). False: the game's thread is done
bool VideoStep(std::chrono::steady_clock::time_point until)
{
  VideoItem item;
  DisplayTick();
  if (s_spin_now.load(std::memory_order_relaxed))
  {
    // Polling for the next item, at most a while (the game may be loading or quitting)
    const auto spin = std::min({std::chrono::steady_clock::now() + std::chrono::milliseconds(50), DisplayDue(), until});
    while (s_posted_count.load(std::memory_order_acquire) == s_taken &&
           std::chrono::steady_clock::now() < spin)
      std::this_thread::yield();
  }
  {
    std::unique_lock lock(s_queue_mutex);
    const auto due = std::min(DisplayDue(), until);
    if (due == std::chrono::steady_clock::time_point::max())
    {
      s_queue_items.wait(lock, [] { return !s_queue.empty(); });
    }
    else if (!s_queue_items.wait_until(lock, due, [] { return !s_queue.empty(); }))
    {
      return true;  // the next picture is due: made at the top
    }
    item = std::move(s_queue.front());
    s_queue.pop_front();
    s_queued_bytes -= item.bytes.size();
    ++s_taken;
  }
  if (!item.stop)
  {
    const auto start = std::chrono::steady_clock::now();
    const auto presenting = VideoPresentTime();
    if (!item.bytes.empty())
      ParseCommands(item.bytes.data(), static_cast<u32>(item.bytes.size()));
    else if (item.work)
      item.work();
    s_busy_ns.fetch_add(std::chrono::duration_cast<std::chrono::nanoseconds>(
                            std::chrono::steady_clock::now() - start - (VideoPresentTime() - presenting))
                            .count(),
                        std::memory_order_relaxed);
  }
  {
    std::lock_guard lock(s_queue_mutex);
    if (item.bytes.capacity() != 0)
    {
      item.bytes.clear();
      s_spare_buffers.push_back(std::move(item.bytes));
    }
    ++s_done;
  }
  s_queue_done.notify_all();
  return !item.stop;
}

#if defined(_WIN32) && defined(SKIES_STANDALONE_AURORA)
// While the player holds the title bar or an edge of the window, or has its menu open, Windows reads the window's
// messages in a loop of its own, and SDL's call returns only when they let go. In the present, as elsewhere, that held
// the pictures and, over the input lock and the wait for the last picture, the game and its sound too. So on Windows the
// messages are read here, between two items, where nothing is half done, and a timer (window_timer_win.cpp), which
// Windows runs in that loop too, does the video thread's work meanwhile. SKIES_WINDOW_HOLD=0: as before
bool s_reading = false;     // inside SDL_PumpEvents below, and not in a step of the timer's
bool s_loop_ended = false;  // the game's thread ended in such a step
std::chrono::steady_clock::time_point s_reading_since{};
std::unique_lock<std::recursive_mutex> s_reading_lock;

// The timer's, on this thread
void StepsWhileHeld()
{
  using namespace std::chrono;
  const auto now = steady_clock::now();
  // (it also comes among ordinary messages, which take microseconds)
  if (!s_reading || s_loop_ended || now - s_reading_since < milliseconds(5))
    return;
  s_reading = false;
  // The presents in these steps handle SDL's events, but must not take the messages Windows' loop waits for
  SDL_SetHint(SDL_HINT_WINDOWS_ENABLE_MESSAGELOOP, "0");
  if (s_reading_lock.owns_lock())
    s_reading_lock.unlock();
  const auto until = now + milliseconds(10);
  while (!s_loop_ended && steady_clock::now() < until)
    s_loop_ended = !VideoStep(until);
  s_reading = true;
}

void ReadWindowMessages()
{
  // (a busy lock: the next item's turn. Not waited for, as in PollEvents)
  s_reading_lock = std::unique_lock(s_input_mutex, std::try_to_lock);
  if (!s_reading_lock.owns_lock())
    return;
  s_messages_due = false;
  SDL_SetHint(SDL_HINT_WINDOWS_ENABLE_MESSAGELOOP, "1");
  s_reading_since = std::chrono::steady_clock::now();
  s_reading = true;
  SDL_PumpEvents();
  s_reading = false;
  SDL_SetHint(SDL_HINT_WINDOWS_ENABLE_MESSAGELOOP, "0");
  if (s_reading_lock.owns_lock())
    s_reading_lock.unlock();
  const auto took = std::chrono::steady_clock::now() - s_reading_since;
  if (took > std::chrono::milliseconds(100))
    Log("[video] Windows held the window's messages for %.1f s\n", std::chrono::duration<double>(took).count());
}
#endif

// The video thread until the game's thread is done
void VideoLoop()
{
  constexpr auto forever = std::chrono::steady_clock::time_point::max();
#if defined(_WIN32) && defined(SKIES_STANDALONE_AURORA)
  const char* const hold = std::getenv("SKIES_WINDOW_HOLD");
  SDL_Window* const window = MainWindow();
  void* const handle =
      window ? SDL_GetPointerProperty(SDL_GetWindowProperties(window), SDL_PROP_WINDOW_WIN32_HWND_POINTER, nullptr) : nullptr;
  if ((!hold || hold[0] != '0') && handle && WindowTimerStart(handle, StepsWhileHeld))
  {
    SDL_SetHint(SDL_HINT_WINDOWS_ENABLE_MESSAGELOOP, "0");
    while (!s_loop_ended && VideoStep(forever))
    {
      if (s_messages_due)
        ReadWindowMessages();
    }
    WindowTimerStop(handle);
    SDL_SetHint(SDL_HINT_WINDOWS_ENABLE_MESSAGELOOP, "1");
    return;
  }
#endif
  while (VideoStep(forever))
  {
  }
}

#ifdef SKIES_STANDALONE_AURORA
// The picture's aspect: the widescreen game patch keeps its target in ws_config at the start of its
// data section (patches/game/cave.ld, widescreen.c: magic 'WSCF', then display_aspect; 0 = 4:3).
// It defaults to 16:9 and nothing here writes it, so a ws DOL shows 16:9 and the plain DOL 4:3.
constexpr u32 WS_CONFIG = 0x80002A00;
double PictureAspect()
{
  if (Read32(WS_CONFIG) != 0x57534346)
    return 4.0 / 3.0;
  const u32 bits = Read32(WS_CONFIG + 8);
  float aspect;
  std::memcpy(&aspect, &bits, sizeof(aspect));
  return aspect > 0.5f && aspect < 8.0f ? aspect : 4.0 / 3.0;
}

bool ResolveGuestAddress(void*, u32 address, u32, DolGuestAddressSpace, DolGuestResourceKind,
                         const void** data, u32* available)
{
  const u32 physical = address & 0x1FFFFFFFu;
  if (physical >= RAM_SIZE)
  {
    static int s_logged = 0;
    if (s_logged < 8)
    {
      ++s_logged;
      Log("[video] unresolved guest address %08x\n", address);
    }
    return false;
  }
  *data = g_ram + physical;
  *available = RAM_SIZE - physical;
  return true;
}

// 60 fps (interp60.cpp): Aurora keeps each frame's real picture in slot frame % 4 * 2 and the
// in-between one leading up to it in the slot after; the retraces present them (s_retrace_presents):
// the first retrace after the frame's XFB copy the in-between picture (the real one when there is
// none), the next the real one, as the Dolphin build's single-core order. Counted from the copy, as
// the 30 fps presents are, not from the VI's flip to the frame's XFB: the game flips a field late
// now and then, and a field then went without a picture (about 15 intervals of 33 ms in 20 s on
// Windows where the game itself takes a third field 2-3 times).
struct Shown
{
  u32 address;  // the frame's XFB, physical
  u64 frame;
  bool interp;
  u32 retraces = 0;
  std::chrono::steady_clock::time_point copy{}, third{};
  double delay = -1.0;
  bool recovered = false;
};
std::deque<Shown> s_shown;
std::atomic<bool> s_retrace_presents{false};  // the video thread's (and the render worker's)
bool s_retrace_presents_wanted = false;  // the game's thread: 60 fps on at the last frame end
// The game's pictures presented, real and in-between, for the FPS counter (menu.cpp): counted where each is
// presented, since at the display's rate (FrameMode 2) most frames' real pictures never show (the pictures
// fall between frames), and counting a frame plus its in-betweens read over the display's rate (issue #24)
std::atomic<u32> s_pictures_shown{0};
std::atomic<u32> s_pictures_out{0};  // the same, since the start
void CountPicture()
{
  s_pictures_shown.fetch_add(1, std::memory_order_relaxed);
  if (s_pictures_out.fetch_add(1, std::memory_order_relaxed) == 0)
    CrashTestAt("picture");
}
// So many pictures handed over, and the renderer has started (main.cpp's safeguard). More than can wait in line: a
// driver that hangs still takes the first two or three
constexpr u32 PICTURES_PROVE = 10;
// SKIES_INTERP_TRACE=1: each frame end and retrace present in the log (read at first use, as above)
bool InterpTrace()
{
  static const bool on = std::getenv("SKIES_INTERP_TRACE") != nullptr;
  return on;
}

int RealSlot(u64 frame)
{
  return static_cast<int>(frame % 4) * 2;
}

// The time the video thread spent in Aurora's present calls, which wait for the render worker
// when it holds the previous picture until its scheduled time: not work (interp60.cpp's budget)
std::atomic<s64> s_present_ns{0};

void Present(int slot)
{
  const auto start = std::chrono::steady_clock::now();
  if (slot < 0)
    aurora_backend_present();
  else
    aurora_backend_present_kept(slot);
  s_present_ns.fetch_add(
      std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - start).count(),
      std::memory_order_relaxed);
  UpdateSurfaceSize();
}

// SKIES_PICTURE_LOG=1, measuring only: who was late with which picture. Kept in memory (6 minutes at 60 fps) and written
// at the end, so the writing disturbs nothing; read it with docs' pics.py. Times are steady_clock, in us.
//   C / T / R  a frame's copy, a retrace, the 60 fps replay: its guest time on the clock, posted, begun, done
//              C: game frame, the game's time (ms), its waits for pictures so far (us), pipelines made / asked for,
//                 the pack's textures and their uploads so far (us)
//              R: 1 = an in-between was made
//   S          a picture went to the screen
//   D          a disc read on the game's thread: begun, done, bytes
struct PictureEvent
{
  char what;
  s64 t[4];
  u64 n[6];
};
constexpr u32 PICTURE_EVENTS = 1 << 17;
std::unique_ptr<PictureEvent[]> s_picture_events;
std::atomic<u32> s_picture_count{0};

s64 Micros(std::chrono::steady_clock::time_point t)
{
  return std::chrono::duration_cast<std::chrono::microseconds>(t.time_since_epoch()).count();
}

void PictureAdd(const PictureEvent& e)
{
  const u32 i = s_picture_count.fetch_add(1, std::memory_order_relaxed);
  if (i < PICTURE_EVENTS)
    s_picture_events[i] = e;
}

void PictureLogWrite()
{
  if (!s_picture_events)
    return;
  const u32 n = std::min(s_picture_count.load(), PICTURE_EVENTS);
  for (u32 i = 0; i < n; ++i)
  {
    const PictureEvent& e = s_picture_events[i];
    Log("[pic] %c %lld %lld %lld %lld %llu %llu %llu %llu %llu %llu\n", e.what, static_cast<long long>(e.t[0]),
        static_cast<long long>(e.t[1]), static_cast<long long>(e.t[2]), static_cast<long long>(e.t[3]),
        static_cast<unsigned long long>(e.n[0]), static_cast<unsigned long long>(e.n[1]),
        static_cast<unsigned long long>(e.n[2]), static_cast<unsigned long long>(e.n[3]),
        static_cast<unsigned long long>(e.n[4]), static_cast<unsigned long long>(e.n[5]));
  }
  Log("[pic] end: %u events, %u kept\n", s_picture_count.load(), n);
}

#if defined(__linux__) && !defined(__ANDROID__)
// Linux has no tool that counts how long a picture stays, but the screen's clock knows each refresh (screen_clock_linux.cpp;
// with SKIES_PRESENT_PACING=1 it runs only for this, too): how many lie between two hand-overs, and how far after a refresh
// a picture is handed over. The hand-over is the present call's end, not the screen's word.
void CountRefreshes(s64 now)
{
  constexpr unsigned PICTURES = 600;
  static s64 s_refresh = 0;  // the last one before the last hand-over
  static unsigned s_between[5]{}, s_count = 0;
  static std::array<double, PICTURES> s_after{};
  const s64 period = g_screen_grid.Period(), seen = g_screen_grid.Last();
  if (period <= 0)
  {
    s_refresh = 0;
    return;
  }
  const s64 refresh = seen + static_cast<s64>(std::floor(static_cast<double>(now - seen) / static_cast<double>(period))) * period;
  const s64 before = s_refresh;
  s_refresh = refresh;
  if (before == 0)
    return;
  const s64 between = std::llround(static_cast<double>(refresh - before) / static_cast<double>(period));
  ++s_between[std::clamp<s64>(between, 0, 4)];
  s_after[s_count] = static_cast<double>(now - refresh) / 1e6;
  if (++s_count < PICTURES)
    return;
  std::sort(s_after.begin(), s_after.end());
  Log("[present-pacing] refreshes between two hand-overs over %u: none %u, 1 %u, 2 %u, 3 %u, more %u; handed over %.1f ms "
      "after a refresh (p1 %.1f, p99 %.1f); the screen %.3f Hz\n",
      PICTURES, s_between[0], s_between[1], s_between[2], s_between[3], s_between[4], s_after[PICTURES / 2],
      s_after[PICTURES / 100], s_after[PICTURES * 99 / 100], 1e9 / static_cast<double>(period));
  std::fill(std::begin(s_between), std::end(s_between), 0u);
  s_count = 0;
}
#endif

// On the render worker after each present: the interval between presents, as the Dolphin build's
// [present-pacing] (>20 / >25 ms counts with 60 fps; Skies presents 30 frames a second otherwise, so
// then >40 / >50 ms)
void PresentDone()
{
  static std::chrono::steady_clock::time_point last{};
  static PacingWindow window;
  const auto now = std::chrono::steady_clock::now();
  const bool sixty = s_retrace_presents.load(std::memory_order_relaxed);
  if (PictureLogOn())
    PictureAdd({'S', {Micros(now), 0, 0, 0}, {sixty, 0, 0, 0, 0, 0}});
  if (last.time_since_epoch().count() != 0)
    PacingAdd(window, std::chrono::duration<double, std::milli>(now - last).count(), "present-pacing", "interval",
              sixty ? 20.0 : 40.0, sixty ? 25.0 : 50.0);
  last = now;
#if defined(__linux__) && !defined(__ANDROID__)
  CountRefreshes(std::chrono::duration_cast<std::chrono::nanoseconds>(now.time_since_epoch()).count());
#endif
}

#if defined(__ANDROID__)
// The display's refresh grid, from Choreographer's frame callbacks on a thread of their own (their
// timestamps are the app's vsync on CLOCK_MONOTONIC, steady_clock here)
RefreshGrid& s_grid = g_screen_grid;

void VsyncFrame(long frame_ns, void*);

void VsyncPost()
{
  AChoreographer_postFrameCallback(AChoreographer_getInstance(), VsyncFrame, nullptr);
}

void VsyncFrame(long frame_ns, void*)
{
  s_grid.Seen(frame_ns);
  VsyncPost();
}

void VsyncGridStart()
{
  static bool s_started = false;
  if (s_started)
    return;
  s_started = true;
  std::thread([] {
    ALooper_prepare(0);
    VsyncPost();
    while (true)
      ALooper_pollOnce(-1, nullptr, nullptr, nullptr);
  }).detach();
}
constexpr bool OWN_CLOCK = false;
#else
// The screen's own clock on a PC (screen_clock.h): [Skies] Smooth30, the menu's "30 fps, smooth". SKIES_FOLLOW_SCREEN goes
// before it: 0 as before, 1 the pictures at 30 fps without V-Sync, 2 also with V-Sync (not on Linux), 60 fps and Display refresh (tests).
RefreshGrid& s_grid = g_screen_grid;
constexpr bool OWN_CLOCK = true;

std::atomic<bool> s_smooth_30{false};

int FollowScreenMode()
{
  static const int env = [] {
    const char* v = std::getenv("SKIES_FOLLOW_SCREEN");
    return v ? std::max(std::atoi(v), 0) : -1;
  }();
  return env >= 0 ? env : s_smooth_30.load(std::memory_order_relaxed) ? 1 : 0;
}
#endif
#if defined(__linux__) && !defined(__ANDROID__)
// Linux: whether the pictures follow the clock, or it runs only to be counted (CountRefreshes)
std::atomic<bool> s_screen_used{false};
#endif
// PC: until then (steady_clock, ns) the screen's clock rests, because it didn't help (SnapToRefresh)
std::atomic<s64> s_screen_rest{0};
// PC: nobody asked for the screen's clock since the last place, so that a new one is our doing (and at the start)
std::atomic<bool> s_screen_let_go{true};
#if defined(__ANDROID__)
s64 ScreenPeriod() { return s_grid.Period(); }
#else
// 0 while it rests, for the game's speed too: kept at the screen's, the pictures would stay at one place between two
// refreshes, maybe a bad one. And 0 when the clock's thread heard nothing for a quarter of a second: a wait that
// doesn't end leaves the last screen's numbers behind.
s64 ScreenPeriod()
{
#if defined(__linux__)
  if (!s_screen_used.load(std::memory_order_relaxed))
    return 0;
#endif
  const s64 now = std::chrono::duration_cast<std::chrono::nanoseconds>(
                      std::chrono::steady_clock::now().time_since_epoch())
                      .count();
  if (now < s_screen_rest.load(std::memory_order_relaxed) || now - s_grid.Last() > 250'000'000)
    return 0;
  const s64 period = s_grid.Period();
#if defined(__linux__)
  // Smooth 30 stops at 60 Hz, as on Windows (FollowScreenCheck). By the measured rate: Gamescope makes the mode's up
  if (FollowScreenMode() < 2 && period < 1'000'000'000 / 61)
    return 0;
#endif
  return period;
}
#endif
// PC: the game's speed fits the screen's (main.cpp FollowDisplay), and the pictures come at 30 fps
std::atomic<bool> s_screen_fits{false}, s_screen_plain{false};
// The player's V-Sync as the window has it. The settings' lines belong to the game's thread, the video thread asks here
std::atomic<bool> s_vsync{false};

// A present time moved to a refresh: Choreographer's vsync plus SKIES_VSYNC_OFFSET_MS (10), so a frame always
// reaches the compositor at the same point of a refresh. Unsnapped, present times that drift across the
// compositor's latch flipped frames between two and three refreshes for seconds at a time (on the Pocket 5
// ~28 frames of 50 ms a minute at 30 fps). On the Pocket 5 offsets 4-12 ms are clean, 0 and 15 not (the GPU
// takes 7-15 ms from the present call). The present times themselves wobble by a few ms (a copy's guest
// time follows the game's work; the auto delay moves), so a frame keeps the last one's refresh plus the
// refreshes between their times, and is snapped again only when that slot ends up more than 5 ms before its
// time or a refresh and 5 ms after it. With the game paced to the display (main.cpp FollowDisplay) that
// leaves 2-3 frames a minute a refresh longer. SKIES_VSYNC_SNAP=0 turns it off.
// On a PC the offset is 0.4 of a refresh (the pictures go up at the next one, and the blit is short), only while the
// game follows the screen, and the slots are led back to the measured refreshes slowly: a thread's wakes are less
// exact than Choreographer's times, and hours of small errors would move them.
// `delay_ns`: how much of the time is our own delay (PresentDelay). It jumps by 3 to 25 ms at a door or a fight.
s64 SnapToRefresh(s64 steady_ns, s64 delay_ns = 0)
{
  static s64 s_last_time = 0, s_last_slot = 0;
  static const bool s_on = [] {
    const char* v = std::getenv("SKIES_VSYNC_SNAP");
    return !v || std::atoi(v) != 0;
  }();
  static const s64 s_offset = [] {
    const char* v = std::getenv("SKIES_VSYNC_OFFSET_MS");
    return static_cast<s64>((v ? std::atof(v) : OWN_CLOCK ? -1.0 : 10.0) * 1e6);
  }();
  static s64 s_before = 0;  // the picture before this one, with a place or without
  // A load, a pause. Also where the game fell so far behind that its clock was moved: at least four pictures without a time
  const bool pause = steady_ns - std::exchange(s_before, steady_ns) > 120'000'000;
  static s64 s_delay = 0, s_calm = 0;
  if (OWN_CLOCK && (std::abs(delay_ns - std::exchange(s_delay, delay_ns)) > 3'000'000 || pause))
    s_calm = steady_ns + 1'000'000'000;  // a hitch: what the graphics chip does now says nothing about the place
  const s64 period = ScreenPeriod();
  if (!s_on || period == 0 || (OWN_CLOCK && !s_screen_fits.load(std::memory_order_relaxed)))
  {
    if (OWN_CLOCK)
    {
      s_last_slot = 0;
      aurora_backend_ask_scene_ready(0);
    }
    return steady_ns;
  }
  const s64 offset = s_offset >= 0 ? s_offset : period * 4 / 10;
  // PC: a slow graphics chip gets one refresh more (16.7 ms at 60 Hz) before the clock rests for it
  static bool s_later = false;
  if (OWN_CLOCK && s_later)
    steady_ns += period;
  // PC: the way back. On a screen that keeps its own time a place holds for minutes, but for our own doing: a load,
  // our delay that jumps after a hitch, or a picture the game had less or more work with. The fourth new one within two minutes without such a reason means that the
  // screen doesn't keep its time (a variable refresh rate in step with us). Those with a reason cost a picture each,
  // where the game's own time costs 30 to 45 a minute, so only the thirtieth within a minute ends it (loads not counted).
  // And a place has to be in time for the graphics chip: scenes that aren't ready when their picture is handed over
  // could be ready right at a refresh, and with the place kept every one of them, for as long as it is kept.
  // Then the clock rests for 5 minutes, the next time for 10, 20 ...
  static s64 s_rest = 300'000'000'000;
  static std::array<s64, 3> s_places{};
  static std::array<s64, 29> s_all_places{};
  static unsigned s_place = 0, s_all_place = 0;
  constexpr s64 SLACK = 5'000'000;
  const auto rest = [&](const char* why) {
    Log("[video] the place between two refreshes doesn't help (%s): the game's own time for %lld minutes\n", why,
        static_cast<long long>(s_rest / 60'000'000'000));
    s_screen_rest.store(steady_ns + s_rest, std::memory_order_relaxed);
    s_rest *= 2;
    s_last_slot = 0;
    s_places.fill(0);
    s_all_places.fill(0);
    s_screen_let_go.store(true, std::memory_order_relaxed);
    aurora_backend_ask_scene_ready(0);
  };
  if (OWN_CLOCK)
  {
    if (pause)
      s_last_slot = 0;
    aurora_backend_ask_scene_ready(steady_ns >= s_calm);  // (0 forgets the ones it counted)
    const bool unready = std::popcount(aurora_backend_scenes_unready()) >= 8;
    if (unready && PacingOn())
      Log("[video] scenes not ready at their place, which was %.1f ms after the present time\n",
          s_last_slot != 0 ? static_cast<double>(s_last_slot - s_last_time) / 1e6 : 0.0);
    // The game hands a picture over when it has drawn it, so one with less work comes some ms early. A place chosen for
    // such a one is hardly after the time of those that follow: they come to the chip right before it, and a quick chip
    // isn't ready either. The next refresh is a place like any other, so that comes first.
    if (unready && s_last_slot != 0 && s_last_slot - s_last_time < SLACK)
    {
      s_last_slot += period;
      s_calm = steady_ns + 1'000'000'000;
      aurora_backend_ask_scene_ready(0);
    }
    else if (unready)
    {
      s_later = !s_later;
      if (!s_later)
      {
        rest("the graphics chip needs longer");
        return steady_ns;
      }
      Log("[video] the graphics chip needs longer: every picture a refresh later\n");
      steady_ns += period;
      s_calm = steady_ns + 1'000'000'000;
      s_last_slot = 0;
      s_screen_let_go.store(true, std::memory_order_relaxed);
      aurora_backend_ask_scene_ready(0);
    }
  }
  if (s_last_slot != 0)
  {
    const s64 refreshes = (steady_ns - s_last_time + period / 2) / period;
    s64 slot = s_last_slot + refreshes * period;
    if (OWN_CLOCK)
    {
      const s64 from = slot - (s_grid.Last() + offset);
      slot -= (from - static_cast<s64>(std::llround(static_cast<double>(from) / period)) * period) / 200;
    }
    if (refreshes >= 1 && slot >= steady_ns - SLACK && slot <= steady_ns + period + SLACK)
    {
      s_last_time = steady_ns;
      s_last_slot = slot;
      return slot;
    }
  }
  const s64 kept = s_last_slot + (steady_ns - s_last_time + period / 2) / period * period;
  bool ours = pause;
  if (OWN_CLOCK)
  {
    if (s_screen_let_go.exchange(false, std::memory_order_relaxed))
      ours = true;
    if (s_last_slot != 0)
    {
      // The kept places still lie where the measured refreshes do: then the screen kept its time, and our delay moved, or
      // the game, which hands a picture over when it has drawn it
      const s64 moved = kept - (s_grid.Last() + offset);
      if (std::abs(moved - std::llround(static_cast<double>(moved) / period) * period) < 3'000'000)
        ours = true;
    }
  }
  if (PacingOn() && s_last_slot != 0)
    Log("[video] refresh slot again%s: the kept one was %.1f ms from the present time (%.1f ms since the last)\n",
        !OWN_CLOCK ? "" : ours ? " (our delay or the game)" : " (the screen)", (kept - steady_ns) / 1e6, (steady_ns - s_last_time) / 1e6);
  if (OWN_CLOCK)
  {
    const s64 thirtieth = pause ? 0 : std::exchange(s_all_places[s_all_place++ % s_all_places.size()], steady_ns);
    const s64 fourth = ours ? 0 : std::exchange(s_places[s_place++ % s_places.size()], steady_ns);
    if ((thirtieth != 0 && steady_ns - thirtieth < 60'000'000'000) || (fourth != 0 && steady_ns - fourth < 120'000'000'000))
    {
      rest(fourth != 0 && steady_ns - fourth < 120'000'000'000 ? "it doesn't hold" : "too many hitches");
      return steady_ns;
    }
  }
  // PC: from a few refreshes back, as a late picture's time can lie before the last one. Its place from the last one on
  // was up to a refresh too late for the next picture, which lost it again
  const s64 base = s_grid.Last() + offset - (OWN_CLOCK ? 8 * period : 0);
  const s64 refreshes = steady_ns > base ? (steady_ns - base + period - 1) / period : 0;
  s_last_time = steady_ns;
  s_last_slot = base + refreshes * period;
  return s_last_slot;
}

// Presents on the throttle's clock: the render worker presents each frame at its copy's guest time plus a
// delay instead of when the emulation thread got there, so the intervals keep the game's rhythm while the
// threads' own timing wobbles (on the Pocket 5 the copy comes 6-11 ms after its guest time, p99 up to 18:
// the drawing field runs slower than real time and the next one catches up; Windows 0.7-1.5 ms, p99 6-8).
// SKIES_PRESENT_DELAY_MS=auto (the default) keeps the delay at the last 300 copies' 99th percentile lateness
// + 1.5 ms (at most 30), or the last late one's + 1.5 ms until that is counted again, N fixes it, off presents at once. Hitches over 50 ms (state loads) are left out;
// unthrottled runs present at once. `wall` is the copy's (or the retrace's) guest time on the throttle's
// clock (WallForGuest, from the game's thread); how late it is, is how late the video thread got here.
constexpr double FAST_DELAY_MS = 8.0;  // the longest at speed

// The delay for a copy at `wall` (as SchedulePresent's), ms; -1: present at once
double PresentDelay(std::chrono::steady_clock::time_point wall, bool fast = false)
{
  static const double s_mode = [] {  // -2 auto, -1 off, else fixed ms
    const char* v = std::getenv("SKIES_PRESENT_DELAY_MS");
    const std::string mode = v ? v : "auto";
    return mode == "auto" ? -2.0 : mode == "off" ? -1.0 : std::atof(mode.c_str());
  }();
  const double late = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - wall).count();
  if (PacingOn())
  {
    static PacingWindow window;
    PacingAdd(window, late, "present-late", "copy after its guest time", 5.0, 10.0);
  }
  if (s_mode == -1.0 || late > 50.0)
    return -1.0;
  double delay = s_mode;
  static double s_delay = 20.0;  // from above: a delay that grows makes late presents, one that shrinks doesn't
  // A battle at speed makes a picture every 8 to 16 ms, and one held for its time holds the render worker and so the
  // game two pictures on: a long delay there made the game late, and that the delay longer. Its lateness isn't the
  // rest of the game's either.
  if (fast)
    return std::min(delay == -2.0 ? s_delay : delay, FAST_DELAY_MS);
  if (s_mode == -2.0)
  {
    constexpr unsigned HISTORY = 300;
    static double s_late[HISTORY];
    static unsigned s_count = 0;
    s_late[s_count++ % HISTORY] = late;
    if (s_count >= 60 && s_count % 30 == 0)
    {
      const unsigned n = std::min(s_count, HISTORY);
      std::vector<double> sorted(s_late, s_late + n);
      const size_t at = static_cast<size_t>(n * 0.99);
      std::nth_element(sorted.begin(), sorted.begin() + at, sorted.end());
      const double next = std::clamp(sorted[at] + 1.5, 0.0, 30.0);
      if (std::abs(next - s_delay) >= 1.0 && PacingOn())
        Log("[video] present delay %.1f ms\n", next);
      s_delay = next;
    }
    // A picture later than the delay raises it at once: a heavier scene (the boss fight's wide shots) was 10-15 ms
    // late from one frame to the next, and up to half a second of its pictures missed their time until the count above
    // came round. That one is late either way; the ones after it keep the rhythm. SKIES_PRESENT_RISE=0: as before.
    static const bool s_rise = [] {
      const char* v = std::getenv("SKIES_PRESENT_RISE");
      return !v || std::atoi(v) != 0;
    }();
    if (s_rise && late > s_delay)
      s_delay = std::min(late + 1.5, 30.0);
    delay = s_delay;
  }
  return delay;
}

// SKIES_LATE_TRACE=1: how far behind its guest time each step of a picture ran, in ms (which thread a late picture
// waited for): posted by the game's thread, begun and done on the video thread
bool LateTrace()
{
  static const bool on = std::getenv("SKIES_LATE_TRACE") != nullptr;
  return on;
}

void LateTraceLine(const char* what, std::chrono::steady_clock::time_point wall,
                   std::chrono::steady_clock::time_point posted, std::chrono::steady_clock::time_point begun, double delay)
{
  const auto ms = [wall](std::chrono::steady_clock::time_point t) {
    return std::chrono::duration<double, std::milli>(t - wall).count();
  };
  Log("[late-trace] %lld %s posted %.2f begun %.2f done %.2f delay %.2f\n",
      static_cast<long long>(std::chrono::duration_cast<std::chrono::nanoseconds>(wall.time_since_epoch()).count()), what,
      ms(posted), ms(begun), ms(std::chrono::steady_clock::now()), delay);
}

double SchedulePresent(std::chrono::steady_clock::time_point wall, bool fast = false)
{
  if (wall.time_since_epoch().count() == 0)
    return -1.0;
  const double delay = PresentDelay(wall, fast);
  if (delay < 0.0)
    return -1.0;
  s64 at = std::chrono::duration_cast<std::chrono::nanoseconds>(
               (wall + std::chrono::microseconds(static_cast<s64>(delay * 1000))).time_since_epoch())
               .count();
  if (!OWN_CLOCK || !fast)
    at = SnapToRefresh(at, static_cast<s64>(delay * 1e6));
  aurora_backend_set_present_time(at);
  return delay;
}

int s_picture_rect[4] = {-1, -1, -1, -1};  // left, top, width, height as last applied

// The picture centred in the window at PictureAspect (Dolphin's aspect ratio letterbox), from the
// game's thread when it changes.
void ApplyPresentRect()
{
  unsigned width = 0, height = 0;
  if (!VideoSurfaceSize(&width, &height) || width == 0 || height == 0)
    return;
  const double aspect = PictureAspect();
  int w = static_cast<int>(width), h = static_cast<int>(height);
  if (static_cast<double>(width) / height > aspect)
    w = static_cast<int>(height * aspect + 0.5);
  else
    h = static_cast<int>(width / aspect + 0.5);
  const int left = (static_cast<int>(width) - w) / 2, top = (static_cast<int>(height) - h) / 2;
  int(&s_applied)[4] = s_picture_rect;
  if (s_applied[0] == left && s_applied[1] == top && s_applied[2] == w && s_applied[3] == h)
    return;
  s_applied[0] = left;
  s_applied[1] = top;
  s_applied[2] = w;
  s_applied[3] = h;
  VideoPost([=] { aurora_backend_set_present_rect(left, top, w, h); });
}

bool DumpWanted(u64 frame)
{
  if (!s_dump_frames.empty())
    return std::find(s_dump_frames.begin(), s_dump_frames.end(), frame) != s_dump_frames.end();
  return s_dump_every != 0 && frame >= s_dump_from && (frame % s_dump_every) == 0;
}

void DumpFrame(u64 frame, const char* suffix)
{
  const u8* rgba = nullptr;
  u32 width = 0, height = 0;
  for (int attempt = 0; attempt < 20000; ++attempt)
  {
    if (aurora_take_framebuffer_readback(&rgba, &width, &height))
      break;
    aurora_pump_framebuffer_readback();
    std::this_thread::sleep_for(std::chrono::microseconds(250));
    rgba = nullptr;
  }
  if (!rgba)
  {
    Log("[video] frame %llu: readback never completed\n", static_cast<unsigned long long>(frame));
    return;
  }
  char path[512];
  std::snprintf(path, sizeof(path), "%s/frame_%06llu%s.ppm", s_dump_dir.c_str(),
                static_cast<unsigned long long>(frame), suffix);
  FILE* f = std::fopen(path, "wb");
  if (!f)
    return;
  std::fprintf(f, "P6\n%u %u\n255\n", width, height);
  std::vector<u8> rgb(static_cast<size_t>(width) * height * 3);
  for (size_t i = 0; i < static_cast<size_t>(width) * height; ++i)
  {
    rgb[i * 3] = rgba[i * 4];
    rgb[i * 3 + 1] = rgba[i * 4 + 1];
    rgb[i * 3 + 2] = rgba[i * 4 + 2];
  }
  std::fwrite(rgb.data(), 1, rgb.size(), f);
  std::fclose(f);
}

// Aurora's window (the only one)
SDL_Window* MainWindow()
{
  int count = 0;
  SDL_Window** windows = SDL_GetWindows(&count);
  SDL_Window* window = windows && count > 0 ? windows[0] : nullptr;
  SDL_free(windows);
  return window;
}

// SKIES_RESIZE_AT=SECONDS:WxH[,SECONDS:WxH...]: the window resized at those guest times (tests: a size
// change keeps the EFB copies)
void ApplyTestResize()
{
  struct Resize
  {
    double seconds;
    int width, height;
  };
  static std::vector<Resize> s_resizes = [] {
    std::vector<Resize> list;
    if (const char* v = std::getenv("SKIES_RESIZE_AT"))
      for (const char* p = v; *p;)
      {
        Resize r{};
        int used = 0;
        if (std::sscanf(p, "%lf:%dx%d%n", &r.seconds, &r.width, &r.height, &used) != 3)
        {
          Log("[video] SKIES_RESIZE_AT=SECONDS:WxH[,...], not '%s'\n", v);
          break;
        }
        list.push_back(r);
        p += used;
        if (*p == ',')
          ++p;
      }
    return list;
  }();
  const double now = static_cast<double>(Now()) / CPU_HZ;
  while (!s_resizes.empty() && now >= s_resizes.front().seconds)
  {
    const Resize r = s_resizes.front();
    s_resizes.erase(s_resizes.begin());
    Log("[video] resizing the window to %dx%d at %.2f s guest\n", r.width, r.height, now);
    VideoPost([r] {
      if (SDL_Window* window = MainWindow())
        SDL_SetWindowSize(window, r.width, r.height);
    });
  }
}
#endif
}  // namespace

#if defined(SKIES_STANDALONE_AURORA) && defined(__linux__) && !defined(__ANDROID__)
// Linux: as below, but with Vulkan, and only while the pictures are handed over as Mailbox: whole ones, the newest at each
// refresh. V-Sync isn't that, so SKIES_FOLLOW_SCREEN=2 adds 60 fps and Display refresh here. For the count of
// SKIES_PRESENT_PACING=1 the clock runs in any case, and the pictures go as they would without it.
static void FollowScreenCheck()
{
  static std::chrono::steady_clock::time_point s_next{};
  const auto now = std::chrono::steady_clock::now();
  const int follow = FollowScreenMode();
  static bool s_followed = false;  // switched off in the menu: once more, so that the clock stops
  if ((follow == 0 && !s_followed && !PacingOn()) || now < s_next)
    return;
  if (follow != 0 && !s_followed)
    s_screen_rest.store(0, std::memory_order_relaxed);  // switched on: a new try
  s_followed = follow != 0;
  s_next = now + std::chrono::milliseconds(500);
  ScreenLooks looks;
  bool used = false;
  SDL_Window* const window = MainWindow();
  if (window && Throttled() && aurora_get_backend() == BACKEND_VULKAN &&
      !(SDL_GetWindowFlags(window) & (SDL_WINDOW_MINIMIZED | SDL_WINDOW_HIDDEN | SDL_WINDOW_OCCLUDED)))
  {
    const bool whole = aurora_present_mailbox();
    static bool s_said = false;
    if (follow != 0 && !whole && !s_said)
    {
      Log("[video] the pictures aren't handed over as Mailbox: they keep the game's time\n");
      s_said = true;
    }
    used = whole && (follow >= 2 || (follow == 1 && s_screen_plain.load(std::memory_order_relaxed)));
    const SDL_DisplayID display = SDL_GetDisplayForWindow(window);
    const SDL_DisplayMode* const mode = display ? SDL_GetCurrentDisplayMode(display) : nullptr;
    if (mode && (used || PacingOn()))
    {
      int screens = 0;
      SDL_free(SDL_GetDisplays(&screens));
      const double density = mode->pixel_density > 0.0f ? mode->pixel_density : 1.0;
      looks = {screens, static_cast<int>(std::lround(mode->w * density)), static_cast<int>(std::lround(mode->h * density)),
               mode->refresh_rate};
    }
  }
  s_screen_used.store(used, std::memory_order_relaxed);
  if (!used)
    s_screen_let_go.store(true, std::memory_order_relaxed);
  ScreenClockFollowLinux(looks);
}
#elif defined(SKIES_STANDALONE_AURORA) && !defined(__ANDROID__)
// Whether the screen's clock is needed, twice a second (the video thread). Not while nobody sees the window, and only
// with Direct3D: without V-Sync ours shows whole pictures, where another system may tear in the middle of one.
static void FollowScreenCheck()
{
  static std::chrono::steady_clock::time_point s_next{};
  const auto now = std::chrono::steady_clock::now();
  const int follow = FollowScreenMode();
  static bool s_followed = false;  // switched off in the menu: once more, so that the clock stops
  if ((follow == 0 && !s_followed) || now < s_next)
    return;
  if (follow != 0 && !s_followed)
    s_screen_rest.store(0, std::memory_order_relaxed);  // switched on: a new try
  s_followed = follow != 0;
  s_next = now + std::chrono::milliseconds(500);
  void* handle = nullptr;
  double hz = 0.0;
#if defined(_WIN32)
  const bool all = follow >= 2;
  const bool vsync = s_vsync.load(std::memory_order_relaxed);
  const AuroraBackend api = aurora_get_backend();
  SDL_Window* const window = MainWindow();
  if (window && follow != 0 && Throttled() && (all || (!vsync && s_screen_plain.load(std::memory_order_relaxed))) &&
      (api == BACKEND_D3D12 || api == BACKEND_D3D11) &&
      !(SDL_GetWindowFlags(window) & (SDL_WINDOW_MINIMIZED | SDL_WINDOW_HIDDEN | SDL_WINDOW_OCCLUDED)))
  {
    const SDL_DisplayID display = SDL_GetDisplayForWindow(window);
    const SDL_DisplayMode* const mode = display ? SDL_GetCurrentDisplayMode(display) : nullptr;
    handle = SDL_GetPointerProperty(SDL_GetWindowProperties(window), SDL_PROP_WINDOW_WIN32_HWND_POINTER, nullptr);
    hz = mode ? mode->refresh_rate : 0.0;
    // Another screen or another rate: a new try
    static SDL_DisplayID s_display = 0;
    static double s_hz = 0.0;
    if (std::exchange(s_display, display) != display || std::exchange(s_hz, hz) != hz)
      s_screen_rest.store(0, std::memory_order_relaxed);
    // Above 130 a refresh is shorter than our own wobble, and nobody sees one more or less. 1 stops at 60 Hz: at 90
    // and 120 the graphics chip has half the time, and nobody has measured it there
    if (hz > (all ? 130.0 : 61.0))
      hz = 0.0;
  }
#endif
  if (!handle || hz <= 0.0)
    s_screen_let_go.store(true, std::memory_order_relaxed);
  ScreenClockFollow(handle, hz);
}
#endif

void VideoScreenFits(bool fits)
{
#ifdef SKIES_STANDALONE_AURORA
  s_screen_fits.store(fits, std::memory_order_relaxed);
#else
  (void)fits;
#endif
}

u32 VideoTakePicturesShown()
{
#ifdef SKIES_STANDALONE_AURORA
  return s_pictures_shown.exchange(0, std::memory_order_relaxed);
#else
  return 1;  // no pictures without Aurora: the game's frames
#endif
}

void VideoSetTitleFps(double fps)
{
#ifdef SKIES_STANDALONE_AURORA
  if (!g_window.fps_in_title || !s_active)
    return;
  // As the Dolphin build's runner: "<title> | 29.9 FPS"
  char text[32];
  std::snprintf(text, sizeof(text), " | %.1f FPS", std::isfinite(fps) && fps > 0 ? fps : 0.0);
  std::string title = g_window.title + text;
  VideoPost([title = std::move(title)] {
    if (SDL_Window* window = MainWindow())
      SDL_SetWindowTitle(window, title.c_str());
  });
#else
  (void)fps;
#endif
}

static std::atomic<bool> s_fullscreen{false};

bool VideoFullscreen()
{
  return s_fullscreen.load();
}

void VideoSetFullscreen(bool on)
{
#ifdef SKIES_STANDALONE_AURORA
  if (!s_active || s_fullscreen.exchange(on) == on)
    return;
  VideoPost([on] {
    SDL_Window* window = MainWindow();
    if (window && SDL_SetWindowFullscreen(window, on))
    {
      Log("[video] full screen %s\n", on ? "on" : "off");
      return;
    }
    Log("[video] full screen %s failed: %s\n", on ? "on" : "off", SDL_GetError());
    s_fullscreen.store(!on);
  });
#else
  (void)on;
#endif
}

#ifdef SKIES_STANDALONE_AURORA
static const char* BackendName(AuroraBackend backend)
{
  switch (backend)
  {
  case BACKEND_D3D12: return "Direct3D 12";
  case BACKEND_D3D11: return "Direct3D 11";
  case BACKEND_METAL: return "Metal";
  case BACKEND_VULKAN: return "Vulkan";
  case BACKEND_OPENGL: return "OpenGL";
  case BACKEND_OPENGLES: return "OpenGL ES";
  case BACKEND_NULL: return "none";
  default: return "";
  }
}
#endif

bool VideoGamescope()
{
#if defined(__linux__) && !defined(__ANDROID__)
  static const bool gamescope = [] {
    const char* const desktop = std::getenv("XDG_CURRENT_DESKTOP");
    return std::getenv("GAMESCOPE_WAYLAND_DISPLAY") || (desktop && std::string_view(desktop) == "gamescope");
  }();
  return gamescope;
#else
  return false;
#endif
}

#if defined(SKIES_STANDALONE_AURORA) && defined(__linux__) && !defined(__ANDROID__)
// Under Gamescope (the Steam Deck's Gaming Mode) a window fills the screen whatever size it asked for, scaled and
// with bars around it: one 1707x960 stayed 16:9 on the Deck's 16:10 screen, and Picture's Match screen with it. So
// it opens at the screen's size there.
static void GamescopeWindowSize(unsigned& width, unsigned& height)
{
  if (!VideoGamescope())
    return;
  if (!SDL_InitSubSystem(SDL_INIT_VIDEO))
    return;
  const SDL_DisplayMode* const mode = SDL_GetDesktopDisplayMode(SDL_GetPrimaryDisplay());
  if (mode && mode->w >= 640 && mode->h >= 480)
  {
    width = static_cast<unsigned>(mode->w);
    height = static_cast<unsigned>(mode->h);
    Log("[video] Gamescope: the window opens at the screen's %ux%u\n", width, height);
  }
  SDL_QuitSubSystem(SDL_INIT_VIDEO);
}
#endif

// Every pad still, whatever the game wants
static bool s_led_set = false;
static void PadsStill()
{
  for (u32 channel = 0; channel < 4; ++channel)
    VideoPadMotor(channel, 2);
  if (s_led_set)
  {
    VideoPadColor(0, 0, 0, true);
#ifdef SKIES_STANDALONE_AURORA
    // Aurora's PADSetColor only marks the LED dirty until the next PADRead flushes it to SDL.
    if (s_active)
    {
      const auto input = VideoInputLock();
      std::lock_guard pads(s_pad_mutex);
      PADStatus status[4]{};
      PADRead(status);
    }
#endif
    s_led_set = false;
  }
}

#if defined(SKIES_STANDALONE_AURORA) && defined(_WIN32)
// Aurora opens the window with its picture at the screen's 0,0, which leaves the title bar above the screen:
// nothing to move it by. In the middle of the free area, and no larger than that (a small or scaled-up screen).
static void PlaceWindow()
{
  SDL_Window* const window = MainWindow();
  SDL_Rect area{};
  int width = 0, height = 0;
  if (!window || !SDL_GetDisplayUsableBounds(SDL_GetDisplayForWindow(window), &area) ||
      !SDL_GetWindowSize(window, &width, &height) || width <= 0 || height <= 0)
    return;
  int top = 0, left = 0, bottom = 0, right = 0;
  SDL_GetWindowBordersSize(window, &top, &left, &bottom, &right);
  const int free_width = area.w - left - right, free_height = area.h - top - bottom;
  const double fit = std::min({1.0, static_cast<double>(free_width) / width, static_cast<double>(free_height) / height});
  if (fit < 1.0 && fit > 0.0)
  {
    width = static_cast<int>(width * fit);
    height = static_cast<int>(height * fit);
    SDL_SetWindowSize(window, width, height);
  }
  const int x = area.x + left + std::max(0, (free_width - width) / 2), y = area.y + top + std::max(0, (free_height - height) / 2);
  SDL_SetWindowPosition(window, x, y);
  Log("[video] window %dx%d at %d,%d (free area %dx%d)\n", width, height, x, y, area.w, area.h);
}
#endif

bool VideoInit(bool headless)
{
  if (const char* dir = std::getenv("SKIES_DUMP_DIR"))
    s_dump_dir = dir;
  s_dump_every = s_dump_dir.empty() ? 0 : 60;
  if (const char* every = std::getenv("SKIES_DUMP_EVERY"))
    s_dump_every = std::strtoull(every, nullptr, 0);
  if (const char* from = std::getenv("SKIES_DUMP_FROM"))
    s_dump_from = std::strtoull(from, nullptr, 0);
  if (const char* list = std::getenv("SKIES_DUMP_FRAMES"))
  {
    for (const char* p = list; *p;)
    {
      char* end = nullptr;
      s_dump_frames.push_back(std::strtoull(p, &end, 0));
      p = *end ? end + 1 : end;
    }
    s_dump_every = 1;
  }
#ifdef SKIES_STANDALONE_AURORA
  if (headless)
    return true;
  // Aurora's controller and keyboard bindings (keyboard_bindings.dat and the controller
  // mappings) in USER/Config/Aurora beside the Dolphin build's GCPadNew.ini; its shader caches stay
  // in the system's per-user app folder.
  static std::string s_aurora_user;
  if (!SettingsConfigDir().empty())
  {
    s_aurora_user = (std::filesystem::path(SettingsConfigDir()) / "Aurora").string();
    std::error_code ec;
    std::filesystem::create_directories(s_aurora_user, ec);
  }
  // Started by RecompLauncher: the shader caches in its folder for the game too, under cache/
  // (left out of its save backups), not the system's per-user app folder
  static std::string s_aurora_cache;
  if (const char* launcher = std::getenv("RECOMPLAUNCHER_DATA");
      launcher && std::filesystem::path(launcher).is_absolute() && !SettingsUserDir().empty())
  {
    s_aurora_cache = (std::filesystem::path(SettingsUserDir()) / "cache" / "Aurora").string();
    std::error_code ec;
    std::filesystem::create_directories(s_aurora_cache, ec);
  }
  // A portable game: in its own folder too. What an earlier version left in the per-user folder stays there, unread
  else if (FrontendPortable() && !SettingsUserDir().empty())
  {
    s_aurora_cache = (std::filesystem::path(SettingsUserDir()) / "Cache" / "Aurora").string();
    std::error_code ec;
    std::filesystem::create_directories(s_aurora_cache, ec);
    if (!std::filesystem::is_directory(s_aurora_cache, ec))
      s_aurora_cache.clear();  // as before
  }
  const char* w = std::getenv("SKIES_WIDTH");
  const char* h = std::getenv("SKIES_HEIGHT");
  // The DOL is in memory by now, so the window can open at the picture's shape (960 lines high).
  unsigned window_width = static_cast<unsigned>(960.0 * PictureAspect() + 0.5), window_height = 960;
#if defined(__linux__) && !defined(__ANDROID__)
  if (!w && !h)
    GamescopeWindowSize(window_width, window_height);
#endif
  s_vsync.store(std::getenv("SKIES_VSYNC") || SettingGet(SettingFile::Gfx, "Hardware", "VSync", 0) != 0, std::memory_order_relaxed);
  const AuroraBackendConfig config = {
      .app_name = g_window.title.c_str(),
      .window_width = w ? static_cast<unsigned>(std::atoi(w)) : window_width,
      .window_height = h ? static_cast<unsigned>(std::atoi(h)) : window_height,
      .vsync = s_vsync.load(std::memory_order_relaxed),
      .allow_texture_dumps = false,
      // Aurora's info lines are a few at startup (OS, CPU, the graphics adapter, API and driver): in every
      // log, so a player's report says which GPU ran the game (issue #32, a laptop with two). Its graphics
      // logging is per frame: SKIES_AURORA_LOG only.
      .info_logging = true,
      .graphics_logging = std::getenv("SKIES_AURORA_LOG") != nullptr,
      .force_untextured = false,
      .native_window = nullptr,
      .native_window_width = 0,
      .native_window_height = 0,
      .native_window_scale = 0.f,
      .user_path = s_aurora_user.empty() ? nullptr : s_aurora_user.c_str(),
      .cache_path = s_aurora_cache.empty() ? nullptr : s_aurora_cache.c_str(),
      .log_sink = [](const char* line) { Log("%s", line); },  // through the host's log (paths redacted)
      // Before the shaders are prepared: set only later (menu.cpp), they were all prepared for no anti-aliasing
      .msaa = static_cast<unsigned>(std::max(1, SettingGet(SettingFile::Gfx, "Settings", "MSAA", 1))),
  };
  char arg0[] = "skies-standalone";
  char* argv[] = {arg0, nullptr};
#if !defined(__ANDROID__) && !defined(__APPLE__)
  aurora_set_backend_filter([](AuroraBackend api) { return GpuStartAttempt(BackendName(api)); });
#endif
#if defined(_WIN32)
  if (!w && !h)
    aurora_set_window_created(PlaceWindow);  // before it is seen, and before the graphics take its size
#endif
  if (!dol_aurora_initialize(1, argv, &config))
  {
    Log("[video] Aurora could not initialize its window or GPU device\n");
    return false;
  }
  // No graphics API started (Aurora's last resort is Dawn's Null backend, which draws nothing): say so rather
  // than run behind a black window. DOL_AURORA_BACKEND=null shows it.
  if (aurora_get_backend() == BACKEND_NULL)
  {
    dol_aurora_shutdown();
#if defined(_WIN32)
    const char* apis = "Direct3D 12, Direct3D 11 or Vulkan";
#elif defined(__APPLE__)
    const char* apis = "Metal";
#else
    const char* apis = "Vulkan or OpenGL ES";
#endif
    FrontendError("No graphics support", std::string("The game couldn't start ") + apis +
                                             " on this device. Updating the graphics driver usually fixes this.");
    return false;
  }
#if !defined(__ANDROID__)
  CrashTestAt("graphics");
#endif
  aurora_backend_set_guest_address_resolver(ResolveGuestAddress, nullptr);
  // config.ini's Screen (the launcher's Fullscreen)
  if (g_window.fullscreen)
    if (SDL_Window* window = MainWindow())
      s_fullscreen = SDL_SetWindowFullscreen(window, true);
  if (PacingOn())
    aurora_backend_set_present_callback(PresentDone);
#if defined(__ANDROID__)
  VsyncGridStart();
#endif
  // As the Dolphin-side backend (ApplyEfbScale): the EFB keeps 640x480 times the scale whatever the
  // window's shape (the ws patch draws anamorphic) and the picture is stretched at the present.
  // The scale is the Resolution setting (menu.cpp; SKIES_EFB_SCALE=N overrides it), 0 = the window's.
  aurora_backend_set_frame_buffer_aspect_fit(1);
#if !defined(__ANDROID__)
  // Resolution "window" (no scale) covers the window like Dolphin's Auto, rather than fitting the 4:3 buffer
  // inside it: on a 16:9 screen the fitted buffer was stretched sideways at the present (1920x1440 shown
  // at 2560x1440), so textures looked soft next to the Dolphin build (issue #35). Android keeps the fit:
  // covering costs about 1.8x the pixels, which a phone's GPU feels.
  aurora_backend_set_frame_buffer_cover_auto(1);
#endif
  // SDK baseline before the game's own GXInit, as the Dolphin-side backend does.
  static std::vector<u8> s_gx_fifo(64 * 1024);
  GXInit(s_gx_fifo.data(), static_cast<u32>(s_gx_fifo.size()));
  GXFlush();
  dol_platform_pad_init();
  dol_platform_audio_set_sample_rate(32000);
  s_active = true;
  const char* threaded = std::getenv("SKIES_VIDEO_THREAD");
  s_threaded = !threaded || std::atoi(threaded) != 0;
  if (s_threaded)
    aurora_backend_set_event_poller(PollEvents);
  StartPadThread();
  Log("[video] Aurora on %s\n", s_threaded ? "the video thread" : "the game's thread");
  UpdateSurfaceSize();
  MenuApplyGame();
  return true;
#else
  (void)headless;
  return true;
#endif
}

void WavClose();

void AudioResetPacket()
{
#ifdef SKIES_STANDALONE_AURORA
  s_packet.Reset();
#endif
}

bool PictureLogOn()
{
#ifdef SKIES_STANDALONE_AURORA
  static const bool on = [] {  // (at first use: Android sets the environment in main)
    if (!std::getenv("SKIES_PICTURE_LOG"))
      return false;
    s_picture_events = std::make_unique<PictureEvent[]>(PICTURE_EVENTS);
    return true;
  }();
  return on;
#else
  return false;
#endif
}

void PictureLogRead([[maybe_unused]] std::chrono::steady_clock::time_point begun, [[maybe_unused]] u32 bytes)
{
#ifdef SKIES_STANDALONE_AURORA
  PictureAdd({'D', {Micros(begun), 0, 0, Micros(std::chrono::steady_clock::now())}, {bytes, 0, 0, 0, 0, 0}});
#endif
}

void VideoShutdown()
{
#ifdef SKIES_STANDALONE_AURORA
  PictureLogWrite();
#endif
  PadsStill();  // before the graphics close, which can take a while or fail
#ifdef SKIES_STANDALONE_AURORA
  StopPadThread();
#endif
  AudioResetPacket();
  WavClose();
#ifdef SKIES_STANDALONE_AURORA
  if (s_active)
    dol_aurora_shutdown();
#endif
  s_active = false;
}

namespace
{
// Commands into Aurora, parsed as they come (at most DrainBytes behind)
void ParseCommands(const u8* data, u32 size)
{
#ifdef SKIES_STANDALONE_AURORA
  aurora_backend_write_raw(data, size);
  const u32 drain = DrainBytes();
  // Timed only when it drains: a clock read per command chunk cost the Pocket 5 15% of its speed
  if (PacingOn() && aurora_backend_fifo_over(drain))
  {
    const auto t0 = std::chrono::steady_clock::now();
    aurora_backend_drain_if_over(drain);
    s_drain_ms += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
  }
  else
    aurora_backend_drain_if_over(drain);
#else
  (void)data;
  (void)size;
#endif
}
}  // namespace

void VideoNoteDisplayList(u32 bytes)
{
  static const bool enabled = [] {
    const char* value = std::getenv("SKIES_GX_LIST_BUDGET");
    return value && std::strcmp(value, "1") == 0;
  }();
  if (enabled && s_active && s_threaded)
    s_stage_list_bytes += bytes;
}

void VideoCommands(const u8* data, u32 size, bool reads_ram)
{
  if (!s_active)
  {
    s_noted_arrays.clear();  // (a run without a window would keep them all)
    return;
  }
  if (!s_threaded)
    ParseCommands(data, size);
  else
  {
    s_stage.Append(data, size);
    s_stage_reads_ram |= reads_ram;
    // Before anything else is posted: these commands go with the next item
    for (const u32 address : s_noted_arrays)
      s_array_items[address >> ARRAY_SHIFT] = s_posted + 1;
    if (s_stage.size() >= STAGE_BYTES || s_stage_list_bytes >= 64 * 1024)
      FlushStage();
  }
  s_noted_arrays.clear();
  s_since_fence += size;
  if (s_release_deferred && s_since_fence >= STAGE_BYTES)
    PostDeferred();
}

void VideoPostDeferred(std::function<void()> work)
{
  s_deferred.push_back(std::move(work));
}

void VideoReleaseDeferred()
{
  if (s_threaded && !s_deferred.empty())
    PostDeferred();
}

void VideoFence()
{
  if (s_threaded)
  {
    if (s_stage_reads_ram)
      FlushStage();
    WaitDone(s_reads_ram_item, 0);
  }
  s_release_deferred = !s_deferred.empty();
  s_since_fence = 0;
}

void VideoNoteArray(u32 address)
{
  if (s_noted_arrays.empty() || s_noted_arrays.back() != address)
    s_noted_arrays.push_back(address);
}

// A full wait would also be for the in-between picture and the present that stand in the queue behind the strips, and it
// would let the next deferred work in: 9 ms a picture on a Pocket 5 in a town at 60 fps. Most models that move their
// texture coordinates are drawn once a picture, so their last strip is long parsed.
void VideoFenceArrays(u32 begin, u32 end)
{
  static const bool off = [] {
    const char* v = std::getenv("SKIES_ARRAY_FENCE");
    return v && std::strcmp(v, "0") == 0;
  }();
  if (!s_threaded || begin >= end || off)
    return;
  u64 item = 0;
  for (u32 k = begin >> ARRAY_SHIFT; k <= (end - 1) >> ARRAY_SHIFT && k < s_array_items.size(); ++k)
    item = std::max(item, s_array_items[k]);
  if (item > s_posted)
    FlushStage();
  ++s_array_fences;
  s_array_waits += WaitDone(item, 0);
}

void VideoPost(std::function<void()> work)
{
  if (!s_threaded)
  {
    work();
    return;
  }
  FlushStage();
  VideoItem item;
  item.work = std::move(work);
  Push(std::move(item));
}

void VideoSync(const std::function<void()>& work)
{
  PostDeferred();
  if (!s_threaded)
  {
    work();
    return;
  }
  FlushStage();
  VideoItem item;
  item.work = work;
  WaitDone(Push(std::move(item)), 1);
}

std::unique_lock<std::recursive_mutex> VideoInputLock()
{
  return std::unique_lock(s_input_mutex);
}

std::unique_lock<std::recursive_timed_mutex> VideoPadsUnlessBusy()
{
  return PadsUnlessBusy();
}

bool VideoThreaded()
{
  return s_threaded;
}

std::chrono::steady_clock::duration VideoBusy()
{
  return std::chrono::nanoseconds(s_busy_ns.load(std::memory_order_relaxed));
}

std::chrono::steady_clock::duration VideoWaited()
{
  return s_waited[0] + s_waited[1] + s_waited[2];
}

// The start's shader preparation: waiting, and a skip from Android's touch view or Back (main.cpp's JNI calls,
// on the UI thread), which SDL never sees: the touch-control view takes every touch
std::atomic<bool> s_shader_prep_active{false}, s_shader_prep_tapped{false};

bool VideoShaderPrepSkip()
{
  if (!s_shader_prep_active.load(std::memory_order_acquire))
    return false;
  s_shader_prep_tapped.store(true, std::memory_order_release);
  return true;
}

#ifdef SKIES_STANDALONE_AURORA
namespace
{
// A button, key or touchscreen finger down now (the shader preparation's skip). Only direct touch devices: a
// laptop's trackpad is a touch device to SDL too, and a resting finger would skip.
bool AnyInputDown(bool* touch)
{
  int count = 0;
  if (const bool* keys = SDL_GetKeyboardState(&count))
  {
    for (int i = 0; i < count; ++i)
      if (keys[i])
        return true;
  }
  bool down = false;
  if (SDL_JoystickID* pads = SDL_GetGamepads(&count))
  {
    for (int i = 0; i < count && !down; ++i)
    {
      SDL_Gamepad* pad = SDL_GetGamepadFromID(pads[i]);
      if (!pad)
        continue;
      for (int b = 0; b < SDL_GAMEPAD_BUTTON_COUNT && !down; ++b)
        down = SDL_GetGamepadButton(pad, static_cast<SDL_GamepadButton>(b));
    }
    SDL_free(pads);
  }
  if (SDL_TouchID* devices = SDL_GetTouchDevices(&count))
  {
    for (int i = 0; i < count && !down; ++i)
    {
      if (SDL_GetTouchDeviceType(devices[i]) != SDL_TOUCH_DEVICE_DIRECT)
        continue;
      *touch = true;
      int fingers = 0;
      if (SDL_Finger** list = SDL_GetTouchFingers(devices[i], &fingers))
      {
        down = fingers > 0;
        SDL_free(list);
      }
    }
    SDL_free(devices);
  }
  return down;
}
}  // namespace
#endif

// Before the game starts: wait while Aurora compiles the pipelines it already knows (the packaged
// initial_pipeline_cache.db merged into the player's cache, and that cache's own), with a progress bar
// (menu.cpp MenuShaderProgress). Aurora skips a draw whose pipeline is still compiling, so without the wait
// the first scenes drew with pieces missing on a slow compiler (issue #34, an AYN Thor: the Valuan gate came
// in late in the opening, fine the second time; there 725 pipelines took 12.6 s). Later starts find Dawn's own
// cache (0.9 s on the Thor); the bar shows only after a second, so they pass without it. Ends early on any
// button, key or touchscreen finger (pressed after it began), a tap or Back on Android (VideoShaderPrepSkip),
// on quit, or when nothing finished for 15 s. A skip leaves the rest compiling in the background, earliest
// used first. SKIES_SHADER_PREP=0 turns it off.
void VideoPrepareShaders()
{
#ifdef SKIES_STANDALONE_AURORA
  const char* env = std::getenv("SKIES_SHADER_PREP");
  if (!s_active || (env && std::atoi(env) == 0))
    return;
  const AuroraStats* stats = aurora_get_stats();
  if (!stats || stats->queuedPipelines == 0)
    return;
  // Overlay work runs here directly: the game's thread doesn't exist yet
  const bool threaded = s_threaded;
  s_threaded = false;
  const auto start = std::chrono::steady_clock::now();
  const u32 created_before = stats->createdPipelines;
  u32 last_queued = stats->queuedPipelines;
  auto last_change = start;
  bool held = true;  // input already down at the start (the launcher's button) doesn't skip
  bool touch = false, shown = false, skipped = false;
  u32 bars = 0;  // pictures with the progress bar
#if defined(__ANDROID__)
  touch = true;  // the hint says tap: Android's touch reaches the host through its own view
#endif
  s_shader_prep_tapped.store(false);
  s_shader_prep_active.store(true, std::memory_order_release);
  for (;;)
  {
    PollEvents();
    if (s_quit.load(std::memory_order_relaxed))
      break;
    const bool down = AnyInputDown(&touch);
    const bool tapped = s_shader_prep_tapped.exchange(false, std::memory_order_acq_rel);
    if (((down && !held) || tapped) && shown)
    {
      skipped = true;
      break;
    }
    held = down;
    const auto now = std::chrono::steady_clock::now();
    const u32 queued = stats->queuedPipelines;
    if (queued == 0)
      break;
    if (queued != last_queued)
      last_queued = queued, last_change = now;
    if (now - last_change > std::chrono::seconds(15))
      break;
    if (now - start >= std::chrono::seconds(1))
    {
      const u32 done = stats->createdPipelines - created_before;
      unsigned width = 0, height = 0;
      if (VideoSurfaceSize(&width, &height) && width != 0 && height != 0)
      {
        MenuShaderProgress(width, height, done, done + queued, touch);
        shown = true;
        if (now - start >= std::chrono::seconds(4))
          CrashTestAt("shaders");
      }
    }
    Present(-1);
    // Who ends the program while the bar is there didn't wait for the graphics driver
    if (shown && ++bars == PICTURES_PROVE)
      GpuStartApi(VideoRendererName());
    std::this_thread::sleep_for(std::chrono::milliseconds(16));
  }
  if (bars >= PICTURES_PROVE)
    GpuStartApi(VideoRendererName(), false);  // the game's own pictures have to come too
  const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
  Log("[video] shaders prepared: %u pipelines in %.1f s%s\n", stats->createdPipelines - created_before, seconds,
      skipped ? " (skipped by the player)" : stats->queuedPipelines ? " (stopped waiting)" : "");
  s_shader_prep_active.store(false, std::memory_order_release);
  if (shown)
  {
    MenuShaderProgressEnd();
    Present(-1);  // the bar off the screen now, not at the game's first picture
  }
  s_threaded = threaded;
#endif
}

void VideoRun(const std::function<void()>& game)
{
#ifdef SKIES_STANDALONE_AURORA
  if (s_threaded)
  {
    // The game's thread: recompiled guest calls nest on the host stack, so a large one
    struct Run
    {
      const std::function<void()>* game;
    } run{&game};
    const SDL_PropertiesID props = SDL_CreateProperties();
    SDL_SetPointerProperty(props, SDL_PROP_THREAD_CREATE_ENTRY_FUNCTION_POINTER,
                           reinterpret_cast<void*>(+[](void* data) -> int {
                             (*static_cast<Run*>(data)->game)();
                             FlushStage();
                             VideoItem stop;
                             stop.stop = true;
                             Push(std::move(stop));
                             return 0;
                           }));
    SDL_SetStringProperty(props, SDL_PROP_THREAD_CREATE_NAME_STRING, "Skies game");
    SDL_SetPointerProperty(props, SDL_PROP_THREAD_CREATE_USERDATA_POINTER, &run);
    SDL_SetNumberProperty(props, SDL_PROP_THREAD_CREATE_STACKSIZE_NUMBER, 16 << 20);
    SDL_Thread* thread = SDL_CreateThreadWithProperties(props);
    SDL_DestroyProperties(props);
    if (thread)
    {
      PinVideoThread();
      VideoLoop();
      SDL_WaitThread(thread, nullptr);
      return;
    }
    Log("[video] no game thread (%s): everything on this one\n", SDL_GetError());
    s_threaded = false;
    aurora_backend_set_event_poller(nullptr);
  }
#endif
  game();
}

// SKIES_POKE=ADDR=WORDS[;ADDR=WORDS...] (hex; WORDS: 8 hex digits each, big-endian guest words)
// written to RAM at every frame, as a frontend writes the game patch's input blocks every poll
// (e.g. qol_input at 80002EA0: 'QOLC', encounter percent, ...). An entry as @SECONDS:ADDR=WORDS is
// written once, at the first frame end at or after that guest time (tests: a map change is
// "@110:80305CF0=6D65323938612E7363740000;@110:80311AEC=0000000F", the script name then field state
// 0xF, USA addresses). ADDR|=WORDS ORs the words in instead (set a flag bit, keep the others); @+T is T
// seconds after the run's start (the loaded state's time).
void ApplyPokes()
{
  struct Poke
  {
    u32 address;
    std::vector<u32> words;
    double at = -1;  // once, at this guest time; < 0: every frame
    bool done = false;
    bool or_in = false;  // ADDR|=WORDS
    bool relative = false;  // @+T: T seconds after the run's start
  };
  static std::vector<Poke> pokes = [] {
    std::vector<Poke> list;
    const char* spec = std::getenv("SKIES_POKE");
    for (std::string rest = spec ? spec : ""; !rest.empty();)
    {
      const size_t semi = rest.find(';');
      std::string one = rest.substr(0, semi);
      rest = semi == std::string::npos ? "" : rest.substr(semi + 1);
      double at = -1;
      bool relative = false;
      if (!one.empty() && one[0] == '@')
      {
        const size_t colon = one.find(':');
        if (colon == std::string::npos)
          continue;
        relative = one.size() > 1 && one[1] == '+';
        at = std::strtod(one.c_str() + (relative ? 2 : 1), nullptr);
        one = one.substr(colon + 1);
      }
      const size_t eq = one.find('=');
      if (eq == std::string::npos)
        continue;
      const bool or_in = eq > 0 && one[eq - 1] == '|';
      Poke p{static_cast<u32>(std::strtoul(one.substr(0, or_in ? eq - 1 : eq).c_str(), nullptr, 16)), {}, at};
      p.or_in = or_in;
      p.relative = relative;
      const std::string hex = one.substr(eq + 1);
      for (size_t i = 0; i + 8 <= hex.size(); i += 8)
        p.words.push_back(static_cast<u32>(std::strtoul(hex.substr(i, 8).c_str(), nullptr, 16)));
      list.push_back(std::move(p));
    }
    return list;
  }();
  const double now = static_cast<double>(Now()) / CPU_HZ;
  // SKIES_PEEK=@T:ADDR:N[;...] (tests): the N words at ADDR logged once at guest time T (@+T: after the start)
  struct Peek
  {
    u32 address, count;
    double at;
    bool relative, done = false;
  };
  static std::vector<Peek> peeks = [] {
    std::vector<Peek> list;
    const char* spec = std::getenv("SKIES_PEEK");
    for (std::string rest = spec ? spec : ""; !rest.empty();)
    {
      const size_t semi = rest.find(';');
      const std::string one = rest.substr(0, semi);
      rest = semi == std::string::npos ? "" : rest.substr(semi + 1);
      const size_t c1 = one.find(':'), c2 = one.find(':', c1 + 1);
      if (one.size() < 2 || one[0] != '@' || c1 == std::string::npos || c2 == std::string::npos)
        continue;
      const bool relative = one[1] == '+';
      list.push_back(Peek{static_cast<u32>(std::strtoul(one.substr(c1 + 1, c2 - c1 - 1).c_str(), nullptr, 16)),
                          static_cast<u32>(std::strtoul(one.c_str() + c2 + 1, nullptr, 0)),
                          std::strtod(one.c_str() + (relative ? 2 : 1), nullptr), relative});
    }
    return list;
  }();
  for (Peek& p : peeks)
  {
    if (p.done || now < (p.relative ? g_run_start_seconds + p.at : p.at))
      continue;
    p.done = true;
    for (u32 i = 0; i < p.count; i += 8)
    {
      std::string line;
      char word[16];
      for (u32 k = i; k < std::min(p.count, i + 8); ++k)
      {
        std::snprintf(word, sizeof(word), " %08x", Read32(p.address + 4 * k));
        line += word;
      }
      Log("[peek] %08x:%s (%.3f s)\n", p.address + 4 * i, line.c_str(), now);
    }
  }
  for (Poke& p : pokes)
  {
    if (p.at >= 0)
    {
      if (p.done || now < (p.relative ? g_run_start_seconds + p.at : p.at))
        continue;
      p.done = true;
      Log("[video] poke %08x (%zu words) at %.3f s guest\n", p.address, p.words.size(), now);
    }
    for (size_t i = 0; i < p.words.size(); ++i)
    {
      const u32 at = p.address + static_cast<u32>(4 * i);
      Write32(at, p.or_in ? Read32(at) | p.words[i] : p.words[i]);
    }
  }
}

#ifdef SKIES_STANDALONE_AURORA
static void ArmDrawLog(u64 frame);

namespace
{
// The frame end on the video thread: the 60 fps replay, the present
struct FrameEnd
{
  u64 frame;
  std::chrono::steady_clock::time_point wall;  // the copy's guest time on the throttle's clock
  InterpHandoff interp;
  u32 xfb, vi_xfb;  // for SKIES_INTERP_TRACE
  bool fast;        // the game at speed (menu.cpp), and
  bool unseen;      // another of its pictures shows in this field already
  bool held;        // HeldCut
};
bool HeldBattleCut();
bool s_cuts_anew = false;  // a state was loaded: its shot is no cut from the one before
// Some camera cuts of the cutscenes change more than the camera in the frame of its command. The camera's place shows a
// picture after its command; a file given back takes its models along at once, and an effect shows at once. So one picture of
// the old shot has no room (black), no people, or the next shot's sky, on the console too. That picture isn't shown, the one
// before stays for its time. The game patch notes the camera command it saw last (patches/game/cutscene.h, cs_shot.key,
// the same address on the three discs). SKIES_CUT_HOLD=0: as the game has it.
bool HeldCut()
{
  static const bool on = [] {
    const char* v = std::getenv("SKIES_CUT_HOLD");
    return !v || v[0] != '0';
  }();
  struct Cut
  {
    u32 key;
    u32 pictures;  // 1: the command's, the old shot's last; 2: the one after it, the new shot's first; 4: its second
  };
  static constexpr Cut CUTS[] = {
      {0x363AFD81, 1},  // me201a: the opening, the hall of the prince's ship
      {0xE9CC6063, 1},  // me250a, me298a: the wedding
      {0x2CE2F718, 1},  // me241a: a cockpit, then the evening sky
      {0x4DC00F9E, 3},  // me127b: the ship under water in the next room's fog, then that room without anything in it
      {0x4D97A984, 2},  // me106b: the new shot with the old lens
      // The old shot, but the next one's already: people gone or moved, the lens, the fog
      {0xE6090160, 1},  // me010a
      {0xEEC4014E, 1},  // me250a
      {0x33E24AC7, 1},  // me209a
      {0x412C1E92, 1},  // me230a
      {0xE06EE66D, 1},  // me232a
      {0x8AD3280C, 1},  // me205a
      {0xF9C84CF9, 1},  // me205a
      {0x3723D923, 1},  // me250a
      {0x7DE874EC, 1},  // me250a
      {0x505EB5DF, 1},  // me250a
      {0x83A9C1F9, 1},  // me204a
      {0x0423BF46, 1},  // me247a
      {0xFFF2A086, 1},  // me260a
      {0xB892D59F, 2},  // me123b
      {0x99E05FC7, 1},  // me111d
      {0x8ACF2063, 4},  // me244a
      {0x640320F5, 2},  // me109a
      {0x7BFFAEF5, 1},  // me130d
      {0x2E653D9A, 1},  // me243a
      {0xC0DED010, 2},  // me243a
      {0x8F1203B1, 2},  // me243a
      {0xEE01BFC7, 3},  // me028a
      {0x4373A2A4, 1},  // me201a
      {0x905CA5C9, 1},  // me243a
      {0x010D8764, 1},  // me243a
      {0x2B4E2FFD, 1},  // me018a
      {0x4924D9C0, 1},  // me260a
      {0xEBB682D5, 1},  // me122b
      {0xE2FC69C8, 1},  // me017h: the people and the fire gone
      {0xA8A00BE5, 1},  // me522a: the enemy ship gone
      {0x505D678C, 1},  // me215a: black
      {0xAE916B93, 1},  // me215a: with its row in cutscene_order.S
      {0xF5C5CC34, 1},  // me017c: a camera of one picture
      {0x7C1BA063, 1},  // me247a, me297a: the ship gone
      {0xFC540657, 1},  // me247a, me297a: the fleet gone
      {0x3E102E4D, 1},  // me250a: the man gone
      {0xA355934D, 1},  // me017h
      {0xBE5DEE7C, 1},  // me017i
      {0xC82AF18C, 1},  // me250a: everybody gone
      {0x205103D1, 1},  // me250a: the light gone
      {0x1744FA52, 1},  // me250a: everybody gone
      {0x16EAA063, 3},  // me250a: the lens, then a camera of one picture
      {0xF6242E50, 1},  // me250a
      {0xC75363DF, 1},  // me202a: the spyglass a picture early
      {0xF8BAA7B2, 1},  // me116c: the sky gone
      {0xD5CD1BA8, 1},  // me109e: the light a picture early
      {0xD7E06F67, 1},  // me204a
      {0x43238615, 1},  // me204a
      {0xB68D511D, 1},  // me204a: the ship gone
      {0x229750DB, 1},  // me017h
      {0xB9FB39F1, 1},  // me017h
      {0xAB576C44, 3},  // me017h: then the next one without its fires
      {0xCE094EBF, 1},  // me017h: the night a picture early
      {0x692B3936, 1},  // me017i
      {0x5743E246, 1},  // me017i
      {0x9AAE0616, 1},  // me017i
      {0x7EF49A73, 1},  // me017i
      {0x289924D3, 1},  // me017i: the night a picture early
      {0xB04A4344, 1},  // me243a
      {0x514BF0D8, 1},  // me243a
      {0x90DC49EB, 1},  // me215a: the light gone
      {0x4C18798C, 1},  // me215a: the light gone
      {0x1E708EA6, 1},  // me247a, me297a: the ship gone
      {0xEF638462, 1},  // me247a, me297a: the ships gone
      {0x0DAB2063, 1},  // me247a
      {0xF9BAEF87, 1},  // me250a: the windows black
      {0x15D3FAB5, 1},  // me299a: the ships gone
      {0x60AB2A07, 1},  // me299a: the explosion gone
      {0x8D38CBE2, 1},  // the same in Europe
      {0x7A1B1FBE, 1},  // me299a: the haze gone
      {0xD12FC431, 1},  // the same in Europe
      {0x350486D7, 1},  // me017i: the fires gone
      {0x6FA74447, 1},  // me013b: three ships gone
      {0xC81843A9, 1},  // me013b: a fire gone
      {0x01F9B4B3, 1},  // me013d: the smoke gone
      {0xF54FF04B, 1},  // me017h: a fire gone
      {0x80DFE825, 1},  // me017h: a fire gone
      {0x69A07839, 1},  // me017h: a fire gone
      {0x5F84FBAE, 1},  // me017h: a fire gone
      {0x5F32E95E, 1},  // me017h: a fire gone
      {0xFB599889, 1},  // me017h: the next fire
      {0xA7796D36, 1},  // me017h: a fire gone
      {0x6C11787F, 1},  // me017h: a fire gone
      {0x8E3DC503, 1},  // me017h: a fire gone
      {0xBDD93E65, 1},  // me017h: a fire gone
      {0x14D3774A, 1},  // me017h: a fire gone
      {0x61E2A063, 1},  // me017h: a fire gone
      {0x6DA9C91A, 1},  // me017h: a fire gone
      {0x82EAEDE7, 1},  // me017h: a fire gone
      {0xC36547D3, 1},  // me017h: a fire gone
      {0xD51FF35C, 1},  // me017h: a fire gone
      {0x0F782108, 1},  // me017h: a fire gone
      {0x45C971EB, 1},  // me017h: a fire gone
      {0xDFBAAE66, 1},  // me017h: the rays gone
      {0x5DADD90C, 1},  // me017h: a fire gone
      {0x95130D6B, 1},  // me017h: a fire gone
      {0xF21BEFD8, 1},  // me017h: the smoke gone, the next haze
      {0x35BF8D4C, 1},  // me017i: a fire gone
      {0x37911D25, 1},  // me017i: a fire gone
      {0x74070EDF, 1},  // me017i: a fire gone
      {0x6E422A9F, 1},  // me017i: a fire gone
      {0xDFD08D2C, 1},  // me017i: a fire gone
      {0x868AFD29, 1},  // me017i: a fire gone
      {0x4AE7311F, 1},  // me017i: a fire gone
      {0xE2E3E1D8, 1},  // me017i: a fire gone
      {0xA8A24F83, 1},  // me017i: a fire gone
      {0x13DDDC00, 1},  // me017i: a fire gone
      {0x351AA063, 1},  // me017i: a fire gone
      {0xBD8E5804, 1},  // me017i: a fire gone
      {0x0E667337, 1},  // me017i: a fire gone
      {0xB97BC6D2, 1},  // me017i: a fire gone
      {0x5C9A1A3F, 1},  // me017i: a fire gone
      {0xA83D314C, 1},  // me017i: Vyse and Aika gone
      {0xD25D4B2E, 1},  // me017i: the rays gone
      {0xB30F14E0, 1},  // me017i: a fire gone
      {0x3D367F88, 1},  // me017i: the haze gone
      {0x7A60A063, 1},  // me028c: the light gone
      {0x7F5DD0F7, 1},  // me109a: the light gone
      {0xABDF2063, 1},  // me247a: the small ships gone
      {0x4CA8B6F8, 1},  // me250a: the figure gone
      {0xB39562EA, 1},  // me116c: the room gone
      {0xB3103D18, 1},  // me215a: black
      {0x82D92063, 1},  // me246a: the light gone
      {0x25442063, 1},  // me209a: a small light gone
      {0x1972D863, 1},  // me099i: the ships gone
      {0x6B20365A, 1},  // me099i: the ships gone
      {0x022F27C8, 1},  // me099i: everybody gone
      {0x8C471CAD, 1},  // me249a: the rock gone
      {0x8BCC4F30, 1},  // me250a: the clouds gone
      {0x6DABAB91, 1},  // me250a: a light gone
      {0x3EB212C5, 1},  // me250a: a light gone
      {0xEFF6ED0F, 1},  // me250a: a light gone
      {0x10F21F7F, 1},  // me250a: a light gone
      {0x8BCD6245, 1},  // me130d: a light gone
      {0x2F133EEC, 1},  // me130d: the explosion gone
      {0x79C3FF73, 1},  // me250a: the haze gone
      {0xACBB8063, 1},  // me250a: the haze gone
      {0x1732E93D, 1},  // me250a: the haze gone
      {0xBA3B3ECE, 1},  // me242a: the next rock
      {0x15EEA063, 2},  // me250a: the new shot's clouds (its old effects: cutscene_order.S)
      // The new shot, but the old one's still: the lens, the fog, the light, an effect, the sky without the room
      {0xE2C23104, 2},  // me247a
      {0x0E68A063, 2},  // me247a, me297a
      {0xB55825BB, 2},  // me240a
      {0x53CE5A86, 2},  // me240a
      {0x57FD8C5E, 2},  // me131g
      {0x61A0E70D, 2},  // me243a
      {0xC943570D, 2},  // me107e
      {0x757F1A18, 2},  // me107e
      {0x2E858DD5, 2},  // me116a
      {0x3D5D0576, 2},  // me240a
      {0x31DB36B9, 2},  // me240a
      {0xC3053D65, 2},  // me240a
      {0x56B3B59F, 2},  // me243a
      {0xE12075D5, 2},  // me243a
      {0xA805E190, 2},  // me240a
      {0xBBCF7FAA, 2},  // me299a: the sky without the ship
      {0x7335C7FF, 2},  // me299a: the lens
      {0x72D770F2, 2},  // me299a: the ship a picture late
      {0x20D77A55, 2},  // me249a: the old sky
      {0xA261C34B, 2},  // me200a: the soldier's old pose
      {0x2626A063, 6},  // me130d: by day, then black and the light comes up
      {0xD74AB227, 4},  // me109a: the sandstorm is gone for a picture
      {0xAA281374, 6},  // me249a: the barrier's tower by day, then without the barrier
  };
  constexpr u32 SHOT_KEY = 0x80002BE0;
  static u32 s_last = 0;
  static u32 s_pictures = 0;  // still to hold
  const u32 key = Read32(WS_CONFIG) == 0x57534346 ? Read32(SHOT_KEY) : 0;
  if (s_cuts_anew)
    s_last = key, s_pictures = 0;
  s_pictures >>= 1;
  if (key != s_last)
  {
    for (const Cut& cut : CUTS)
      if (cut.key == key)
        s_pictures = cut.pictures;
  }
  s_last = key;
  const bool battle = HeldBattleCut();
  const bool scene = (s_pictures & 1) != 0;
  if (on)
  {
    g_in_use.held_scene += scene;
    g_in_use.held_battle += battle && !scene;
  }
  return on && (scene || battle);
}
// The battles have it too, where an attack or spell puts its fighters on their marks or back home: they stand there in the
// next picture, the camera follows one picture later. So one picture has the fighters gone from the old shot. That is so when
// the camera in charge changes in the frame after a fighter leapt (a mark set in the camera's own frame is right as it is).
bool HeldBattleCut()
{
  static const bool log = std::getenv("SKIES_CUT_LEAPS") != nullptr;
  constexpr u32 FIGHTERS = 14;
  constexpr float LEAP = 8.0f;  // farther than any fighter runs or falls in a frame
  static u32 s_camera = 0, s_object[FIGHTERS] = {};
  static float s_place[FIGHTERS][3] = {};
  static bool s_battle = false, s_leapt = false;
  const TuningDisc& disc = Tuning();
  const auto pointer = [](u32 address) {
    const u32 v = Read32(address);
    return v >= 0x80003000u && v < 0x817FFF00u && v % 4 == 0 ? v : 0u;
  };
  if (s_cuts_anew)
    s_battle = s_leapt = false;
  s_cuts_anew = false;
  if (Read32(disc.mode) != 7)
  {
    s_battle = false;
    return false;
  }
  const u32 camera = Read32(disc.battle_camera + 0x40);
  float farthest = 0;
  for (u32 i = 0; i < FIGHTERS; ++i)
  {
    const u32 task = pointer(disc.battle_camera - 0xA4 + 4 * i);
    const u32 object = task ? pointer(task + 0x24) : 0;
    float square = 0;
    for (u32 k = 0; k < 3; ++k)
    {
      const float at = object ? std::bit_cast<float>(Read32(object + 0x1C + 4 * k)) : 0.0f;
      square += (at - s_place[i][k]) * (at - s_place[i][k]);
      s_place[i][k] = at;
    }
    if (s_battle && object && object == s_object[i] && std::isfinite(square))
      farthest = std::max(farthest, std::sqrt(square));
    s_object[i] = object;
  }
  const bool changed = s_battle && camera != s_camera;
  if (log && (changed || farthest > 2.0f))
    Log("[video] battle camera %08x%s, farthest step %.1f\n", camera, changed ? " (new)" : "", farthest);
  const bool held = changed && s_leapt;
  s_battle = true;
  s_camera = camera;
  s_leapt = farthest > LEAP;
  return held;
}
// A battle at 3x or 4x draws up to 120 frames a second. The display takes one a field: the first to end in it is
// presented, the others end without a present (which waits for the display at more than its rate, and the game for it).
// SKIES_FAST_PRESENTS=1: every one, held as at normal speed (before).
bool FastPresentsAll()
{
  static const bool all = [] {
    const char* v = std::getenv("SKIES_FAST_PRESENTS");
    return v && v[0] == '1';
  }();
  return all;
}
u64 s_fields = 0;                  // VI fields (the game's thread)
u64 s_shown_field = UINT64_MAX;    // the one the last picture shown at speed ended in

// ---- FrameMode 2: pictures at the display's refresh rate ----------------------------------------
// Dusklight's way (src/dusk/game_clock.cpp, TwilitRealm/dusklight): the game runs at its own rate and
// each picture shows the game between its last two frames at the time the picture is shown, one frame
// behind. Each frame gets a show time (s_disp): its copy's guest time on the throttle's clock, the
// present delay (SchedulePresent's) and two VI fields, so the next frame is there before its time comes.
// A picture at time T between frame A's and frame B's show times is their blend at t = (T - A) / (B - A)
// (interp60.cpp InterpDisplayReplay, kept in one of the odd slots in turn); at or past the newest
// frame's time its real picture shows, once. Pictures come a refresh apart ([Skies] MaxFrameRate caps
// it), each made just before its time (DisplayLead) and presented at it, so the render worker holds at
// most one. Against FrameMode 1 the real frame shows a field later (16.7 ms): the price of any number of
// pictures between two frames. A frame end far after the last (a load, a pause) starts the timeline
// again. SKIES_DISPLAY_TRACE=1: each picture in the log; SKIES_DISPLAY_HZ=N: the display's rate taken as N
// (tests); SKIES_MAX_FPS=N overrides MaxFrameRate.
struct DisplayFrame
{
  u64 frame;
  std::chrono::steady_clock::time_point show;
  int slot;  // its real picture
};
std::deque<DisplayFrame> s_disp;
std::chrono::steady_clock::time_point s_disp_next = std::chrono::steady_clock::time_point::max();
std::chrono::steady_clock::time_point s_disp_last{};  // the last picture's time
u64 s_disp_real = UINT64_MAX;  // the frame whose real picture shows (none after an in-between)
u64 s_disp_count = 0;          // in-betweens made (their slot)
std::atomic<int> s_disp_cap{0};       // [Skies] MaxFrameRate (from the game's thread)
std::atomic<double> s_disp_hz{0.0};   // the rate in use (the menu's)
constexpr std::chrono::microseconds DISPLAY_BEHIND{33367};  // two VI fields

bool DisplayTrace()
{
  static const bool on = std::getenv("SKIES_DISPLAY_TRACE") != nullptr;
  return on;
}

#if defined(__ANDROID__)
// Android runs an app at 60 Hz on a faster screen unless it asks (the AYN Thor: 60 / 120): with FrameMode 2 the
// game's surface asks for the display's highest rate (Display.getSupportedModes over JNI, then
// ANativeWindow_setFrameRate, Android 11+, looked up at run time); 0 clears the request. Again whenever SDL's
// surface changes (a pause and resume makes a new one). Choreographer's measured period then follows.
float AndroidHighestRefresh()
{
  static float s_highest = -1.0f;
  if (s_highest >= 0.0f)
    return s_highest;
  s_highest = 0.0f;
  JNIEnv* env = static_cast<JNIEnv*>(SDL_GetAndroidJNIEnv());
  jobject activity = static_cast<jobject>(SDL_GetAndroidActivity());
  if (!env || !activity)
    return s_highest;
  const auto call = [&](jobject object, const char* name, const char* signature) -> jobject {
    if (!object)
      return nullptr;
    jclass cls = env->GetObjectClass(object);
    jmethodID method = env->GetMethodID(cls, name, signature);
    jobject result = method ? env->CallObjectMethod(object, method) : nullptr;
    env->DeleteLocalRef(cls);
    if (env->ExceptionCheck())
    {
      env->ExceptionClear();
      return nullptr;
    }
    return result;
  };
  jobject manager = call(activity, "getWindowManager", "()Landroid/view/WindowManager;");
  jobject display = call(manager, "getDefaultDisplay", "()Landroid/view/Display;");
  auto modes = static_cast<jobjectArray>(call(display, "getSupportedModes", "()[Landroid/view/Display$Mode;"));
  if (modes)
  {
    const jsize count = env->GetArrayLength(modes);
    for (jsize i = 0; i < count; ++i)
    {
      jobject mode = env->GetObjectArrayElement(modes, i);
      jclass cls = env->GetObjectClass(mode);
      if (jmethodID rate = env->GetMethodID(cls, "getRefreshRate", "()F"))
        s_highest = std::max(s_highest, env->CallFloatMethod(mode, rate));
      env->DeleteLocalRef(cls);
      env->DeleteLocalRef(mode);
    }
    env->DeleteLocalRef(modes);
  }
  if (env->ExceptionCheck())
    env->ExceptionClear();
  for (jobject o : {display, manager, activity})
  {
    if (o)
      env->DeleteLocalRef(o);
  }
  Log("[video] the display's highest refresh rate: %.1f Hz\n", s_highest);
  return s_highest;
}

void AndroidRequestFrameRate(bool high)
{
  using SetFrameRate = int32_t (*)(ANativeWindow*, float, int8_t);
  // (through libandroid's handle: RTLD_DEFAULT doesn't reach it from the app's linker namespace)
  static const auto s_set = [] {
    void* android = dlopen("libandroid.so", RTLD_NOW | RTLD_NOLOAD);
    if (!android)
      android = dlopen("libandroid.so", RTLD_NOW);
    return reinterpret_cast<SetFrameRate>(android ? dlsym(android, "ANativeWindow_setFrameRate") : nullptr);
  }();
  static ANativeWindow* s_window = nullptr;
  static float s_applied = -1.0f;
  SDL_Window* sdl = MainWindow();
  auto* window = sdl ? static_cast<ANativeWindow*>(SDL_GetPointerProperty(SDL_GetWindowProperties(sdl),
                                                                          SDL_PROP_WINDOW_ANDROID_WINDOW_POINTER, nullptr))
                     : nullptr;
  static bool s_reported = false;
  if ((!s_set || !window) && high && !s_reported)
  {
    s_reported = true;
    Log("[video] can't ask for a refresh rate: %s\n", !s_set ? "no ANativeWindow_setFrameRate (Android 11+)" : "no window");
  }
  if (!s_set)
    return;
  const float rate = high ? AndroidHighestRefresh() : 0.0f;
  if (!window || (window == s_window && rate == s_applied))
    return;
  const int32_t result = s_set(window, rate, 0 /* ANATIVEWINDOW_FRAME_RATE_COMPATIBILITY_DEFAULT */);
  Log("[video] asked for %.1f Hz (%s): %d\n", rate, rate > 0.0f ? "Display refresh" : "the default", result);
  s_window = window;
  s_applied = rate;
}
#endif

// A refresh, from the display (SDL's mode or the clock's measure on the desktop, Choreographer's period on Android), at
// most [Skies] MaxFrameRate; looked at again every second (the window may move to another display)
std::chrono::nanoseconds DisplayPeriod()
{
  static std::chrono::steady_clock::time_point s_checked{};
  static double s_hz = 60.0;
  const auto now = std::chrono::steady_clock::now();
  if (now - s_checked > std::chrono::seconds(1))
  {
    s_checked = now;
    double hz = 0.0;
#if defined(__ANDROID__)
    AndroidRequestFrameRate(true);
    const s64 period = s_grid.Period();
    if (period > 0)
      hz = 1e9 / static_cast<double>(period);
    // Choreographer's measure wanders (118.8-119.6 on the Thor's 120): the mode's own rate when it is near it, so
    // the pictures don't slip a refresh every second
    const double highest = AndroidHighestRefresh();
    if (highest > 0.0 && std::abs(hz - highest) < highest * 0.05)
      hz = highest;
    else if (std::abs(hz - 60.0) < 3.0)
      hz = 60.0;
#else
    if (SDL_Window* window = MainWindow())
    {
      const SDL_DisplayID display = SDL_GetDisplayForWindow(window);
      const SDL_DisplayMode* mode = display ? SDL_GetCurrentDisplayMode(display) : nullptr;
      if (mode && mode->refresh_rate > 1.0f)
        hz = mode->refresh_rate;
    }
#endif
    static const int s_env_cap = [] {
      const char* v = std::getenv("SKIES_MAX_FPS");
      return v ? std::atoi(v) : -1;
    }();
    const int cap = s_env_cap >= 0 ? s_env_cap : s_disp_cap.load(std::memory_order_relaxed);
    static const double s_env_hz = [] {  // tests: the display's rate as given
      const char* v = std::getenv("SKIES_DISPLAY_HZ");
      return v ? std::atof(v) : 0.0;
    }();
    if (s_env_hz > 0.0)
      hz = s_env_hz;
    if (hz < 30.0)
      hz = 60.0;  // unknown
    if (cap >= 30 && hz > cap)
      hz = cap;
#if !defined(__ANDROID__)
    // With the screen's own clock (screen_clock.h) the rate it measured, or a whole part of it under MaxFrameRate: the
    // mode's is rounded, and Xwayland makes one up (a Steam Deck's 59.998 Hz reads 59.81). Each time the two are a refresh
    // apart a picture repeats, and SnapToRefresh has to choose its place again. Only while the pictures have their place
    // between two refreshes: the right rate alone could keep them at a refresh's edge for minutes.
    const s64 refresh = s_screen_fits.load(std::memory_order_relaxed) && s_env_hz <= 0.0 ? ScreenPeriod() : 0;
    bool measured = false;
    if (refresh > 0)
    {
      const double screen = 1e9 / static_cast<double>(refresh);
      const double part = screen / std::max(1.0, std::round(screen / hz));
      measured = std::abs(part - hz) < 1.0;
      if (measured)
        hz = part;
    }
    static bool s_measured = false;
    if (measured != s_measured)
      Log("[video] Display refresh takes the %s: %.3f Hz\n", measured ? "screen's measured rate" : "mode's rate", hz);
    s_measured = measured;
#endif
    if (std::abs(hz - s_hz) > 1.0)
      Log("[video] the display's rate: %.2f Hz\n", hz);
    s_hz = hz;
  }
  // Every `s_every` refreshes when the in-betweens of all of them don't fit (interp60.cpp's measure): a
  // whole number, so each picture still lands on a refresh. More often again after a second with room
  // (90%): the first frames after a load or a scene change cost more.
  static int s_every = 1;
  static int s_room = 0;  // checks in a row with room for more pictures
  static std::chrono::steady_clock::time_point s_every_checked{};
  if (now - s_every_checked > std::chrono::milliseconds(250))
  {
    s_every_checked = now;
    const double allowed = InterpDisplayAllowed();
    const double per_frame = DISPLAY_BEHIND.count() * 1e-6 * s_hz;  // refreshes in a 30 fps frame
    const auto needed = [&](int every) { return per_frame / every - 1.0; };
    int every = s_every;
    while (every < 8 && needed(every) > allowed)
      ++every;
    s_room = every > 1 && needed(every - 1) <= allowed * 0.9 ? s_room + 1 : 0;
    if (s_room >= 4)
    {
      --every;
      s_room = 0;
    }
    if (every != s_every || s_disp_hz.load(std::memory_order_relaxed) == 0.0)
      Log("[video] pictures at %.2f Hz (every %d refresh%s; %.1f in-betweens a frame fit)\n", s_hz / every, every,
          every == 1 ? "" : "es", allowed);
    s_every = every;
    s_disp_hz.store(s_hz / every, std::memory_order_relaxed);
  }
  return std::chrono::nanoseconds(static_cast<s64>(1e9 * s_every / s_hz));
}

// How long before its time a picture is made: its replay and present call before the render worker needs it
std::chrono::nanoseconds DisplayLead(std::chrono::nanoseconds period)
{
  return std::min<std::chrono::nanoseconds>(period * 6 / 10, std::chrono::milliseconds(6));
}

void DisplayClear()
{
  s_disp.clear();
  s_disp_next = std::chrono::steady_clock::time_point::max();
  s_disp_real = UINT64_MAX;
}

void DisplayPresentAt(std::chrono::steady_clock::time_point at, int slot)
{
  s64 ns = std::chrono::duration_cast<std::chrono::nanoseconds>(at.time_since_epoch()).count();
  ns = SnapToRefresh(ns);
  aurora_backend_set_present_time(ns);
  Present(slot);
  CountPicture();
  s_disp_last = at;
}

void DisplayTickNow()
{
  const auto period = DisplayPeriod();
  const auto now = std::chrono::steady_clock::now();
  if (s_disp.empty())
  {
    s_disp_next = std::chrono::steady_clock::time_point::max();
    return;
  }
  auto at = s_disp_next;
  if (at + period < now)
    at = now + DisplayLead(period);  // behind (a long item, a hitch): again from now
  // The frames around `at`: `to` the first shown after it
  size_t to = 0;
  while (to < s_disp.size() && s_disp[to].show <= at)
    ++to;
  int slot = -1;
  u64 real = UINT64_MAX;
  u64 shown = 0;  // the frame the picture leads up to (the trace's)
  int why = 0;    // the replay's result (the trace's)
  float t = 1.0f;
  if (to == 0 || to == s_disp.size())
  {
    // Before the oldest frame's time, or at or past the newest's: that real picture
    const DisplayFrame& f = to == 0 ? s_disp.front() : s_disp.back();
    if (s_disp_real != f.frame)
    {
      slot = f.slot;
      real = f.frame;
    }
  }
  else
  {
    const DisplayFrame& a = s_disp[to - 1];
    const DisplayFrame& b = s_disp[to];
    t = static_cast<float>(std::chrono::duration<double>(at - a.show).count() /
                           std::chrono::duration<double>(b.show - a.show).count());
    const int in_between = static_cast<int>(s_disp_count % 4) * 2 + 1;
    shown = b.frame;
    why = b.frame == a.frame + 1 ? InterpDisplayReplay(b.frame, t, in_between) : -5;
    if (why == 1)
    {
      slot = in_between;
      ++s_disp_count;
    }
    else
    {
      // No blend (a scene change, the replay not ready yet): the nearer real picture
      const DisplayFrame& f = t < 0.5f ? a : b;
      if (s_disp_real != f.frame)
      {
        slot = f.slot;
        real = f.frame;
      }
    }
    // Frames before `a` are done with
    while (s_disp.front().frame < a.frame)
      s_disp.pop_front();
    InterpDisplayDrop(s_disp.front().frame);
  }
  if (DisplayTrace() && why != 1 && why != 0)
    Log("[display-trace] no in-between at %+.2f ms (frame %llu, t %.3f): %d%s\n",
        std::chrono::duration<double, std::milli>(at - now).count(), static_cast<unsigned long long>(shown), t, why,
        slot < 0 ? ", nothing presented" : "");
  if (slot >= 0)
  {
    if (DisplayTrace())
      Log("[display-trace] picture at %+.2f ms: %s (frame %llu, t %.3f, slot %d)\n",
          std::chrono::duration<double, std::milli>(at - now).count(), real != UINT64_MAX ? "real" : "in-between",
          static_cast<unsigned long long>(real != UINT64_MAX ? real : shown), t, slot);
    // Display refresh can replay one guest frame several times. Keep each requested
    // picture separately so a bad intermediate blend cannot be hidden by a later one.
    const u64 picture = real != UINT64_MAX ? real : shown;
    const bool dump = !s_dump_dir.empty() && DumpWanted(picture);
    if (dump)
    {
      aurora_backend_synchronize();
      aurora_request_framebuffer_readback();
    }
    DisplayPresentAt(at, slot);
    if (dump)
    {
      char suffix[48] = {};
      if (real == UINT64_MAX)
        std::snprintf(suffix, sizeof(suffix), "-interp-%llu", static_cast<unsigned long long>(s_disp_count));
      DumpFrame(picture, suffix);
    }
    s_disp_real = real;
    s_disp_next = at + period;
  }
  else if (to == s_disp.size())
  {
    // The newest real picture shows: nothing until the next frame end
    s_disp_next = std::chrono::steady_clock::time_point::max();
  }
  else
  {
    s_disp_next = at + period;
  }
}

std::atomic<u32> s_render_size{0};  // the EFB's size in pixels, width << 16 | height (the menu's Resolution row)

void FrameEndVideo(const FrameEnd& end)
{
#if !defined(__ANDROID__)
  FollowScreenCheck();
#endif
  {
    u32 width = 0, height = 0;
    AuroraGetRenderSize(&width, &height);
    s_render_size.store((std::min(width, 0xFFFFu) << 16) | std::min(height, 0xFFFFu), std::memory_order_relaxed);
  }
  if ((end.frame % 600) == 1)
    HdTexturesLog();
  ArmDrawLog(end.frame);
  if (end.held)
  {
    Log("[video] frame %llu not shown: half of the next shot is in it\n", static_cast<unsigned long long>(end.frame));
    InterpSkipVideo(end.interp);
    aurora_backend_set_present_time(-1);  // (recompcore-gxruntime-unseen-frames.patch)
    Present(-1);
    return;
  }
  // How far behind the throttle's clock the copy came (unthrottled runs have none)
  const double late_ms =
      end.wall.time_since_epoch().count() == 0
          ? 0.0
          : std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - end.wall).count();
  // FrameMode 2: the real picture kept here, its show time on the timeline (DisplayTickNow presents)
  if (end.interp.display)
  {
    if (InterpFrameEndVideo(end.interp, RealSlot(end.frame), end.frame, late_ms) >= 0 &&
        end.wall.time_since_epoch().count() != 0)
    {
      const double delay = std::max(PresentDelay(end.wall), 0.0);
      auto show = end.wall + std::chrono::microseconds(static_cast<s64>(delay * 1000)) + DISPLAY_BEHIND;
      if (!s_disp.empty() && show - s_disp.back().show > std::chrono::milliseconds(250))
      {
        DisplayClear();  // a load or a pause: no blend across it
        InterpDisplayDrop(end.frame);
      }
      if (!s_disp.empty() && show <= s_disp.back().show)
        show = s_disp.back().show + std::chrono::milliseconds(1);
      s_disp.push_back(DisplayFrame{end.frame, show, RealSlot(end.frame)});
      while (s_disp.size() > 4)
        s_disp.pop_front();
      if (s_disp_next == std::chrono::steady_clock::time_point::max())
      {
        // Pictures again: on the last one's refresh grid if it is recent, else from the first frame's time
        const auto period = DisplayPeriod();
        const auto now = std::chrono::steady_clock::now();
        auto next = s_disp_last + period;
        if (s_disp_last.time_since_epoch().count() == 0 || next + std::chrono::milliseconds(100) < now)
          next = std::max(s_disp.front().show, now + DisplayLead(period));
        while (next < now)
          next += period;
        s_disp_next = next;
      }
      s_retrace_presents = false;
      s_shown.clear();
      return;
    }
    DisplayClear();  // not fitting (presented as at 30 fps) or unthrottled
  }
  else if (!s_disp.empty())
  {
    DisplayClear();
  }
#if defined(__ANDROID__)
  if (!end.interp.display)
    AndroidRequestFrameRate(false);  // (once: it returns when nothing changed)
#endif
  // 60 fps: the real picture kept here, the in-between one by the replay after the frame's tokens
  // (ReplayVideo), both presented from the retraces

  // Optional catch-up for fixed 60 Hz only. Keep normal history rotation and present the real picture.
  static const int late_limit = [] {
    const char* v = std::getenv("SKIES_LATE_MS");
    return v ? std::atoi(v) : 0;
  }();
  const bool late = late_limit > 0 && end.interp.wanted && !end.interp.display &&
                    end.wall.time_since_epoch().count() && !DumpWanted(end.frame) &&
                    std::chrono::steady_clock::now() - end.wall > std::chrono::milliseconds(late_limit);
  if (late && InterpTrace())
    Log("[late] real only %llu\n", static_cast<unsigned long long>(end.frame));
  if (!end.interp.display && InterpFrameEndVideo(end.interp, RealSlot(end.frame), end.frame, late_ms, late) >= 0)
  {
    s_shown.push_back(Shown{end.xfb, end.frame, false, 0, end.wall});
    if (InterpTrace())
      Log("[interp-trace] frame %llu end: xfb %08x; VI shows %08x; at %.3f ms\n",
          static_cast<unsigned long long>(end.frame), end.xfb, end.vi_xfb,
          static_cast<double>(end.interp.cycles) * 1000.0 / CPU_HZ);
    while (s_shown.size() > 3)
      s_shown.pop_front();
    s_retrace_presents = true;
    return;
  }
  s_retrace_presents = false;
  s_shown.clear();
  const bool dump = DumpWanted(end.frame);
  if (dump)
  {
    // As ReplayVideo: the readback goes with the next submitted present, so the frame before (still
    // queued when presents are scheduled, as on Android) must be out first, or its picture gets this
    // frame's number
    aurora_backend_synchronize();
    aurora_request_framebuffer_readback();
  }
  // Behind the clock the fields come closer together than the display's
  static std::chrono::steady_clock::time_point s_last_shown{};
  const auto ended = std::chrono::steady_clock::now();
  const bool behind = end.fast && ended - end.wall > std::chrono::milliseconds(8) &&
                      ended - s_last_shown < std::chrono::milliseconds(12);
  if (!dump && (end.unseen || behind))
  {
    aurora_backend_set_present_time(-1);  // (recompcore-gxruntime-unseen-frames.patch)
    Present(-1);
    return;
  }
  s_last_shown = ended;
  SchedulePresent(end.wall, end.fast);
  if (PacingOn())
  {
    const auto now = std::chrono::steady_clock::now();
    static PacingWindow drains;
    PacingAdd(drains, s_drain_ms, "present-drain", "in drains per frame", 2.0, 8.0);
    s_drain_ms = 0;
    static PacingWindow call;
    Present(-1);
    PacingAdd(call, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - now).count(),
              "present-call", "in aurora_backend_present", 2.0, 8.0);
  }
  else
    Present(-1);
  CountPicture();
  if (dump)
    DumpFrame(end.frame, "");
}

// The frame's 60 fps replay (interp60.cpp), after the copy and the next frame's tokens
bool ReplayVideo()  // whether an in-between was made
{
  const int kept = InterpReplayVideo();
  if (!s_disp.empty())
    return kept == 1;  // FrameMode 2: the frame joined the timeline's
  if (kept == 1 && !s_shown.empty())
    s_shown.back().interp = true;
  if (InterpTrace() && kept >= 0 && !s_shown.empty())
    Log("[interp-trace] frame %llu replayed: %s\n", static_cast<unsigned long long>(s_shown.back().frame),
        kept == 1 ? "in-between kept" : "no in-between");
  return kept == 1;
}
}  // namespace
#endif

namespace
{
std::chrono::steady_clock::time_point DisplayDue()
{
#ifdef SKIES_STANDALONE_AURORA
  if (s_disp_next == std::chrono::steady_clock::time_point::max())
    return s_disp_next;
  return s_disp_next - DisplayLead(DisplayPeriod());
#else
  return std::chrono::steady_clock::time_point::max();
#endif
}

void DisplayTick()
{
#ifdef SKIES_STANDALONE_AURORA
  if (std::chrono::steady_clock::now() >= DisplayDue())
    DisplayTickNow();
#endif
}
}  // namespace

bool VideoRenderSize(u32* width, u32* height)
{
#ifdef SKIES_STANDALONE_AURORA
  const u32 size = s_render_size.load(std::memory_order_relaxed);
  *width = size >> 16;
  *height = size & 0xFFFF;
  return size != 0;
#else
  *width = *height = 0;
  return false;
#endif
}

double VideoDisplayHz()
{
#ifdef SKIES_STANDALONE_AURORA
  return s_disp_hz.load(std::memory_order_relaxed);
#else
  return 0.0;
#endif
}

void VideoFrameEnd()
{
  ++s_frames;
  // The renderer's crash safeguard (main.cpp) counts this process's frames: s_frames jumps to a state's own count
  static u64 s_frames_here = 0;
#ifdef SKIES_STANDALONE_AURORA
  static bool s_proven = false;
  if (!s_proven && s_pictures_out.load(std::memory_order_relaxed) >= PICTURES_PROVE)
  {
    s_proven = true;
    if (s_frames_here < 300)
      GpuStartApi(VideoRendererName());
  }
#endif
  if (++s_frames_here == 300)
    GpuStartSurvived();
  ApplyPokes();
  CheatsApply();
  MenuVideoFrame();
  DiPicture();
  // SKIES_SOUND_TRACE: the game drew nothing for a while (it waits for the disc)
  static const bool s_trace = std::getenv("SKIES_SOUND_TRACE") != nullptr;
  if (s_trace)
  {
    static u64 s_last_frame = Now();
    if (Now() - s_last_frame > CPU_HZ / 19)
      Log("[still] %.0f ms to %.3f s\n", static_cast<double>(Now() - s_last_frame) * 1000 / CPU_HZ, static_cast<double>(Now()) / CPU_HZ);
    s_last_frame = Now();
  }
  if ((s_frames % 600) == 1)
    Log("[video] frame %llu at %.2f s guest\n", static_cast<unsigned long long>(s_frames),
        static_cast<double>(Now()) / CPU_HZ);
#ifdef SKIES_STANDALONE_AURORA
  if (!s_active)
    return;
  ApplyTestResize();
  {
    const auto input = VideoInputLock();
    MenuApplyGame();
    // (the open menu names the controller's buttons; without them the last picture of it stays)
    if (const auto pads = PadsUnlessBusy(); pads.owns_lock())
      MenuFrame();
  }
  ApplyPresentRect();
  // The previous frame's replay first, if no token or retrace came since
  PostDeferred();
  FrameEnd end{s_frames, WallForGuest(Now()), InterpFrameEndGame(), GpuXfbCopyAddress(),
               ViXfbAddress() & 0x01FFFFFF, false, false, HeldCut()};
  end.fast = MenuInterpHeld() && Throttled() && !FastPresentsAll();
  end.unseen = end.fast && s_shown_field == s_fields;
  if (!end.unseen)
    s_shown_field = s_fields;
  s_retrace_presents_wanted = end.interp.wanted && !end.interp.display;
  // (60 pictures in a row: a load leaves 60 fps for a few)
  static u32 s_plain = 0;
  s_plain = end.interp.wanted || end.interp.display ? 0 : s_plain + 1;
  s_screen_plain.store(s_plain > 60, std::memory_order_relaxed);
  static const SettingHeld s_cap_held{};
  s_disp_cap.store(SettingGet(SettingFile::Main, "Skies", "MaxFrameRate", 0, s_cap_held), std::memory_order_relaxed);
  if (PictureLogOn())
    VideoPost([end, posted = std::chrono::steady_clock::now(), game_ms = Now() * 1000 / CPU_HZ,
               waited = VideoWaited()] {
      const auto begun = std::chrono::steady_clock::now();
      FrameEndVideo(end);
      const AuroraStats* stats = aurora_get_stats();
      const aurora::texture::ReplacementStats pack = aurora::texture::replacement_stats();
      PictureAdd({'C',
                  {Micros(end.wall), Micros(posted), Micros(begun), Micros(std::chrono::steady_clock::now())},
                  {end.frame, game_ms,
                   static_cast<u64>(std::chrono::duration_cast<std::chrono::microseconds>(waited).count()),
                   (u64{stats->createdPipelines} << 32) | stats->queuedPipelines, pack.loaded,
                   static_cast<u64>(pack.uploadMsTotal * 1000)}});
    });
  else if (LateTrace())
    VideoPost([end, posted = std::chrono::steady_clock::now()] {
      const auto begun = std::chrono::steady_clock::now();
      FrameEndVideo(end);
      LateTraceLine("copy", end.wall, posted, begun, -1.0);
    });
  else
    VideoPost([end] { FrameEndVideo(end); });
  if (end.interp.wanted && !end.interp.display)  // (FrameMode 2: the timeline's at the frame end)
    VideoPostDeferred([wall = end.wall] {
      const auto begun = std::chrono::steady_clock::now();
      const bool made = ReplayVideo();
      if (PictureLogOn())
        PictureAdd({'R', {Micros(wall), 0, Micros(begun), Micros(std::chrono::steady_clock::now())}, {made, 0, 0, 0, 0, 0}});
      if (LateTrace())
        LateTraceLine("replay", wall, begun, begun, -1.0);
    });
  // At most a frame ahead of the video thread: this frame end posted, the previous one done
  if (s_threaded)
  {
    UpdateSpin();
    WaitDone(s_previous_frame_end, 1);
    std::lock_guard lock(s_queue_mutex);
    s_previous_frame_end = s_posted;
  }
  if (VideoStats() && (s_frames % 600) == 0)
  {
    static std::chrono::steady_clock::time_point s_last_wall = std::chrono::steady_clock::now();
    static std::chrono::steady_clock::duration s_last_busy{}, s_last_present{}, s_last_waited[3]{};
    const auto now = std::chrono::steady_clock::now();
    const auto ms = [](std::chrono::steady_clock::duration d) {
      return std::chrono::duration<double, std::milli>(d).count() / 600;
    };
    Log("[video-stats] ms per frame: wall %.2f; the game's thread waited %.2f at tokens, %.2f at frame "
        "ends, %.2f on a full queue; the video thread worked %.2f (%.2f in present calls)\n",
        ms(now - s_last_wall), ms(s_waited[0] - s_last_waited[0]), ms(s_waited[1] - s_last_waited[1]),
        ms(s_waited[2] - s_last_waited[2]), ms(VideoBusy() - s_last_busy),
        ms(VideoPresentTime() - s_last_present));
    Log("[video-stats] arrays about to change: %u, waited for %u\n", s_array_fences, s_array_waits);
    s_array_fences = s_array_waits = 0;
    s_last_wall = now;
    s_last_busy = VideoBusy();
    s_last_present = VideoPresentTime();
    std::copy(std::begin(s_waited), std::end(s_waited), std::begin(s_last_waited));  // (s_waited counts on: VideoWaited)
  }
  if (VideoQuitRequested())
    RequestQuit();
#endif
}

// The EFB copies Aurora holds (the picture the game copied to a texture lives on the GPU only,
// the memory under it is zeroed: hw_gpu.cpp MarkEfbCopy), read back into the state; a load hands
// them back once the rest is in place (VideoRestoreCopies).
static std::vector<u8> s_loaded_copies;

#ifdef SKIES_STANDALONE_AURORA
// SKIES_DRAW_LOG_FRAME=N: Aurora's draw log for frame N only (run with SKIES_DRAIN=0 so the
// frame's commands are parsed before the switch). Set at each frame end, and after a state load.
static void ArmDrawLog(u64 frame)
{
  static const u64 log_frame = [] {
    const char* v = std::getenv("SKIES_DRAW_LOG_FRAME");
    return v ? std::strtoull(v, nullptr, 0) : 0ull;
  }();
  if (log_frame != 0)
  {
    aurora_backend_drain_if_over(0);
    aurora_debug_draw_log = frame + 1 == log_frame;
  }
}
#endif

void VideoDoState(StateIO& p)
{
  p.Do(s_frames);  // the frame dumps' numbers
  std::vector<u8> copies;
#ifdef SKIES_STANDALONE_AURORA
  if (!p.Reading() && p.with_gpu && s_active)
  {
    // Aurora caught up with the stream, then the copies read back there
    VideoSync([&copies] {
      const u32 count = aurora_backend_copies_snapshot(
          g_ram, RAM_SIZE,
          [](const void* data, u32 size, void* user) {
            const u8* bytes = static_cast<const u8*>(data);
            static_cast<std::vector<u8>*>(user)->assign(bytes, bytes + size);
          },
          &copies);
      Log("[video] state: %u EFB copies (%.1f MB)\n", count, copies.size() / 1048576.0);
    });
  }
#endif
  p.Do(copies);
  if (p.Reading())
    s_loaded_copies = std::move(copies);
}

// A Dolphin state's EFB copies: its texture cache's (TextureCacheBase::DoState: each entry's
// texels as an RGBA8 / BGRA8 texture at the internal resolution, its guest address, base format and
// copy size), rebuilt in Aurora once the rest is in place (fork 0047). Its XFB copies aren't: the
// display copy is presented here, not kept.
struct DolphinCopy
{
  u32 offset, format, logical_width, logical_height, width, height;
  std::vector<u8> rgba;
};
static std::vector<DolphinCopy> s_dolphin_copies;

void VideoFromDolphin(const DolphinState& d)
{
  s_frames = d.U("video/presenter/frame_count");
  // An empty snapshot: the copies of the run before the load go
  s_loaded_copies.assign(8, 0);
  const u32 magic = 0x53504F43;  // "COPS"
  std::memcpy(s_loaded_copies.data(), &magic, 4);
  // Built apart and kept only once every entry parsed: a state that throws partway (DolphinStateApply
  // fails, state.cpp restores its backup) must not leave copies for the next load's VideoStateLoaded
  s_dolphin_copies.clear();
  std::vector<DolphinCopy> copies;
  const u64 count = d.U("video/texture_cache/entry_count");
  for (u64 i = 0; i < count; ++i)
  {
    const std::string at = "video/texture_cache/entry[" + std::to_string(i) + "]/";
    if (!d.Bool(at + "is_efb_copy") || d.Bool(at + "is_xfb_copy"))
      continue;
    // TextureConfig: width, height, levels, layers, samples, format (AbstractTextureFormat:
    // RGBA8 = 0, BGRA8 = 1)
    u32 config[8];
    d.Array(at + "config", config, 8);
    const u32 width = config[0], height = config[1], format = config[5];
    const std::span<const u8> texels = d.Bytes(at + "data/data");
    if (format > 1 || width == 0 || height == 0 || texels.size() < static_cast<size_t>(width) * height * 4)
    {
      Log("[video] state: EFB copy %llu skipped (texture format %u, %ux%u)\n",
          static_cast<unsigned long long>(i), format, width, height);
      continue;
    }
    DolphinCopy copy{static_cast<u32>(d.U(at + "addr")) & 0x01FFFFFF,
                     static_cast<u32>(d.U(at + "format_texfmt")),
                     static_cast<u32>(d.U(at + "native_width")),
                     static_cast<u32>(d.U(at + "native_height")),
                     width,
                     height,
                     std::vector<u8>(texels.begin(), texels.begin() + static_cast<long>(width) * height * 4)};
    if (format == 1)
    {
      for (size_t k = 0; k + 3 < copy.rgba.size(); k += 4)
        std::swap(copy.rgba[k], copy.rgba[k + 2]);
    }
    copies.push_back(std::move(copy));
  }
  s_dolphin_copies = std::move(copies);
}

static void RestoreFrame(bool overlap)
{
  InterpReset();
#ifdef SKIES_STANDALONE_AURORA
  if (s_active)
  {
    const u64 frame = s_frames;
    auto restore = [frame] {
      InterpResetVideo();
      s_shown.clear();
      DisplayClear();
      if (!s_loaded_copies.empty())
      {
        const int count = restore_disposable(g_ram, RAM_SIZE, s_loaded_copies.data(),
                                                        static_cast<u32>(s_loaded_copies.size()));
        Log("[video] state: %d EFB copies restored\n", count);
      }
      int converted = 0;
      for (const DolphinCopy& c : s_dolphin_copies)
        converted += aurora_backend_copy_restore_rgba(g_ram, RAM_SIZE, c.offset, c.format, c.logical_width,
                                                      c.logical_height, c.width, c.height, c.rgba.data());
      if (!s_dolphin_copies.empty())
        Log("[video] state: %d of the Dolphin build's %zu EFB copies rebuilt\n", converted,
            s_dolphin_copies.size());
      ArmDrawLog(frame);
    };
    if (overlap && s_threaded)
    {
      PostDeferred();
      FlushStage();
      VideoItem item;
      item.work = restore;
      const auto ticket = Push(std::move(item));
      // Both consumers only read guest RAM. Do not resume guest execution or
      // release the copy vectors until the same queue item has completed.
      try { DiscAdoptGuestFst(); }
      catch (...) { WaitDone(ticket, 1); throw; }
      WaitDone(ticket, 1);
    }
    else
    {
      VideoSync(restore);
    }

  }
#endif
  s_loaded_copies = {};
  s_dolphin_copies = {};
}

#ifdef SKIES_STANDALONE_AURORA
namespace
{
// A VI field on the video thread, with 60 fps on: the in-between picture, then the real one
void RetraceVideo(std::chrono::steady_clock::time_point wall)
{
  if (!s_retrace_presents)
    return;
  // The newest frame (a frame done in less than two fields gives up its real picture to the next)
  if (s_shown.empty())
    return;
  Shown* current = &s_shown.back();
  ++current->retraces;
  if (current->retraces == 3)
    current->third = wall;
  if (current->retraces > 2 && InterpTrace())
    Log("[interp-trace] retrace %u of frame %llu: held\n", current->retraces,
        static_cast<unsigned long long>(current->frame));
  bool interp;
  if (current->retraces == 1)
    interp = current->interp;
  else if (current->retraces == 2 && current->interp && !current->recovered)
    interp = false;
  else
    return;  // the real picture shows already
  if (InterpTrace())
    Log("[interp-trace] retrace %u of frame %llu: %s (slot %d)\n", current->retraces,
        static_cast<unsigned long long>(current->frame), interp ? "in-between" : "real",
        RealSlot(current->frame) + (interp ? 1 : 0));
  const bool dump = DumpWanted(current->frame);
  if (dump)
  {
    // The readback goes with the next submitted present: none may be queued before this one
    aurora_backend_synchronize();
    aurora_request_framebuffer_readback();
  }
  // Fixed-rate interpolation only. If a copy barely missed the third field,
  // use that field's unused deadline for its blend and this one for its real picture.
  // SKIES_INTERP_RECOVER_FIELD=0 turns it off.
  static const bool recover = [] {
    const char* value = std::getenv("SKIES_INTERP_RECOVER_FIELD");
    return !value || std::strcmp(value, "0") != 0;
  }();
  if (recover && interp && current->retraces == 1 && !dump && s_shown.size() >= 2)
  {
    using namespace std::chrono;
    const Shown& prev = s_shown[s_shown.size() - 2];
    const auto slip = current->copy - prev.third;
    const auto spacing = wall - prev.third;
    if (prev.interp && prev.retraces == 3 && !prev.recovered && prev.frame + 1 == current->frame &&
        prev.third.time_since_epoch().count() != 0 && prev.delay > 0.0 &&
        slip >= milliseconds(0) && slip <= milliseconds(6) &&
        spacing >= milliseconds(15) && spacing <= milliseconds(18))
    {
      const auto due = prev.third + microseconds(static_cast<s64>(prev.delay * 1000));
      const auto now = steady_clock::now();
      if (due >= now - milliseconds(4) && due <= now + milliseconds(12))
      {
        aurora_backend_set_present_time(duration_cast<nanoseconds>(due.time_since_epoch()).count());
        Present(RealSlot(current->frame) + 1);
        CountPicture();
        current->recovered = true;
        interp = false;
      }
    }
  }
  current->delay = SchedulePresent(wall);
  // The real picture after its in-between: nothing else of this frame comes, so a late one needn't hold up the next
  aurora_backend_set_present_may_wait(!interp && current->interp && !dump);
  Present(RealSlot(current->frame) + (interp ? 1 : 0));
  aurora_backend_set_present_may_wait(0);  // when that present didn't happen
  CountPicture();
  if (dump)
    DumpFrame(current->frame, interp ? "-interp" : "");
}
}  // namespace
#endif

void VideoSetSmooth30(bool on)
{
#if defined(SKIES_STANDALONE_AURORA) && !defined(__ANDROID__)
  s_smooth_30.store(on, std::memory_order_relaxed);
#else
  (void)on;
#endif
}

void VideoSetVsync(bool on)
{
#ifdef SKIES_STANDALONE_AURORA
  VideoPost([on] {
    s_vsync.store(on, std::memory_order_relaxed);
    aurora_enable_vsync(on);
  });
#else
  (void)on;
#endif
}

// On when the screen is a little faster than the game's fields: then the slow drift between the two costs whole
// pictures, and a queue of pictures (Fifo) never fills. Not on an equal or slower screen, where the queue would hold
// the game back, nor from 1.5 times on, where nothing is lost (except pictures at the screen's own rate; the Mac
// tears without V-Sync). Off while nobody sees the window: some systems let a present wait then.
void VideoVsyncAuto(double field_hz, bool display_mode)
{
#if defined(SKIES_STANDALONE_AURORA) && !defined(__ANDROID__)
  SDL_Window* const window = MainWindow();
  if (!window)
    return;
  static const double s_env_hz = [] {  // tests: the display's rate as given
    const char* v = std::getenv("SKIES_DISPLAY_HZ");
    return v ? std::atof(v) : 0.0;
  }();
  double hz = s_env_hz;
  if (hz <= 0.0)
  {
    const SDL_DisplayID display = SDL_GetDisplayForWindow(window);
    const SDL_DisplayMode* const mode = display ? SDL_GetCurrentDisplayMode(display) : nullptr;
    hz = mode ? mode->refresh_rate : 0.0;  // 0: not known
  }
  const bool hidden =
      (SDL_GetWindowFlags(window) & (SDL_WINDOW_MINIMIZED | SDL_WINDOW_HIDDEN | SDL_WINDOW_OCCLUDED)) != 0;
#if defined(__APPLE__)
  const bool below = true;
#else
  const bool below = display_mode || hz < field_hz * 1.5;
#endif
  const bool on = !hidden && hz >= field_hz * 1.0005 && below;
  static int s_on = -1;
  if (on == (s_on == 1) && s_on >= 0)
    return;
  Log("[video] V-Sync Auto: %s (the screen %.3f Hz, the game %.3f%s)\n", on ? "on" : "off", hz, field_hz,
      hidden ? ", the window is hidden" : "");
  if (on)
    aurora_enable_vsync_fifo();
  else if (s_on == 1)
    aurora_enable_vsync(false);
  s_on = on ? 1 : 0;
#else
  (void)field_hz;
  (void)display_mode;
#endif
}

void VideoRetrace()
{
#ifdef SKIES_STANDALONE_AURORA
  ++s_fields;
  HdTexturesAhead();
  // Only while the last frame end had 60 fps on (the video thread knows whether it presents)
  if (!s_active || !s_retrace_presents_wanted)
    return;
  PostDeferred();  // the replay before the presents
  const auto wall = WallForGuest(Now());
  if (PictureLogOn())
  {
    VideoPost([wall, posted = std::chrono::steady_clock::now()] {
      const auto begun = std::chrono::steady_clock::now();
      RetraceVideo(wall);
      PictureAdd({'T',
                  {Micros(wall), Micros(posted), Micros(begun), Micros(std::chrono::steady_clock::now())},
                  {0, 0, 0, 0, 0, 0}});
    });
    return;
  }
  if (LateTrace())
  {
    VideoPost([wall, posted = std::chrono::steady_clock::now()] {
      const auto begun = std::chrono::steady_clock::now();
      RetraceVideo(wall);
      LateTraceLine("retrace", wall, posted, begun, s_shown.empty() ? -1.0 : s_shown.back().delay);
    });
    return;
  }
  VideoPost([wall] { RetraceVideo(wall); });
#endif
}

s64 VideoRefreshPeriodNs()
{
#ifdef SKIES_STANDALONE_AURORA
  return ScreenPeriod();
#else
  return 0;
#endif
}

std::chrono::steady_clock::duration VideoPresentTime()
{
#ifdef SKIES_STANDALONE_AURORA
  return std::chrono::nanoseconds(s_present_ns.load(std::memory_order_relaxed));
#else
  return {};
#endif
}

bool VideoPictureRect(int* left, int* top, int* width, int* height)
{
#ifdef SKIES_STANDALONE_AURORA
  if (s_picture_rect[2] < 0)
    return false;
  *left = s_picture_rect[0];
  *top = s_picture_rect[1];
  *width = s_picture_rect[2];
  *height = s_picture_rect[3];
  return true;
#else
  (void)left, (void)top, (void)width, (void)height;
  return false;
#endif
}

bool VideoSurfaceSize(unsigned* width, unsigned* height)
{
#ifdef SKIES_STANDALONE_AURORA
  // As of the last present (the video thread's)
  const unsigned w = s_surface_width.load(std::memory_order_relaxed);
  const unsigned h = s_surface_height.load(std::memory_order_relaxed);
  if (!s_active || w == 0 || h == 0)
    return false;
  if (width)
    *width = w;
  if (height)
    *height = h;
  return true;
#else
  (void)width;
  (void)height;
  return false;
#endif
}

bool VideoQuitRequested()
{
#ifdef SKIES_STANDALONE_AURORA
  return s_active && (s_threaded ? s_quit.load(std::memory_order_relaxed) : aurora_backend_should_quit());
#else
  return false;
#endif
}

// The graphics API Aurora started with, for the menu's Renderer row
const char* VideoRendererName()
{
#ifdef SKIES_STANDALONE_AURORA
  if (!s_active)
    return "";
  return BackendName(aurora_get_backend());
#else
  return "";
#endif
}

// SKIES_PRESS="12.5:START,14:A,...": port 1 holds that button for 0.2 guest seconds from each time ("+12.5:A":
// seconds after the run's start, the loaded state's time)
// (START A B X Y Z L R UP DOWN LEFT RIGHT; CUP CDOWN CLEFT CRIGHT push the C-stick fully over, LT RT
// the analog triggers fully in), for unattended runs. The low 16 bits are buttons.
// While a script is set the host's own controllers and keyboard are left out of port 1-4, so an
// unattended run doesn't pick up a connected pad's resting stick (one unit off centre changes the
// encounter dice: two runs of one route met their battle 37 s apart); SKIES_PRESS_HOST_PADS=1 keeps them.
static bool s_script_active = false;
constexpr u32 SCRIPT_STICK_LEFT = 1u << 24, SCRIPT_STICK_RIGHT = 1u << 25;
constexpr u32 SCRIPT_STICK_DOWN = 1u << 23;
constexpr u32 SCRIPT_STICK_UP = 1u << 22;
constexpr u32 SCRIPT_C_UP = 1u << 16, SCRIPT_C_DOWN = 1u << 17, SCRIPT_C_LEFT = 1u << 18,
              SCRIPT_C_RIGHT = 1u << 19, SCRIPT_LT = 1u << 20, SCRIPT_RT = 1u << 21;
u32 ScriptedButtons()
{
  struct Press
  {
    double at;
    u32 button;
    bool relative = false;  // "+T": T seconds after the run's start (g_run_start_seconds)
  };
  static std::vector<Press> s_presses;
  static bool s_parsed = false;
  if (!s_parsed)
  {
    s_parsed = true;
    // SKIES_PRESS_FILE=FILE: the same script read from a file (long scripts; Windows' cmd cuts
    // environment values read with set /p at 1023 characters)
    static std::string s_file_script;
    const char* script = std::getenv("SKIES_PRESS");
    if (const char* path = std::getenv("SKIES_PRESS_FILE"))
    {
      if (std::FILE* f = std::fopen(path, "rb"))
      {
        char buf[4096];
        size_t n;
        while ((n = std::fread(buf, 1, sizeof(buf), f)) > 0)
          s_file_script.append(buf, n);
        std::fclose(f);
        while (!s_file_script.empty() && std::isspace(static_cast<unsigned char>(s_file_script.back())))
          s_file_script.pop_back();
        script = s_file_script.c_str();
      }
      else
        Log("[video] cannot read SKIES_PRESS_FILE %s\n", path);
    }
    static const struct
    {
      const char* name;
      u32 bit;
    } kNames[] = {{"LEFT", 0x1},           {"RIGHT", 0x2},      {"DOWN", 0x4},
                  {"UP", 0x8},             {"Z", 0x10},         {"R", 0x20},
                  {"L", 0x40},             {"A", 0x100},        {"B", 0x200},
                  {"X", 0x400},            {"Y", 0x800},        {"START", 0x1000},
                  {"CUP", SCRIPT_C_UP},    {"CDOWN", SCRIPT_C_DOWN}, {"CLEFT", SCRIPT_C_LEFT},
                  {"CRIGHT", SCRIPT_C_RIGHT}, {"LT", SCRIPT_LT}, {"RT", SCRIPT_RT},
                  {"STICKLEFT", SCRIPT_STICK_LEFT}, {"STICKRIGHT", SCRIPT_STICK_RIGHT},
                  {"STICKUP", SCRIPT_STICK_UP}, {"STICKDOWN", SCRIPT_STICK_DOWN}};
    while (script && *script)
    {
      char* end = nullptr;
      const bool relative = *script == '+';
      const double at = std::strtod(script + (relative ? 1 : 0), &end);
      if (!end || *end != ':')
        break;
      std::string name;
      for (script = end + 1; *script && *script != ','; ++script)
        name += *script;
      if (*script == ',')
        ++script;
      for (const auto& n : kNames)
        if (name == n.name)
          s_presses.push_back({at, n.bit, relative});
    }
    if (!s_presses.empty())
    {
      const char* host = std::getenv("SKIES_PRESS_HOST_PADS");
      s_script_active = !(host && host[0] != '0');
      if (s_script_active)
        Log("[video] press script: %zu presses, the host's controllers and keyboard left out\n", s_presses.size());
    }
  }
  const double now = static_cast<double>(Now()) / CPU_HZ;
  u32 held = 0;
  for (const Press& p : s_presses)
  {
    const double at = p.relative ? g_run_start_seconds + p.at : p.at;
    if (now >= at && now < at + 0.2)
      held |= p.button;
  }
  return held;
}

// The touch controls' state, packed: buttons (16 bits), stick x / y, C-stick x / y, L / R (8 bits each)
static std::atomic<u64> s_touch_pad{0};

void TouchPadSet(u16 buttons, s8 stick_x, s8 stick_y, s8 c_x, s8 c_y, u8 trigger_l, u8 trigger_r)
{
  if (buttons != 0 && VideoShaderPrepSkip())
    return;
  s_touch_pad.store(u64{buttons} | u64{static_cast<u8>(stick_x)} << 16 | u64{static_cast<u8>(stick_y)} << 24 |
                        u64{static_cast<u8>(c_x)} << 32 | u64{static_cast<u8>(c_y)} << 40 | u64{trigger_l} << 48 |
                        u64{trigger_r} << 56,
                    std::memory_order_relaxed);
}

static std::atomic<int> s_touch_mode{0 | 75 << 8 | 100 << 16};  // Auto, 75% opaque, 100% size
void TouchModeSet(int mode, int opacity_percent, int size_percent)
{
  s_touch_mode.store(mode | opacity_percent << 8 | size_percent << 16, std::memory_order_relaxed);
}
static std::atomic<bool> s_touch_fade{false};
void TouchFade(bool on)
{
  s_touch_fade.store(on, std::memory_order_relaxed);
}
int TouchMode()
{
  constexpr int FADED = 20;  // percent: the menu's text reads through them, and they can still be found
  const int mode = s_touch_mode.load(std::memory_order_relaxed);
  if (!s_touch_fade.load(std::memory_order_relaxed) || ((mode >> 8) & 0xFF) <= FADED)
    return mode;
  return (mode & ~0xFF00) | FADED << 8;
}

// Port 1 with the touch controls added: their buttons to the controller's, their sticks over its own while
// touched, each trigger the further in of the two
static void AddTouchPad(u16& buttons, s8 sticks[4], u8 triggers[2])
{
  const u64 t = s_touch_pad.load(std::memory_order_relaxed);
  if (t == 0)
    return;
  buttons |= static_cast<u16>(t);
  const s8 sx = static_cast<s8>(t >> 16), sy = static_cast<s8>(t >> 24), cx = static_cast<s8>(t >> 32),
           cy = static_cast<s8>(t >> 40);
  if (sx != 0 || sy != 0)
    sticks[0] = sx, sticks[1] = sy;
  if (cx != 0 || cy != 0)
    sticks[2] = cx, sticks[3] = cy;
  triggers[0] = std::max(triggers[0], static_cast<u8>(t >> 48));
  triggers[1] = std::max(triggers[1], static_cast<u8>(t >> 56));
}

void VideoPadRead(u16 buttons[4], s8 sticks[4][4], u8 triggers[4][2], bool connected[4])
{
  for (int i = 0; i < 4; ++i)
  {
    buttons[i] = 0;
    sticks[i][0] = sticks[i][1] = sticks[i][2] = sticks[i][3] = 0;
    triggers[i][0] = triggers[i][1] = 0;
    connected[i] = i == 0;  // port 1 always holds a controller
  }
  const u32 scripted = ScriptedButtons();
  buttons[0] = static_cast<u16>(scripted);
  sticks[0][0] = scripted & SCRIPT_STICK_LEFT ? -100 : scripted & SCRIPT_STICK_RIGHT ? 100 : 0;
  sticks[0][1] = scripted & SCRIPT_STICK_UP ? 100 : scripted & SCRIPT_STICK_DOWN ? -100 : 0;
  sticks[0][2] = scripted & SCRIPT_C_LEFT ? -127 : scripted & SCRIPT_C_RIGHT ? 127 : 0;
  sticks[0][3] = scripted & SCRIPT_C_DOWN ? -127 : scripted & SCRIPT_C_UP ? 127 : 0;
  triggers[0][0] = scripted & SCRIPT_LT ? 255 : 0;
  triggers[0][1] = scripted & SCRIPT_RT ? 255 : 0;
#ifdef SKIES_STANDALONE_AURORA
  if (!s_active || s_script_active)
    return;
  const auto input = VideoInputLock();
  std::lock_guard pads(s_pad_mutex);
  DolPadState state[4];
  dol_platform_pad_read(state);
  state[0].button &= static_cast<u16>(~InputAltEnterButtons());
  InputPoll();
  for (int i = 0; i < 4; ++i)
  {
    if (state[i].error != 0)
      continue;
    connected[i] = true;
    buttons[i] = static_cast<u16>(state[i].button | (i == 0 ? buttons[0] : 0));
    sticks[i][0] = state[i].stick_x;
    sticks[i][1] = state[i].stick_y;
    if (i != 0 || !(scripted & (SCRIPT_C_UP | SCRIPT_C_DOWN | SCRIPT_C_LEFT | SCRIPT_C_RIGHT)))
    {
      sticks[i][2] = state[i].substick_x;
      sticks[i][3] = state[i].substick_y;
    }
    triggers[i][0] = std::max(triggers[i][0], state[i].trigger_left);
    triggers[i][1] = std::max(triggers[i][1], state[i].trigger_right);
  }
  AddTouchPad(buttons[0], sticks[0], triggers[0]);
#endif
}

bool VideoPadHasLED()
{
#ifdef SKIES_STANDALONE_AURORA
  if (!s_active)
    return false;
  static bool s_has_led = false;
  const auto input = VideoInputLock();
  auto pads = PadsUnlessBusy();
  if (!pads.owns_lock())
    return s_has_led;
  bool has = false;
  for (u32 port = 0; port < 4; ++port)
  {
    if (PADHasLED(port))
    {
      has = true;
      break;
    }
  }
  s_has_led = has;
  return has;
#else
  return false;
#endif
}

bool VideoPadColor(u8 red, u8 green, u8 blue, bool wait)
{
#ifdef SKIES_STANDALONE_AURORA
  if (!s_active)
    return false;
  const auto input = VideoInputLock();
  auto pads = PadsUnlessBusy();
  if (!pads.owns_lock())
  {
    if (!wait)
      return false;
    pads.lock();
  }
  int lit = 0;
  for (u32 port = 0; port < 4; ++port)
  {
    if (PADHasLED(port) && PADSetColor(port, red, green, blue))
      ++lit;
  }
  if (lit > 0)
    s_led_set = true;
  static int s_lit = -1;
  if (lit != s_lit)
  {
    s_lit = lit;
    Log("[input] controller light: %d controller%s with a colour light\n", lit, lit == 1 ? "" : "s");
  }
  return lit > 0;
#else
  (void)red, (void)green, (void)blue, (void)wait;
  return false;
#endif
}

bool VideoPadMotor(u32 channel, u32 command, bool wait)
{
#ifdef SKIES_STANDALONE_AURORA
  // A press script's run leaves the host's pads out (ScriptedButtons), so it doesn't shake them either
  if (s_active && !s_script_active)
  {
    const auto input = VideoInputLock();
    auto pads = PadsUnlessBusy();
    if (!pads.owns_lock())
    {
      if (!wait)
        return false;
      pads.lock();
    }
    dol_platform_pad_control_motor(channel, command);
  }
#else
  (void)channel;
  (void)command;
  (void)wait;
#endif
  return true;
}

// SKIES_WAV=FILE: the audio DMA's output (32 kHz stereo, left first) as a WAV file, muted or not.
std::FILE* s_wav = nullptr;
u32 s_wav_bytes = 0;

void WavHeader(std::FILE* f, u32 data_bytes)
{
  auto u32le = [&](u32 v) { std::fwrite(&v, 4, 1, f); };
  auto u16le = [&](u16 v) { std::fwrite(&v, 2, 1, f); };
  std::fwrite("RIFF", 1, 4, f);
  u32le(36 + data_bytes);
  std::fwrite("WAVEfmt ", 1, 8, f);
  u32le(16);
  u16le(1);  // PCM
  u16le(2);
  u32le(32000);
  u32le(32000 * 4);
  u16le(4);
  u16le(16);
  std::fwrite("data", 1, 4, f);
  u32le(data_bytes);
}

void WavClose()
{
  if (!s_wav)
    return;
  std::fseek(s_wav, 0, SEEK_SET);
  WavHeader(s_wav, s_wav_bytes);
  std::fclose(s_wav);
  s_wav = nullptr;
}

// The console's analog audio output is AC-coupled, so the DC the game's own mix carries never reaches the
// speakers. The game has some: MusyX's depop leaves a remainder under 160 in its start values for good
// (DoDepopFade, 0x8027C814 USA), and the game's reverb on the AUX buses amplifies that constant (about 8x in
// Vigoro's cell), the real microcode too (Dolphin's DSP LLE from a clean boot). Passed on as it is, it thumps
// when it changes and takes headroom from the Dreamcast music added on top (issue #26). A first-order DC
// blocker (about 7 Hz) on the game's audio stands in for the coupling capacitors (dc_blocker.h; the Dreamcast
// music has its own, DCMusic.cpp).

void VideoStateLoaded()
{
  s_cuts_anew = true;
  RestoreFrame(false);
}

void RestoreGraphicsAndDisc(bool overlap)
{
#ifdef SKIES_STANDALONE_AURORA
  overlap = overlap && s_active && s_threaded;
#else
  overlap = false;
#endif
  if (!overlap)
    DiscAdoptGuestFst();
  RestoreFrame(overlap);
}

// For players' reports of sound cutting out: the times the queue ran empty before the next packet came (main.cpp logs them
// every 5 seconds, when there were any). The game sends silence too, so a gap is late work or a stop of the whole
// program, not a quiet place.
SoundGaps s_sound_gaps{};

void CountSoundGap(int queue_ms)
{
  static std::chrono::steady_clock::time_point s_last{};
  static double s_left = -1;
  const auto now = std::chrono::steady_clock::now();
  const double gap = std::chrono::duration<double, std::milli>(now - s_last).count() - s_left;
  if (s_left >= 0 && queue_ms >= 0 && gap > 1)
  {
    ++s_sound_gaps.count;
    s_sound_gaps.ms += gap;
    s_sound_gaps.longest_ms = std::max(s_sound_gaps.longest_ms, gap);
  }
  s_last = now;
  s_left = queue_ms >= 0 ? queue_ms + 512 * 1000.0 / 32000 : -1;
}

SoundGaps TakeSoundGaps()
{
  return std::exchange(s_sound_gaps, {});
}

// SKIES_SOUND_TRACE=1 (tests): each time the sound ran out before the next packet came, for how long, how much
// of the time since the last packet this thread worked (the rest it slept or waited), and where the game was.
void SoundTrace(int queue_ms)
{
  static const bool on = std::getenv("SKIES_SOUND_TRACE") != nullptr;
  if (!on || queue_ms < 0)
    return;
  static std::chrono::steady_clock::time_point s_last{};
  static double s_left = 0, s_last_cpu = 0;
  static u32 s_mode = ~0u;
  const auto now = std::chrono::steady_clock::now();
  double cpu = 0;
#if defined(__linux__)
  timespec ts{};
  if (clock_gettime(CLOCK_THREAD_CPUTIME_ID, &ts) == 0)
    cpu = ts.tv_sec * 1000.0 + ts.tv_nsec * 1e-6;
#endif
  const double guest = static_cast<double>(Now()) / CPU_HZ;
  const double wall = std::chrono::duration<double, std::milli>(now - s_last).count();
  const u32 mode = Read32(Tuning().mode);
  static u32 s_phase = 0;
  const u32 phase = mode == 7 ? Read32(Tuning().phase) : 0;
  if (phase != s_phase)
    Log("[sound] battle phase %u at %.3f s\n", s_phase = phase, guest);
  if (mode != s_mode)
    Log("[sound] game mode %u at %.3f s, %.0f ms after the last packet\n", mode, guest, wall);
  if (s_mode != ~0u && wall > s_left + 1)
    Log("[sound] ran out for %.0f ms at %.3f s: %.0f ms since the last packet, %.0f of work, mode %u, clock %.2f\n",
        wall - s_left, guest, wall, cpu - s_last_cpu, mode, g_overclock);
  s_mode = mode;
  s_last = now;
  s_last_cpu = cpu;
  s_left = queue_ms + 512 * 1000.0 / 32000;
}

void AudioPushSamples(const s16* samples, u32 frames)
{
  static DcBlocker s_dc_blocker(DcBlocker::POLE_32K);
  static std::vector<s16> s_blocked;
  // SKIES_KEEP_DC=1 (A/B tests): the DC as it was, the Dreamcast music's too (DCMusic.cpp)
  static const bool s_keep_dc = std::getenv("SKIES_KEEP_DC") != nullptr;
  if (!s_keep_dc)
  {
    s_blocked.resize(frames * 2);
    s_dc_blocker.Run(samples, s_blocked.data(), frames);
    samples = s_blocked.data();
  }
#ifdef SKIES_STANDALONE_AURORA
  // SKIES_DC_MUSIC_SYNC=1: the Dreamcast music in the game's audio, in guest time (dreamcast.cpp)
  static std::vector<s16> s_with_music;
  if (DreamcastMusicSync())
  {
    s_with_music.assign(samples, samples + frames * 2);
    DreamcastAudio(s_with_music.data(), frames);
    samples = s_with_music.data();
  }
#endif
  static const char* s_wav_path = std::getenv("SKIES_WAV");
  if (s_wav_path && !s_wav && s_wav_bytes == 0)
  {
    s_wav = std::fopen(s_wav_path, "wb");
    if (s_wav)
      WavHeader(s_wav, 0);
    else
      s_wav_path = nullptr;
  }
  if (s_wav)
  {
    std::fwrite(samples, sizeof(s16), frames * 2, s_wav);  // the host is little-endian
    s_wav_bytes += frames * 4;
  }
#ifdef SKIES_STANDALONE_AURORA
  static const bool s_mute = std::getenv("SKIES_MUTE") != nullptr;
  if (!s_active || s_mute)
  {
    AudioResetPacket();
    return;
  }
  const auto finish = [](const s16* block, u32 count, unsigned accepted) {
    static const bool reserve = [] {
      const char* env = std::getenv("SKIES_RETURN_RESERVE");
      return env && std::string_view(env) == "1";
    }();
    static const bool trace = std::getenv("SKIES_RETURN_TRACE") != nullptr;
    if ((reserve || trace) && DiReturning())
    {
      if (reserve)
        aurora_backend_audio_reserve_next_push();
      if (trace)
      {
        // Values are cumulative
        const auto ms = [](auto d) { return std::chrono::duration<double, std::milli>(d).count(); };
        double cpu = -1;
#if defined(__linux__)
        timespec ts{};
        if (clock_gettime(CLOCK_THREAD_CPUTIME_ID, &ts) == 0)
          cpu = ts.tv_sec * 1000.0 + ts.tv_nsec * 1e-6;
#endif
        Log("[return-push] guest=%.4f wall=%.3f cpu=%.3f sleep=%.3f fence=%.3f end=%.3f full=%.3f video=%.3f\n",
            static_cast<double>(Now()) / CPU_HZ, ms(std::chrono::steady_clock::now().time_since_epoch()), cpu,
            ms(ThrottleIdle()), ms(s_waited[0]), ms(s_waited[1]), ms(s_waited[2]), ms(VideoBusy()));
      }
    }
    if (accepted)
      aurora_backend_audio_tail(block);
    else
      dol_platform_audio_push(block, count);
    InterpAudioPush(aurora_backend_audio_last_queue_ms());
    CountSoundGap(aurora_backend_audio_last_queue_ms());
    static int s_kept_ms = aurora_backend_audio_target_ms();
    if (const int kept_ms = aurora_backend_audio_target_ms(); kept_ms != s_kept_ms)
      LogLater("[sound] %d ms kept ready, %d before\n", kept_ms, std::exchange(s_kept_ms, kept_ms));
    SoundTrace(aurora_backend_audio_last_queue_ms());
  };
  static const bool early = [] {
    const char* option = std::getenv("SKIES_AUDIO_EARLY");
    return option && std::string_view(option) == "1";
  }();
  if (early)
  {
    s_packet.Feed(samples, frames, MenuVolume(), aurora_backend_audio_generation(),
                  aurora_backend_audio_prefix, finish);
    return;
  }
  const int volume = MenuVolume();
  if (volume >= 100)
  {
    s_audio.insert(s_audio.end(), samples, samples + frames * 2);
  }
  else
  {
    // The Volume setting (the WAV dump above stays the DSP's own output)
    for (u32 i = 0; i < frames * 2; ++i)
      s_audio.push_back(static_cast<s16>(samples[i] * volume / 100));
  }
  if (s_audio.size() >= 512 * 2)
  {
    finish(s_audio.data(), static_cast<u32>(s_audio.size() / 2), 0);
    s_audio.clear();
  }
#else
  (void)samples;
  (void)frames;
#endif
}
}  // namespace host
