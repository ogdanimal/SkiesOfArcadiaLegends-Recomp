// 60 fps: the Dolphin build's frame interpolation (Source/Core/VideoCommon/FrameInterpolator.cpp)
// on this host.
//
// While a frame is processed, its GX command stream is recorded (display lists expanded, indexed
// matrix loads turned into immediate ones, the vertex-array bytes each indexed draw reads copied),
// together with where each XF matrix load and each draw's inline float positions sit in it. At the
// frame's XFB copy the stream is blended with the previous frame's: matrices and positions with a
// counterpart (by XF address and the next draw's key; draws by vertex format, count and texture,
// the lists of alike ones aligned by their first vertices) are averaged, values that jump (a camera
// cut, the menu's fade quad) snap, and a frame with too few counterparts (a scene change) isn't
// interpolated. Skies transforms vertices on the CPU (Ninja), so positions matter as much as
// matrices. The blend, Align, Blendable and VertexJumps are the Dolphin build's. [Skies] Each draw also
// records which game object (task) drew it (DrawTask), and two objects' draws are never paired; an object whose draws
// are alike one for one in both frames pairs them by their order (Prim::ordinal).
//
// The game's thread records (InterpCommand, from hw_gpu.cpp); at the frame's XFB copy the recording
// goes to the video thread (video.cpp) with the frame end, which keeps the real picture there
// (InterpFrameEndVideo) and blends and replays once the next frame's tokens are passed
// (InterpReplayVideo), beside the game, as the Dolphin build's GPU thread does. The replay runs in
// Aurora's replay context (fork 0019: its own GX state on a spare EFB): the registers the frame
// started with, then the blended stream with each indexed draw's arrays handed over as host pointers
// (Aurora's command 0x50, sub 0x0010 + array), Aurora keeping the in-between picture just before the
// replay's own XFB copy. The real picture is kept too, and video.cpp presents the in-between one at
// the first retrace after the copy, the real one at the next (the Dolphin build's order).
//
// [Skies] FrameMode (-1 the default and 0: 30 fps, 1: 60 fps, 2: the display's refresh rate; SKIES_INTERP=0/1/2
// overrides it), held off while the game runs fast (menu.cpp qol::Write).
//
// At the display's refresh rate (FrameMode 2, from Dusklight's game_clock.cpp: the game at its own rate, the
// pictures between its last two frames at the time each is shown) the recordings stay here a while
// (s_display) and video.cpp's timeline asks for a blend at any position between two of them
// (InterpDisplayReplay) for each refresh.
// SKIES_INTERP_T: the blend's position between the frames (0.5). SKIES_INTERP_STATS=1: counts and
// times every 600 frames. SKIES_INTERP_TRACE=1 (video.cpp): each frame end and retrace present. To compare
// (issues #18 and #24), =0 turns off: SKIES_INTERP_CENTROID (pairing by mean vertex), SKIES_INTERP_GAP_FLOOR (the
// least cost of leaving a draw or a position matrix unpaired), SKIES_INTERP_ORDINAL (an object's draws paired by number),
// SKIES_INTERP_LOCAL_SNAP (a jump snaps its object, or nearby object-less draws, not every draw with its texture),
// SKIES_INTERP_CAMERA_PAIR (an object's alike pieces paired again by its motion or the camera's),
// SKIES_INTERP_NEW_PIECES (pieces of the map that just came into the picture move with it),
// SKIES_INTERP_SAME_PIECE (but not one that was there before: the same strip of the same model),
// SKIES_INTERP_NEWCOMERS (=0 off: pieces that follow no object take the camera's motion, MoveNewcomers),
// SKIES_INTERP_COPIES (a trail's newest copy comes out of the one before it),
// SKIES_INTERP_LETTERS (=0: the text's letters paired like other draws, not by the line),
// SKIES_INTERP_COLOURS (=0 off, or a mask, default 31: 4 direct vertex colours, 8 indexed colours and texture coordinates,
// 16 direct texture coordinates, of paired draws blended like the positions, a coordinate that jumps (a flipbook cell) taking
// the previous frame's for the first half of the way: the pyramid's torch glow quads scroll their coordinates through an
// indexed array; 1 lights (position and direction taken into the current view first), 2 the chans' ambient and material
// colour registers: the Red Alarm's pulsing light and turning beacon),
// SKIES_INTERP_RIGID (an object that moved as one rigid body, the map with the camera: its draws without a partner of
// their shape, or that jumped, follow that motion, and a draw that doesn't follow it finds its partner by it).
// SKIES_INTERP_TURN (a fast camera turn along its arc, DecideTurn),
// SKIES_INTERP_CUT_SWING (the world map's camera around the ship is no cut; =0: it can be, as in v0.95.3),
// SKIES_INTERP_CUT_FAR (a jump too far for any swing is a cut in battle, whatever came before; =0: not, as in v0.95.2),
// SKIES_INTERP_FLAT (=1: no in-between that squashes somebody who turned round in one step, =2 only counted),
// SKIES_INTERP_CUT_ANGLE (degrees, default 18, 0 off: a camera cut has no in-between) and _CUT_MOVE (percent, 30). SKIES_INTERP_GAME_CAMERA (cuts in the field by the
// game's own camera; =0: guessed from the draws, as in battles). SKIES_INTERP_STRICT=1 (a test, with SKIES_INTERP_T=0): what had no partner isn't drawn, so the in-between
// should equal the previous frame (development notes, "60 fps after v0.93").
// SPDX-License-Identifier: GPL-3.0-or-later
#include "byte_stream.h"
#include "host.h"
#include "audio_pressure.h"
#include "tuning_disc.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <bit>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <limits>
#include <map>
#include <unordered_map>
#include <mutex>
#include <tuple>
#include <thread>
#include <vector>

#ifdef SKIES_STANDALONE_AURORA
extern "C" {
void aurora_backend_write_raw(const void* data, u32 size);
bool aurora_backend_drain_if_over(u32 bytes);
void aurora_backend_replay_context(int enter);
int aurora_backend_keep_picture_before_copy(int slot, int clears);
int aurora_backend_in_replay_context(void);
unsigned aurora_backend_texture_frame(void);
void aurora_backend_replay_texture_frame(unsigned frame);
}
#endif

namespace host
{
namespace
{
// XF addresses (VideoCommon/XFMemory.h)
constexpr u32 XFMEM_POSMATRICES_END = 0x100;
constexpr u32 XFMEM_NORMALMATRICES = 0x400;
constexpr u32 XFMEM_NORMALMATRICES_END = 0x460;
constexpr u32 XFMEM_POSTMATRICES = 0x500;
constexpr u32 XFMEM_POSTMATRICES_END = 0x600;
constexpr u32 XFMEM_SETPROJECTION = 0x1020;
// [Skies] Lights (0x600 + 16 * i: three unused words, the colour, then the cosine and distance attenuation, the position
// and the direction, floats) and the chans' colour registers (0x100A-0x100D: ambient 0 and 1, material 0 and 1)
constexpr u32 XFMEM_LIGHTS = 0x600;
constexpr u32 XFMEM_LIGHTS_END = 0x680;
constexpr u32 XFMEM_AMBIENT0 = 0x100A;
constexpr u32 XFMEM_MATERIAL1 = 0x100D;
// ComponentFormat
constexpr u8 FORMAT_UBYTE = 0, FORMAT_BYTE = 1, FORMAT_USHORT = 2, FORMAT_SHORT = 3, FORMAT_FLOAT = 4;

// An XF load that sets matrices or the projection, and where its data sits in the stream.
struct Load
{
  u32 data_offset;  // first data word in the recorded stream
  u16 address;
  u8 count;         // words
  u64 key;          // the next draw's vertex format, count and texture, to tell objects apart
  u32 task = 0;     // [Skies] the game object (task) of the draw that uses it, 0 if not known (as Prim::task)
  u32 func = 0;     // the task's function
  u32 texture = 0;  // the next draw's texture (in key): its shape without it is key ^ (texture << 20)
  u32 prim = ~0u;   // the next draw, when it has direct positions: its index in Frame::prims
};

// A draw with its vertex positions in the stream (direct positions only).
struct Prim
{
  u32 data_offset;  // first vertex in the recorded stream
  u16 num_vertices;
  u16 vertex_size;
  u8 pos_offset;    // within a vertex
  u8 pos_format;    // ComponentFormat
  u8 pos_count;     // 2 or 3
  u64 key;
  u32 texture;      // texture unit 0's image address: draws of one object share it
  u32 task = 0;     // the game object (task) that drew it, 0 if not known (DrawTask)
  u32 func = 0;     // the task's function (its class), against a task freed and another made at its address
  u32 ordinal = 0;  // the object's draws numbered in the order it made them (recorded blocks by recording order)
  u32 draw = 0;     // its command in Frame::draws
  // [Skies] Which of the object's models it belongs to (the game patch's ws_part: the models the object tested in this
  // picture, numbered; the top bit: that model was left out, and this is of an untested one after it), 0 if not known
  u32 part = 0, model = 0;
  // [Skies] The same for a draw of a recorded block (a see-through strip, drawn late): the model tested last before it
  // was recorded. Apart from part: a model's number in the recorded walk isn't its number in the direct one
  u32 late_part = 0, late_model = 0;
  // [Skies] For a model without a number: its place in Frame::shapes plus 1 (0: not known), and which of its strips it is
  u32 shape = 0, shape_strip = 0;
  // [Skies] The colours the draw sends direct (CP colour 0 and 1: offset within a vertex, 0xFF if not direct, and
  // their ComponentFormat), blended with the positions (ApplyPlan)
  u8 col_off[2] = {0xFF, 0xFF};
  u8 col_fmt[2] = {0, 0};
  // [Skies] Texture coordinates of units 0-3 sent direct (offset within a vertex, 0xFF if not; components 1 or 2, their
  // ComponentFormat and fraction bits): scrolling or flipbook coordinates blended like the positions
  struct TexAttr
  {
    u8 off = 0xFF, elems = 0, format = 0, frac = 0;
  };
  TexAttr tex[4];
  // [Skies] In perspective and under the unit matrix: its positions are the view's (noted for NewcomersMode only)
  bool in_view = false;
  bool normal_xyz = false;  // direct float normal following the position
  // [Skies] In the flat projection: its positions are the screen's
  bool on_screen = false;
  // [Skies] A letter of the game's text: which one (its picture and the half of it that is shown), 0 if none (NoteLetter)
  u64 letter = 0;
};

// Vertex array data a draw reads by index, copied when it was drawn.
struct ArrayCopy
{
  u8 array;         // CP array: 0 position, 1 normal, 2-3 colours, 4-11 texture coordinates
  u32 data_offset;  // in Frame::array_data
  u32 lo;           // bytes from the array base to the first byte copied
  u32 size;
  u32 guest_base;   // the array's base register when it was drawn, put back after the replay's draw
  // [Skies] What blends (ApplyPlan): 0 nothing, 1 a colour array (colour_format), 2 texture coordinates (elems of
  // tex_format, frac fraction bits);
  // where the draw's index sits in a vertex, its size, and the array's stride
  u8 kind = 0, idx_off = 0, idx_size = 0, elems = 0, colour_format = 0, tex_format = 0, frac = 0;
  u32 stride = 0;
};

// Every draw command: where it is, and its array copies (array_copies[arrays_begin..arrays_end])
struct Draw
{
  u32 offset, length;
  u32 arrays_begin, arrays_end;
};

// [Skies] What the battle's own camera (orders, a round's start and end) did for a picture (NextOrderStep)
enum class OrderStep : u8
{
  None,    // nothing special, or an attack's or spell's camera shows
  Glides,  // one of the ten equal steps to the next fighter: never a cut
  Jumps,   // it was put somewhere else: a cut, if that is far enough to be seen
};

struct Frame
{
  ByteStream stream;
  std::vector<Load> loads;
  std::vector<Prim> prims;
  std::vector<Draw> draws;
  std::vector<u8> array_data;
  std::vector<ArrayCopy> array_copies;
  // An indexed array a draw reads from the game's memory (no copy was made): the replay sets its base before the draw
  struct RamArray
  {
    u32 draw;
    u8 array;
    u32 guest_base;
  };
  std::vector<RamArray> ram_arrays;
  // [Skies] The models without a number that were drawn, told apart by where their corners are (NoteShape), in the order
  // they came; repeated: the object drew the same one more than once
  struct Shape
  {
    u32 task, corners, sent;
    u32 strips = 0;
    bool repeated = false;
  };
  std::vector<Shape> shapes;
  // [Skies] The EFB copies to textures made in the frame: the destination (BP 0x4B, as a draw's texture address reads
  // it) and the number of draws recorded before it
  std::vector<std::pair<u32, u32>> copies;
  // Loads by address, count and key (then their order in the frame), and draws by key (then draw order), as indices:
  // sorted once, the current frame's order serves again when it becomes the previous frame.
  std::vector<u32> load_order, prim_order;
  bool sorted = false;
  u64 serial = 0;      // set when the recording is handed over (BuildBlendedStream's plan key)
  GpRegisters start;   // the registers when the frame began (the previous frame's XFB copy done)
  bool has_start = false;
  // Aurora's texture-hash frame of the frame's draws (InterpFrameEndVideo): the replay draws with the
  // textures they had. The game rewrites some in place every frame (the glyph ring the menus' text goes
  // through), and by the replay RAM holds the next frame's: other letters (issue #37).
  u32 texture_frame = 0;
  // [Skies] The game's own camera of this picture (NoteCamera): the game's mode it belongs to (0 not known), the eye, the
  // direction, and in battle which attack's or spell's camera it is
  u32 camera_mode = 0, shot = 0, entry_task = 0;
  bool grendel_shot = false;
  OrderStep order = OrderStep::None;
  float eye[3] = {};
  double look[3] = {};
  bool around = false;  // the world map's camera behind the ship, which turns around it: `pivot`
  float pivot[3] = {};
  bool view_known = false;  // and its whole view: 3 rows of 4, world to view
  double view[12] = {};
  bool results = false;  // the page of results after a fight is open (ResultsOpen)

  void Clear()
  {
    stream.clear();
    loads.clear();
    prims.clear();
    draws.clear();
    array_data.clear();
    array_copies.clear();
    ram_arrays.clear();
    shapes.clear();
    copies.clear();
    load_order.clear();
    prim_order.clear();
    sorted = false;
    serial = 0;
    has_start = false;
    texture_frame = 0;
    camera_mode = 0, shot = 0, entry_task = 0;
    order = OrderStep::None;
    around = view_known = results = grendel_shot = false;
  }
};

// The game's thread records into s_current; the video thread keeps the last complete recording in
// s_previous to blend the next with. Recordings come from a pool, so their buffers are used again.
Frame* s_current = nullptr;   // the game's thread
Frame* s_previous = nullptr;  // the video thread
std::mutex s_pool_mutex;
std::vector<Frame*> s_pool;

Frame* TakeFrame()
{
  {
    std::lock_guard lock(s_pool_mutex);
    if (!s_pool.empty())
    {
      Frame* frame = s_pool.back();
      s_pool.pop_back();
      return frame;
    }
  }
  return new Frame;
}

void GiveBack(Frame* frame)
{
  if (!frame)
    return;
  frame->Clear();
  std::lock_guard lock(s_pool_mutex);
  s_pool.push_back(frame);
}
// Statistics (SKIES_INTERP_STATS) every 600 frames: loads and draws, blended, and changed
// Time on the video thread per frame end, ms: keeping the real picture, the blend, the replay's
// context switch in, its feed, keeping the in-between picture and the switch back out
double s_ms[6] = {};
using Clock = std::chrono::steady_clock;
double Ms(Clock::time_point since)
{
  return std::chrono::duration<double, std::milli>(Clock::now() - since).count();
}
u64 s_stat_loads = 0, s_stat_prims = 0, s_stat_loads_blended = 0, s_stat_prims_blended = 0,
    s_stat_words_changed = 0, s_stat_draws = 0, s_stat_prims_changed = 0;
u64 s_stat_repaired = 0;  // draws paired across a texture change (issue #18)
u64 s_stat_loads_apart = 0;  // matrix pairings refused as two objects' (issue #24)
u64 s_stat_loads_by_object = 0;  // [Skies] groups of loads paired by object alone, their kinds unmatched (issue #24)
u64 s_stat_colours_held = 0;    // [Skies] blended draws whose colours stayed: another draw of their object's couldn't blend
u64 s_stat_new_pieces = 0;  // [Skies] new pieces of an object, paired with an alike one, moved with it instead (issue #24)
u64 s_stat_same_piece = 0;  // [Skies] would have been taken for new ones, but are the same strip of the same model (issue #60)
u64 s_stat_own_place = 0;   // [Skies] such a strip kept its own old place, where the object's motion found another piece's
u64 s_stat_jumps_explained = 0;  // [Skies] paired draws past the jump test that their object's motion explains (issue #24)
u64 s_stat_collapsed = 0, s_stat_matrix_snaps = 0;  // draws and matrices snapped as turning round (issue #35)
u64 s_stat_camera_paired = 0;  // [Skies] draws re-paired by the camera's motion (issue #24)
u64 s_stat_camera_cuts = 0;    // [Skies] in-betweens dropped as camera cuts
u64 s_stat_copies = 0;  // [Skies] draws of a trail's newest copy, blended from the copy before it
u64 s_stat_tasked = 0, s_stat_kept_apart = 0, s_stat_by_number = 0, s_stat_by_part = 0, s_stat_by_fade = 0, s_stat_moved = 0, s_stat_rigid_repaired = 0;  // draws with a known object; pairings refused as two objects'
// Which game object drew each draw (the game's thread). Skies runs every object as a task (decomp
// docs/draw.md: TaskRunAll calls each task's function, which updates and draws it), and the running task is
// at 0x80311A7C (USA), so a draw made inside TaskRunAll's call belongs to that task. Most draws go straight into
// the FIFO: hw_gpu.cpp takes the object at the FIFO burst that brought a command's first bytes, which is
// while the game writes it (the GPU runs synchronously). The draw queue's display lists (battles, cutscene
// models) are recorded inside the task's call and replayed later, sorted by depth: the object is taken
// when GXBeginDisplayList points the CPU FIFO at the block (the PI FIFO base) and looked up when the block
// is called. Draws made by the deferred tasks (TaskRunDeferred doesn't update the running task) take the task from
// its loop (DeferredTask); the 2D layer and the frame's own drawing get 0. The pairing below never pairs two different
// objects' draws: alike sprites of two objects that depth sorting swaps (#18, #24) stay apart. Each object's draws
// are numbered in the order it made them (blocks by recording order, not the depth-sorted replay's).
struct RecordedBlock
{
  InterpObject object;
  u32 block = 0;                          // its number among its object's blocks
  u32 parts_begin = 0, parts_end = 0;     // in s_dl_parts
  u32 size = 0;                           // the bytes seen going into it
};
std::unordered_map<u32, RecordedBlock> s_dl_tasks;  // by block address (physical), this frame
// [Skies] Which model the bytes of a recorded block belong to, from an offset in the block on. Asked at each burst: one
// block holds a whole character, and when its recording begins none of its models is tested yet. (The burst in which the
// number changes still belongs to the model before: a model's matrix alone takes longer than one)
struct BlockPart
{
  u32 at, part, model;
};
std::vector<BlockPart> s_dl_parts;
RecordedBlock* s_dl_recorded = nullptr;   // the block being recorded
u32 s_dl_recorded_base = 0, s_dl_last_part = 0;
InterpObject s_dl_task;                   // the top-level display list being replayed
u32 s_dl_block = 0, s_dl_draw = 0;        // its number among its object's blocks; draws in it so far
const RecordedBlock* s_dl_replayed = nullptr;
const u8* s_dl_start = nullptr;
u32 s_dl_part_at = 0;                     // in s_dl_parts: the first one after the draws so far
std::unordered_map<u32, u32> s_task_blocks, s_task_draws;  // task -> blocks recorded, direct draws made, this frame
u64 s_serial = 0;  // the game's thread: each finished recording's (BlendPlan's key)
std::unordered_map<u64, u32> s_shapes;    // [Skies] task and corners -> its place in the frame's shapes
u64 s_shape_name = 0;                     // [Skies] the last draw's of those (a model's strips come one after another), 0: none
u32 s_shape_at = 0;
bool s_in_dl = false;
InterpObject s_top_task;                  // the top-level command being applied
// [Skies] The game patch's words for the 60 fps mode (ws52, patches/game/widescreen.c; free ones in earlier patches):
// ws_part (the task, its count, the part, the model) and ws_edge
constexpr u32 WS_PART = 0x80002E88, WS_EDGE = 0x80002E98, WS_TURN = 0x80002E78;
// ws55's: the task being run (patches/game/task_call.S), 0 in earlier patches
constexpr u32 WS_TASK = 0x80002E84;
// SKIES_INTERP_TASKS=0: don't use the objects (to compare). Read on first use, not at static init:
// Android sets env.txt's variables after the library's static initializers have run.
bool TasksOn()
{
  static const bool on = [] {
    const char* env = std::getenv("SKIES_INTERP_TASKS");
    return !env || env[0] != '0';
  }();
  return on;
}

// The game's addresses per region (USA; Europe and Japan from tools/dolmatch.py's map, exact matches):
// the running task, TaskRunAll (0x244 bytes), TaskRunDeferred (0x164 bytes), the function of a trail's copies and that of
// eff_sparcAnim's sparks
struct TaskAddresses
{
  u32 running, run_all, run_deferred, trail_copy, sparks;
};
const TaskAddresses& Tasks()
{
  static constexpr TaskAddresses USA{0x80311A7C, 0x8022642C, 0x80226984, 0x8004B458, 0x800A4924};
  static constexpr TaskAddresses EUR{0x803150FC, 0x802290DC, 0x80229634, 0x8004B6C8, 0x800A4CD8};
  static constexpr TaskAddresses JAP{0x803114FC, 0x802261A4, 0x802266FC, 0x8004B4A8, 0x800A490C};
  const u8 code = DiscHeader()[3];  // the game id's region letter
  return code == 'P' ? EUR : code == 'J' ? JAP : USA;
}

// [Skies] What the game itself knows of the model it is drawing (read in its code, the same on every disc). The game patch
// numbers a model when the game asks whether it is in the picture. For all that a scene's script moves, for the player and
// for people the game doesn't ask, so they have no numbers. But before a model's strips the game notes where the model's
// corners are, and that is another place for each model.
struct ModelWords
{
  u32 kind;        // not 0 only while an object's models are being drawn; its one bit says by which of the routines
  u32 corners[4];  // by that bit's place within its group of four: where the corners of the model being drawn are
  u32 sent;        // the corners sent so far in this picture: grows with each model that has any
  u32 lock, ask;   // (for the log only) not 0: objects are drawn without asking; bit 0x100: the game asks
};
const ModelWords& Models()
{
  static constexpr ModelWords USA{0x80347228, {0x8030078C, 0x8034664C, 0x803007C0, 0x80346684}, 0x80347EF4, 0x80347530, 0x80347EEC};
  static constexpr ModelWords EUR{0x8034A940, {0x80303DEC, 0x80349C3C, 0x80303E20, 0x80349C74}, 0x8034B5D4, 0x8034AC48, 0x8034B5CC};
  static constexpr ModelWords JAP{0x80346CA8, {0x8030020C, 0x803460CC, 0x80300240, 0x80346104}, 0x80347974, 0x80346FB0, 0x8034796C};
  const u8 code = DiscHeader()[3];  // the game id's region letter
  return code == 'P' ? EUR : code == 'J' ? JAP : USA;
}

// SKIES_INTERP_PIECE_LOG=1 (a test): for each object with 32 draws or more of models without a number, what the words above
// said while it was drawn and what its draws were named by. A line when that differs from the object's last one, and one
// every 60 pictures.
bool PieceLogOn()
{
  static const bool on = [] {
    const char* env = std::getenv("SKIES_INTERP_PIECE_LOG");
    return env && env[0] == '1';
  }();
  return on;
}
struct PieceBursts
{
  u32 outside = 0, inside = 0, locked = 0, asking = 0, kinds = 0;
};
std::unordered_map<u32, PieceBursts> s_piece_bursts;  // by object, this frame

// Which model an object without numbers is drawing, at a burst
void NoteShape(InterpObject& object)
{
  const ModelWords& at = Models();
  const u32 kind = Read32(at.kind);
  if (PieceLogOn())
  {
    PieceBursts& seen = s_piece_bursts[object.task];
    ++(kind ? seen.inside : seen.outside);
    seen.locked += kind && Read32(at.lock) != 0 ? 1 : 0;
    seen.asking += kind && (Read32(at.ask) & 0x100) != 0 ? 1 : 0;
    seen.kinds |= kind;
  }
  if (kind == 0)
    return;
  const u32 corners = Read32(at.corners[std::countr_zero(kind) & 3]);
  if (corners < 0x80000000u || corners >= 0x81800000u)
    return;
  object.corners = corners;
  object.corners_sent = Read32(at.sent);
}

// The frame's end on the game's thread
void PieceLog(const Frame& frame)
{
  if (!PieceLogOn())
    return;
  struct Sum
  {
    u32 func = 0, draws = 0, named = 0, pieces = 0, repeated = 0, order = 2166136261u;
    bool operator==(const Sum&) const = default;
  };
  static std::map<u32, Sum> last;
  std::map<u32, Sum> now;
  for (const Prim& prim : frame.prims)
  {
    if (prim.task == 0 || prim.part != 0 || (prim.ordinal >> 31) != 0)  // (numbered, or out of a recorded block)
      continue;
    Sum& sum = now[prim.task];
    sum.func = prim.func;
    ++sum.draws;
    sum.named += prim.shape != 0 ? 1 : 0;
  }
  for (const Frame::Shape& shape : frame.shapes)
  {
    Sum& sum = now[shape.task];
    ++sum.pieces;
    sum.repeated += shape.repeated ? 1 : 0;
    for (const u32 word : {shape.corners, shape.strips})
      sum.order = (sum.order ^ word) * 16777619u;
  }
  for (const auto& [task, sum] : now)
  {
    const auto before = last.find(task);
    const bool same = before != last.end() && before->second == sum;
    if (sum.draws < 32 || (same && s_serial % 60 != 0))
      continue;
    const PieceBursts seen = s_piece_bursts[task];
    Log("[piece] %llu object %08x of %08x: %u draws, %u named, %u pieces (%u drawn again), order %08x, %s; bursts %u in a model "
        "(locked %u, asking %u, kinds %08x), %u outside\n",
        static_cast<unsigned long long>(s_serial), task, sum.func, sum.draws, sum.named, sum.pieces, sum.repeated, sum.order,
        same ? "as before" : before != last.end() ? "CHANGED" : "first", seen.inside, seen.locked, seen.asking, seen.kinds, seen.outside);
  }
  last = std::move(now);
  s_piece_bursts.clear();
}

// Whether the page of results after a fight is open: the word its routine keeps its step in is 1 from when its pieces are
// loaded until it has closed (0 at the start, 2 or more after). One word a frame.
bool ResultsOpen()
{
  const u8 code = DiscHeader()[3];
  return Read32(code == 'P' ? 0x8034A4D0u : code == 'J' ? 0x80346850u : 0x80346DD0u) == 1;
}

// [Skies] One object of eff_sparcAnim draws up to a few sparks (a scene's beams, sparks and splinters), each only while its
// middle is on the screen. One going and another coming in the same picture were one draw before and one now: paired, and
// the in-between stood halfway between the two, right before the camera (me017h's white beams, three times as wide). Each
// spark has a size of its own for its whole life, and the game puts it (its reach on the screen, a float) in the object's
// work area before it draws the spark: that tells them apart. SKIES_INTERP_SPARKS=0 turns it off (to compare).
u32 SparkOf(u32 task)
{
  static const bool on = [] {
    const char* env = std::getenv("SKIES_INTERP_SPARKS");
    return !env || env[0] != '0';
  }();
  if (!on || !task || Read32(task) != Tasks().sparks)
    return 0;
  const auto in_ram = [](u32 at, u32 bytes) { return at >= 0x80000000u && at < 0x81800000u && bytes <= 0x81800000u - at; };
  const u32 work = Read32(task + 0x24);
  if (!in_ram(work, 0x26Cu))
    return 0;
  const u32 size = Read32(work + 0x258);
  // Sparks of one size (62 of the scenes' 205 emitters with several): their number tells them apart instead. The game
  // writes the places of the spark it is about to draw, moved to the object's place, into a row of their own (+0x268):
  // the first of them is that of one spark's newest record (+0x264, one record per trail copy).
  const u32 count = Read32(work + 0x204) & 0xFFFFu, copies = Read32(work + 0x234) >> 16;
  const u32 sparks = Read32(work + 0x260), records = Read32(work + 0x264), drawn = Read32(work + 0x268);
  if (count < 2 || count > 256 || copies == 0 || copies > 256 || !in_ram(sparks, count * 0x4Cu) ||
      !in_ram(records, count * copies * 0x34u) || !in_ram(drawn, 0x34u))
    return size;
  u32 alike = 0;
  for (u32 i = 0; i < count; ++i)
    alike += Read32(sparks + i * 0x4Cu + 0x1Cu) == size;
  if (alike < 2)
    return size;
  const auto real = [](u32 at) { return std::bit_cast<float>(Read32(at)); };
  for (u32 i = 0; i < count; ++i)
  {
    const u32 record = records + i * copies * 0x34u;
    bool same = Read32(sparks + i * 0x4Cu + 4) == 0 && Read32(sparks + i * 0x4Cu + 0x1Cu) == size;  // 0: it lives
    for (u32 axis = 0; same && axis < 12; axis += 4)
      same = real(record + axis) + real(work + 0x24Cu + axis) == real(drawn + axis);
    if (same)
      return size + 1 + i;
  }
  return size;
}

// SKIES_INTERP_NEWCOMERS: 0 off, 1 (the default) a piece that just came into the picture and follows no object takes the
// camera's motion (NewcomersMode), 2 the same and each picture's pieces in the log, 3 only the log: nothing moves
int NewcomersMode()
{
  static const int mode = [] {
    const char* env = std::getenv("SKIES_INTERP_NEWCOMERS");
    return env ? std::clamp(std::atoi(env), 0, 3) : 1;
  }();
  return mode;
}

// Snow, storms and rain by the function of their object, which stay out of it (yuki, its flakes, fldRain, fldStorm1,
// fldStorm2, stormgrd in the game's behaviour table)
bool IsWeather(u32 func)
{
  static constexpr std::array<u32, 6> USA{0x8010361C, 0x801034BC, 0x8011A2D4, 0x800DCB78, 0x800C7398, 0x8019C190};
  static constexpr std::array<u32, 6> EUR{0x80103C80, 0x80103B20, 0x8011A938, 0x800DCFD0, 0x800C775C, 0x8019D454};
  static constexpr std::array<u32, 6> JAP{0x801035FC, 0x8010349C, 0x8011A2B4, 0x800DCB64, 0x800C7380, 0x8019C2C8};
  const u8 code = DiscHeader()[3];
  const std::array<u32, 6>& list = code == 'P' ? EUR : code == 'J' ? JAP : USA;
  return std::find(list.begin(), list.end(), func) != list.end();
}

// What became of the pieces without a partner or a motion (SKIES_INTERP_NEWCOMERS), since the last lines in the log
enum Newcomer : u32 { NEW_MOVED, NEW_FLAT, NEW_WEATHER, NEW_SHEET, NEW_AGAINST, NEW_COUNT };
constexpr const char* NEWCOMER_NAMES[NEW_COUNT] = {"moved", "flat or no object", "weather", "sheet", "own way"};
u64 s_newcomers[NEW_COUNT] = {};
u64 s_newcomers_first = 0;  // of the moved ones: nothing was known of their kind
u64 s_newcomers_drawn = 0, s_newcomers_held = 0;  // moved in an in-between, or held back by their texture's group

// The name an object's draws are paired by: its address, a spark's with its size (spread over the word)
u32 PairName(const InterpObject& object)
{
  if (!object.task || !object.piece)
    return object.task;
  const u32 name = object.task ^ (object.piece * 0x9E3779B1u);
  return name ? name : object.task;
}

// [Skies] The deferred task being run (decomp docs/draw.md, TaskRunDeferred). The deferred pass doesn't update the
// running task, but its loop keeps r30 = &gTaskDeferredList[i] while it calls list entry i's function (r29 = the task).
// A callee that needs r30 saves it in its own frame, so the value is in r30 now or in a saved word between the stack
// pointer and TaskRunDeferred's frame. The list's address and count are read from TaskRunDeferred's own code (the same
// instructions on every disc). The pyramid's flames and glows are deferred tasks (issue #18): before this they had no
// object, and depth sorting swapped them.
struct DeferredList
{
  u32 list = 0, count = 0;  // 0: not found
};
const DeferredList& Deferred()
{
  static const DeferredList found = [] {
    DeferredList d;
    const u32 at = Tasks().run_deferred;
    const u32 lis = Read32(at + 0x48), addi = Read32(at + 0x50), lwz = Read32(at + 0x114);
    // lis r3,hi / addi r30,r3,lo / lwz r0,count(r13)
    if ((lis & 0xFFFF0000u) != 0x3C600000u || (addi & 0xFFFF0000u) != 0x3BC30000u || (lwz & 0xFFFF0000u) != 0x800D0000u)
    {
      Log("[interp] TaskRunDeferred not as expected (%08x %08x %08x): deferred tasks get no object\n", lis, addi, lwz);
      return d;
    }
    d.list = (lis << 16) + static_cast<u32>(static_cast<s32>(static_cast<s16>(addi & 0xFFFFu)));
    d.count = g_cpu.gpr[13] + static_cast<u32>(static_cast<s32>(static_cast<s16>(lwz & 0xFFFFu)));
    return d;
  }();
  return found;
}
// The task whose function runs now. The game's own word (all there is before ws55) also takes a task that the running one
// has just started, so a fighter that starts an effect and then draws itself was the effect to us: no partner in this
// picture nor the next.
u32 RunningTask()
{
  const u32 task = Read32(WS_TASK);
  return task ? task : Read32(Tasks().running);
}

// Whether the code the task function was in when it called down (its callee's saved return address, at its frame + 4)
// is the task's own function (+0x00, the class): a stale copy of another entry is another class's, or same-class
// entries save r30 in the same slot, where the current one has overwritten it.
bool InTaskFunction(u32 task, u32 task_frame)
{
  if (task < 0x80000000u || task >= 0x81800000u)
    return false;
  if (task_frame == g_cpu.gpr[1])  // the task function is writing itself: nothing saved below it
    return true;
  const u32 function = Read32(task), at = Read32(task_frame + 4);
  return at >= function && at - function < 0x4000u;
}
u32 DeferredTask(u32 sp, u32 task_frame, u32 deferred_frame)
{
  if (const u32 task = Read32(WS_TASK))
    return task;
  const DeferredList& d = Deferred();
  if (!d.list)
    return 0;
  const s32 count = static_cast<s32>(Read32(d.count));
  if (count <= 0 || count > 0x400)
    return 0;
  const u32 end = d.list + static_cast<u32>(count) * 4u;
  const auto in_list = [&](u32 v) { return v >= d.list && v < end && (v & 3u) == 0; };
  if (in_list(g_cpu.gpr[30]))
    return Read32(g_cpu.gpr[30]);
  // The slot found last time, while it still holds the entry (called once per FIFO burst: ~3,300 times a frame in the
  // pyramid, a full scan each time cost the game thread a millisecond or two)
  static u32 cached_frame = 0, cached_slot = 0, cached_entry = 0;
  if (task_frame == cached_frame && cached_slot >= sp && cached_slot < deferred_frame &&
      Read32(cached_slot) == cached_entry && in_list(cached_entry) && InTaskFunction(Read32(cached_entry), task_frame))
    return Read32(cached_entry);
  // Saved words, outermost first (the task function saves r30 at the top of its frame); the first whose task is the
  // class the code is in, else the outermost
  u32 outermost = 0;
  for (u32 a = deferred_frame - 4; a >= sp && a + 0x4000u >= deferred_frame; a -= 4)
  {
    const u32 v = Read32(a);
    if (!in_list(v))
      continue;
    if (InTaskFunction(Read32(v), task_frame))
    {
      cached_frame = task_frame;
      cached_slot = a;
      cached_entry = v;
      return Read32(v);
    }
    if (!outermost)
      outermost = v;
  }
  return outermost ? Read32(outermost) : 0;
}

// The running task, if the guest is inside TaskRunAll's call of it now: a saved return address on the
// guest stack (each frame's back chain word, the caller's return address at the frame above +4) inside
// TaskRunAll and none inside TaskRunDeferred first; inside TaskRunDeferred's call, the deferred task (DeferredTask).
u32 DrawTask(bool* deferred = nullptr)
{
  if (deferred)
    *deferred = false;
  const TaskAddresses& t = Tasks();
  u32 sp = g_cpu.gpr[1];
  for (int i = 0; i < 32; ++i)
  {
    if (sp < 0x80000000u || sp >= 0x81800000u)
      return 0;
    const u32 next = Read32(sp);
    if (next < 0x80000000u || next >= 0x81800000u || next <= sp)
      return 0;
    const u32 ret = Read32(next + 4);
    if (ret >= t.run_all && ret < t.run_all + 0x244)
      return RunningTask();
    // Its call of a task (bctrl at +0x108); its own calls of DrawSubmit replay recorded blocks, which carry their objects
    if (ret == t.run_deferred + 0x10C)
    {
      if (deferred)
        *deferred = true;
      return DeferredTask(g_cpu.gpr[1], sp, next);
    }
    if (ret >= t.run_deferred && ret < t.run_deferred + 0x164)
      return 0;
    sp = next;
  }
  return 0;
}
// The game's thread
std::vector<size_t> s_unkeyed;  // loads in s_current still waiting for the draw that uses them
AudioPressure s_audio_pressure;
unsigned s_fresh_needed = 0;
// The in-betweens give way while the sound runs low. SKIES_INTERP_AUDIO=1: on (the Steam Deck's list, deck_profile.cpp).
// Elsewhere off: a stop is made up for at once either way, and 60 fps would only be lost for a moment
bool AudioAdaptive()
{
  static const bool on = [] {
    const char* option = std::getenv("SKIES_INTERP_AUDIO");
    const char* adaptive = std::getenv("SKIES_INTERP_ADAPTIVE");
    return !(adaptive && adaptive[0] == '0') && option && std::atoi(option) == 1;
  }();
  return on;
}

bool s_on_game = false;         // recording
bool s_recording = false;       // this frame's stream is complete so far (not over the cap)
// The video thread
bool s_on = false;  // replaying
u64 s_frames = 0, s_interpolated = 0;
// Whether the next frames are worth recording (the budget's, on the video thread, for the game's)
std::atomic<bool> s_record_wanted{true};

// A frame's recording beyond this (no XFB copy ending it: a long load) is dropped.
constexpr size_t MAX_RECORDED_BYTES = 64u << 20;

void Sort(Frame& frame)
{
  if (frame.sorted)
    return;
  // (the keys beside the indices: through the frame's loads and draws every comparison was two cache misses)
  struct LoadKey
  {
    u64 key;
    u32 address_count;
    u32 index;
  };
  static std::vector<LoadKey> loads;
  loads.resize(frame.loads.size());
  for (u32 i = 0; i < loads.size(); ++i)
  {
    const Load& load = frame.loads[i];
    loads[i] = {load.key, (u32{load.address} << 8) | load.count, i};
  }
  std::sort(loads.begin(), loads.end(), [](const LoadKey& a, const LoadKey& b) {
    return a.address_count != b.address_count ? a.address_count < b.address_count
           : a.key != b.key                   ? a.key < b.key
                                              : a.index < b.index;
  });
  frame.load_order.resize(loads.size());
  for (size_t i = 0; i < loads.size(); ++i)
    frame.load_order[i] = loads[i].index;
  static std::vector<std::pair<u64, u32>> prims;
  prims.resize(frame.prims.size());
  for (u32 i = 0; i < prims.size(); ++i)
    prims[i] = {frame.prims[i].key, i};
  std::sort(prims.begin(), prims.end());
  frame.prim_order.resize(prims.size());
  for (size_t i = 0; i < prims.size(); ++i)
    frame.prim_order[i] = prims[i].second;
  frame.sorted = true;
}

bool IsMatrixOrProjection(u32 address)
{
  return address < XFMEM_POSMATRICES_END ||
         (address >= XFMEM_NORMALMATRICES && address < XFMEM_NORMALMATRICES_END) ||
         (address >= XFMEM_POSTMATRICES && address < XFMEM_POSTMATRICES_END) ||
         (address >= XFMEM_SETPROJECTION && address < XFMEM_SETPROJECTION + 6);
}

// SKIES_INTERP_COLOURS: 0 off, otherwise a mask (default 31): 1 lights, 2 the chans' colour registers (on since the replay
// reads the game's held screen copy, and lights' vectors follow the camera: before, they made the Red Alarm scene and the
// first-person reef worse), 4 direct vertex
// colours, 8 indexed colours and texture coordinates, 16 direct texture coordinates
int ColourMask()
{
  static const int mask = [] {
    const char* env = std::getenv("SKIES_INTERP_COLOURS");
    return env ? std::atoi(env) : 31;
  }();
  return mask;
}

// How a word of an XF load is blended: floats (matrices, a light's attenuation, position and direction), a packed RGBA
// colour (a light's, the chans' ambient and material), or not at all (the lights' unused words, the chans' other
// settings: the current frame's stay)
enum class Word : u8 { Float, Colour, Keep };

Word WordKind(u32 address)
{
  if (address >= XFMEM_LIGHTS && address < XFMEM_LIGHTS_END)
  {
    const u32 w = address & 15;
    return w < 3 ? Word::Keep : w == 3 ? Word::Colour : Word::Float;
  }
  if (address >= XFMEM_AMBIENT0 && address <= XFMEM_MATERIAL1)
    return Word::Colour;
  if (address >= 0x1000 && address < 0x1020)
    return Word::Keep;
  return Word::Float;
}

// [Skies] A light's position (words 10-12) and direction (13-15) are in view space, and so are the normals of the
// draws they light: the game lights view-space draws (the map, models transformed on the CPU), whose normals aren't
// blended. The previous frame's light, blended as it is, lit the current frame's normals from where the camera was (the
// first-person reef switch: the sun at T=0 put the strict test from 637 to 2,755 per in-between); it is first taken into
// the current frame's view by the rigid motion of the object it lights, or the camera's when that object isn't rigid
// (BlendLightVectors), so only the light's own motion is blended (the Red Alarm's turning beacon); without a motion
// they stay the current frame's. A light the game holds fixed to the camera (most battle lights) is carried too: the
// normals it meets are the current frame's, so at T=0 only the carried light gives the previous frame's shading
// (left as sent, the Antonio battle's strict test was 1,710 per in-between, carried 1,664; T=0.5 the same).
bool LightVectorWord(u32 address)
{
  return address >= XFMEM_LIGHTS && address < XFMEM_LIGHTS_END && (address & 15) >= 10;
}

// A load of lights or colours (not counted with the matrices when frames are told apart)
bool IsColourLoad(u32 address, u32 count)
{
  return (address >= XFMEM_LIGHTS && address < XFMEM_LIGHTS_END) ||
         (address >= 0x1000 && address <= XFMEM_MATERIAL1 && address + count > XFMEM_AMBIENT0);
}

float ColourDistance(const u8* c, const u8* p)
{
  float sum = 0.0f;
  for (int k = 0; k < 4; ++k)
    sum += std::fabs(static_cast<float>(c[k]) - static_cast<float>(p[k]));
  return sum * (1.0f / 255.0f);
}

// The distance between two loads' word (the alignment's cost)
float WordDistance(u32 address, const u8* c, const u8* p)
{
  switch (WordKind(address))
  {
  case Word::Colour:
    return ColourDistance(c, p);
  case Word::Keep:
    return 0.0f;
  default:
    return std::fabs(std::bit_cast<float>(BE32(c)) - std::bit_cast<float>(BE32(p)));
  }
}

// [Skies] Whether n bytes are equal, inline for the sizes of a vertex attribute (memcmp was a call per vertex)
bool SameBytes(const u8* a, const u8* b, u32 n)
{
  switch (n)
  {
  case 1: return a[0] == b[0];
  case 2: return a[0] == b[0] && a[1] == b[1];
  case 4:
  {
    u32 x, y;
    std::memcpy(&x, a, 4);
    std::memcpy(&y, b, 4);
    return x == y;
  }
  case 8:
  {
    u64 x, y;
    std::memcpy(&x, a, 8);
    std::memcpy(&y, b, 8);
    return x == y;
  }
  case 12:
  {
    u64 x, y;
    u32 z, w;
    std::memcpy(&x, a, 8);
    std::memcpy(&y, b, 8);
    std::memcpy(&z, a + 8, 4);
    std::memcpy(&w, b + 8, 4);
    return x == y && z == w;
  }
  default: return std::memcmp(a, b, n) == 0;
  }
}

float ReadFloat(const u8* p)
{
  return std::bit_cast<float>(BE32(p));
}

void WriteFloat(u8* p, float value)
{
  const u32 word = std::bit_cast<u32>(value);
  p[0] = static_cast<u8>(word >> 24);
  p[1] = static_cast<u8>(word >> 16);
  p[2] = static_cast<u8>(word >> 8);
  p[3] = static_cast<u8>(word);
}

// Whether two loads of the same matrix are close enough to blend: a large jump means a camera cut
// or a different object, which should snap rather than smear.
bool Blendable(const Load& load, const u8* cur, const u8* prev)
{
  for (u32 i = 0; i < load.count; ++i)
  {
    const u32 address = load.address + i;
    if (WordKind(address) != Word::Float)
      continue;
    const float c = ReadFloat(cur + i * 4), p = ReadFloat(prev + i * 4);
    if (!std::isfinite(c) || !std::isfinite(p))
      return false;
    const bool translation =
        (address < XFMEM_POSMATRICES_END ||
         (address >= XFMEM_POSTMATRICES && address < XFMEM_POSTMATRICES_END)) &&
        (address & 3) == 3;
    const float slack = translation ? 200.0f : 0.5f;
    if (std::fabs(c - p) > 0.5f * std::max(std::fabs(c), std::fabs(p)) + slack)
      return false;
  }
  return true;
}

// A position matrix blended element by element shrinks while it turns: halfway through a 90 degree turn
// its axes are 0.71 as long, through a 180 degree one they vanish, so a character turning round in one
// frame collapsed to a sliver in the in-between picture (issue #35's "warping"; Vyse turning back on
// Tenkou Island's stairs). Each whole 3x4 matrix in the load: an axis (the 3x3 part's columns) shorter
// than 0.7 of the frames' mean length (about a 90 degree turn or more in one frame) snaps the matrix to
// the current frame's, as a cut; otherwise the axes get the mean length back. The translation column is
// left as blended. `out` holds the blended words. [Skies] Whether a matrix snaps is decided at the middle (t = 0.5) for
// every t, and it snaps to the previous frame's before the middle and the current frame's after (as a flipbook step):
// at the display's rate (several in-betweens a frame) a part turning round was blended early, snapped in the middle
// and blended again late, stepping new -> shrunken -> new.
void KeepMatrixScale(const Load& load, const u8* cur, const u8* prev, float t, u8* out)
{
  // Position matrices: 3 rows of 4 words from a multiple of 4. Normal matrices (lighting): 3 rows of 3 words
  // from 0x400 plus a multiple of 3, treated the same so a snapped model isn't lit by a shrunken normal matrix.
  u32 stride, size, end;
  if (load.address < XFMEM_POSMATRICES_END && (load.address & 3) == 0)
    stride = 4, size = 12, end = XFMEM_POSMATRICES_END;
  else if (load.address >= XFMEM_NORMALMATRICES && load.address < XFMEM_NORMALMATRICES_END &&
           (load.address - XFMEM_NORMALMATRICES) % 3 == 0)
    stride = 3, size = 9, end = XFMEM_NORMALMATRICES_END;
  else
    return;
  for (u32 m = 0; m + size <= load.count && load.address + m + size <= end; m += size)
  {
    float scale[3];
    bool snap = false;
    for (u32 col = 0; col < 3 && !snap; ++col)
    {
      float lc = 0, lp = 0, lh = 0;
      for (u32 row = 0; row < 3; ++row)
      {
        const u32 w = (m + row * stride + col) * 4;
        const float c = ReadFloat(cur + w), p = ReadFloat(prev + w), h = p + (c - p) * 0.5f;
        lc += c * c;
        lp += p * p;
        lh += h * h;
      }
      const float target = std::sqrt(lp) + (std::sqrt(lc) - std::sqrt(lp)) * 0.5f;
      snap = target > 0.0f && std::sqrt(lh) < 0.7f * target;
    }
    if (snap)
      ++s_stat_matrix_snaps;
    const u8* snap_to = t < 0.5f ? prev : cur;
    for (u32 col = 0; col < 3 && !snap; ++col)
    {
      float lc = 0, lp = 0, lb = 0;
      for (u32 row = 0; row < 3; ++row)
      {
        const u32 w = (m + row * stride + col) * 4;
        const float c = ReadFloat(cur + w), p = ReadFloat(prev + w), b = ReadFloat(out + w);
        lc += c * c;
        lp += p * p;
        lb += b * b;
      }
      const float target = std::sqrt(lp) + (std::sqrt(lc) - std::sqrt(lp)) * t;
      const float blended = std::sqrt(lb);
      scale[col] = target > 0.0f && blended > 0.0f ? target / blended : 1.0f;
    }
    for (u32 row = 0; row < 3; ++row)
    {
      for (u32 col = 0; col < 3; ++col)
      {
        const u32 w = (m + row * stride + col) * 4;
        WriteFloat(out + w, snap ? ReadFloat(snap_to + w) : ReadFloat(out + w) * scale[col]);
      }
      if (snap && stride == 4)
      {
        const u32 w = (m + row * 4 + 3) * 4;
        WriteFloat(out + w, ReadFloat(snap_to + w));
      }
    }
  }
}

// Whether a float vertex position jumps between frames: a coordinate moves more than half its value
// and more than 50 units, or a tenth of the vertex's distance from the camera if that is more (the
// positions are in view space: turning the camera moves a far-off vertex's coordinate a lot).
bool VertexJumps(const u8* cur, const u8* prev, u32 count)
{
  // [Skies] Unmoved (most of a still scene's vertices): a move of 0 is never past the slack, which is at least 50
  if (SameBytes(cur, prev, count * 4))
  {
    for (u32 k = 0; k < count; ++k)
      if ((BE32(cur + k * 4) & 0x7F800000u) == 0x7F800000u)
        return true;
    return false;
  }
  float c[3] = {}, p[3] = {};
  bool near = true;
  for (u32 k = 0; k < count; ++k)
  {
    c[k] = ReadFloat(cur + k * 4);
    p[k] = ReadFloat(prev + k * 4);
    near = near && std::fabs(c[k] - p[k]) <= 50.0f;
  }
  // [Skies] Every move within the least slack (false for an infinite one or not a number): most of the rest
  if (near)
    return false;
  for (u32 k = 0; k < count; ++k)
    if (!std::isfinite(c[k]) || !std::isfinite(p[k]))
      return true;
  const float length = std::sqrt(std::max(c[0] * c[0] + c[1] * c[1] + c[2] * c[2],
                                          p[0] * p[0] + p[1] * p[1] + p[2] * p[2]));
  const float slack = std::max(50.0f, 0.1f * length);
  for (u32 k = 0; k < count; ++k)
  {
    if (std::fabs(c[k] - p[k]) > std::max(0.5f * std::max(std::fabs(c[k]), std::fabs(p[k])), slack))
      return true;
  }
  return false;
}

// Whether a draw's float positions blended halfway shrink: the RMS distance of its vertices from their
// mean, blended, under 0.7 of the frames' (blended) value. Characters the game skins on the CPU send
// positions, not matrices, so a model turning round in one frame was blended vertex by vertex into a
// sliver (issue #35's "warping"; Vyse turning back on Tenkou Island's stairs); such a draw snaps, as a
// jump. Draws too small to judge (a point, a line) don't count.
bool Collapses(const u8* cur_data, const u8* prev_data, const Prim& prim, float t)
{
  if (prim.num_vertices < 3)
    return false;
  double mc[3] = {}, mp[3] = {};
  for (u32 v = 0; v < prim.num_vertices; ++v)
  {
    const u32 at = v * prim.vertex_size + prim.pos_offset;
    for (u32 k = 0; k < prim.pos_count; ++k)
    {
      mc[k] += ReadFloat(cur_data + at + k * 4);
      mp[k] += ReadFloat(prev_data + at + k * 4);
    }
  }
  for (u32 k = 0; k < 3; ++k)
    mc[k] /= prim.num_vertices, mp[k] /= prim.num_vertices;
  double rc = 0, rp = 0, rb = 0;
  for (u32 v = 0; v < prim.num_vertices; ++v)
  {
    const u32 at = v * prim.vertex_size + prim.pos_offset;
    for (u32 k = 0; k < prim.pos_count; ++k)
    {
      const double c = ReadFloat(cur_data + at + k * 4) - mc[k];
      const double p = ReadFloat(prev_data + at + k * 4) - mp[k];
      const double b = p + (c - p) * t;
      rc += c * c, rp += p * p, rb += b * b;
    }
  }
  rc = std::sqrt(rc), rp = std::sqrt(rp), rb = std::sqrt(rb);
  const double target = rp + (rc - rp) * t;
  if (!(target > 1e-6) || !std::isfinite(rb))
    return false;
  return rb < 0.7 * target;
}

// Pairs two lists of alike items, n_cur in this frame and n_prev in the previous one, allowing for
// items that appear or go (one of many cloud strips culled): the lists are aligned by dynamic
// programming in a band around the diagonal by distance(i, j); pair(i, j) is called for each pair.
// Returns how many items were left without a partner. The Dolphin build's Align. [Skies] gap_floor(is_cur, index), if
// given, is the least a gap costs for that item (issue #24, below).
struct NoGapFloor
{
  float operator()(bool, int) const { return 0.0f; }
};
template <typename Distance, typename PairFn, typename GapFloor = NoGapFloor>
int Align(int n_cur, int n_prev, const Distance& distance, const PairFn& pair, const GapFloor& gap_floor = GapFloor{})
{
  if (n_cur == 1 && n_prev == 1)
  {
    pair(0, 0);
    return 0;
  }
  const int band = std::abs(n_cur - n_prev) + 3;
  const int width = 2 * band + 1;
  // A kind whose count changes by hundreds (particles) would make the table huge: pair those in
  // order.
  if (static_cast<s64>(n_cur + 1) * width > 200000)
  {
    for (int i = 0; i < std::min(n_cur, n_prev); ++i)
      pair(i, i);
    return std::abs(n_cur - n_prev);
  }
  // [Skies] As many items as before, each at the same place (most kinds, most frames: the save point's ~1800 matrices,
  // 40 of them changed): in order, as the test below decides (the table's cost is never below 0), without the table
  float in_order = -1.0f;
  if (n_cur == n_prev)
  {
    in_order = 0.0f;
    for (int k = 0; k < n_cur; ++k)
      in_order += distance(k, k);
    if (in_order == 0.0f)
    {
      for (int k = 0; k < n_cur; ++k)
        pair(k, k);
      return 0;
    }
  }
  static std::vector<float> cost_table, typical, cur_floor, prev_floor;
  static std::vector<u8> move_table;
  // [Skies] Each item's gap floor, once (the table asked for it at every cell, a square root each)
  cur_floor.resize(n_cur);
  prev_floor.resize(n_prev);
  for (int i = 0; i < n_cur; ++i)
    cur_floor[i] = gap_floor(true, i);
  for (int j = 0; j < n_prev; ++j)
    prev_floor[j] = gap_floor(false, j);
  // A gap costs a few times the typical motion of an item, so unpaired items only win over a
  // pairing that is clearly wrong.
  typical.clear();
  for (int i = 0; i < n_cur; ++i)
  {
    float nearest = 1e30f;
    for (int j = std::max(0, i - 1); j <= std::min(n_prev - 1, i + 1); ++j)
      nearest = std::min(nearest, distance(i, j));
    // [Skies] Not one whose neighbours are all kept apart from it: with half of a kind so (another object's, new in the
    // picture) the gap was endless, every cell of the table full, and none of the kind was paired (a deck's railing)
    if (nearest < 1e30f)
      typical.push_back(nearest);
  }
  if (typical.empty())
    typical.push_back(0.0f);
  std::nth_element(typical.begin(), typical.begin() + typical.size() / 2, typical.end());
  const float gap = std::max(4.0f * typical[typical.size() / 2], 1.0f);
  // [Skies] As many items as before: any order but the diagonal has two gaps at least (as many new items as gone ones),
  // so the table's cost is at least the lesser of the in-order cost and 2 gaps; when that can't be under half the
  // in-order cost, the test below keeps the order without the table. Not when the in-order cost reaches 1e30 (pairs
  // kept apart): the table's cells stop at 1e30, under half of it, and the walk then pairs nothing.
  if (n_cur == n_prev && in_order < 1e30f && 2.0f * gap >= 0.5f * in_order)
  {
    for (int k = 0; k < n_cur; ++k)
      pair(k, k);
    return 0;
  }
  // cost_table[i][d]: best cost with i current and j = i + d - band previous items used.
  cost_table.assign(static_cast<size_t>(n_cur + 1) * width, 1e30f);
  move_table.assign(static_cast<size_t>(n_cur + 1) * width, 0);
  const auto at = [&](int i, int j) -> int {
    const int d = j - i + band;
    return (d < 0 || d >= width || j < 0 || j > n_prev) ? -1 : i * width + d;
  };
  cost_table[at(0, 0)] = 0.0f;
  for (int i = 0; i <= n_cur; ++i)
  {
    for (int j = std::max(0, i - band); j <= std::min(n_prev, i + band); ++j)
    {
      const int here = at(i, j);
      if (here < 0 || (i == 0 && j == 0))
        continue;
      float best = 1e30f;
      u8 move = 0;
      if (i > 0 && j > 0 && at(i - 1, j - 1) >= 0)
      {
        const float c = cost_table[at(i - 1, j - 1)] + distance(i - 1, j - 1);
        if (c < best)
          best = c, move = 1;  // pair
      }
      if (i > 0 && at(i - 1, j) >= 0)
      {
        const float c = cost_table[at(i - 1, j)] + std::max(gap, cur_floor[i - 1]);
        if (c < best)
          best = c, move = 2;  // a new item
      }
      if (j > 0 && at(i, j - 1) >= 0)
      {
        const float c = cost_table[at(i, j - 1)] + std::max(gap, prev_floor[j - 1]);
        if (c < best)
          best = c, move = 3;  // an item that went
      }
      cost_table[here] = best;
      move_table[here] = move;
    }
  }
  int i = n_cur, j = n_prev;
  int unpaired = 0;
  if (at(i, j) < 0)
    return n_cur;  // outside the band: leave this kind unblended
  // As many items as before: in order, unless the alignment is far better (motion faster than the
  // items' spacing made a neighbour's old position look closer: seams in spinning strips).
  if (n_cur == n_prev)
  {
    if (!(cost_table[at(i, j)] < 0.5f * in_order))
    {
      for (int k = 0; k < n_cur; ++k)
        pair(k, k);
      return 0;
    }
  }
  while (i > 0 || j > 0)
  {
    const u8 move = move_table[at(i, j)];
    if (move == 1)
    {
      pair(i - 1, j - 1);
      --i, --j;
    }
    else if (move == 2)
    {
      --i, ++unpaired;
    }
    else if (move == 3)
    {
      --j, ++unpaired;
    }
    else
    {
      break;
    }
  }
  return unpaired;
}

// [Skies] The game's text (decomp text.c, TextFlush): one quad a letter, straight on the screen, all with the same key. A
// letter was paired with whatever letter stood in its place in the order or was nearest: when a text changed (the shop's
// cursor on another line), its letters stood halfway to other letters' places, and before the middle showed the other half
// of their picture (two letters share one: "Oarr" for "Nasr"; issue #59). So text is paired by the line: the same letters
// at the same distances. SKIES_INTERP_LETTERS=0: as other draws (to compare).
bool PairsText()
{
  static const bool on = [] {
    const char* env = std::getenv("SKIES_INTERP_LETTERS");
    return !env || env[0] != '0';
  }();
  return on;
}

struct TextLine
{
  u64 name = 0;             // of its letters, in order
  u32 first = 0, count = 0;  // in the list of the frame's letters
  float x = 0.0f, y = 0.0f;  // its first letter's corner
};

const u8* Corner(const Frame& frame, const Prim& prim)
{
  return frame.stream.data() + prim.data_offset + prim.pos_offset;
}

// The frame's letters (indices in Frame::prims) and its lines: letters one after the other at one height, at most a space
// between them (so the columns of a table are lines of their own)
void FindLines(const Frame& frame, std::vector<u32>* letters, std::vector<TextLine>* lines)
{
  letters->clear();
  lines->clear();
  float end = 0.0f, width = 0.0f;
  for (u32 i = 0; i < frame.prims.size(); ++i)
  {
    const Prim& prim = frame.prims[i];
    if (prim.letter == 0)
      continue;
    const u8* p = Corner(frame, prim);
    const float x = ReadFloat(p), y = ReadFloat(p + 4);
    const bool goes_on = !lines->empty() && std::fabs(y - lines->back().y) < 0.01f && x > end - 0.5f * width &&
                         x <= end + 1.5f * width && frame.prims[letters->back()].task == prim.task;
    if (!goes_on)
      lines->push_back({0, static_cast<u32>(letters->size()), 0, x, y});
    TextLine& line = lines->back();
    line.name = (line.name ^ prim.letter) * 0x9E3779B97F4A7C15u;
    ++line.count;
    letters->push_back(i);
    end = ReadFloat(p + prim.vertex_size);  // the second corner: top right
    width = end - x;
  }
}

// How far a window and its text go in one step at most to glide (a menu's 57). Further: another place, as before
constexpr float SLIDE_MOST = 120.0f;

// A window that slides (the camp menu's, out of 14 to 23 quads): its alike tiles were paired by place, but in one step it
// moves further than a tile is wide, so they took their neighbour's, or none, and it stood at its new place while its text
// was halfway. When a flat object has as many draws as before and at least three quarters of them, taken in their order,
// went exactly the same way, that is it: those are paired so and glide as one. slides: by cur_frame.prims index, 1: such a
// draw. False: no such window. SKIES_INTERP_SLIDES=0: off.
bool FindSlides(const Frame& cur_frame, const Frame& prev_frame, const std::vector<std::pair<u32, u32>>& cur_tasks,
                const std::vector<std::pair<u32, u32>>& prev_tasks, std::vector<const Prim*>* partner, std::vector<u8>* exact,
                std::vector<u8>* slides)
{
  static const bool on = [] {
    const char* env = std::getenv("SKIES_INTERP_SLIDES");
    return !env || env[0] != '0';
  }();
  slides->assign(cur_frame.prims.size(), 0);
  if (!on)
    return false;
  static std::vector<u32> mine, theirs;
  static std::vector<std::array<float, 2>> ways;  // by place in mine; NaN: not moved as a whole, or another shape
  constexpr float NONE = std::numeric_limits<float>::quiet_NaN();
  bool any = false;
  for (size_t a = 0, b = 0; a < cur_tasks.size(); a = b)
  {
    const u32 task = cur_tasks[a].first;
    mine.clear(), theirs.clear();
    for (b = a; b < cur_tasks.size() && cur_tasks[b].first == task; ++b)
      if (const Prim& prim = cur_frame.prims[cur_tasks[b].second]; prim.on_screen && prim.letter == 0 && prim.num_vertices != 0)
        mine.push_back(cur_tasks[b].second);
    if (task == 0 || mine.size() < 3)
      continue;
    for (auto it = std::lower_bound(prev_tasks.begin(), prev_tasks.end(), std::make_pair(task, 0u)); it != prev_tasks.end() && it->first == task; ++it)
      if (const Prim& prim = prev_frame.prims[it->second]; prim.on_screen && prim.letter == 0 && prim.num_vertices != 0)
        theirs.push_back(it->second);
    if (theirs.size() != mine.size() || cur_frame.prims[mine[0]].func != prev_frame.prims[theirs[0]].func)
      continue;
    ways.assign(mine.size(), {NONE, NONE});
    for (size_t k = 0; k < mine.size(); ++k)
    {
      const Prim &prim = cur_frame.prims[mine[k]], &old = prev_frame.prims[theirs[k]];
      if (prim.num_vertices != old.num_vertices || prim.vertex_size != old.vertex_size || prim.pos_offset != old.pos_offset ||
          prim.pos_format != FORMAT_FLOAT || old.pos_format != FORMAT_FLOAT || prim.pos_count != 3 || old.pos_count != 3)
        continue;
      const u8 *c = Corner(cur_frame, prim), *q = Corner(prev_frame, old);
      const float x = ReadFloat(c) - ReadFloat(q), y = ReadFloat(c + 4) - ReadFloat(q + 4);
      bool whole = std::fabs(x) <= SLIDE_MOST && std::fabs(y) <= SLIDE_MOST;
      for (u32 v = 1; v < prim.num_vertices && whole; ++v)
        whole = std::fabs(ReadFloat(c + v * prim.vertex_size) - ReadFloat(q + v * old.vertex_size) - x) < 0.1f &&
                std::fabs(ReadFloat(c + v * prim.vertex_size + 4) - ReadFloat(q + v * old.vertex_size + 4) - y) < 0.1f;
      if (whole)
        ways[k] = {x, y};
    }
    // (false for NONE. The game cuts text and icons to whole pixels, their window's frame not: up to 1.33 apart)
    const auto alike = [](const std::array<float, 2>& x, const std::array<float, 2>& y) {
      return std::fabs(x[0] - y[0]) < 1.5f && std::fabs(x[1] - y[1]) < 1.5f;
    };
    // (Three quarters agree: the first of them is among the first quarter and one)
    const size_t enough = std::max<size_t>(3, (mine.size() * 3 + 3) / 4);
    for (size_t k = 0; k + enough <= mine.size(); ++k)
    {
      const std::array<float, 2> way = ways[k];
      if (!(std::fabs(way[0]) + std::fabs(way[1]) > 0.01f) ||
          static_cast<size_t>(std::count_if(ways.begin(), ways.end(), [&](const std::array<float, 2>& w) { return alike(w, way); })) < enough)
        continue;
      for (size_t n = 0; n < mine.size(); ++n)
        if (alike(ways[n], way))
        {
          (*partner)[mine[n]] = &prev_frame.prims[theirs[n]];
          (*exact)[mine[n]] = (*slides)[mine[n]] = 1;
        }
      any = true;
      break;
    }
  }
  return any;
}

// The page of results after a fight. The game's main loop calls it, no task does, so its draws have no object and FindSlides
// passes them by. All its pieces share one texture, so one key: by place, a piece that moves 53 or 107 took its neighbour's
// partner or that of its row's other copy (the game moves and draws the members' rows twice a step, the copies 53 apart),
// and a row came apart. Its pieces are always drawn in one order, so when there are as many as before the first goes with
// the first: a row's first copy with its first. Only pieces that moved as a whole; the rest is as it was.
// SKIES_INTERP_RESULTS=0: off (to compare).
bool FindResults(const Frame& cur_frame, const Frame& prev_frame, std::vector<const Prim*>* partner, std::vector<u8>* exact,
                 std::vector<u8>* slides)
{
  static const bool on = [] {
    const char* env = std::getenv("SKIES_INTERP_RESULTS");
    return !env || env[0] != '0';
  }();
  if (!on || !cur_frame.results || !prev_frame.results)
    return false;
  static std::vector<u32> mine, theirs;
  const auto pieces = [](const Frame& frame, std::vector<u32>* out) {
    out->clear();
    for (u32 i = 0; i < frame.prims.size(); ++i)
      if (const Prim& prim = frame.prims[i]; prim.task == 0 && prim.on_screen && prim.letter == 0 && prim.num_vertices != 0)
        out->push_back(i);
  };
  pieces(cur_frame, &mine);
  pieces(prev_frame, &theirs);
  if (mine.size() != theirs.size())
    return false;
  bool any = false;
  for (size_t k = 0; k < mine.size(); ++k)
  {
    const Prim &prim = cur_frame.prims[mine[k]], &old = prev_frame.prims[theirs[k]];
    if (prim.key != old.key || prim.vertex_size != old.vertex_size || prim.pos_offset != old.pos_offset ||
        prim.pos_format != FORMAT_FLOAT || old.pos_format != FORMAT_FLOAT || prim.pos_count != 3 || old.pos_count != 3)
      continue;
    const u8 *c = Corner(cur_frame, prim), *q = Corner(prev_frame, old);
    const float x = ReadFloat(c) - ReadFloat(q), y = ReadFloat(c + 4) - ReadFloat(q + 4);
    bool whole = std::fabs(x) + std::fabs(y) > 0.01f && std::fabs(x) <= SLIDE_MOST && std::fabs(y) <= SLIDE_MOST;
    for (u32 v = 1; v < prim.num_vertices && whole; ++v)
      whole = std::fabs(ReadFloat(c + v * prim.vertex_size) - ReadFloat(q + v * old.vertex_size) - x) < 0.1f &&
              std::fabs(ReadFloat(c + v * prim.vertex_size + 4) - ReadFloat(q + v * old.vertex_size + 4) - y) < 0.1f;
    if (!whole)
      continue;
    (*partner)[mine[k]] = &old;
    (*exact)[mine[k]] = (*slides)[mine[k]] = 1;
    any = true;
  }
  return any;
}

// SKIES_INTERP_TEXT_LOG=1 (a test): each moved line and each flat draw of a frame in which text moved: its corner, its way
bool LogsText()
{
  static const bool on = std::getenv("SKIES_INTERP_TEXT_LOG") != nullptr;
  return on;
}

void LogFlat(const Frame& cur_frame, const Frame& prev_frame, const std::vector<const Prim*>& partner, const std::vector<u8>& slides)
{
  for (size_t i = 0; i < cur_frame.prims.size(); ++i)
  {
    const Prim& prim = cur_frame.prims[i];
    if (!prim.on_screen || prim.letter != 0 || prim.num_vertices == 0)
      continue;
    const Prim* old = partner[i];
    if (prim.pos_format != FORMAT_FLOAT)
    {
      Log("[textlog]   flat %zu: %u vertices, format %u, partner %d\n", i, prim.num_vertices, prim.pos_format, old ? 1 : 0);
      continue;
    }
    float lo[2] = {1e30f, 1e30f}, hi[2] = {-1e30f, -1e30f}, least[2] = {1e30f, 1e30f}, most[2] = {-1e30f, -1e30f};
    const bool alike = old && old->pos_format == FORMAT_FLOAT && old->num_vertices == prim.num_vertices && old->pos_count == prim.pos_count;
    u32 jumps = 0;
    for (u32 v = 0; v < prim.num_vertices; ++v)
    {
      const u8* a = Corner(cur_frame, prim) + v * prim.vertex_size;
      const u8* b = alike ? Corner(prev_frame, *old) + v * old->vertex_size : a;
      for (u32 k = 0; k < 2; ++k)
      {
        const float x = ReadFloat(a + k * 4), way = x - ReadFloat(b + k * 4);
        lo[k] = std::min(lo[k], x), hi[k] = std::max(hi[k], x), least[k] = std::min(least[k], way), most[k] = std::max(most[k], way);
      }
      jumps += alike && VertexJumps(a, b, prim.pos_count) ? 1 : 0;
    }
    Log("[textlog]   flat %zu: %u vertices, task %08x %.1f %.1f to %.1f %.1f, %s %lld, way %.1f %.1f to %.1f %.1f, %u jump%s\n", i,
        prim.num_vertices, prim.task, lo[0], lo[1], hi[0], hi[1], alike ? "with" : old ? "unlike" : "alone",
        old ? static_cast<long long>(old - prev_frame.prims.data()) : -1ll, least[0], least[1], most[0], most[1], jumps,
        slides[i] ? ", slides" : "");
  }
}

// Pairs the letters, line by line. A line goes with the same line of the previous frame when that stood in the same place,
// or moved by a little, or moved as the line before or after it did (a list that scrolls), or as something else flat did
// (the window it is on). Else the same words only turned up in another place ("Already Equipped" one row lower): like a
// changed line it has no partner and stands where it is now. When no word on the whole page changed, its lines go in their
// order: windows slide, and "5/ 5" holds the same line twice. `swing`: the camera swings around the ship, flat signs jump.
// slides: FindSlides'
void PairText(const Frame& cur_frame, const Frame& prev_frame, bool swing, const std::vector<u8>& slides,
              std::vector<const Prim*>* partner, std::vector<u8>* exact)
{
  static const bool cut_log = std::getenv("SKIES_INTERP_CUT_LOG") != nullptr;
  static std::vector<u32> cur_letters, prev_letters;
  static std::vector<TextLine> cur_lines, prev_lines;
  FindLines(cur_frame, &cur_letters, &cur_lines);
  for (const u32 index : cur_letters)
    (*partner)[index] = nullptr;
  if (cur_letters.empty())
    return;
  FindLines(prev_frame, &prev_letters, &prev_lines);
  const auto same_text = [&](const TextLine& c, const TextLine& q) {
    if (c.name != q.name || c.count != q.count)
      return false;
    // (not the key: it holds the texture of unit 0, which is whatever was drawn before the text)
    for (u32 k = 0; k < c.count; ++k)
    {
      const Prim &a = cur_frame.prims[cur_letters[c.first + k]], &b = prev_frame.prims[prev_letters[q.first + k]];
      if (a.letter != b.letter || a.vertex_size != b.vertex_size || a.pos_offset != b.pos_offset ||
          !(std::fabs((ReadFloat(Corner(cur_frame, a)) - c.x) - (ReadFloat(Corner(prev_frame, b)) - q.x)) <= 0.1f))
        return false;
    }
    return true;
  };
  static std::vector<u8> taken;
  taken.assign(prev_lines.size(), 0);
  u32 glide = 0, stand = 0;
  const auto pair_line = [&](const TextLine& c, size_t j) {
    taken[j] = 1;
    for (u32 k = 0; k < c.count; ++k)
    {
      const u32 index = cur_letters[c.first + k];
      (*partner)[index] = &prev_frame.prims[prev_letters[prev_lines[j].first + k]];
      (*exact)[index] = 1;
    }
  };
  bool same_page = !swing && cur_lines.size() == prev_lines.size();
  for (size_t i = 0; i < cur_lines.size() && same_page; ++i)
    same_page = same_text(cur_lines[i], prev_lines[i]) && std::fabs(cur_lines[i].x - prev_lines[i].x) <= SLIDE_MOST &&
                std::fabs(cur_lines[i].y - prev_lines[i].y) <= SLIDE_MOST;
  if (same_page)
  {
    for (size_t i = 0; i < cur_lines.size(); ++i)
    {
      const TextLine &c = cur_lines[i], &q = prev_lines[i];
      const bool moved = std::fabs(c.x - q.x) + std::fabs(c.y - q.y) > 0.01f;
      glide += moved ? 1 : 0;
      if (moved && LogsText())
        Log("[textlog] %llu page line %zu: %u letters at %.1f %.1f, way %.1f %.1f\n", static_cast<unsigned long long>(cur_frame.serial), i,
            c.count, c.x, c.y, c.x - q.x, c.y - q.y);
      pair_line(c, i);
    }
    if (glide != 0 && LogsText())
      LogFlat(cur_frame, prev_frame, *partner, slides);
    if (cut_log)
      Log("[cutlog] %llu text: %zu lines, %u glide, 0 stand (same page)\n", static_cast<unsigned long long>(cur_frame.serial), cur_lines.size(), glide);
    return;
  }
  static std::vector<u32> left;  // the lines not in the same place
  left.clear();
  for (u32 i = 0; i < cur_lines.size(); ++i)
  {
    const TextLine& c = cur_lines[i];
    size_t j = 0;
    while (j < prev_lines.size() && !(!taken[j] && std::fabs(c.x - prev_lines[j].x) < 0.01f &&
                                      std::fabs(c.y - prev_lines[j].y) < 0.01f && same_text(c, prev_lines[j])))
      ++j;
    if (j < prev_lines.size())
      pair_line(c, j);
    else
      left.push_back(i);
  }
  if (left.empty())
    return;
  // The ways the other flat draws moved, each as a whole
  static std::vector<std::array<float, 2>> ways;
  ways.clear();
  for (size_t i = 0; i < cur_frame.prims.size(); ++i)
  {
    const Prim& prim = cur_frame.prims[i];
    const Prim* old = (*partner)[i];
    if (!old || prim.letter != 0 || !prim.on_screen || !old->on_screen || prim.pos_format != FORMAT_FLOAT ||
        old->pos_format != FORMAT_FLOAT || prim.num_vertices != old->num_vertices || prim.pos_count != old->pos_count)
      continue;
    const u8 *c = Corner(cur_frame, prim), *q = Corner(prev_frame, *old);
    const std::array<float, 2> way = {ReadFloat(c) - ReadFloat(q), ReadFloat(c + 4) - ReadFloat(q + 4)};
    bool whole = std::fabs(way[0]) + std::fabs(way[1]) > 0.01f;
    for (u32 v = 0; v < prim.num_vertices && whole; ++v)
    {
      const u8 *a = c + v * prim.vertex_size, *b = q + v * old->vertex_size;
      whole = std::fabs(ReadFloat(a) - ReadFloat(b) - way[0]) < 0.1f && std::fabs(ReadFloat(a + 4) - ReadFloat(b + 4) - way[1]) < 0.1f &&
              (slides[i] || !VertexJumps(a, b, prim.pos_count));
    }
    if (whole)
      ways.push_back(way);
  }
  for (const u32 i : left)
  {
    const TextLine& c = cur_lines[i];
    size_t best = prev_lines.size();
    float least = 1e30f;
    for (size_t j = 0; j < prev_lines.size(); ++j)
    {
      const TextLine& q = prev_lines[j];
      if (taken[j] || !same_text(c, q))
        continue;
      const float dx = c.x - q.x, dy = c.y - q.y, move = std::fabs(dx) + std::fabs(dy);
      if (!(move < least))
        continue;
      const auto alike = [&](float x, float y) { return std::fabs(x - dx) < 1.5f && std::fabs(y - dy) < 1.5f; };
      const auto beside = [&](u32 ci, size_t qj) {
        return ci < cur_lines.size() && qj < prev_lines.size() &&
               alike(cur_lines[ci].x - prev_lines[qj].x, cur_lines[ci].y - prev_lines[qj].y) && same_text(cur_lines[ci], prev_lines[qj]);
      };
      // (8: less than a letter is wide, or a row high. In a swing two lines of one name sign that jumps must not vouch for
      // each other. The unsigned -1 of the first line is past the end)
      const bool on_window = std::any_of(ways.begin(), ways.end(), [&](const std::array<float, 2>& way) { return alike(way[0], way[1]); });
      bool goes = on_window || move <= 8.0f || ((!swing || move <= 50.0f) && (beside(i - 1, j - 1) || beside(i + 1, j + 1)));
      for (u32 k = 0; k < c.count && goes && !on_window; ++k)
      {
        const Prim &a = cur_frame.prims[cur_letters[c.first + k]], &b = prev_frame.prims[prev_letters[q.first + k]];
        for (u32 v = 0; v < 4 && goes; ++v)
          goes = !VertexJumps(Corner(cur_frame, a) + v * a.vertex_size, Corner(prev_frame, b) + v * b.vertex_size, a.pos_count);
      }
      if (goes)
        least = move, best = j;
    }
    if (LogsText())
    {
      float x = 0.0f, y = 0.0f;  // the same text's nearest place before, whether taken or not
      least = 1e30f;
      for (const TextLine& q : prev_lines)
        if (const float move = std::fabs(c.x - q.x) + std::fabs(c.y - q.y); move < least && same_text(c, q))
          least = move, x = c.x - q.x, y = c.y - q.y;
      Log("[textlog] %llu line %u: %u letters at %.1f %.1f, %s %d, nearest way %.1f %.1f%s\n", static_cast<unsigned long long>(cur_frame.serial), i,
          c.count, c.x, c.y, best < prev_lines.size() ? "with" : "stands", best < prev_lines.size() ? static_cast<int>(best) : -1, x, y,
          least > 1e29f ? " (new)" : "");
    }
    if (best < prev_lines.size())
      pair_line(c, best), ++glide;
    else
      ++stand;
  }
  if (LogsText())
    LogFlat(cur_frame, prev_frame, *partner, slides);
  if (cut_log)
    Log("[cutlog] %llu text: %zu lines, %u glide, %u stand\n", static_cast<unsigned long long>(cur_frame.serial), cur_lines.size(), glide, stand);
}

// The halfway matrices and positions written into a copy of the current stream. False when too few
// loads and draws have a partner in the previous frame to be worth it (a scene change). The Dolphin
// build's BuildBlendedStream, less its trace lines.
float DefaultT()
{
  static const float t = [] {
    const char* env = std::getenv("SKIES_INTERP_T");
    return env ? static_cast<float>(std::atof(env)) : 0.5f;
  }();
  return t;
}

// The pairing of two frames, which doesn't depend on the blend's position: FrameMode 2 blends a pair at
// several positions (one per refresh) and pairs them once. BuildPlan is the Dolphin build's
// BuildBlendedStream up to the blend; ApplyPlan the blend at t.
// [Skies] The camera's motion between two pictures, any part of it: a turn about an axis in space with a step along it (every
// rigid motion is one). prev = r cur + move
struct Turn
{
  bool on = false;
  std::array<double, 9> r{};
  std::array<double, 3> move{}, axis{}, middle{};  // (middle: a point on the axis)
  double angle = 0.0, along = 0.0;
};

struct BlendPlan
{
  u64 cur_serial = 0, prev_serial = 0;  // the frames (pooled recordings are used again: by serial)
  std::vector<std::pair<const Load*, const Load*>> loads;  // Blendable pairs
  struct PrimPair
  {
    u32 index;          // in cur_frame.prims
    const Prim* old;    // its partner
    bool jumps;         // VertexJumps (float positions only)
    bool check_collapse;  // float positions, same layout, no jump: Collapses decides (at t = 0.5 for every t)
    bool whole;         // [Skies] a letter or a sliding window's piece: blends, whatever its texture's group does
  };
  std::vector<PrimPair> prims;          // partners with the same layout
  std::vector<u64> jumping_textures;    // textures with a paired draw that jumps (sorted)
  // [Skies] Each draw that jumped or went unpaired after a release: texture, object and first vertex (local snapping)
  struct Trigger
  {
    u64 texture;
    u32 task;
    std::array<float, 3> at;
  };
  std::vector<Trigger> triggers;
  // [Skies] Draws of an object with no usable partner (a map piece the game clipped to another vertex count: issue
  // #24's pier), moved by the rigid motion fitted to that object's paired draws: prev = r (cur - from) + to
  struct Moved
  {
    u32 index;
    std::array<float, 9> r;
    std::array<float, 3> from, to;
    float limit = 0.0f;  // the miss a draw that follows the motion stays within
    bool rigid = false;  // most points follow it as good as exactly: a map or a ship, not a body with limbs
    bool by_camera = false;  // [Skies] not the object's own: the camera's, which explains how most of it moved
    bool newcomer = false;   // [Skies] the camera's, for a piece of an object without a motion (MoveNewcomers)
  };
  std::vector<Moved> moved;
  // SKIES_INTERP_STRICT (a test): the loads and draws that had no partner (new in the current frame), hidden
  std::vector<u32> new_loads, new_prims;
  // [Skies] For a paired light load (Moved::index: its place in `loads`, ascending), the motion (prev = R (cur - from) +
  // to) its position and direction are taken into the current view by: the lit object's own, else the camera's
  std::vector<Moved> light_moves;
  // [Skies] A fast camera turn (Turn, DecideTurn): what follows it, by place in prims, loads and moved. 1: its points, 2: a
  // picture that always faces the camera (its middle)
  Turn turn;
  std::vector<u8> turn_prims, turn_loads, turn_moved;
  // Position matrices without a partner that follow it too, by place in Frame::loads (the world map's cloud wall: the one
  // thing there whose points aren't in the view already, so MoveNewcomers can't move its new sections)
  std::vector<u32> turn_new;
  std::vector<u32> pose;  // view-space strips kept together through a fast turn
  std::vector<const Prim*> pose_from;  // previous strips in pose order, null for newly visible ones
  std::array<double, 3> pose_shift{};
  size_t total = 0;
  size_t before = 0;  // the same of the picture before
  bool cut = false;  // [Skies] the camera cut to another shot: no in-between (ApplyPlan's false)
  u64 version = 0;   // [Skies] a new number at each BuildPlan (ApplyPlan's decisions are kept by it)
};

BlendPlan::Trigger MakeTrigger(const Frame& frame, const Prim& prim)
{
  BlendPlan::Trigger trigger{prim.texture, prim.task, {0.0f, 0.0f, 0.0f}};
  if (prim.pos_format == FORMAT_FLOAT)
  {
    const u8* p = frame.stream.data() + prim.data_offset + prim.pos_offset;
    for (u32 k = 0; k < prim.pos_count; ++k)
      trigger.at[k] = ReadFloat(p + k * 4);
  }
  return trigger;
}

// [Skies] The largest eigenvector of a symmetric 4x4 matrix (Jacobi rotations)
std::array<double, 4> LargestEigenvector(std::array<std::array<double, 4>, 4> a)
{
  std::array<std::array<double, 4>, 4> v{};
  for (int i = 0; i < 4; ++i)
    v[i][i] = 1.0;
  for (int sweep = 0; sweep < 32; ++sweep)
  {
    double off = 0.0;
    for (int i = 0; i < 4; ++i)
      for (int j = i + 1; j < 4; ++j)
        off += a[i][j] * a[i][j];
    if (off < 1e-24)
      break;
    for (int p = 0; p < 4; ++p)
    {
      for (int q = p + 1; q < 4; ++q)
      {
        if (std::fabs(a[p][q]) < 1e-30)
          continue;
        const double theta = (a[q][q] - a[p][p]) / (2.0 * a[p][q]);
        const double tt = (theta >= 0 ? 1.0 : -1.0) / (std::fabs(theta) + std::sqrt(theta * theta + 1.0));
        const double c = 1.0 / std::sqrt(tt * tt + 1.0), sn = tt * c;
        for (int k = 0; k < 4; ++k)
        {
          const double akp = a[k][p], akq = a[k][q];
          a[k][p] = c * akp - sn * akq;
          a[k][q] = sn * akp + c * akq;
        }
        for (int k = 0; k < 4; ++k)
        {
          const double apk = a[p][k], aqk = a[q][k];
          a[p][k] = c * apk - sn * aqk;
          a[q][k] = sn * apk + c * aqk;
        }
        for (int k = 0; k < 4; ++k)
        {
          const double vkp = v[k][p], vkq = v[k][q];
          v[k][p] = c * vkp - sn * vkq;
          v[k][q] = sn * vkp + c * vkq;
        }
      }
    }
  }
  int best = 0;
  for (int i = 1; i < 4; ++i)
    if (a[i][i] > a[best][best])
      best = i;
  return {v[0][best], v[1][best], v[2][best], v[3][best]};
}

// [Skies] The rotation and translation that best take the points cur to prev (Horn's quaternion method, over the
// points with keep set), as BlendPlan::Moved's r / from / to; the mean distance left over in *residual
bool FitRigid(const std::vector<std::array<float, 3>>& cur, const std::vector<std::array<float, 3>>& prev,
              const std::vector<u8>& keep, BlendPlan::Moved* fit)
{
  double cc[3] = {}, cp[3] = {};
  size_t n = 0;
  for (size_t i = 0; i < cur.size(); ++i)
  {
    if (!keep[i])
      continue;
    for (int k = 0; k < 3; ++k)
      cc[k] += cur[i][k], cp[k] += prev[i][k];
    ++n;
  }
  if (n < 8)
    return false;
  for (int k = 0; k < 3; ++k)
    cc[k] /= n, cp[k] /= n;
  double m[3][3] = {};
  for (size_t i = 0; i < cur.size(); ++i)
  {
    if (!keep[i])
      continue;
    for (int r = 0; r < 3; ++r)
      for (int c = 0; c < 3; ++c)
        m[r][c] += (cur[i][r] - cc[r]) * (prev[i][c] - cp[c]);
  }
  const double sxx = m[0][0], sxy = m[0][1], sxz = m[0][2], syx = m[1][0], syy = m[1][1], syz = m[1][2],
               szx = m[2][0], szy = m[2][1], szz = m[2][2];
  const std::array<std::array<double, 4>, 4> nm = {{{sxx + syy + szz, syz - szy, szx - sxz, sxy - syx},
                                                     {syz - szy, sxx - syy - szz, sxy + syx, szx + sxz},
                                                     {szx - sxz, sxy + syx, -sxx + syy - szz, syz + szy},
                                                     {sxy - syx, szx + sxz, syz + szy, -sxx - syy + szz}}};
  const std::array<double, 4> q = LargestEigenvector(nm);
  const double w = q[0], x = q[1], y = q[2], z = q[3];
  const double r[9] = {w * w + x * x - y * y - z * z, 2 * (x * y - w * z),         2 * (x * z + w * y),
                       2 * (x * y + w * z),         w * w - x * x + y * y - z * z, 2 * (y * z - w * x),
                       2 * (x * z - w * y),         2 * (y * z + w * x),         w * w - x * x - y * y + z * z};
  for (int k = 0; k < 9; ++k)
    fit->r[k] = static_cast<float>(r[k]);
  for (int k = 0; k < 3; ++k)
    fit->from[k] = static_cast<float>(cc[k]), fit->to[k] = static_cast<float>(cp[k]);
  return true;
}

std::array<float, 3> MoveBack(const BlendPlan::Moved& fit, const float* c)
{
  const float d[3] = {c[0] - fit.from[0], c[1] - fit.from[1], c[2] - fit.from[2]};
  return {fit.r[0] * d[0] + fit.r[1] * d[1] + fit.r[2] * d[2] + fit.to[0],
          fit.r[3] * d[0] + fit.r[4] * d[1] + fit.r[5] * d[2] + fit.to[1],
          fit.r[6] * d[0] + fit.r[7] * d[1] + fit.r[8] * d[2] + fit.to[2]};
}

// [Skies] How a thing that stands still in the world moves in the picture between two views (3 rows of 4, world to view)
BlendPlan::Moved ViewMotion(const double* cur, const double* prev)
{
  BlendPlan::Moved motion{};
  for (u32 a = 0; a < 3; ++a)
  {
    for (u32 b = 0; b < 3; ++b)
      motion.r[a * 3 + b] = static_cast<float>(prev[a * 4] * cur[b * 4] + prev[a * 4 + 1] * cur[b * 4 + 1] +
                                               prev[a * 4 + 2] * cur[b * 4 + 2]);
    motion.from[a] = static_cast<float>(cur[a * 4 + 3]);
    motion.to[a] = static_cast<float>(prev[a * 4 + 3]);
  }
  motion.rigid = true;
  return motion;
}

// [Skies] Two decorations on a Rixis wall (#60) trade places at the edge of the view. The repair pass
// ignores texture changes for animated draws. A recorded model number is only the last one tested, so
// also require a large miss after taking out the camera motion before rejecting a wall pair.
bool DifferentWallPieces(const Frame& frame, const Frame& before, const Prim& p, const Prim& q,
                         const u8* cur, const u8* prev)
{
  if (p.texture == q.texture || !p.late_model || !q.late_model || p.late_model == q.late_model ||
      !p.task || p.task != q.task || p.func != q.func || !p.in_view || !q.in_view ||
      p.pos_count != 3 || q.pos_count != 3 || !frame.view_known || !before.view_known ||
      frame.camera_mode != 6 || before.camera_mode != 6)
    return false;
  // fldAct_wall (US, EU, JP). Scrolling walls and effects have their own tasks.
  if (p.func != 0x8010427C && p.func != 0x801048E0 && p.func != 0x8010425C)
    return false;

  const float point[3] = {ReadFloat(cur), ReadFloat(cur + 4), ReadFloat(cur + 8)};
  const auto back = MoveBack(ViewMotion(frame.view, before.view), point);
  float miss2 = 0.0f, old2 = 0.0f, back2 = 0.0f;
  for (u32 k = 0; k < 3; ++k)
  {
    const float old = ReadFloat(prev + k * 4);
    miss2 += (back[k] - old) * (back[k] - old);
    old2 += old * old;
    back2 += back[k] * back[k];
  }
  // VertexJumps' 10% allowance, without its 50-unit floor that spans much of this room.
  return miss2 > 0.01f * std::max(old2, back2);
}

// [Skies] A point of the previous picture in the current one's view, had only the camera moved
std::array<double, 3> TurnForward(const Turn& turn, const std::array<double, 3>& p)
{
  const double d[3] = {p[0] - turn.move[0], p[1] - turn.move[1], p[2] - turn.move[2]};
  return {turn.r[0] * d[0] + turn.r[3] * d[1] + turn.r[6] * d[2], turn.r[1] * d[0] + turn.r[4] * d[1] + turn.r[7] * d[2],
          turn.r[2] * d[0] + turn.r[5] * d[1] + turn.r[8] * d[2]};
}

// [Skies] The turn as its axis, angle and step, from the motion between the two views
Turn MakeTurn(const BlendPlan::Moved& motion)
{
  Turn turn;
  for (u32 k = 0; k < 9; ++k)
    turn.r[k] = motion.r[k];
  for (u32 a = 0; a < 3; ++a)
    turn.move[a] = motion.to[a] - (turn.r[a * 3] * motion.from[0] + turn.r[a * 3 + 1] * motion.from[1] + turn.r[a * 3 + 2] * motion.from[2]);
  turn.angle = std::acos(std::clamp(0.5 * (turn.r[0] + turn.r[4] + turn.r[8] - 1.0), -1.0, 1.0));
  // (from 4 degrees on, where a straight way is 0.06% short; near 180 the axis isn't known)
  if (!(turn.angle > 0.07 && turn.angle < 3.0))
    return turn;
  const double s = 0.5 / std::sin(turn.angle);
  turn.axis = {(turn.r[7] - turn.r[5]) * s, (turn.r[2] - turn.r[6]) * s, (turn.r[3] - turn.r[1]) * s};
  const std::array<double, 3>&a = turn.axis, &m = turn.move;
  turn.along = a[0] * m[0] + a[1] * m[1] + a[2] * m[2];
  const double flat[3] = {m[0] - turn.along * a[0], m[1] - turn.along * a[1], m[2] - turn.along * a[2]};
  const double cot = 1.0 / std::tan(0.5 * turn.angle);
  turn.middle = {0.5 * (flat[0] + cot * (a[1] * flat[2] - a[2] * flat[1])), 0.5 * (flat[1] + cot * (a[2] * flat[0] - a[0] * flat[2])),
                 0.5 * (flat[2] + cot * (a[0] * flat[1] - a[1] * flat[0]))};
  turn.on = std::isfinite(turn.middle[0] + turn.middle[1] + turn.middle[2]);
  return turn;
}

// [Skies] The part of the turn back towards the previous picture (part 0: none, 1: all of it), 3 rows of 4
std::array<double, 12> TurnPart(const Turn& turn, double part)
{
  const double angle = turn.angle * part, c = std::cos(angle), s = std::sin(angle), v = 1.0 - c;
  const std::array<double, 3>&a = turn.axis, &o = turn.middle;
  std::array<double, 12> m = {c + v * a[0] * a[0],        v * a[0] * a[1] - s * a[2], v * a[0] * a[2] + s * a[1], 0.0,
                              v * a[1] * a[0] + s * a[2], c + v * a[1] * a[1],        v * a[1] * a[2] - s * a[0], 0.0,
                              v * a[2] * a[0] - s * a[1], v * a[2] * a[1] + s * a[0], c + v * a[2] * a[2],        0.0};
  for (u32 i = 0; i < 3; ++i)
    m[i * 4 + 3] = o[i] + turn.along * part * a[i] - (m[i * 4] * o[0] + m[i * 4 + 1] * o[1] + m[i * 4 + 2] * o[2]);
  return m;
}

// SKIES_INTERP_STRICT=1 (a test, with SKIES_INTERP_T=0): what had no partner in the previous frame (new) isn't drawn,
// so the in-between should equal the previous frame; every pixel that differs is a pairing or position to look at
// (or a change that isn't a position: colours, texture animation)
// [Skies] A position matrix (12 words) or normal matrix (9) that is the identity: draws already in view space (Maramba's
// rocks, the map) load it before their own positions, and the draws after them use it too
bool IdentityMatrix(const u8* words, u32 count)
{
  const u32 columns = count == 12 ? 4 : 3;
  for (u32 w = 0; w < count; ++w)
  {
    const float v = ReadFloat(words + w * 4);
    const float want = (w % columns) == (w / columns) ? 1.0f : 0.0f;
    if (std::fabs(v - want) > 1e-5f)
      return false;
  }
  return true;
}

// [Skies] A draw of a texture the frame itself copied from the EFB just before (the Red Alarm shatter copies the
// screen and draws it again in strips) shows what the frame's earlier draws, paired and blended, made: it is not new
// content, so the strict test leaves it drawn.
bool ShowsOwnCopy(const Frame& frame, u32 prim)
{
  for (const auto& copy : frame.copies)
    if (copy.second <= prim && copy.first == (frame.prims[prim].texture & 0xFFFFFF))
      return true;
  return false;
}

bool StrictTest()
{
  static const bool on = std::getenv("SKIES_INTERP_STRICT") != nullptr;
  return on;
}

// [Skies] Lists BuildPlan makes from one frame alone (its object-tagged draws by object and number, its float draws by
// object), kept by the recording's serial: a frame is paired as the current frame and then as the next one's previous,
// and sorting both every time cost the Pocket 5 (#18 cost). Two kept, the less recently used one made again; a frame
// without a serial is never found.
struct FrameLists
{
  u64 serial = 0;
  u64 used = 0;
  std::vector<u32> by_object;                 // object-tagged draws: (task, ordinal, index) order
  struct Part
  {
    u32 task, part, ordinal, index;  // (part without its top bit)
    bool operator<(const Part& o) const { return std::tie(task, part, ordinal, index) < std::tie(o.task, o.part, o.ordinal, o.index); }
  };
  std::vector<Part> parts;                    // draws whose model is known, sorted
  std::vector<Part> late;                     // the same for draws of recorded blocks (Prim::late_part)
  std::vector<std::pair<u32, u32>> tasks;     // float draws of an object: (task, index), sorted
  std::vector<std::pair<u64, u32>> colours;   // colour and light loads before a draw: (prim << 32 | address << 8 | count, load index), sorted
};

const FrameLists& ListsFor(const Frame& frame)
{
  static FrameLists s_lists[2];
  static u64 s_use = 0;
  ++s_use;
  for (FrameLists& lists : s_lists)
    if (frame.serial != 0 && lists.serial == frame.serial)
    {
      lists.used = s_use;
      return lists;
    }
  FrameLists& lists = s_lists[0].used <= s_lists[1].used ? s_lists[0] : s_lists[1];
  lists.serial = frame.serial;
  lists.used = s_use;
  static std::vector<std::pair<u64, u32>> objects;  // (task << 32 | ordinal, index)
  objects.clear();
  for (u32 i = 0; i < frame.prims.size(); ++i)
  {
    if (frame.prims[i].task != 0)
      objects.emplace_back((u64{frame.prims[i].task} << 32) | frame.prims[i].ordinal, i);
  }
  std::sort(objects.begin(), objects.end());
  lists.by_object.resize(objects.size());
  for (size_t i = 0; i < objects.size(); ++i)
    lists.by_object[i] = objects[i].second;
  lists.parts.clear();
  for (u32 i = 0; i < frame.prims.size(); ++i)
    if (const Prim& prim = frame.prims[i]; prim.task != 0 && prim.part != 0)
      lists.parts.push_back({prim.task, prim.part & 0x7FFFFFFFu, prim.ordinal, i});
  std::sort(lists.parts.begin(), lists.parts.end());
  lists.late.clear();
  for (u32 i = 0; i < frame.prims.size(); ++i)
    if (const Prim& prim = frame.prims[i]; prim.task != 0 && prim.late_part != 0)
      lists.late.push_back({prim.task, prim.late_part & 0x7FFFFFFFu, prim.ordinal, i});
  std::sort(lists.late.begin(), lists.late.end());
  lists.tasks.clear();
  for (size_t index = 0; index < frame.prims.size(); ++index)
    if (frame.prims[index].task != 0 && frame.prims[index].pos_format == FORMAT_FLOAT)
      lists.tasks.emplace_back(frame.prims[index].task, static_cast<u32>(index));
  std::sort(lists.tasks.begin(), lists.tasks.end());
  lists.colours.clear();
  for (u32 j = 0; j < frame.loads.size(); ++j)
  {
    const Load& l = frame.loads[j];
    if (l.prim != ~0u && IsColourLoad(l.address, l.count))
      lists.colours.emplace_back((u64{l.prim} << 32) | (u64{l.address} << 8) | l.count, j);
  }
  std::sort(lists.colours.begin(), lists.colours.end());
  return lists;
}

// SKIES_INTERP_CUT_SWING=0: a fast swing of the world map's camera can be a cut, as in v0.95.3
bool CountsSwings()
{
  static const bool on = [] {
    const char* env = std::getenv("SKIES_INTERP_CUT_SWING");
    return !env || env[0] != '0';
  }();
  return on;
}

// [Skies] A piece that just came into the picture has no place in the picture before. When its object is large it follows
// the object (move_with_object); of a small or new object (a rock in the sky, a puff of smoke) it stood where the NEXT
// picture has it, half a step ahead of all else while the camera turns. Such a piece takes the motion between the game's
// two views, as if it stood still in the world, when all of this holds:
// - both views are known and of one mode, and it has neither a partner nor a motion;
// - it belongs to an object and is drawn in the view (Prim::in_view), not flat on the screen;
// - it is no weather (IsWeather) and no sheet that may hang on the camera: smaller than a quarter of its distance;
// - what is known doesn't speak against it: most paired draws of its object, else of its kind (in this picture or the last
//   one that had any), went with the camera. Nothing known: it is taken.
// A fast swing of the world map's camera around the ship (SwingsAround) is known to be no other shot. There a turn of up to
// 60 degrees counts, and large sheets too when most of their object or kind went with the camera: the cloud wall's sections
// stood where the next picture has them, and a strip of the wall was missing at the picture's edge.
bool SwingsAround(const Frame& cur_frame, const Frame& prev_frame);
void MoveNewcomers(const Frame& cur_frame, const Frame& prev_frame, const std::vector<const Prim*>& partner,
                   std::vector<u8>* moved_prim, BlendPlan* plan)
{
  struct Votes
  {
    u32 with = 0, all = 0;
  };
  static std::unordered_map<u32, Votes> objects, kinds, kinds_before;
  static u32 s_mode = 0;
  if (!cur_frame.view_known || !prev_frame.view_known || cur_frame.camera_mode != prev_frame.camera_mode)
    return;
  // Not in fights: an effect of several layers (Aika's blade) came apart when only some of them were moved
  if (cur_frame.camera_mode == 7)
    return;
  if (s_mode != cur_frame.camera_mode || kinds_before.size() > 256)
    kinds_before.clear();
  s_mode = cur_frame.camera_mode;
  BlendPlan::Moved camera = ViewMotion(cur_frame.view, prev_frame.view);
  camera.by_camera = camera.newcomer = true;
  // (nothing to do while the camera stands still)
  if (camera.r[0] + camera.r[4] + camera.r[8] > 2.9999999f && std::fabs(camera.from[0] - camera.to[0]) +
      std::fabs(camera.from[1] - camera.to[1]) + std::fabs(camera.from[2] - camera.to[2]) < 0.001f)
    return;
  // (nothing is moved back over a turn of more than 20 degrees in one step: it can be another shot that the cut rules miss,
  // as most draws found a partner. Turns with new pieces to move, measured outside fights: up to 17 a step)
  const float trace = camera.r[0] + camera.r[4] + camera.r[8];
  const bool swing = CountsSwings() && trace < 2.99239f && trace > 2.0f && SwingsAround(cur_frame, prev_frame);  // 5 to 60 degrees
  if (!swing && trace < 2.8794f)
    return;
  const auto length = [](float x, float y, float z) { return std::sqrt(x * x + y * y + z * z); };
  const auto point = [](const Frame& frame, const Prim& prim, u32 v) -> std::array<float, 3> {
    const u8* q = frame.stream.data() + prim.data_offset + v * prim.vertex_size + prim.pos_offset;
    return {ReadFloat(q), ReadFloat(q + 4), ReadFloat(q + 8)};
  };
  const auto known_shape = [](const Prim& prim) {
    return prim.task != 0 && prim.in_view && prim.pos_format == FORMAT_FLOAT && prim.pos_count == 3 && prim.num_vertices != 0;
  };
  constexpr float EYE[3] = {0.0f, 0.0f, 0.0f};
  const std::array<float, 3> eye_before = MoveBack(camera, EYE);
  const float eye_step = length(eye_before[0], eye_before[1], eye_before[2]);
  objects.clear();
  kinds.clear();
  for (size_t i = 0; i < cur_frame.prims.size(); ++i)
  {
    const Prim& prim = cur_frame.prims[i];
    if (!partner[i] || !known_shape(prim) || !partner[i]->in_view || partner[i]->num_vertices != prim.num_vertices ||
        partner[i]->pos_format != prim.pos_format || partner[i]->pos_count != prim.pos_count)
      continue;
    const std::array<float, 3> c = point(cur_frame, prim, 0), p = point(prev_frame, *partner[i], 0), m = MoveBack(camera, c.data());
    // (only where the camera's motion shows: a thousandth of the distance is about a pixel)
    if (!(length(m[0] - c[0], m[1] - c[1], m[2] - c[2]) > 0.001f * length(c[0], c[1], c[2])))
      continue;
    const bool with = length(m[0] - p[0], m[1] - p[1], m[2] - p[2]) < 0.5f * length(c[0] - p[0], c[1] - p[1], c[2] - p[2]);
    for (Votes* votes : {&objects[prim.task], &kinds[prim.func]})
      votes->with += with ? 1 : 0, ++votes->all;
  }
  for (const auto& [func, votes] : kinds)
    if (votes.all >= 2)
      kinds_before[func] = votes;
  const auto votes_of = [](const std::unordered_map<u32, Votes>& votes, u32 key) {
    const auto it = votes.find(key);
    return it != votes.end() && it->second.all >= 2 ? it->second : Votes{};
  };
  std::map<std::pair<u32, u32>, u32> names;  // by what became of them and function, for the log
  float furthest = 0.0f;
  u32 total = 0;
  for (size_t i = 0; i < cur_frame.prims.size(); ++i)
  {
    const Prim& prim = cur_frame.prims[i];
    if (partner[i] || (*moved_prim)[i] || prim.num_vertices == 0)
      continue;
    Newcomer what = NEW_MOVED;
    bool first = false;
    if (!known_shape(prim) || ShowsOwnCopy(cur_frame, static_cast<u32>(i)))
      what = NEW_FLAT;
    else if (IsWeather(prim.func))
      what = NEW_WEATHER;
    else
    {
      const std::array<float, 3> c = point(cur_frame, prim, 0), m = MoveBack(camera, c.data());
      const float distance = length(c[0], c[1], c[2]), shift = length(m[0] - c[0], m[1] - c[1], m[2] - c[2]);
      if (!(shift > 0.001f * distance))
        continue;  // the camera stands still for it
      float size = 0.0f;
      for (u32 v = 1; v < prim.num_vertices; ++v)
      {
        const std::array<float, 3> q = point(cur_frame, prim, v);
        size = std::max(size, length(q[0] - c[0], q[1] - c[1], q[2] - c[2]));
      }
      Votes votes = votes_of(objects, prim.task);
      if (votes.all == 0)
        votes = votes_of(kinds_before, prim.func);
      first = votes.all == 0;
      // (a sheet, or as far as a jump of the camera's place; in a swing the turn alone makes it far)
      const bool with_camera = !first && votes.with * 2 > votes.all;
      if (!(size < 0.25f * distance || (swing && with_camera)) || !((swing ? eye_step : shift) < 0.35f * distance))
        what = NEW_SHEET;
      else if (!first && votes.with * 2 <= votes.all)
        what = NEW_AGAINST;
      else
        furthest = std::max(furthest, 0.5f * shift / distance);
    }
    ++s_newcomers[what];
    ++total;
    if (NewcomersMode() >= 2)
      ++names[{what, prim.func}];
    if (what != NEW_MOVED)
      continue;
    s_newcomers_first += first ? 1 : 0;
    if (NewcomersMode() == 3)
      continue;
    camera.index = static_cast<u32>(i);
    plan->moved.push_back(camera);
    (*moved_prim)[i] = 1;
  }
  if (NewcomersMode() < 2 || total == 0)
    return;
  std::string text;
  u32 last = NEW_COUNT;
  for (const auto& [name, count] : names)
  {
    char part[32];
    if (name.first != last)
      text += std::string(last == NEW_COUNT ? " " : "; ") + NEWCOMER_NAMES[name.first] + ":";
    last = name.first;
    std::snprintf(part, sizeof(part), " %08x:%u", name.second, count);
    text += part;
  }
  Log("[newcomer] %llu by up to %.2f degrees,%s\n", static_cast<unsigned long long>(cur_frame.serial), furthest * 57.29578f, text.c_str());
}

bool BattleEntryEnabled()
{
  static const bool enabled = [] {
    const char* value = std::getenv("SKIES_INTERP_BATTLE_FADE");
    return !value || value[0] != '0';
  }();
  return enabled;
}

u32 BattleEntryActor(const TuningDisc* disc)
{
  return disc->id == "GEAP8P" ? 0x800229C4 : 0x80022850;
}

// At battle entry a model can switch from recorded pairs of strips to direct draws
// one material at a time. The copies can repeat in several blocks, not two halves.
// Keep the still-recorded pairs. Match the rest in their original submission order.
void MatchBattleEntry(const Frame& cur, const Frame& prev, const FrameLists& now, const FrameLists& before,
                      std::vector<const Prim*>& partner, std::vector<u8>& exact)
{
  if (!cur.entry_task || cur.entry_task != prev.entry_task || cur.shot != prev.shot ||
      cur.camera_mode != 7 || prev.camera_mode != 7)
    return;
  if (!BattleEntryEnabled())
    return;

  const auto layout = [](const Prim& a, const Prim& b) {
    return a.num_vertices == b.num_vertices && a.vertex_size == b.vertex_size && a.pos_offset == b.pos_offset;
  };
  const auto position = [](const Frame& frame, const Prim& p, u32 v) {
    return frame.stream.data() + p.data_offset + p.pos_offset + v * p.vertex_size;
  };
  const auto same = [&](const Frame& frame, const Prim& a, const Prim& b) {
    if (!layout(a, b) || a.texture != b.texture)
      return false;
    for (u32 v = 0; v < a.num_vertices; ++v)
      if (std::memcmp(position(frame, a, v), position(frame, b, v), 12) != 0)
        return false;
    return true;
  };
  struct Copies
  {
    u32 first, second = ~0u;
  };
  struct Model
  {
    std::vector<Copies> faded, retained;
    std::vector<u32> direct;
  };
  // Submission order of the first copy of each strip. Reject ambiguous duplicates.
  const auto record = [&](const Frame& frame, std::vector<Copies>& list, u32 index) {
    for (Copies& pair : list)
    {
      if (!same(frame, frame.prims[pair.first], frame.prims[index]))
        continue;
      if (pair.second != ~0u)
        return false;
      pair.second = index;
      return true;
    }
    list.push_back({index});
    return true;
  };
  // Only the first solid picture of a fighter. A task may own several models.
  const auto match = [&](u32 task, size_t start, size_t end) {
    auto it = std::lower_bound(before.by_object.begin(), before.by_object.end(), task,
                               [&](u32 i, u32 t) { return prev.prims[i].task < t; });
    if (it == before.by_object.end() || prev.prims[*it].task != task || !prev.prims[*it].late_part)
      return;
    std::map<u32, Model> models;
    const auto actor = [&](const Prim& p) {
      return p.func == cur.entry_task && p.pos_format == FORMAT_FLOAT && p.pos_count == 3 && p.num_vertices != 0;
    };
    for (; it != before.by_object.end() && prev.prims[*it].task == task; ++it)
    {
      const Prim& p = prev.prims[*it];
      if (!actor(p) || !p.late_model || !p.late_part || p.part ||
          !record(prev, models[p.late_model].faded, *it))
        return;
    }
    std::vector<u32> fresh;
    for (size_t k = start; k < end; ++k)
    {
      const u32 i = now.by_object[k];
      const Prim& p = cur.prims[i];
      if (!actor(p) || (p.part != 0) == (p.late_part != 0))
        return;
      const u32 model = p.part ? p.model : p.late_model;
      if (!model)
        return;
      auto found = models.find(model);
      if (found == models.end())
        fresh.push_back(i);
      else if (p.part)
        found->second.direct.push_back(i);
      else if (!record(cur, found->second.retained, i))
        return;
    }

    std::vector<std::pair<u32, const Prim*>> pairs;
    const auto accept = [&](u32 i, u32 j) {
      const Prim& p = cur.prims[i];
      const Prim& q = prev.prims[j];
      if (!layout(p, q))
        return false;
      for (u32 v = 0; v < p.num_vertices; ++v)
        if (VertexJumps(position(cur, p, v), position(prev, q, v), 3))
          return false;
      pairs.emplace_back(i, &q);
      return true;
    };
    // Partition by material and layout, then require both sequences to agree
    // completely. A retained face texture can animate during the transition.
    for (const auto& [model, group] : models)
    {
      if (group.faded.size() != group.direct.size() + group.retained.size())
        return;
      size_t solid = 0, late = 0;
      for (const Copies& s : group.faded)
      {
        if (s.second == ~0u)
          return;
        const Prim& old = prev.prims[s.first];
        const auto direct = [&](u32 i) {
          const Prim& p = cur.prims[i];
          return p.texture == old.texture && layout(p, old);
        };
        if (std::any_of(group.direct.begin(), group.direct.end(), direct))
        {
          if (solid == group.direct.size() || !direct(group.direct[solid]) || !accept(group.direct[solid++], s.first))
            return;
        }
        else
        {
          if (late == group.retained.size())
            return;
          const Copies& keep = group.retained[late++];
          if (keep.second == ~0u || !accept(keep.first, s.first) || !accept(keep.second, s.second))
            return;
        }
      }
    }
    if (pairs.empty())
      return;
    for (auto [index, old] : pairs)
      partner[index] = old, exact[index] = 1;
    for (u32 index : fresh)
      partner[index] = nullptr, exact[index] = 0;  // use the existing object motion
    static const bool trace = std::getenv("SKIES_INTERP_CUT_LOG") != nullptr;
    if (trace)
      Log("[battle-fade] %llu paired %zu new %zu\n", static_cast<unsigned long long>(cur.serial), pairs.size(), fresh.size());
  };
  for (size_t start = 0; start < now.by_object.size();)
  {
    const Prim& p = cur.prims[now.by_object[start]];
    size_t end = start + 1;
    while (end < now.by_object.size() && cur.prims[now.by_object[end]].task == p.task)
      ++end;
    if (p.part && p.func == cur.entry_task)
      match(p.task, start, end);
    start = end;
  }
}

void DecideTurn(const Frame& cur_frame, const Frame& prev_frame, BlendPlan* plan);
void FindFlat(const Frame& cur_frame, const Frame& prev_frame, BlendPlan* plan);

// The world map's camera went around the ship from one picture to the next: about as far from it as before (a tenth; the
// zoom takes far less a step), and the ship itself didn't jump (a quarter of that distance)
bool SwingsAround(const Frame& cur_frame, const Frame& prev_frame)
{
  if (!cur_frame.around || !prev_frame.around)
    return false;
  double now = 0.0, then = 0.0, ship = 0.0;
  for (int k = 0; k < 3; ++k)
  {
    const double a = cur_frame.eye[k] - cur_frame.pivot[k], b = prev_frame.eye[k] - prev_frame.pivot[k],
                 c = cur_frame.pivot[k] - prev_frame.pivot[k];
    now += a * a, then += b * b, ship += c * c;
  }
  now = std::sqrt(now), then = std::sqrt(then), ship = std::sqrt(ship);
  return now > 1.0 && std::fabs(now - then) < 0.1 * now && ship < 0.25 * now;
}

void BuildPlan(const Frame& cur_frame, const Frame& prev_frame, BlendPlan* plan)
{
  static u64 s_version = 0;
  plan->version = ++s_version;
  const FrameLists& prev_lists = ListsFor(prev_frame);  // (the previous one first: the current one's never evicts it)
  const FrameLists& cur_lists = ListsFor(cur_frame);
  static std::vector<u8> load_had_partner;
  if (StrictTest())
    load_had_partner.assign(cur_frame.loads.size(), 0);
  plan->loads.clear();
  plan->light_moves.clear();
  plan->prims.clear();
  plan->jumping_textures.clear();
  plan->triggers.clear();
  plan->moved.clear();
  // [Skies] Two objects' matrices are never blended (issue #24): an alike object leaving the picture as another came in
  // could pair the newcomer's matrix with the other's (a single item of a kind always was), sweeping it across the
  // screen for an in-between
  const auto loads_apart = [](const Load& a, const Load& b) {
    return a.task != 0 && b.task != 0 && (a.task != b.task || a.func != b.func);
  };
  // Which loads were aligned with one (whether blended or not), for the pass by object below
  static std::vector<u8> cur_load_aligned, prev_load_aligned;
  cur_load_aligned.assign(cur_frame.loads.size(), 0);
  prev_load_aligned.assign(prev_frame.loads.size(), 0);
  const auto blend_load = [&](const Load& load, const Load& match) {
    cur_load_aligned[static_cast<size_t>(&load - cur_frame.loads.data())] = 1;
    prev_load_aligned[static_cast<size_t>(&match - prev_frame.loads.data())] = 1;
    if (StrictTest())
      load_had_partner[static_cast<size_t>(&load - cur_frame.loads.data())] = 1;
    if (loads_apart(load, match))
    {
      ++s_stat_loads_apart;
      return;
    }
    const u8* cur = cur_frame.stream.data() + load.data_offset;
    const u8* prev = prev_frame.stream.data() + match.data_offset;
    if (!Blendable(load, cur, prev))
      return;
    // Colour and light loads are paired through their draws, below
    if (IsColourLoad(load.address, load.count))
      return;
    ++s_stat_loads_blended;
    s_stat_words_changed += std::memcmp(cur, prev, load.count * 4u) != 0 ? 1 : 0;
    plan->loads.emplace_back(&load, &match);
  };
  // Loads of a kind (address, count and the next draw's key) are aligned like draws: when the game
  // culls one of many alike objects, pairing them by occurrence put every later object's matrix
  // halfway to its neighbour's.
  {
    static std::vector<const Load*> cur_loads, prev_loads;
    const auto kind = [](const Load& l) { return std::make_tuple(l.address, l.count, l.key); };
    const std::vector<u32>& cur_lo = cur_frame.load_order;
    const std::vector<u32>& prev_lo = prev_frame.load_order;
    size_t la = 0, lb = 0;
    while (la < cur_lo.size() && lb < prev_lo.size())
    {
      const auto k = kind(cur_frame.loads[cur_lo[la]]);
      const auto pk = kind(prev_frame.loads[prev_lo[lb]]);
      if (k != pk)
      {
        if (k < pk)
          ++la;
        else
          ++lb;
        continue;
      }
      // [Skies] Colour and light loads are paired through their draws (below), never here: their alignment only
      // marked them (the pass by object and the strict test's new loads, which hide position matrices only)
      if (IsColourLoad(std::get<0>(k), std::get<1>(k)))
      {
        for (; la < cur_lo.size() && kind(cur_frame.loads[cur_lo[la]]) == k; ++la)
          ;
        for (; lb < prev_lo.size() && kind(prev_frame.loads[prev_lo[lb]]) == k; ++lb)
          ;
        continue;
      }
      cur_loads.clear();
      prev_loads.clear();
      for (; la < cur_lo.size() && kind(cur_frame.loads[cur_lo[la]]) == k; ++la)
        cur_loads.push_back(&cur_frame.loads[cur_lo[la]]);
      for (; lb < prev_lo.size() && kind(prev_frame.loads[prev_lo[lb]]) == k; ++lb)
        prev_loads.push_back(&prev_frame.loads[prev_lo[lb]]);
      // The projection type word isn't a float: compare the six parameters only.
      const u32 address = std::get<0>(k);
      u32 words = cur_loads[0]->count;
      if (address <= XFMEM_SETPROJECTION + 6 && address + words > XFMEM_SETPROJECTION + 6)
        words = XFMEM_SETPROJECTION + 6 - address;
      // (matrices and the projection are floats throughout: WordDistance's float case, without asking each word)
      bool all_float = true;
      for (u32 w = 0; w < words && all_float; ++w)
        all_float = WordKind(address + w) == Word::Float;
      const auto distance = [&](int i, int j) {
        if (loads_apart(*cur_loads[i], *prev_loads[j]))
          return 1e30f;
        const u8* c = cur_frame.stream.data() + cur_loads[i]->data_offset;
        const u8* p = prev_frame.stream.data() + prev_loads[j]->data_offset;
        float sum = 0.0f;
        if (all_float)
          for (u32 w = 0; w < words; ++w)
            sum += std::fabs(ReadFloat(c + w * 4) - ReadFloat(p + w * 4));
        else
          for (u32 w = 0; w < words; ++w)
            sum += WordDistance(address + w, c + w * 4, p + w * 4);
        return std::isfinite(sum) ? sum : 1e30f;
      };
      // [Skies] As for draws below (issue #24): leaving a position matrix unpaired costs at least a tenth of its
      // distance from the camera. A kind whose items are mostly alike identity matrices (the map, already in view
      // space) had a typical motion of 0, so one real object's matrix among them, moving with the camera, was left
      // unpaired and drawn a frame ahead in some frames and not in others (Maramba: 75 of 90 frames, now 0).
      static const bool load_gap_floor_on = [] {
        const char* env = std::getenv("SKIES_INTERP_GAP_FLOOR");
        return !env || env[0] != '0';
      }();
      const bool has_translation = load_gap_floor_on && address < 0x78 && address % 4 == 0 && words >= 12;
      const auto load_gap_floor = [&](bool is_cur, int index) {
        if (!has_translation)
          return 0.0f;
        const u8* d = (is_cur ? cur_frame.stream.data() + cur_loads[index]->data_offset
                              : prev_frame.stream.data() + prev_loads[index]->data_offset);
        const float x = ReadFloat(d + 12), y = ReadFloat(d + 28), z = ReadFloat(d + 44);
        const float length = std::sqrt(x * x + y * y + z * z);
        return std::isfinite(length) ? 0.1f * length : 0.0f;
      };
      // [Skies] Each object's loads are aligned on their own (their order in a frame is the object's, but objects of a
      // kind can come in another order), then the rest (no object known, or an object in one frame only) together.
      // A kind whose loads come from the same objects in the same order as before (most, most frames) is aligned
      // whole, as one: grouping every kind cost the Pocket 5 8% speed at the save point.
      bool same_objects = cur_loads.size() == prev_loads.size();
      for (size_t k = 0; same_objects && k < cur_loads.size(); ++k)
        same_objects = cur_loads[k]->task == prev_loads[k]->task && cur_loads[k]->func == prev_loads[k]->func;
      if (same_objects)
      {
        Align(static_cast<int>(cur_loads.size()), static_cast<int>(prev_loads.size()), distance,
              [&](int i, int j) { blend_load(*cur_loads[i], *prev_loads[j]); }, load_gap_floor);
        continue;
      }
      static std::vector<const Load*> all_cur, all_prev;
      static std::vector<std::pair<u64, u32>> cur_ids, prev_ids;
      all_cur = cur_loads;
      all_prev = prev_loads;
      cur_ids.clear();
      prev_ids.clear();
      const auto id_of = [](const Load* l) { return (u64{l->task} << 32) | l->func; };
      for (u32 i = 0; i < all_cur.size(); ++i)
        if (all_cur[i]->task)
          cur_ids.emplace_back(id_of(all_cur[i]), i);
      for (u32 j = 0; j < all_prev.size(); ++j)
        if (all_prev[j]->task)
          prev_ids.emplace_back(id_of(all_prev[j]), j);
      std::stable_sort(cur_ids.begin(), cur_ids.end(), [](const auto& x, const auto& y) { return x.first < y.first; });
      std::stable_sort(prev_ids.begin(), prev_ids.end(), [](const auto& x, const auto& y) { return x.first < y.first; });
      static std::vector<u8> cur_done, prev_done;
      cur_done.assign(all_cur.size(), 0);
      prev_done.assign(all_prev.size(), 0);
      const bool grouped = !cur_ids.empty() && !prev_ids.empty();
      for (size_t a = 0, b = 0; grouped && a < cur_ids.size() && b < prev_ids.size();)
      {
        if (cur_ids[a].first != prev_ids[b].first)
        {
          (cur_ids[a].first < prev_ids[b].first ? a : b)++;
          continue;
        }
        const u64 id = cur_ids[a].first;
        cur_loads.clear();
        prev_loads.clear();
        for (; a < cur_ids.size() && cur_ids[a].first == id; ++a)
          cur_loads.push_back(all_cur[cur_ids[a].second]), cur_done[cur_ids[a].second] = 1;
        for (; b < prev_ids.size() && prev_ids[b].first == id; ++b)
          prev_loads.push_back(all_prev[prev_ids[b].second]), prev_done[prev_ids[b].second] = 1;
        Align(static_cast<int>(cur_loads.size()), static_cast<int>(prev_loads.size()), distance,
              [&](int i, int j) { blend_load(*cur_loads[i], *prev_loads[j]); }, load_gap_floor);
      }
      cur_loads.clear();
      prev_loads.clear();
      for (u32 i = 0; i < all_cur.size(); ++i)
        if (!cur_done[i])
          cur_loads.push_back(all_cur[i]);
      for (u32 j = 0; j < all_prev.size(); ++j)
        if (!prev_done[j])
          prev_loads.push_back(all_prev[j]);
      if (!cur_loads.empty() && !prev_loads.empty())
        Align(static_cast<int>(cur_loads.size()), static_cast<int>(prev_loads.size()), distance,
              [&](int i, int j) { blend_load(*cur_loads[i], *prev_loads[j]); }, load_gap_floor);
    }
  }
  // [Skies] A load's kind takes in the next draw (its vertex format, count and texture) to tell objects apart, so an
  // object whose draw after a matrix changed between frames (Maramba's sky backdrop, issue #24) had no partner of its
  // kind and its matrices took the next frame's place: a frame ahead, every pixel of the sky. Loads of a known object
  // left without a partner are aligned again by object, matrix address and size alone; loads of no known object by
  // the next draw's shape without its texture, matrix address and size.
  {
    struct Left
    {
      u32 task, func;
      u64 shape;  // no object known: the next draw's key without its texture (a buffer the game draws into, used
                  // from alternating addresses: Maramba's shadows, every matrix before them unpaired when it swapped)
      u16 address;
      u8 count;
      u32 index;
      bool operator<(const Left& o) const
      {
        return std::tie(task, func, shape, address, count, index) <
               std::tie(o.task, o.func, o.shape, o.address, o.count, o.index);
      }
    };
    static std::vector<Left> cur_left, prev_left;
    cur_left.clear();
    prev_left.clear();
    for (u32 i = 0; i < cur_frame.loads.size(); ++i)
    {
      const Load& l = cur_frame.loads[i];
      if (!cur_load_aligned[i] && !IsColourLoad(l.address, l.count))
        cur_left.push_back({l.task, l.func, l.task ? 0 : l.key ^ (u64{l.texture} << 20), l.address, l.count, i});
    }
    for (u32 j = 0; j < prev_frame.loads.size(); ++j)
    {
      const Load& l = prev_frame.loads[j];
      if (!prev_load_aligned[j] && !IsColourLoad(l.address, l.count))
        prev_left.push_back({l.task, l.func, l.task ? 0 : l.key ^ (u64{l.texture} << 20), l.address, l.count, j});
    }
    if (!cur_left.empty() && !prev_left.empty())
    {
      std::sort(cur_left.begin(), cur_left.end());
      std::sort(prev_left.begin(), prev_left.end());
      static std::vector<const Load*> cl, pl;
      const auto same = [](const Left& a, const Left& b) {
        return a.task == b.task && a.func == b.func && a.shape == b.shape && a.address == b.address && a.count == b.count;
      };
      for (size_t a = 0, b = 0; a < cur_left.size() && b < prev_left.size();)
      {
        if (!same(cur_left[a], prev_left[b]))
        {
          (cur_left[a] < prev_left[b] ? a : b)++;
          continue;
        }
        cl.clear();
        pl.clear();
        const Left head = cur_left[a];
        for (; a < cur_left.size() && same(cur_left[a], head); ++a)
          cl.push_back(&cur_frame.loads[cur_left[a].index]);
        for (; b < prev_left.size() && same(prev_left[b], head); ++b)
          pl.push_back(&prev_frame.loads[prev_left[b].index]);
        u32 words = head.count;
        if (head.address <= XFMEM_SETPROJECTION + 6 && head.address + words > XFMEM_SETPROJECTION + 6)
          words = XFMEM_SETPROJECTION + 6 - head.address;
        const auto distance = [&](int i, int j) {
          const u8* c = cur_frame.stream.data() + cl[i]->data_offset;
          const u8* p = prev_frame.stream.data() + pl[j]->data_offset;
          float sum = 0.0f;
          for (u32 w = 0; w < words; ++w)
            sum += WordDistance(head.address + w, c + w * 4, p + w * 4);
          return std::isfinite(sum) ? sum : 1e30f;
        };
        ++s_stat_loads_by_object;
        Align(static_cast<int>(cl.size()), static_cast<int>(pl.size()), distance,
              [&](int i, int j) { blend_load(*cl[i], *pl[j]); });
      }
    }
  }

  // Draws with the same key are aligned by the distance between their first vertices; a draw left
  // without a partner is drawn as it is. partner[i]: the previous frame's draw for prims[i].
  static std::vector<const Prim*> partner;
  partner.assign(cur_frame.prims.size(), nullptr);
  // Two different objects' draws (DrawTask) are never paired
  const auto apart = [](const Prim& cur, const Prim& prev) { return cur.task != 0 && prev.task != 0 && cur.task != prev.task; };
  for (const Prim& prim : cur_frame.prims)
    s_stat_tasked += prim.task != 0 ? 1 : 0;
  const auto set_partner = [&](const Prim* cur, const Prim* prev) {
    if (apart(*cur, *prev))
    {
      ++s_stat_kept_apart;
      return;
    }
    partner[static_cast<size_t>(cur - cur_frame.prims.data())] = prev;
  };
  // [Skies] An object whose draws in the two frames are alike one for one (same count, and each the same vertex layout,
  // the texture free to change) pairs them by their numbers (Prim::ordinal), before and instead of the alignment by
  // position below: the game draws an object's parts and an effect's quads in the same order every frame, but sorts
  // alike sprites by depth, which swaps them (issues #18, #24). An object whose draws differ is aligned as before.
  // SKIES_INTERP_ORDINAL=0: no pairing by number (to compare).
  static std::vector<u8> cur_identity, prev_identity;
  cur_identity.assign(cur_frame.prims.size(), 0);
  prev_identity.assign(prev_frame.prims.size(), 0);
  // [Skies] The text's letters aren't for the passes below: PairText pairs them, by the line
  bool has_text = false;
  for (size_t i = 0; i < cur_frame.prims.size(); ++i)
    if (cur_frame.prims[i].letter != 0)
      cur_identity[i] = 1, has_text = true;
  for (size_t j = 0; j < prev_frame.prims.size(); ++j)
    if (prev_frame.prims[j].letter != 0)
      prev_identity[j] = 1, has_text = true;
  static const bool ordinal_on = [] {
    const char* env = std::getenv("SKIES_INTERP_ORDINAL");
    return !env || env[0] != '0';
  }();
  // [Skies] First by the game's own numbers: which of its object's models a draw belongs to (Prim::part). Two fighters of a
  // kind are one object with the same models and textures; when some parts of one came into the picture or left it, the
  // others were paired with the wrong fighter's or the wrong leg's. An object's numbers count when each stands for the
  // same model in both frames and what they pair is where the camera's motion puts it (else, say when one of its fighters
  // went, all is paired as below). A part only one frame has is new or gone: never another's partner; it moves with the
  // object. SKIES_INTERP_PARTS=0: not by them (to compare).
  static std::vector<u8> exact;  // by cur_frame.prims index: paired so
  exact.assign(cur_frame.prims.size(), 0);
  static std::vector<u32> exact_tasks;  // sorted
  exact_tasks.clear();
  static const bool parts_on = [] {
    const char* env = std::getenv("SKIES_INTERP_PARTS");
    return !env || env[0] != '0';
  }();
  static const bool fade_on = [] {
    const char* env = std::getenv("SKIES_INTERP_FADE");
    return !env || env[0] != '0';
  }();
  if (parts_on)
  {
    using Part = FrameLists::Part;
    const std::vector<Part>& cur_by = cur_lists.parts;
    const std::vector<Part>& prev_by = prev_lists.parts;
    const bool view = cur_frame.view_known && prev_frame.view_known && cur_frame.camera_mode == prev_frame.camera_mode;
    const BlendPlan::Moved motion = view ? ViewMotion(cur_frame.view, prev_frame.view) : BlendPlan::Moved{};
    // Whether a pair is too far apart (the size of a jump as in VertexJumps), once the camera's motion is taken off
    const auto far_apart = [&](const Prim& c, const Prim& q) {
      if (c.pos_format != FORMAT_FLOAT || c.pos_count != 3)
        return false;
      const u8* x = cur_frame.stream.data() + c.data_offset + c.pos_offset;
      const u8* y = prev_frame.stream.data() + q.data_offset + q.pos_offset;
      if (!view)
        return VertexJumps(x, y, 3);
      const float cv[3] = {ReadFloat(x), ReadFloat(x + 4), ReadFloat(x + 8)};
      const std::array<float, 3> m = MoveBack(motion, cv);
      const float slack = std::max(50.0f, 0.1f * std::sqrt(cv[0] * cv[0] + cv[1] * cv[1] + cv[2] * cv[2]));
      for (u32 k = 0; k < 3; ++k)
        if (!(std::fabs(m[k] - ReadFloat(y + k * 4)) <= slack))
          return true;
      return false;
    };
    const auto alike = [](const Prim& p, const Prim& q) {
      return p.num_vertices == q.num_vertices && p.vertex_size == q.vertex_size && p.pos_offset == q.pos_offset &&
             p.pos_format == q.pos_format && p.pos_count == q.pos_count;
    };
    // A character that fades is drawn from recorded blocks, each strip twice; a solid one directly, its models numbered
    // on from there. In the picture where one turns into the other (the end of a fade-in at a fight's start) nothing
    // paired by number, and strips went to others of the same character. Its models are found again by the model and by
    // where the camera's motion puts them (two of a kind have the same ones). SKIES_INTERP_FADE=0: not so (to compare).
    if (fade_on)
    {
      struct Group
      {
        size_t begin, end;  // in its list
      };
      const auto model_of = [](const Prim& p) { return p.late_part != 0 ? p.late_model : p.model; };
      // The groups (one model each) of a task that the other frame's list of the same kind doesn't have
      const auto groups_of = [&](const Frame& frame, const std::vector<Part>& list, const Frame& other_frame, const std::vector<Part>& other,
                                 u32 task, std::vector<Group>* out) {
        out->clear();
        const auto less = [](const Part& a, const Part& b) { return std::tie(a.task, a.part) < std::tie(b.task, b.part); };
        for (size_t at = std::lower_bound(list.begin(), list.end(), Part{task, 0, 0, 0}, less) - list.begin();
             at < list.size() && list[at].task == task;)
        {
          size_t end = at + 1;
          while (end < list.size() && list[end].task == task && list[end].part == list[at].part)
            ++end;
          const auto same = std::equal_range(other.begin(), other.end(), list[at], less);
          if (same.first == same.second || model_of(other_frame.prims[same.first->index]) != model_of(frame.prims[list[at].index]))
            out->push_back({at, end});
          at = end;
        }
      };
      struct Match
      {
        float distance;
        u32 solid, faded;
        bool operator<(const Match& o) const { return std::tie(distance, solid, faded) < std::tie(o.distance, o.solid, o.faded); }
      };
      static std::vector<Group> solid_groups, faded_groups;
      static std::vector<Match> matches;
      static std::vector<u8> solid_used, faded_used;
      // solid_in_cur: it has just turned solid; else it has just begun to fade
      const auto pair_fade = [&](const Frame& solid_frame, const std::vector<Part>& solid, const std::vector<Part>& other_solid,
                                 const Frame& faded_frame, const std::vector<Part>& faded, const std::vector<Part>& other_faded, bool solid_in_cur) {
        const auto first_at = [&](const Frame& frame, u32 index) {
          const Prim& p = frame.prims[index];
          const u8* x = frame.stream.data() + p.data_offset + p.pos_offset;
          std::array<float, 3> at = {ReadFloat(x), ReadFloat(x + 4), ReadFloat(x + 8)};
          if (&frame == &cur_frame && view)
            at = MoveBack(motion, at.data());
          return at;
        };
        for (size_t at = 0; at < solid.size();)
        {
          const u32 task = solid[at].task;
          while (at < solid.size() && solid[at].task == task)
            ++at;
          groups_of(solid_frame, solid, faded_frame, other_solid, task, &solid_groups);
          if (solid_groups.empty())
            continue;
          groups_of(faded_frame, faded, solid_frame, other_faded, task, &faded_groups);
          matches.clear();
          for (u32 s = 0; s < solid_groups.size(); ++s)
            for (u32 f = 0; f < faded_groups.size(); ++f)
            {
              const Group &a = solid_groups[s], &b = faded_groups[f];
              const size_t n = a.end - a.begin;
              if (b.end - b.begin != 2 * n)
                continue;
              const Prim& first = solid_frame.prims[solid[a.begin].index];
              const Prim& late = faded_frame.prims[faded[b.begin].index];
              if (first.model != late.late_model || first.func != late.func)
                continue;
              bool same = true;
              for (size_t k = 0; same && k < n; ++k)
              {
                const Prim& p = solid_frame.prims[solid[a.begin + k].index];
                const Prim& q = faded_frame.prims[faded[b.begin + k].index];
                const Prim& twice = faded_frame.prims[faded[b.begin + n + k].index];
                same = p.pos_format == FORMAT_FLOAT && p.pos_count == 3 && alike(p, q) && alike(q, twice) &&
                       std::memcmp(faded_frame.stream.data() + q.data_offset + q.pos_offset,
                                   faded_frame.stream.data() + twice.data_offset + twice.pos_offset, 12) == 0 &&
                       !(solid_in_cur ? far_apart(p, q) : far_apart(q, p));
              }
              if (!same)
                continue;
              const std::array<float, 3> x = first_at(solid_frame, solid[a.begin].index), y = first_at(faded_frame, faded[b.begin].index);
              matches.push_back({std::hypot(x[0] - y[0], x[1] - y[1], x[2] - y[2]), s, f});
            }
          std::sort(matches.begin(), matches.end());
          solid_used.assign(solid_groups.size(), 0);
          faded_used.assign(faded_groups.size(), 0);
          for (const Match& m : matches)
          {
            if (solid_used[m.solid] || faded_used[m.faded])
              continue;
            solid_used[m.solid] = faded_used[m.faded] = 1;
            const Group &a = solid_groups[m.solid], &b = faded_groups[m.faded];
            const size_t n = a.end - a.begin;
            for (size_t k = 0; k < 2 * n; ++k)
            {
              const u32 s = solid[a.begin + k % n].index, f = faded[b.begin + k].index;
              const u32 c = solid_in_cur ? s : f, q = solid_in_cur ? f : s;
              if (!solid_in_cur || k < n)
              {
                partner[c] = &prev_frame.prims[q];
                cur_identity[c] = exact[c] = 1;
                ++s_stat_by_fade;
              }
              prev_identity[q] = 1;
            }
          }
        }
      };
      pair_fade(cur_frame, cur_lists.parts, prev_lists.parts, prev_frame, prev_lists.late, cur_lists.late, true);
      pair_fade(prev_frame, prev_lists.parts, cur_lists.parts, cur_frame, cur_lists.late, prev_lists.late, false);
    }
    static std::vector<std::pair<u32, u32>> pairs;
    static std::vector<u32> lone_cur, lone_prev;
    size_t i = 0, j = 0;
    while (i < cur_by.size() && j < prev_by.size())
    {
      const u32 task = cur_by[i].task;
      if (task != prev_by[j].task)
      {
        (task < prev_by[j].task ? i : j)++;
        continue;
      }
      pairs.clear();
      lone_cur.clear();
      lone_prev.clear();
      size_t shared = 0, cur_parts = 0, prev_parts = 0;
      bool sound = cur_frame.prims[cur_by[i].index].func == prev_frame.prims[prev_by[j].index].func;
      const auto end_of = [task](const std::vector<Part>& list, size_t at) {
        size_t end = at;
        while (end < list.size() && list[end].task == task && list[end].part == list[at].part)
          ++end;
        return end;
      };
      while ((i < cur_by.size() && cur_by[i].task == task) || (j < prev_by.size() && prev_by[j].task == task))
      {
        const u32 cur_part = i < cur_by.size() && cur_by[i].task == task ? cur_by[i].part : ~0u;
        const u32 prev_part = j < prev_by.size() && prev_by[j].task == task ? prev_by[j].part : ~0u;
        const size_t i_end = cur_part <= prev_part ? end_of(cur_by, i) : i;
        const size_t j_end = prev_part <= cur_part ? end_of(prev_by, j) : j;
        cur_parts += i_end > i, prev_parts += j_end > j;
        if (cur_part == prev_part)
        {
          const Prim &c = cur_frame.prims[cur_by[i].index], &q = prev_frame.prims[prev_by[j].index];
          ++shared;
          sound = sound && c.model == q.model;
          // The model left out in one of the frames: only what follows it (an untested model's draws) is in both
          const size_t n = i_end - i, m = j_end - j, both = std::min(n, m);
          const bool tail = ((c.part ^ q.part) >> 31) != 0 && ((c.part >> 31) != 0 ? n <= m : m <= n);
          if (n == m || tail)
            for (size_t k = 0; k < both; ++k)
              pairs.emplace_back(cur_by[i_end - both + k].index, prev_by[j_end - both + k].index);
          if (tail)
          {
            for (size_t k = i; k < i_end - both; ++k)
              lone_cur.push_back(cur_by[k].index);
            for (size_t k = j; k < j_end - both; ++k)
              lone_prev.push_back(prev_by[k].index);
          }
        }
        else
        {
          for (size_t k = i; k < i_end; ++k)
            lone_cur.push_back(cur_by[k].index);
          for (size_t k = j; k < j_end; ++k)
            lone_prev.push_back(prev_by[k].index);
        }
        i = i_end;
        j = j_end;
      }
      size_t far = 0;
      for (const auto& [c, q] : pairs)
        far += alike(cur_frame.prims[c], prev_frame.prims[q]) && far_apart(cur_frame.prims[c], prev_frame.prims[q]);
      if (!sound || 2 * shared < std::min(cur_parts, prev_parts) || 4 * far > pairs.size())
        continue;
      exact_tasks.push_back(task);
      for (const auto& [c, q] : pairs)
      {
        const Prim &prim = cur_frame.prims[c], &old = prev_frame.prims[q];
        if (!alike(prim, old) || far_apart(prim, old))
          continue;
        partner[c] = &old;
        cur_identity[c] = prev_identity[q] = exact[c] = 1;
        ++s_stat_by_part;
      }
      for (const u32 c : lone_cur)
        cur_identity[c] = 1;
      for (const u32 q : lone_prev)
        prev_identity[q] = 1;
    }
  }
  const auto by_parts = [](u32 task) { return std::binary_search(exact_tasks.begin(), exact_tasks.end(), task); };
  if (ordinal_on)
  {
    // (an object paired by its parts: the draws whose part isn't known)
    static std::vector<u32> cur_rest, prev_rest;
    const auto rest = [&](const Frame& frame, const std::vector<u32>& all, const std::vector<u8>& done, std::vector<u32>* out) -> const std::vector<u32>& {
      if (exact_tasks.empty() && !has_text)
        return all;
      out->clear();
      for (const u32 index : all)
        if (!done[index] && !(frame.prims[index].part != 0 && by_parts(frame.prims[index].task)))
          out->push_back(index);
      return *out;
    };
    const std::vector<u32>& cur_by = rest(cur_frame, cur_lists.by_object, cur_identity, &cur_rest);
    const std::vector<u32>& prev_by = rest(prev_frame, prev_lists.by_object, prev_identity, &prev_rest);
    const auto alike = [](const Prim& p, const Prim& q) {
      return p.func == q.func && p.ordinal == q.ordinal && p.num_vertices == q.num_vertices &&
             p.vertex_size == q.vertex_size && p.pos_offset == q.pos_offset && p.pos_format == q.pos_format &&
             p.pos_count == q.pos_count;
    };
    size_t i = 0, j = 0;
    while (i < cur_by.size() && j < prev_by.size())
    {
      const u32 task = cur_frame.prims[cur_by[i]].task, prev_task = prev_frame.prims[prev_by[j]].task;
      size_t i_end = i, j_end = j;
      while (i_end < cur_by.size() && cur_frame.prims[cur_by[i_end]].task == task)
        ++i_end;
      while (j_end < prev_by.size() && prev_frame.prims[prev_by[j_end]].task == prev_task)
        ++j_end;
      if (task != prev_task)
      {
        if (task < prev_task)
          i = i_end;
        else
          j = j_end;
        continue;
      }
      bool same = i_end - i == j_end - j;
      for (size_t k = 0; same && k < i_end - i; ++k)
        same = alike(cur_frame.prims[cur_by[i + k]], prev_frame.prims[prev_by[j + k]]);
      // A pair that jumps means the numbers moved (Maramba's floating rocks, one object: a rock left the view as
      // another came in, and every rock after it was paired with its neighbour): the object is aligned as before
      for (size_t k = 0; same && k < i_end - i; ++k)
      {
        const Prim& c = cur_frame.prims[cur_by[i + k]];
        const Prim& q = prev_frame.prims[prev_by[j + k]];
        same = c.pos_format != FORMAT_FLOAT ||
               !VertexJumps(cur_frame.stream.data() + c.data_offset + c.pos_offset,
                            prev_frame.stream.data() + q.data_offset + q.pos_offset, c.pos_count);
      }
      for (size_t k = 0; same && k < i_end - i; ++k)
      {
        const u32 c = cur_by[i + k], q = prev_by[j + k];
        partner[c] = &prev_frame.prims[q];
        cur_identity[c] = 1;
        prev_identity[q] = 1;
        ++s_stat_by_number;
      }
      i = i_end;
      j = j_end;
    }
  }
  static std::vector<const Prim*> cur_list, prev_list, cur_all, prev_all;
  static std::vector<std::array<float, 3>> cur_first, prev_first;
  const std::vector<u32>& cur_order = cur_frame.prim_order;
  const std::vector<u32>& prev_order = prev_frame.prim_order;
  // The draws of one key in cur_list and prev_list
  const auto align_lists = [&] {
    if (cur_list.empty() || prev_list.empty())
      return;
    const int n_cur = static_cast<int>(cur_list.size()), n_prev = static_cast<int>(prev_list.size());
    if (cur_list[0]->pos_format != FORMAT_FLOAT || (n_cur == 1 && n_prev == 1))
    {
      for (int i = 0; i < std::min(n_cur, n_prev); ++i)
        set_partner(cur_list[i], prev_list[i]);
      return;
    }
    // [Skies] Each draw's mean vertex, decoded once (the Dolphin build: the first vertex). Two planks of Maramba's pier
    // (issue #24) shared a first vertex and were paired, the pair jumped and the pier's whole texture snapped a frame
    // ahead. SKIES_INTERP_CENTROID=0: the first vertex (to compare).
    const auto first_vertices = [](const Frame& frame, const std::vector<const Prim*>& list,
                                   std::vector<std::array<float, 3>>* firsts) {
      firsts->resize(list.size());
      for (size_t i = 0; i < list.size(); ++i)
      {
        const u8* p = frame.stream.data() + list[i]->data_offset + list[i]->pos_offset;
        std::array<float, 3>& f = (*firsts)[i];
        f = {0.0f, 0.0f, 0.0f};
        static const bool centroid = [] {
          const char* env = std::getenv("SKIES_INTERP_CENTROID");
          return !env || env[0] != '0';
        }();
        const u32 nv = centroid ? list[i]->num_vertices : 1u;
        for (u32 v = 0; v < nv; ++v)
          for (u32 k = 0; k < list[i]->pos_count; ++k)
            f[k] += ReadFloat(p + v * list[i]->vertex_size + k * 4);
        for (u32 k = 0; k < 3; ++k)
          f[k] /= static_cast<float>(nv);
      }
    };
    first_vertices(cur_frame, cur_list, &cur_first);
    first_vertices(prev_frame, prev_list, &prev_first);
    // [Skies] A sprite by its corners: smoke puffs turn as they rise and share a middle, so when one went and another
    // came each was paired with its neighbour, and halfway between two turned squares it shrank to nothing (issue #24,
    // the smoke over the burning port). SKIES_INTERP_CORNERS=0: by the middle.
    static const u32 max_corners = [] {
      const char* env = std::getenv("SKIES_INTERP_CORNERS");
      return env ? static_cast<u32>(std::atoi(env)) : 4u;
    }();
    static std::vector<float> cur_corners, prev_corners;
    const Prim& shape_of = *cur_list[0];
    const u32 corner_floats = shape_of.num_vertices <= max_corners ? shape_of.num_vertices * u32{shape_of.pos_count} : 0;
    const auto corners = [&](const Frame& frame, const std::vector<const Prim*>& list, std::vector<float>* out) {
      out->resize(list.size() * corner_floats);
      float* f = out->data();
      for (const Prim* prim : list)
      {
        const u8* p = frame.stream.data() + prim->data_offset + prim->pos_offset;
        for (u32 v = 0; v < prim->num_vertices; ++v)
          for (u32 k = 0; k < prim->pos_count; ++k)
            *f++ = ReadFloat(p + v * prim->vertex_size + k * 4);
      }
    };
    bool by_corners = corner_floats != 0;
    for (const std::vector<const Prim*>* list : {&cur_list, &prev_list})
      for (const Prim* prim : *list)
        by_corners = by_corners && prim->num_vertices == shape_of.num_vertices && prim->pos_count == shape_of.pos_count &&
                     prim->pos_format == FORMAT_FLOAT;
    if (by_corners)
    {
      corners(cur_frame, cur_list, &cur_corners);
      corners(prev_frame, prev_list, &prev_corners);
    }
    const auto distance = [&](int i, int j) {
      if (apart(*cur_list[i], *prev_list[j]))
        return 1e30f;
      if (by_corners)
      {
        const float *c = cur_corners.data() + i * corner_floats, *p = prev_corners.data() + j * corner_floats;
        float all = 0.0f;
        for (u32 k = 0; k < corner_floats; ++k)
          all += std::fabs(c[k] - p[k]);
        all /= static_cast<float>(shape_of.num_vertices);
        return std::isfinite(all) ? all : 1e30f;
      }
      const float sum = std::fabs(cur_first[i][0] - prev_first[j][0]) +
                        std::fabs(cur_first[i][1] - prev_first[j][1]) +
                        std::fabs(cur_first[i][2] - prev_first[j][2]);
      return std::isfinite(sum) ? sum : 1e30f;
    };
    // [Skies] A gap costs at least a tenth of the item's distance from the camera (VertexJumps' slack): the typical
    // motion is the median, and when most of a kind doesn't move it is 0 and any motion cost more than leaving the
    // item out. Maramba's sky haze (issue #24): the game sends its culled strips as zeros, 14 of 16 per pass, so the
    // one visible strip went unpaired, was drawn a frame ahead over its neighbour (a band) and left a gap.
    static const bool gap_floor_on = [] {
      const char* env = std::getenv("SKIES_INTERP_GAP_FLOOR");
      return !env || env[0] != '0';
    }();
    const auto gap_floor = [&](bool is_cur, int index) {
      if (!gap_floor_on)
        return 0.0f;
      const std::array<float, 3>& f = is_cur ? cur_first[index] : prev_first[index];
      return 0.1f * std::sqrt(f[0] * f[0] + f[1] * f[1] + f[2] * f[2]);
    };
    Align(n_cur, n_prev, distance, [&](int i, int j) { set_partner(cur_list[i], prev_list[j]); }, gap_floor);
  };
  size_t a = 0, b = 0;
  while (a < cur_order.size() && b < prev_order.size())
  {
    // The next key both frames draw.
    const u64 key = cur_frame.prims[cur_order[a]].key;
    const u64 prev_key = prev_frame.prims[prev_order[b]].key;
    if (key != prev_key)
    {
      if (key < prev_key)
        ++a;
      else
        ++b;
      continue;
    }
    cur_list.clear();
    prev_list.clear();
    for (; a < cur_order.size() && cur_frame.prims[cur_order[a]].key == key; ++a)
    {
      if (!cur_identity[cur_order[a]])
        cur_list.push_back(&cur_frame.prims[cur_order[a]]);
    }
    for (; b < prev_order.size() && prev_frame.prims[prev_order[b]].key == key; ++b)
    {
      if (!prev_identity[prev_order[b]])
        prev_list.push_back(&prev_frame.prims[prev_order[b]]);
    }
    // [Skies] Each object's draws by themselves, when all have a known one: two objects' are never paired, but lined up
    // together they pushed each other's out of reach (the table's band) and out of order. A deck's railing in one object's
    // 12 draws, then in two objects' 6 each: its corner stayed unpaired and stood a frame ahead of the deck.
    // SKIES_INTERP_BY_OBJECT=0: together (to compare).
    static const bool by_object_on = [] {
      const char* env = std::getenv("SKIES_INTERP_BY_OBJECT");
      return !env || env[0] != '0';
    }();
    const auto by_task = [](const Prim* x, const Prim* y) { return x->task < y->task; };
    const auto unknown = [](const Prim* x) { return x->task == 0; };
    const auto several = [](const std::vector<const Prim*>& list) {
      return std::any_of(list.begin(), list.end(), [&](const Prim* x) { return x->task != list[0]->task; });
    };
    if (!by_object_on || !(several(cur_list) || several(prev_list)) ||
        std::any_of(cur_list.begin(), cur_list.end(), unknown) || std::any_of(prev_list.begin(), prev_list.end(), unknown))
    {
      align_lists();
      continue;
    }
    std::stable_sort(cur_list.begin(), cur_list.end(), by_task);
    std::stable_sort(prev_list.begin(), prev_list.end(), by_task);
    cur_all.swap(cur_list);
    prev_all.swap(prev_list);
    for (auto c = cur_all.begin(), q = prev_all.begin(); c != cur_all.end() && q != prev_all.end();)
    {
      const auto c_end = std::upper_bound(c, cur_all.end(), *c, by_task);
      const auto q_end = std::upper_bound(q, prev_all.end(), *q, by_task);
      if ((*c)->task == (*q)->task)
      {
        cur_list.assign(c, c_end);
        prev_list.assign(q, q_end);
        align_lists();
        c = c_end, q = q_end;
      }
      else
        ((*c)->task < (*q)->task ? c = c_end : q = q_end);
    }
  }
  // SKIES_INTERP_REPAIR=0 skips the two passes below (to compare).
  static const bool repair_on = [] {
    const char* env = std::getenv("SKIES_INTERP_REPAIR");
    return !env || env[0] != '0';
  }();
  const auto first_position = [](const Frame& frame, const Prim& prim) {
    return frame.stream.data() + prim.data_offset + prim.pos_offset;
  };
  // Pairs whose first vertices jump, let go to be paired again below (issues #18 and #24). The alignment
  // keeps draw order, but the game sorts see-through sprites by depth (the pyramid's flames, Pirate Isle's
  // rocks), so two alike sprites that change places between frames were paired each with the other one:
  // a jump, which snapped the pair and every draw with its texture to the new frame while the rest of the
  // picture moved halfway (a jump forward at every in-between, more often seen at the display's rate).
  // A released draw that finds no partner below snaps its texture's group as before.
  // A flat picture that hangs on a place of the world map (the name sign beside a harbour) jumps far in a fast swing of
  // the camera around the ship. VertexJumps lets a coordinate move by half its own value, on the screen that is its way
  // from the left edge: the sign's right letters moved halfway, its left ones stood, some were paired with another letter.
  // There all that moves by more than 50 (below that nothing jumps) has no partner, so it stands as a whole. Its middle
  // decides: the compass turns where it is.
  static std::vector<u8> flat_jumps;  // by cur_frame.prims index
  flat_jumps.assign(cur_frame.prims.size(), 0);
  // (a letter never moves with an object: alone, it stands)
  for (size_t index = 0; index < cur_frame.prims.size() && has_text; ++index)
    flat_jumps[index] = cur_frame.prims[index].letter != 0;
  if (CountsSwings() && cur_frame.view_known && prev_frame.view_known && cur_frame.camera_mode == prev_frame.camera_mode &&
      SwingsAround(cur_frame, prev_frame))
  {
    const BlendPlan::Moved camera = ViewMotion(cur_frame.view, prev_frame.view);
    const bool swing = camera.r[0] + camera.r[4] + camera.r[8] < 2.99239f;  // over 5 degrees
    for (size_t index = 0; index < cur_frame.prims.size() && swing; ++index)
    {
      const Prim& prim = cur_frame.prims[index];
      const Prim* old = partner[index];
      if (!old || !prim.on_screen || !old->on_screen || prim.pos_format != FORMAT_FLOAT || old->pos_format != FORMAT_FLOAT ||
          prim.pos_count != old->pos_count || prim.num_vertices != old->num_vertices)
        continue;
      float move[2] = {};
      for (u32 v = 0; v < prim.num_vertices; ++v)
        for (u32 k = 0; k < 2; ++k)
          move[k] += ReadFloat(first_position(cur_frame, prim) + v * prim.vertex_size + k * 4) -
                     ReadFloat(first_position(prev_frame, *old) + v * old->vertex_size + k * 4);
      const float most = 50.0f * static_cast<float>(prim.num_vertices);
      if (!(std::fabs(move[0]) <= most && std::fabs(move[1]) <= most))
        flat_jumps[index] = 1, partner[index] = nullptr;
    }
    static const bool cut_log = std::getenv("SKIES_INTERP_CUT_LOG") != nullptr;
    if (const auto stand = std::count(flat_jumps.begin(), flat_jumps.end(), u8{1}); cut_log && !has_text && stand != 0)
      Log("[cutlog] %llu flat: %d draws on the screen stand\n", static_cast<unsigned long long>(cur_frame.serial), static_cast<int>(stand));
  }
  static std::vector<u8> cur_released, prev_released;
  cur_released.assign(cur_frame.prims.size(), 0);
  prev_released.assign(prev_frame.prims.size(), 0);
  for (size_t index = 0; index < cur_frame.prims.size() && repair_on; ++index)
  {
    const Prim& prim = cur_frame.prims[index];
    const Prim* old = partner[index];
    if (!old || exact[index] || prim.pos_format != FORMAT_FLOAT || old->pos_format != FORMAT_FLOAT ||
        old->pos_count != prim.pos_count)
      continue;
    if (VertexJumps(first_position(cur_frame, prim), first_position(prev_frame, *old), prim.pos_count))
    {
      cur_released[index] = 1;
      prev_released[static_cast<size_t>(old - prev_frame.prims.data())] = 1;
      partner[index] = nullptr;
    }
  }
  // Draws still without a partner, paired again without the texture: a draw whose texture changed
  // between the frames (Fina's face changing expression, a flame's next picture) has a new key, and
  // drawn as it is while the rest of the model moved halfway, the model's edges showed around it
  // (issue #18). Per shape (vertex format, count and size), the closest pairs of draws left over in
  // the two frames are taken first, if their first vertices don't jump (VertexJumps), between
  // another texture or a released pair. Every candidate counts: an animated texture changes on all
  // its sprites at once (the pyramid has ~140 flame quads), where looking at the first 64 left half
  // of them unpaired, drawn a whole frame ahead.
  {
    static std::vector<u8> prev_taken;
    prev_taken.assign(prev_frame.prims.size(), 0);
    for (const Prim* p : partner)
    {
      if (p)
        prev_taken[static_cast<size_t>(p - prev_frame.prims.data())] = 1;
    }
    const auto shape = [](const Prim& prim) { return prim.key ^ (u64{prim.texture} << 20); };
    static std::vector<std::pair<u64, u32>> lone_prev, lone_cur;  // shape, index
    lone_prev.clear();
    lone_cur.clear();
    for (u32 j = 0; j < prev_frame.prims.size(); ++j)
    {
      const Prim& prim = prev_frame.prims[j];
      if (!prev_taken[j] && prim.pos_format == FORMAT_FLOAT && !prev_identity[j])
        lone_prev.emplace_back(shape(prim), j);
    }
    for (u32 i = 0; i < cur_frame.prims.size(); ++i)
    {
      const Prim& prim = cur_frame.prims[i];
      if (!partner[i] && prim.pos_format == FORMAT_FLOAT && !cur_identity[i] && !flat_jumps[i])
        lone_cur.emplace_back(shape(prim), i);
    }
    std::sort(lone_prev.begin(), lone_prev.end());
    std::sort(lone_cur.begin(), lone_cur.end());
    // A scene change leaves everything unpaired: a shape with more candidate pairs than this is left so
    constexpr size_t MAX_PAIRS = 1u << 16;
    struct Candidate
    {
      float distance;
      u32 cur, prev;
      bool operator<(const Candidate& o) const
      {
        return std::tie(distance, cur, prev) < std::tie(o.distance, o.cur, o.prev);
      }
    };
    static std::vector<Candidate> candidates;
    // Objects that draw at most a few draws of a key this frame (a particle: one task each)
    static std::unordered_map<u64, u32> per_object;
    per_object.clear();
    for (const Prim& prim : cur_frame.prims)
    {
      if (prim.task != 0)
        ++per_object[(u64{prim.task} << 32) ^ prim.key];
    }
    const auto small_object = [&](const Prim& prim) {
      const auto it = per_object.find((u64{prim.task} << 32) ^ prim.key);
      return it != per_object.end() && it->second <= 4;
    };
    u32 repaired = 0;
    size_t a = 0, b = 0;
    while (a < lone_cur.size() && b < lone_prev.size() && repair_on)
    {
      const u64 key = lone_cur[a].first;
      if (key != lone_prev[b].first)
      {
        if (key < lone_prev[b].first)
          ++a;
        else
          ++b;
        continue;
      }
      const size_t a_end = std::upper_bound(lone_cur.begin() + a, lone_cur.end(), std::make_pair(key, ~0u)) - lone_cur.begin();
      const size_t b_end = std::upper_bound(lone_prev.begin() + b, lone_prev.end(), std::make_pair(key, ~0u)) - lone_prev.begin();
      if ((a_end - a) * (b_end - b) <= MAX_PAIRS)
      {
        candidates.clear();
        for (size_t i = a; i < a_end; ++i)
        {
          const u32 ci = lone_cur[i].second;
          const Prim& prim = cur_frame.prims[ci];
          const u8* cur = first_position(cur_frame, prim);
          for (size_t j = b; j < b_end; ++j)
          {
            const u32 pj = lone_prev[j].second;
            const Prim& old = prev_frame.prims[pj];
            // Same texture: the alignment above left it unpaired on purpose (a particle that went,
            // another that came), unless both were a released pair's
            // (or the same small object's: the alignment's band can miss a particle that moved far in the draw
            // order; not an object drawing many of these, such as the map, whose pieces are told apart by
            // nothing but their place)
            if (old.texture == prim.texture && !(cur_released[ci] && prev_released[pj]) &&
                !(prim.task != 0 && prim.task == old.task && small_object(prim)))
              continue;
            if (apart(prim, old))
              continue;
            const u8* prev = first_position(prev_frame, old);
            if (VertexJumps(cur, prev, prim.pos_count) || DifferentWallPieces(cur_frame, prev_frame, prim, old, cur, prev))
              continue;
            // [Skies] Every vertex, when the shapes match: a flame is two crossed quads whose first vertices are 3
            // apart, so by the first vertex alone one flame's quads swapped (and collapsed, issue #18).
            float distance = 0.0f;
            const u32 nv = old.num_vertices == prim.num_vertices && old.vertex_size == prim.vertex_size &&
                                   old.pos_offset == prim.pos_offset
                               ? prim.num_vertices
                               : 1u;
            for (u32 v = 0; v < nv; ++v)
              for (u32 k = 0; k < prim.pos_count; ++k)
                distance += std::fabs(ReadFloat(cur + v * prim.vertex_size + k * 4) -
                                      ReadFloat(prev + v * old.vertex_size + k * 4));
            distance /= static_cast<float>(nv);
            candidates.push_back(Candidate{distance, ci, pj});
          }
        }
        std::sort(candidates.begin(), candidates.end());
        for (const Candidate& c : candidates)
        {
          if (partner[c.cur] || prev_taken[c.prev])
            continue;
          partner[c.cur] = &prev_frame.prims[c.prev];
          prev_taken[c.prev] = 1;
          ++repaired;
        }
      }
      a = a_end;
      b = b_end;
    }
    s_stat_repaired += repaired;
  }
  if (parts_on && fade_on)
    MatchBattleEntry(cur_frame, prev_frame, cur_lists, prev_lists, partner, exact);
  // [Skies] An object's draws left without a partner of the same shape (issue #24: the game clips pier pieces of the
  // map to another vertex count as the camera turns, so they have no counterpart) were drawn a frame ahead, and a
  // released one snapped its texture's whole group with it. When the object's paired draws moved as one rigid
  // body (the map, transformed into view space on the CPU, moves only with the camera), the leftovers move back
  // by that motion instead. SKIES_INTERP_RIGID=0 turns it off.
  static const bool rigid_moves = [] {
    const char* env = std::getenv("SKIES_INTERP_RIGID");
    return !env || env[0] != '0';
  }();
  std::vector<u8> moved_prim(cur_frame.prims.size(), 0);
  const auto layout_matches = [](const Prim& prim, const Prim& old) {
    return old.num_vertices == prim.num_vertices && old.vertex_size == prim.vertex_size &&
           old.pos_offset == prim.pos_offset && old.pos_format == prim.pos_format && old.pos_count == prim.pos_count;
  };
  // The rigid motion of an object's paired same-shape float draws (cached per object), false when they didn't move
  // as one body (a character, particles) or are too few
  static std::unordered_map<u32, std::pair<bool, BlendPlan::Moved>> fits;
  fits.clear();
  // Each frame's float draws of an object: (task, index) sorted, a task's run found by binary search (FrameLists)
  static const std::vector<std::pair<u32, u32>> no_tasks;
  const std::vector<std::pair<u32, u32>>& cur_tasks = rigid_moves ? cur_lists.tasks : no_tasks;
  const std::vector<std::pair<u32, u32>>& prev_tasks = rigid_moves ? prev_lists.tasks : no_tasks;
  struct Run
  {
    const std::pair<u32, u32>* first;
    const std::pair<u32, u32>* last;
    size_t size() const { return static_cast<size_t>(last - first); }
    const std::pair<u32, u32>* begin() const { return first; }
    const std::pair<u32, u32>* end() const { return last; }
  };
  const auto task_run = [](const std::vector<std::pair<u32, u32>>& list, u32 task) {
    const auto lo = std::lower_bound(list.begin(), list.end(), std::make_pair(task, 0u));
    const auto hi = std::lower_bound(lo, list.end(), std::make_pair(task + 1, 0u));
    return Run{list.data() + (lo - list.begin()), list.data() + (hi - list.begin())};
  };
  std::vector<std::array<float, 3>> pc, pp;
  std::vector<u8> keep;
  std::vector<float> residual, sorted;
  const auto fit_for = [&](u32 task, BlendPlan::Moved* out) {
    const auto found = fits.find(task);
    if (found != fits.end())
    {
      *out = found->second.second;
      return found->second.first;
    }
    pc.clear();
    pp.clear();
    size_t vertices = 0;
    const auto usable = [&](size_t index) {
      const Prim& prim = cur_frame.prims[index];
      return prim.task == task && partner[index] && prim.pos_format == FORMAT_FLOAT && prim.pos_count == 3 &&
             layout_matches(prim, *partner[index]);
    };
    const Run mine = task_run(cur_tasks, task);
    for (const auto& [unused, index] : mine)
      vertices += usable(index) ? cur_frame.prims[index].num_vertices : 0;
    // Every vertex, up to about 512 points (plenty for a rigid motion; the fit's cost goes with them)
    const size_t stride = std::max<size_t>(1, vertices / 512);
    size_t counter = 0;
    for (const auto& [unused, index] : mine)
    {
      if (!usable(index))
        continue;
      const Prim& prim = cur_frame.prims[index];
      const Prim& old = *partner[index];
      for (u32 v = 0; v < prim.num_vertices; ++v, ++counter)
      {
        if (counter % stride)
          continue;
        const u8* c = cur_frame.stream.data() + prim.data_offset + v * prim.vertex_size + prim.pos_offset;
        const u8* p = prev_frame.stream.data() + old.data_offset + v * old.vertex_size + old.pos_offset;
        pc.push_back({ReadFloat(c), ReadFloat(c + 4), ReadFloat(c + 8)});
        pp.push_back({ReadFloat(p), ReadFloat(p + 4), ReadFloat(p + 8)});
      }
    }
    BlendPlan::Moved fit{};
    float fit_median = 0.0f, fit_spread = 0.0f;
    bool good = pc.size() >= 24;
    if (good)
    {
      // Fit, drop the points left far off (pieces that moved on their own, a mispaired draw), fit again
      keep.assign(pc.size(), 1);
      good = FitRigid(pc, pp, keep, &fit);
      for (int round = 0; round < 3 && good; ++round)
      {
        residual.resize(pc.size());
        double spread = 0.0;
        for (size_t i = 0; i < pc.size(); ++i)
        {
          const std::array<float, 3> m = MoveBack(fit, pc[i].data());
          const float dx = m[0] - pp[i][0], dy = m[1] - pp[i][1], dz = m[2] - pp[i][2];
          residual[i] = std::sqrt(dx * dx + dy * dy + dz * dz);
          spread += std::sqrt(pc[i][0] * pc[i][0] + pc[i][1] * pc[i][1] + pc[i][2] * pc[i][2]);
        }
        spread /= static_cast<double>(pc.size());
        sorted = residual;
        std::nth_element(sorted.begin(), sorted.begin() + sorted.size() / 2, sorted.end());
        const float median = sorted[sorted.size() / 2];
        // Within 1% of the points' distance, or three times the typical miss
        const float limit = std::max(static_cast<float>(0.01 * spread), 3.0f * median);
        size_t kept = 0;
        for (size_t i = 0; i < pc.size(); ++i)
          kept += (keep[i] = residual[i] <= limit) ? 1 : 0;
        // A rigid body: most points (70%) follow it closely
        // A rigid body: after two refits without the far points, most points (70%) follow it closely
        good = kept * 10 >= pc.size() * 7 && (round < 2 ? FitRigid(pc, pp, keep, &fit) : median <= 0.005 * spread);
        fit.limit = limit;
        fit.rigid = median <= 0.0005f * static_cast<float>(spread);
        fit_median = median;
        fit_spread = static_cast<float>(spread);
      }
      // A map in a fast camera move: enough pieces paired with an alike one beside them pull the fit a little off. Drop
      // the worse half and fit again while that gets nearer; a rigid object ends up exact, a body with limbs doesn't
      BlendPlan::Moved closer = fit;
      for (int round = 0; round < 6 && good && !closer.rigid; ++round)
      {
        for (size_t i = 0; i < pc.size(); ++i)
          keep[i] = residual[i] <= fit_median;
        if (!FitRigid(pc, pp, keep, &closer))
          break;
        for (size_t i = 0; i < pc.size(); ++i)
        {
          const std::array<float, 3> m = MoveBack(closer, pc[i].data());
          const float dx = m[0] - pp[i][0], dy = m[1] - pp[i][1], dz = m[2] - pp[i][2];
          residual[i] = std::sqrt(dx * dx + dy * dy + dz * dz);
        }
        sorted = residual;
        std::nth_element(sorted.begin(), sorted.begin() + sorted.size() / 2, sorted.end());
        const float median = sorted[sorted.size() / 2];
        if (median > 0.7f * fit_median)
          break;
        fit_median = median;
        closer.rigid = median <= 0.0005f * fit_spread;
      }
      // (and only a little off: half of a few points, or of flat ones, can fit another motion exactly, a turn of 180
      // degrees, that throws the rest across the picture)
      bool near = good && closer.rigid;
      for (size_t i = 0; i < pc.size() && near; ++i)
      {
        const std::array<float, 3> a = MoveBack(fit, pc[i].data()), b = MoveBack(closer, pc[i].data());
        const float dx = a[0] - b[0], dy = a[1] - b[1], dz = a[2] - b[2];
        near = dx * dx + dy * dy + dz * dz <= fit.limit * fit.limit;
      }
      if (near)
        fit = closer;
    }
    fits.emplace(task, std::make_pair(good, fit));
    *out = fit;
    return good;
  };
  // [Skies] The camera's motion: the rigid motion of the largest object that moved as one body (the map, in view
  // space), which everything that sits still in the world shares (issue #24). Objects by their number of float
  // draws, most first; the camera is looked for once, when first needed (below).
  static std::vector<std::pair<u32, u32>> by_size;  // (count, task)
  by_size.clear();
  for (size_t a = 0; a < cur_tasks.size();)
  {
    size_t b = a;
    while (b < cur_tasks.size() && cur_tasks[b].first == cur_tasks[a].first)
      ++b;
    by_size.emplace_back(static_cast<u32>(b - a), cur_tasks[a].first);
    a = b;
  }
  std::sort(by_size.begin(), by_size.end(), std::greater<>());
  static const bool game_camera_on = [] {
    const char* env = std::getenv("SKIES_INTERP_GAME_CAMERA");
    return !env || env[0] != '0';
  }();
  int camera_state = -1;  // not looked for yet, 0 none, 1 found
  u32 camera_task = 0;
  BlendPlan::Moved camera;
  const auto camera_fit = [&](BlendPlan::Moved* out) {
    if (camera_state < 0)
    {
      camera_state = 0;
      // [Skies] The motion between the game's own two views where they are known: a fit can be a character's (the biggest
      // object while the deck is small in the picture), and there is none when too few of the map's pieces are found again
      // (a battle's camera turning 36 degrees in a picture)
      if (game_camera_on && cur_frame.view_known && prev_frame.view_known && cur_frame.camera_mode == prev_frame.camera_mode)
        camera_state = 1, camera = ViewMotion(cur_frame.view, prev_frame.view);
      for (size_t c = 0; c < by_size.size() && c < 3 && camera_state == 0; ++c)
        if (by_size[c].first >= 16 && fit_for(by_size[c].second, &camera))
          camera_state = 1, camera_task = by_size[c].second;
    }
    *out = camera;
    return camera_state == 1;
  };
  static const bool camera_pair_on = [] {
    const char* env = std::getenv("SKIES_INTERP_CAMERA_PAIR");
    return !env || env[0] != '0';
  }();
  // [Skies] An object's motion; for a body whose limbs move too much for one fit, the camera's, when that explains how most
  // of its paired draws moved in a fast camera move (a character while a battle's camera swings; not a gauge or a menu)
  static const bool limbs_on = [] {
    const char* env = std::getenv("SKIES_INTERP_LIMBS");
    return !env || env[0] != '0';
  }();
  static std::unordered_map<u32, std::pair<bool, float>> with_camera;  // whether, and the limit
  with_camera.clear();
  const auto motion_for = [&](u32 task, BlendPlan::Moved* out) {
    const auto turns = [](const BlendPlan::Moved& m, float cosine) { return 0.5f * (m.r[0] + m.r[4] + m.r[8] - 1.0f) <= cosine; };
    const bool own = fit_for(task, out);
    BlendPlan::Moved cam;
    // (0.9986: 3 degrees)
    if (!limbs_on || (own && out->rigid && !turns(*out, 0.9986f)) || !camera_fit(&cam) || !turns(cam, 0.9986f))
      return own;
    if (task == camera_task)
    {
      out->rigid = out->by_camera = own;
      return own;
    }
    const auto [it, first] = with_camera.try_emplace(task, false, 0.0f);
    if (first)
    {
      size_t with = 0, all = 0;
      double far = 0.0;
      static std::vector<float> misses;
      misses.clear();
      for (const auto& [unused, i] : task_run(cur_tasks, task))
      {
        const Prim& part = cur_frame.prims[i];
        if (!partner[i] || !layout_matches(part, *partner[i]) || part.pos_count != 3 || part.pos_format != FORMAT_FLOAT)
          continue;
        const u8* c = cur_frame.stream.data() + part.data_offset + part.pos_offset;
        const u8* q = prev_frame.stream.data() + partner[i]->data_offset + part.pos_offset;
        const float cv[3] = {ReadFloat(c), ReadFloat(c + 4), ReadFloat(c + 8)};
        const std::array<float, 3> m = MoveBack(cam, cv);
        float miss = 0.0f, move = 0.0f;
        far += std::sqrt(cv[0] * cv[0] + cv[1] * cv[1] + cv[2] * cv[2]);
        for (u32 k = 0; k < 3; ++k)
        {
          const float pv = ReadFloat(q + k * 4);
          miss += (m[k] - pv) * (m[k] - pv), move += (cv[k] - pv) * (cv[k] - pv);
        }
        ++all;
        if (miss < 0.0625f * move)  // within a quarter of the way
          ++with, misses.push_back(std::sqrt(miss));
      }
      it->second.first = all >= 8 && with * 2 > all;
      if (it->second.first)
      {
        // (the limit as fit_for's: within 1% of the distance, or three times the typical miss)
        std::nth_element(misses.begin(), misses.begin() + with / 2, misses.end());
        it->second.second = std::max(static_cast<float>(0.01 * far / all), 3.0f * misses[with / 2]);
      }
    }
    if (!it->second.first)
      return own;
    if (!own)
      *out = cam, out->limit = it->second.second;
    out->rigid = out->by_camera = true;
    return true;
  };
  const auto move_with_object = [&](size_t index) {
    if (flat_jumps[index])
      return false;
    const Prim& prim = cur_frame.prims[index];
    if (!rigid_moves || prim.task == 0 || prim.pos_format != FORMAT_FLOAT || prim.pos_count != 3)
      return false;
    BlendPlan::Moved fit;
    if (!motion_for(prim.task, &fit))
      return false;
    fit.index = static_cast<u32>(index);
    plan->moved.push_back(fit);
    moved_prim[index] = 1;
    return true;
  };
  // [Skies] Alike pieces of one object told apart only by their place (Maramba's reef rocks, issue #24: camera-facing
  // quads in view space): in a fast camera move (into first person) each piece moved further than the gap to its
  // neighbour, so pairing by place took a neighbour's old place. Then either the object's motion didn't fit and its
  // jumps snapped every rock a frame ahead, or it fitted on most pieces and the rest swept across the picture. Each
  // object of 4 to 256 float draws is paired again by its own motion, or when that doesn't fit by the camera's (the
  // largest object that moved as one body: the map; things that sit still in the world move with it): a piece takes
  // the previous piece that motion brings it onto, clearly nearer than any other. When most pieces (70%) find one,
  // none claimed twice, those become the partners and the rest follow the object's motion (pieces coming into the
  // picture); a piece with no clear match keeps a partner that motion agrees with. Objects paired by number are left
  // as they are. SKIES_INTERP_CAMERA_PAIR=0 turns it off (to compare).
  if (rigid_moves && camera_pair_on && !cur_tasks.empty())
  {
    const auto centroid = [](const Frame& frame, const Prim& prim) {
      std::array<float, 3> m = {0.0f, 0.0f, 0.0f};
      for (u32 v = 0; v < prim.num_vertices; ++v)
      {
        const u8* d = frame.stream.data() + prim.data_offset + v * prim.vertex_size + prim.pos_offset;
        for (int k = 0; k < 3; ++k)
          m[k] += ReadFloat(d + k * 4);
      }
      for (int k = 0; k < 3; ++k)
        m[k] /= static_cast<float>(prim.num_vertices);
      return m;
    };
    static std::vector<std::array<float, 3>> prev_centre;
    static std::vector<u32> chosen;
    for (const auto& [count, task] : by_size)
    {
      if (count < 4 || count > 256)
        continue;
      const Run mine = task_run(cur_tasks, task);
      const Run theirs = task_run(prev_tasks, task);
      if (theirs.size() < 4)
        continue;
      // An object paired by number (the same draws as before, none jumping) is right as it is
      if (cur_identity[mine.first[0].second] || by_parts(task))
        continue;
      BlendPlan::Moved own;
      const bool own_good = fit_for(task, &own);
      BlendPlan::Moved cam;
      if (!own_good && (!camera_fit(&cam) || task == camera_task))
        continue;
      const BlendPlan::Moved& motion = own_good ? own : cam;
      prev_centre.clear();
      for (const auto& [unused, j] : theirs)
        prev_centre.push_back(centroid(prev_frame, prev_frame.prims[j]));
      chosen.assign(mine.size(), ~0u);
      size_t matched = 0, considered = 0;
      for (size_t i = 0; i < mine.size(); ++i)
      {
        const Prim& prim = cur_frame.prims[mine.first[i].second];
        if (prim.pos_format != FORMAT_FLOAT || prim.pos_count != 3)
          continue;
        ++considered;
        const std::array<float, 3> c = centroid(cur_frame, prim);
        const std::array<float, 3> back = MoveBack(motion, c.data());
        // (squared misses in the loop, the two nearest' roots after: the same values, as the root keeps order; a tie
        // can name another best_j, but then best equals second and no piece is chosen. Every finite square's root is
        // under the 1e30 the roots started from.)
        constexpr float none = std::numeric_limits<float>::infinity();
        float best2 = none, second2 = none;
        u32 best_j = ~0u;
        for (size_t j = 0; j < theirs.size(); ++j)
        {
          const Prim& old = prev_frame.prims[theirs.first[j].second];
          if (old.key != prim.key || !layout_matches(prim, old))
            continue;
          const float dx = back[0] - prev_centre[j][0], dy = back[1] - prev_centre[j][1], dz = back[2] - prev_centre[j][2];
          const float miss2 = dx * dx + dy * dy + dz * dz;
          if (miss2 < best2)
            second2 = best2, best2 = miss2, best_j = static_cast<u32>(j);
          else if (miss2 < second2)
            second2 = miss2;
        }
        const float best = best2 == none ? 1e30f : std::sqrt(best2);
        const float second = second2 == none ? 1e30f : std::sqrt(second2);
        const float length = std::sqrt(c[0] * c[0] + c[1] * c[1] + c[2] * c[2]);
        const float near = std::max(3.0f * motion.limit, 0.01f * length);
        if (best_j != ~0u && best <= near && 4.0f * best < second)
        {
          chosen[i] = best_j, ++matched;
          continue;
        }
        // No clear match: a partner that motion agrees with stays (alike pieces in one place)
        const Prim* had = partner[mine.first[i].second];
        if (had && had->task == task && had->key == prim.key && layout_matches(prim, *had))
        {
          const size_t j = static_cast<size_t>(had - prev_frame.prims.data());
          for (size_t k = 0; k < theirs.size(); ++k)
            if (theirs.first[k].second == j)
            {
              const float dx = back[0] - prev_centre[k][0], dy = back[1] - prev_centre[k][1],
                          dz = back[2] - prev_centre[k][2];
              if (std::sqrt(dx * dx + dy * dy + dz * dz) <= near)
                chosen[i] = static_cast<u32>(k), ++matched;
              break;
            }
        }
      }
      // Most pieces that can have a partner (70% of the fewer of the two frames': pieces come into the picture, Maramba's
      // second rock object going from 4 to 6) follow the motion, none claimed twice
      if (considered < 4 || matched * 10 < std::min(considered, theirs.size()) * 7)
        continue;
      static std::vector<u32> claimed;
      claimed = chosen;
      std::sort(claimed.begin(), claimed.end());
      const auto valid_end = std::lower_bound(claimed.begin(), claimed.end(), ~0u);
      if (std::adjacent_find(claimed.begin(), valid_end) != valid_end)
        continue;
      bool changed = false;
      for (size_t i = 0; i < mine.size(); ++i)
      {
        const u32 index = mine.first[i].second;
        const Prim& prim = cur_frame.prims[index];
        if (prim.pos_format != FORMAT_FLOAT || prim.pos_count != 3)
          continue;
        const Prim* now = chosen[i] != ~0u ? &prev_frame.prims[theirs.first[chosen[i]].second] : nullptr;
        if (now != partner[index])
          ++s_stat_camera_paired, changed = true;
        partner[index] = now;
      }
      if (changed)
        fits.erase(task);  // refitted from the new pairs
    }
  }
  // [Skies] A trail's newest copy (Irnagun's fans of blades, weapon swings): the game makes a task per picture that draws
  // the moving model once more, stays where it is made and fades. The new one has no picture before, so it stood at its
  // place for the whole in-between, a step ahead of the model it follows, 30 times a second. It comes out of the copy
  // made before it, the nearest one (within the model's own size), which has the same draws in the same order one step
  // behind: it takes that one's partners. A fast model's copies stand further apart (a falling star's), nearer to another
  // one's. They stand still, a step apart: the one made before is halfway to the one before that. SKIES_INTERP_COPIES=0 turns it off.
  static const bool copies_on = [] {
    const char* env = std::getenv("SKIES_INTERP_COPIES");
    return !env || env[0] != '0';
  }();
  static std::vector<u8> new_copy;  // by cur_frame.prims index
  new_copy.assign(cur_frame.prims.size(), 0);
  // An object that starts or ends a fade: the game draws each of the model's nodes twice for it (its back faces, then its
  // front ones), and once at full strength. A model of one node (a falling star): both halves are the same strips, at the
  // same places. (One of several nodes doesn't fit: pair_fade above has the fighters.)
  // Not so when twice the draws are two alike pieces: the other leaf of Maramba's gate, or a second rock, that comes into
  // the picture. It took the first one's partners, seemed to turn round or to jump, and held or snapped both: sky beside
  // the gate, a rock a step ahead (issue #24). SKIES_INTERP_HALVES=0: the places aren't looked at (to compare).
  static const bool halves_on = [] {
    const char* env = std::getenv("SKIES_INTERP_HALVES");
    return !env || env[0] != '0';
  }();
  const auto same_halves = [&](const Frame& frame, const Run& twice) {
    const size_t half = twice.size() / 2;
    for (size_t i = 0; i < half; ++i)
    {
      const Prim &a = frame.prims[twice.first[i].second], &b = frame.prims[twice.first[half + i].second];
      if (!layout_matches(a, b) || a.pos_format != FORMAT_FLOAT ||
          std::memcmp(frame.stream.data() + a.data_offset + a.pos_offset, frame.stream.data() + b.data_offset + b.pos_offset, a.pos_count * 4u) != 0)
        return false;
    }
    return true;
  };
  if (copies_on)
  {
    for (size_t at = 0; at < cur_tasks.size();)
    {
      const u32 task = cur_tasks[at].first;
      const Run run = task_run(cur_tasks, task), old = task_run(prev_tasks, task);
      at += run.size();
      const size_t n = run.size(), m = old.size();
      if (m == 0 || (n != 2 * m && m != 2 * n) ||
          cur_frame.prims[run.first->second].func != prev_frame.prims[old.first->second].func ||
          std::all_of(run.begin(), run.end(), [&](const auto& draw) { return partner[draw.second]; }) ||
          (halves_on && !(n > m ? same_halves(cur_frame, run) : same_halves(prev_frame, old))))
        continue;
      bool fits_all = true;
      for (size_t i = 0; i < std::max(n, m) && fits_all; ++i)
        fits_all = layout_matches(cur_frame.prims[run.first[i % n].second], prev_frame.prims[old.first[i % m].second]);
      if (!fits_all)
        continue;
      for (size_t i = 0; i < n; ++i)
        partner[run.first[i].second] = &prev_frame.prims[old.first[i % m].second];
    }
  }
  if (copies_on && rigid_moves)
  {
    struct Copy
    {
      Run run;
      std::array<float, 3> at;  // its mean vertex
      float size2;              // the vertices' mean squared distance from it
      bool fresh;               // no picture before
    };
    // Fills in `at` and `size2` from the vertices of the copy's draws; false when some can't be read
    const auto place = [&](Copy& copy) {
      float n = 0.0f, sum2 = 0.0f;
      for (const auto& [unused, index] : copy.run)
      {
        const Prim& prim = cur_frame.prims[index];
        if (prim.pos_count != 3 || prim.pos_format != FORMAT_FLOAT ||
            !(copy.fresh ? !partner[index] : partner[index] && layout_matches(prim, *partner[index])))
          return false;
        const u8* data = cur_frame.stream.data() + prim.data_offset + prim.pos_offset;
        for (u32 v = 0; v < prim.num_vertices; ++v, data += prim.vertex_size)
        {
          const float x[3] = {ReadFloat(data), ReadFloat(data + 4), ReadFloat(data + 8)};
          if (x[0] == 0.0f && x[1] == 0.0f && x[2] == 0.0f)  // (strips the game left out: all zero)
            continue;
          for (u32 k = 0; k < 3; ++k)
            copy.at[k] += x[k], sum2 += x[k] * x[k];
          n += 1.0f;
        }
      }
      if (n == 0.0f)
        return false;
      copy.size2 = sum2 / n;
      for (u32 k = 0; k < 3; ++k)
        copy.at[k] /= n, copy.size2 -= copy.at[k] * copy.at[k];
      return true;
    };
    const auto distance2 = [](const std::array<float, 3>& a, const std::array<float, 3>& b) {
      float d2 = 0.0f;
      for (u32 k = 0; k < 3; ++k)
        d2 += (a[k] - b[k]) * (a[k] - b[k]);
      return d2;
    };
    static std::vector<Copy> copies;
    copies.clear();
    bool any = false;
    const u32 copy_func = Tasks().trail_copy;
    for (size_t at = 0; at < cur_tasks.size();)
    {
      const u32 task = cur_tasks[at].first;
      const Run run = task_run(cur_tasks, task);
      at += run.size();
      if (cur_frame.prims[run.first->second].func != copy_func)
        continue;
      Copy copy{run, {0.0f, 0.0f, 0.0f}, 0.0f, task_run(prev_tasks, task).size() == 0};
      if (!place(copy))
        continue;
      copies.push_back(copy);
      any = any || copy.fresh;
    }
    for (size_t c = 0; c < copies.size() && any; ++c)
    {
      const Copy& fresh = copies[c];
      if (!fresh.fresh)
        continue;
      const Copy* before = nullptr;
      float best = fresh.size2;
      // (a task's draws are in the order they are in the frame: the model's own, for both)
      const auto alike = [&](const Copy& other) {
        if (other.fresh || other.run.size() != fresh.run.size())
          return false;
        for (size_t i = 0; i < fresh.run.size(); ++i)
        {
          const Prim& a = cur_frame.prims[fresh.run.first[i].second];
          const Prim& b = cur_frame.prims[other.run.first[i].second];
          if (a.key != b.key || !layout_matches(a, b))
            return false;
        }
        return true;
      };
      for (const Copy& other : copies)
        if (const float d2 = distance2(other.at, fresh.at); d2 <= best && alike(other))
          best = d2, before = &other;
      if (!before)
      {
        for (const Copy& last : copies)
        {
          if (!alike(last))
            continue;
          std::array<float, 3> second;
          for (u32 k = 0; k < 3; ++k)
            second[k] = 2.0f * last.at[k] - fresh.at[k];
          for (const Copy& other : copies)
            if (const float d2 = distance2(other.at, second); d2 <= best && &other != &last && alike(other))
              best = d2, before = &last;
        }
      }
      if (!before)
        continue;
      for (size_t i = 0; i < fresh.run.size(); ++i)
      {
        const u32 index = fresh.run.first[i].second;
        partner[index] = partner[before->run.first[i].second];
        new_copy[index] = 1;
      }
      s_stat_copies += fresh.run.size();
    }
  }
  size_t standing_letters = 0;
  // (the camera swings around the ship: flat signs that jump stand, see flat_jumps)
  const bool swings = cur_frame.view_known && prev_frame.view_known && cur_frame.camera_mode == prev_frame.camera_mode &&
                      SwingsAround(cur_frame, prev_frame) && std::memcmp(cur_frame.view, prev_frame.view, sizeof(cur_frame.view)) != 0;
  static std::vector<u8> slides;  // by cur_frame.prims index
  slides.assign(cur_frame.prims.size(), 0);
  bool slid = !swings && FindSlides(cur_frame, prev_frame, cur_tasks, prev_tasks, &partner, &exact, &slides);
  slid = (!swings && FindResults(cur_frame, prev_frame, &partner, &exact, &slides)) || slid;
  if (slid)
  {
    std::erase_if(plan->moved, [&](const BlendPlan::Moved& moved) { return slides[moved.index] != 0; });
    for (size_t index = 0; index < cur_frame.prims.size(); ++index)
      if (slides[index])
        moved_prim[index] = 0;
  }
  if (has_text)
  {
    PairText(cur_frame, prev_frame, swings, slides, &partner, &exact);
    size_t old_letters = 0;  // the previous frame's that found no partner: only so many can have been replaced
    for (const Prim& prim : prev_frame.prims)
      old_letters += prim.letter != 0 ? 1 : 0;
    for (size_t index = 0; index < cur_frame.prims.size(); ++index)
    {
      if (cur_frame.prims[index].letter == 0)
        continue;
      if (!partner[index])
        ++standing_letters;
      else if (old_letters != 0)
        --old_letters;
    }
    standing_letters = std::min(standing_letters, old_letters);
  }
  for (size_t index = 0; index < cur_frame.prims.size(); ++index)
    if (!partner[index] || !layout_matches(cur_frame.prims[index], *partner[index]))
      move_with_object(index);
  if (NewcomersMode() != 0 && rigid_moves)
    MoveNewcomers(cur_frame, prev_frame, partner, &moved_prim, plan);
  // A released draw left without a partner jumped: its texture's group snaps, as when it was paired
  for (size_t index = 0; index < cur_frame.prims.size(); ++index)
  {
    if (cur_released[index] && !partner[index] && !moved_prim[index])
    {
      plan->jumping_textures.push_back(cur_frame.prims[index].texture);
      plan->triggers.push_back(MakeTrigger(cur_frame, cur_frame.prims[index]));
    }
  }
  // Which paired draws jump (VertexJumps; with the two added, a full-screen quad Skies moves from
  // z = 100 to 0.001 after a menu passed covered the scene halfway). When one draw jumps, every draw
  // with the same texture snaps rather than smears: deciding per draw tore objects made of many
  // draws apart (the battle-entry shatter's card of strips). Collapses, which depends on t, is ApplyPlan's.
  // [Skies] The last object asked about below: whether it has 32 draws or more and a fit (the same answers for each of
  // its draws; fit_for keeps its fits, and nothing in this pass drops one)
  u32 repair_task = 0;
  bool repair_good = false;
  BlendPlan::Moved repair_fit;
  const auto repair_object = [&](u32 task) {
    if (task != repair_task)
    {
      repair_task = task;
      repair_good = task_run(cur_tasks, task).size() >= 32 && motion_for(task, &repair_fit);
    }
    return repair_good;
  };
  const auto same_layout = [](const Prim& prim, const Prim& old) {
    return old.num_vertices == prim.num_vertices && old.vertex_size == prim.vertex_size &&
           old.pos_offset == prim.pos_offset && old.pos_format == prim.pos_format &&
           old.pos_count == prim.pos_count;
  };
  // [Skies] A draw of a rigidly moving object that doesn't follow its motion was paired with another piece (the map's
  // alike pier planks, issue #24): the previous frame's piece of that object that the motion takes it to is its
  // partner. None: a piece that just came into the picture, paired with an alike one, moves with the object when that
  // partner is another piece's by the motion, or when the partner is further off than the piece's size while the object
  // moves (moving_past). Otherwise it is a part that moves on its own, and the pairing stands. A draw whose blend would
  // shrink (Collapses) moves with such an object too: it held its texture's whole group, Tenkou Island's railings and
  // roofs torn from the floor on the way into first person. Only for truly rigid objects: a character's limbs move on
  // their own, and one turning round in a frame would be squashed by its own motion as by the blend.
  // SKIES_INTERP_NEW_PIECES=0 turns the moving with the object off.
  static const bool new_pieces_on = [] {
    const char* env = std::getenv("SKIES_INTERP_NEW_PIECES");
    return !env || env[0] != '0';
  }();
  // [Skies] A part that moves on its own on an object that moves too (the arm of De Loco's ship, issue #60) looks like new
  // pieces: it doesn't follow the object, and its old place is another piece's by the motion or far off. Where the game
  // says which model a draw is of (NoteShape), the same strip of the same model isn't new, and its pair stands. Only for a
  // model that the object drew once in both pictures, with as many strips: alike pieces that share one model (a new plank
  // paired with another plank) go by the rules here. SKIES_INTERP_SAME_PIECE=0 turns it off.
  static const bool same_piece_on = [] {
    const char* env = std::getenv("SKIES_INTERP_SAME_PIECE");
    return !env || env[0] != '0';
  }();
  const auto same_piece = [&](const Prim& prim, const Prim& old) {
    if (!same_piece_on || prim.shape == 0 || old.shape == 0 || prim.task != old.task || prim.func != old.func ||
        prim.shape_strip != old.shape_strip)
      return false;
    const Frame::Shape& now = cur_frame.shapes[prim.shape - 1];
    const Frame::Shape& before = prev_frame.shapes[old.shape - 1];
    return now.corners == before.corners && now.strips == before.strips && !now.repeated && !before.repeated;
  };
  static std::vector<const Prim*> better;  // by cur_frame.prims index
  static std::vector<u8> strays;  // by cur_frame.prims index: doesn't follow its object's motion and no better partner
  static std::vector<u8> followed;  // by prev_frame.prims index: the partner of a piece that follows its object's motion
  better.assign(cur_frame.prims.size(), nullptr);
  strays.assign(cur_frame.prims.size(), 0);
  followed.assign(prev_frame.prims.size(), 0);
  for (size_t index = 0; index < cur_frame.prims.size() && rigid_moves; ++index)
  {
    const Prim& prim = cur_frame.prims[index];
    // (only an object of many draws: alike pieces told apart by nothing but their place; a fit costs)
    if (!partner[index] || prim.task == 0 || prim.pos_format != FORMAT_FLOAT || prim.pos_count != 3 ||
        !same_layout(prim, *partner[index]) || !repair_object(prim.task))
      continue;
    if (exact[index])
    {
      followed[static_cast<size_t>(partner[index] - prev_frame.prims.data())] = 1;
      continue;
    }
    const BlendPlan::Moved& fit = repair_fit;
    const auto miss = [&](const Prim& candidate) {
      float sum = 0.0f;
      for (u32 v = 0; v < prim.num_vertices; ++v)
      {
        const u8* c = cur_frame.stream.data() + prim.data_offset + v * prim.vertex_size + prim.pos_offset;
        const u8* p = prev_frame.stream.data() + candidate.data_offset + v * candidate.vertex_size + candidate.pos_offset;
        const float cv[3] = {ReadFloat(c), ReadFloat(c + 4), ReadFloat(c + 8)};
        const std::array<float, 3> m = MoveBack(fit, cv);
        const float dx = m[0] - ReadFloat(p), dy = m[1] - ReadFloat(p + 4), dz = m[2] - ReadFloat(p + 8);
        sum += std::sqrt(dx * dx + dy * dy + dz * dz);
      }
      return sum;
    };
    const float allowed = fit.limit * static_cast<float>(prim.num_vertices);
    if (miss(*partner[index]) > allowed)
    {
      float best = allowed;
      for (const auto& [unused, j] : task_run(prev_tasks, prim.task))
      {
        const Prim& candidate = prev_frame.prims[j];
        if (candidate.key != prim.key || !same_layout(prim, candidate))
          continue;
        const float m = miss(candidate);
        if (m <= best)
          best = m, better[index] = &candidate;
      }
      // (Nor does such a part take another piece's place: a plate on the arm is 1.5 thick, the arm moved about that much in a
      // picture, and the object's motion brought its dark back onto where its light front had been.)
      if (better[index] && same_piece(prim, *partner[index]))
        better[index] = nullptr, ++s_stat_own_place;
      s_stat_rigid_repaired += better[index] ? 1 : 0;
      if (!better[index])
      {
        strays[index] = 1;
        continue;
      }
    }
    const Prim* follows = better[index] ? better[index] : partner[index];
    followed[static_cast<size_t>(follows - prev_frame.prims.data())] = 1;
  }
  const auto rigid_object = [&] {  // (repair_fit's; 20 degrees: the motion's own blend would shrink too)
    return repair_fit.rigid &&
           (repair_fit.by_camera || 0.5f * (repair_fit.r[0] + repair_fit.r[4] + repair_fit.r[8] - 1.0f) >= 0.94f);
  };
  const auto moving_past = [&](const Prim& prim, const Prim& old) {
    float c[3] = {}, p[3] = {};
    const u8* cur = cur_frame.stream.data() + prim.data_offset + prim.pos_offset;
    const u8* prev = prev_frame.stream.data() + old.data_offset + old.pos_offset;
    const float n = static_cast<float>(prim.num_vertices);
    for (u32 v = 0; v < prim.num_vertices; ++v)
      for (u32 k = 0; k < 3; ++k)
        c[k] += ReadFloat(cur + v * prim.vertex_size + k * 4) / n, p[k] += ReadFloat(prev + v * old.vertex_size + k * 4) / n;
    float size2 = 0.0f;
    for (u32 v = 0; v < prim.num_vertices; ++v)
      for (u32 k = 0; k < 3; ++k)
      {
        const float d = ReadFloat(cur + v * prim.vertex_size + k * 4) - c[k];
        size2 += d * d / n;
      }
    const std::array<float, 3> back = MoveBack(repair_fit, c);
    float miss2 = 0.0f, shift2 = 0.0f;
    for (u32 k = 0; k < 3; ++k)
      miss2 += (back[k] - p[k]) * (back[k] - p[k]), shift2 += (back[k] - c[k]) * (back[k] - c[k]);
    return miss2 > size2 && 4.0f * shift2 > size2;
  };
  for (size_t index = 0; index < cur_frame.prims.size(); ++index)
  {
    if (!partner[index])
      continue;
    const Prim& prim = cur_frame.prims[index];
    if (!same_layout(prim, *partner[index]))
      continue;
    // (A character coming into the picture in a fast swing of a battle's camera, 34 degrees: strips of its arms and legs,
    // in the picture before still left out by the game, were paired with others, seemed to turn round, and took all with
    // their texture along: arms and legs beside the body. A stray that would collapse follows the body too.)
    const bool may_be_new = new_pieces_on && rigid_moves && prim.task != 0 && prim.pos_format == FORMAT_FLOAT &&
                            prim.pos_count == 3 && repair_object(prim.task) && (rigid_object() || strays[index]);
    bool is_new = may_be_new && strays[index] && rigid_object() &&
                  (followed[static_cast<size_t>(partner[index] - prev_frame.prims.data())] || moving_past(prim, *partner[index]));
    if (is_new && same_piece(prim, *partner[index]))
      is_new = false, ++s_stat_same_piece;
    if (may_be_new &&
        (is_new ||
         Collapses(cur_frame.stream.data() + prim.data_offset,
                   prev_frame.stream.data() + (better[index] ? better[index] : partner[index])->data_offset, prim, 0.5f)) &&
        move_with_object(index))
    {
      ++s_stat_new_pieces;
      continue;
    }
    const Prim& old = better[index] ? *better[index] : *partner[index];
    bool jump = false;
    // (a letter: PairText has decided, for its whole line; a sliding window: FindSlides)
    const bool whole = prim.letter != 0 || slides[index];
    if (prim.pos_format == FORMAT_FLOAT && !whole)
    {
      for (u32 v = 0; v < prim.num_vertices && !jump; ++v)
      {
        const u32 at = v * prim.vertex_size + prim.pos_offset;
        jump = VertexJumps(cur_frame.stream.data() + prim.data_offset + at,
                           prev_frame.stream.data() + old.data_offset + at, prim.pos_count);
      }
      // [Skies] A jump its object's motion explains (or the camera's, for an object that didn't fit) isn't one: a fast
      // camera move (into first person, issue #24) moves view-space draws far in a frame, and moving them with the
      // fitted motion instead of their own partner put them a little off (outlines, rocks that shift)
      if (jump && camera_pair_on && rigid_moves && prim.task != 0 && prim.pos_count == 3)
      {
        BlendPlan::Moved motion;
        const bool own = fit_for(prim.task, &motion);
        if (own || (camera_fit(&motion) && prim.task != camera_task))
        {
          float miss = 0.0f, size = 0.0f;
          for (u32 v = 0; v < prim.num_vertices; ++v)
          {
            const u8* c = cur_frame.stream.data() + prim.data_offset + v * prim.vertex_size + prim.pos_offset;
            const u8* p = prev_frame.stream.data() + old.data_offset + v * old.vertex_size + old.pos_offset;
            const float cv[3] = {ReadFloat(c), ReadFloat(c + 4), ReadFloat(c + 8)};
            const std::array<float, 3> m = MoveBack(motion, cv);
            const float dx = m[0] - ReadFloat(p), dy = m[1] - ReadFloat(p + 4), dz = m[2] - ReadFloat(p + 8);
            miss = std::max(miss, std::sqrt(dx * dx + dy * dy + dz * dz));
            size = std::max(size, std::sqrt(cv[0] * cv[0] + cv[1] * cv[1] + cv[2] * cv[2]));
          }
          if (miss <= std::max(3.0f * motion.limit, 0.01f * size))
            jump = false, ++s_stat_jumps_explained;
        }
      }
      if (jump && !move_with_object(index))
      {
        plan->jumping_textures.push_back(prim.texture);
        plan->triggers.push_back(MakeTrigger(cur_frame, prim));
      }
    }
    // [Skies] A draw whose positions didn't change can't collapse (Collapses: the blend of equal values is the value)
    bool check_collapse = prim.pos_format == FORMAT_FLOAT && !jump && !whole;
    if (check_collapse)
    {
      bool unmoved = true;
      for (u32 v = 0; v < prim.num_vertices && unmoved; ++v)
      {
        const u32 at = v * prim.vertex_size + prim.pos_offset;
        unmoved = SameBytes(cur_frame.stream.data() + prim.data_offset + at, prev_frame.stream.data() + old.data_offset + at,
                            prim.pos_count * 4u);
      }
      check_collapse = !unmoved;
    }
    plan->prims.push_back(BlendPlan::PrimPair{static_cast<u32>(index), &old, jump, check_collapse, whole});
    s_stat_prims_changed += std::memcmp(cur_frame.stream.data() + prim.data_offset,
                                        prev_frame.stream.data() + old.data_offset,
                                        static_cast<size_t>(prim.num_vertices) * prim.vertex_size) != 0 ? 1 : 0;
  }
  std::sort(plan->jumping_textures.begin(), plan->jumping_textures.end());
  plan->jumping_textures.erase(std::unique(plan->jumping_textures.begin(), plan->jumping_textures.end()),
                               plan->jumping_textures.end());
  // [Skies] Colour and light loads (ambient, material, lights) go with the draw after them: each is paired with the load
  // of the same register before that draw's partner. Aligned by kind and order like matrices, a frame with one draw more
  // shifted them all (the Red Alarm room's pulsing ambient blended from another draw's: paler walls).
  {
    const std::vector<std::pair<u64, u32>>& prev_colour = prev_lists.colours;  // (FrameLists: made once a frame)
    for (const Load& l : cur_frame.loads)
    {
      if (l.prim == ~0u || !IsColourLoad(l.address, l.count) || !partner[l.prim])
        continue;
      const u32 j = static_cast<u32>(partner[l.prim] - prev_frame.prims.data());
      const u64 want = (u64{j} << 32) | (u64{l.address} << 8) | l.count;
      const auto it = std::lower_bound(prev_colour.begin(), prev_colour.end(), std::make_pair(want, 0u));
      // the last such load before the partner (the one in effect), as the current load is the last before its draw
      auto last = prev_colour.end();
      for (auto k = it; k != prev_colour.end() && k->first == want; ++k)
        last = k;
      if (last != prev_colour.end())
      {
        // [Skies] A colour load (ambient, material) the same in both frames blends to itself: not in the plan (with
        // COLOURS 31, ~2700 colour and light loads a frame). Light loads stay: their vectors are carried (BlendLightVectors).
        const Load& match = prev_frame.loads[last->second];
        if ((l.address < XFMEM_LIGHTS || l.address >= XFMEM_LIGHTS_END) && l.address + l.count <= XFMEM_SETPROJECTION &&
            std::memcmp(cur_frame.stream.data() + l.data_offset, prev_frame.stream.data() + match.data_offset, l.count * 4u) == 0)
          continue;
        plan->loads.emplace_back(&l, &match);
        // The light is in view space, as are the normals of the object it lights (the draw after it), which aren't
        // blended: the previous light goes into the current view by that object's rigid motion (the map's is the
        // camera's; a ship moving against the world has its own), or the camera's when the object isn't rigid
        BlendPlan::Moved motion;
        if (l.address >= XFMEM_LIGHTS && l.address < XFMEM_LIGHTS_END &&
            ((cur_frame.prims[l.prim].task != 0 && fit_for(cur_frame.prims[l.prim].task, &motion)) ||
             camera_fit(&motion)))
        {
          motion.index = static_cast<u32>(plan->loads.size() - 1);
          plan->light_moves.push_back(motion);
        }
      }
    }
  }
  if (StrictTest())
  {
    plan->new_loads.clear();
    plan->new_prims.clear();
    for (u32 i = 0; i < cur_frame.loads.size(); ++i)
      if (!load_had_partner[i])
        plan->new_loads.push_back(i);
    for (u32 i = 0; i < cur_frame.prims.size(); ++i)
      if ((!partner[i] || new_copy[i]) && !moved_prim[i] && !ShowsOwnCopy(cur_frame, i))
        plan->new_prims.push_back(i);
  }
  // [Skies] A camera cut: the fitted camera turned more than 18 degrees in one frame right after a frame pair in which
  // it was found and hardly moved (2 degrees), and its object's draws moved by a good part of their distance. Blended, the in-between was a view from halfway between two shots that doesn't
  // exist (the JP world-map battle start, 72-80 degree cuts; the first battle's 75 degree cut at 9603); its
  // draws snapped instead, the deck tore. No in-between: a real picture shows. A whirl that started (a swoop of 35 then
  // 68 degrees a frame) loses its first in-between and blends after; the fastest moves from rest otherwise turn less
  // (into first person 1.5 degrees, then up to 8.5). SKIES_INTERP_CUT_ANGLE=<degrees> (0: off).
  {
    static const float cut_cos = [] {
      const char* env = std::getenv("SKIES_INTERP_CUT_ANGLE");
      const float degrees = env ? static_cast<float>(std::atof(env)) : 18.0f;
      return degrees > 0.0f ? std::cos(degrees * 0.017453293f) : -2.0f;
    }();
    static const float rest_cos = std::cos(2.0f * 0.017453293f);
    // [Skies] Or it hardly turned but went somewhere else: a close-up of the Empress to the whole throne room, 14.7 and
    // 5.7 degrees, the draws moved by 60 and 56% of their distance. From rest too (under 5% the pair before), so a fast
    // ride keeps its in-betweens. SKIES_INTERP_CUT_MOVE=<percent> (30; 0: off).
    static const double cut_move = [] {
      const char* env = std::getenv("SKIES_INTERP_CUT_MOVE");
      const double percent = env ? std::atof(env) : 30.0;
      return percent > 0.0 ? percent * 0.01 : 1e30;
    }();
    static u64 s_last_serial = 0;   // the last pair's current frame, and whether its camera was at rest (or not found)
    static bool s_last_rest = false;
    static double s_last_part = 0.0;
    BlendPlan::Moved c;
    const bool have = rigid_moves && camera_fit(&c);
    const float cos_angle = have ? 0.5f * (c.r[0] + c.r[4] + c.r[8] - 1.0f) : 1.0f;
    const bool rest_before = prev_frame.serial != 0 && prev_frame.serial == s_last_serial && s_last_rest;
    // How far the picture really moved: the camera object's paired draws (their first vertices; about 256 of them), as a
    // part of their distance from the camera (cuts and whirls 25-109%; the JP deck standing still while its fit read 27
    // degrees: 5%)
    double part = 0.0;
    if (have)
    {
      double moved = 0.0, far = 0.0;
      const auto run = task_run(cur_tasks, camera_task);
      const size_t count = static_cast<size_t>(run.end() - run.begin()), step = std::max<size_t>(1, count / 256);
      for (size_t at = 0; at < count; at += step)
      {
        const u32 index = run.begin()[at].second;
        if (!partner[index] || cur_frame.prims[index].pos_count != 3 || !layout_matches(cur_frame.prims[index], *partner[index]))
          continue;
        const u8* cp = cur_frame.stream.data() + cur_frame.prims[index].data_offset + cur_frame.prims[index].pos_offset;
        const u8* pp = prev_frame.stream.data() + partner[index]->data_offset + partner[index]->pos_offset;
        double d2 = 0.0, c2 = 0.0;
        for (int k = 0; k < 3; ++k)
        {
          const double c = ReadFloat(cp + k * 4), p = ReadFloat(pp + k * 4);
          d2 += (c - p) * (c - p), c2 += c * c;
        }
        if (std::isfinite(d2) && std::isfinite(c2))
          moved += std::sqrt(d2), far += std::sqrt(c2);
      }
      part = far > 0.0 ? moved / far : 0.0;
    }
    plan->cut = rest_before && have &&
                ((cos_angle < cut_cos && part > 0.15) || (part > cut_move && s_last_part < 0.05));
    const bool guessed_cut = plan->cut;
    // The game's camera, where it is known, decides instead: how far it turned, and moved as a part of the mean distance
    // of what it shows. (The guess above took something that stood still for the room in Vyse's house, and one picture
    // mixed both shots.) SKIES_INTERP_GAME_CAMERA=0: the guess.
    double turn = 0.0, move = 0.0;
    const bool known = cur_frame.camera_mode != 0 && cur_frame.camera_mode == prev_frame.camera_mode;
    if (known)
    {
      const double *a = prev_frame.look, *b = cur_frame.look;
      turn = std::acos(std::clamp(a[0] * b[0] + a[1] * b[1] + a[2] * b[2], -1.0, 1.0)) * 57.29577951308232;
      double far = 0.0;
      size_t seen = 0;
      const size_t step = std::max<size_t>(1, cur_frame.prims.size() / 256);
      for (size_t i = 0; i < cur_frame.prims.size(); i += step)
      {
        const Prim& prim = cur_frame.prims[i];
        if (prim.task == 0 || prim.pos_format != FORMAT_FLOAT || prim.pos_count != 3)
          continue;
        const u8* q = cur_frame.stream.data() + prim.data_offset + prim.pos_offset;
        const double x = ReadFloat(q), y = ReadFloat(q + 4), z = ReadFloat(q + 8), d = std::sqrt(x * x + y * y + z * z);
        if (std::isfinite(d))
          far += d, ++seen;
      }
      const double dx = cur_frame.eye[0] - prev_frame.eye[0], dy = cur_frame.eye[1] - prev_frame.eye[1],
                   dz = cur_frame.eye[2] - prev_frame.eye[2];
      move = far > 0.0 ? std::sqrt(dx * dx + dy * dy + dz * dz) * static_cast<double>(seen) / far : 0.0;
      // All 61 cuts of five cutscenes came from a camera that stood still, and turned 5 degrees or more or moved by a good
      // part of the distance; other steps there were 1.8 degrees and 6% at most. While the camera moves (into
      // first person up to 8.4 degrees a picture, a ride) a cut has to stand out from the step before it.
      static u64 s_known_serial = 0;  // the last pair's current frame, and its step
      static double s_turn = 0.0, s_move = 0.0;
      const bool before = prev_frame.serial != 0 && prev_frame.serial == s_known_serial;
      // In battle the camera swings by up to 49 degrees in the first picture but stays within 10% of the distance: that is
      // no cut. The cuts there moved by 16% or more, or another attack's or spell's camera took over.
      if (cur_frame.camera_mode == 7)
        plan->cut = (cur_frame.shot != prev_frame.shot && (turn > 5.0 || move > 0.15)) ||
                    (move > 0.15 && (!before || move > 4.0 * s_move)) || (turn > 60.0 && (!before || turn > 4.0 * s_turn));
      else if (before && s_turn < 0.5 && s_move < 0.01)
        plan->cut = turn > 5.0 || move > 0.15;
      else
        plan->cut = (turn > 18.0 && (!before || turn > 4.0 * s_turn)) || (move > 0.3 && (!before || move > 4.0 * s_move));
      // Of 36,438 battle pictures (three discs) no swing turned by more than 64.3 degrees in one step or moved by more
      // than 0.196 of the distance. A jump that starts from a moving camera could pass the rule above. And a camera that
      // flies over somebody's head turns the whole picture round in one step (177 degrees by the draws, 44 by where it
      // looks): over 120 is a cut. No other fight picture in the logs lies above 82.
      static const bool far_cuts = [] {
        const char* env = std::getenv("SKIES_INTERP_CUT_FAR");
        return !env || env[0] != '0';
      }();
      if (far_cuts && cur_frame.camera_mode == 7)
        plan->cut |= turn > 75.0 || move > 0.25;
      // The battle's own camera says itself what it did. A glide between two fighters who stand far apart moves by up to a
      // quarter of the distance in its first step, from rest: taken for a cut, the next step counted as from rest too, 5 or
      // 6 pictures in a row without an in-between. And its jumps can be smaller than any swing (6 to 27 degrees).
      // SKIES_INTERP_ORDER_CAMERA=0: by the numbers alone, as before.
      static const bool order_camera = [] {
        const char* env = std::getenv("SKIES_INTERP_ORDER_CAMERA");
        return !env || env[0] != '0';
      }();
      if (order_camera && cur_frame.camera_mode == 7 && cur_frame.shot == prev_frame.shot)
      {
        if (cur_frame.order == OrderStep::Glides)
          plan->cut = turn > 75.0;
        else if (cur_frame.order == OrderStep::Jumps)
          plan->cut |= turn > 2.0 || move > 0.03;
      }
      // In every mode, by the game's own two views only (a fit can be wrong). Where the look didn't turn at all the view
      // read was another one (the last picture before a fight): not this. The camera goes on through it, so the step
      // counts as movement for the next picture's rule, not as a cut (the field's would take the rest of a swing for cuts).
      // On the world map the player swings the camera around the ship, from rest by far more than 5 degrees a step. As long
      // as it keeps its distance to the ship that is a turn, not a cut. (Taken for one, the next step counted as from rest
      // too: no in-between for the first 3 or 4 steps of every quick turn, 144 pictures a second down to 98, issue 24.)
      if (CountsSwings() && plan->cut && before && turn < 60.0 && SwingsAround(cur_frame, prev_frame))
        plan->cut = false;
      const bool flip = far_cuts && !plan->cut && turn > 0.1 && cur_frame.view_known && prev_frame.view_known && have && cos_angle < -0.5f;
      plan->cut |= flip;
      static const bool off = [] {
        const char* env = std::getenv("SKIES_INTERP_GAME_CAMERA");
        return env && env[0] == '0';
      }();
      if (off)
        plan->cut = guessed_cut;
      // A cut is no movement: the next picture may be a cut too (the first two after a world map fight)
      s_known_serial = cur_frame.serial, s_turn = plan->cut && !flip ? 0.0 : turn, s_move = plan->cut && !flip ? 0.0 : move;
    }
    static const bool cut_log = std::getenv("SKIES_INTERP_CUT_LOG") != nullptr;  // (a test)
    if (cut_log)
      Log("[cutlog] %llu have %d angle %.2f part %.4f rest %d cut %d known %d shot %d turn %.3f move %.5f prims %zu order %d\n",
                   static_cast<unsigned long long>(cur_frame.serial), have ? 1 : 0,
                   std::acos(std::clamp(cos_angle, -1.0f, 1.0f)) * 57.29578f, part, rest_before ? 1 : 0, plan->cut ? 1 : 0,
                   known ? static_cast<int>(cur_frame.camera_mode) : 0, cur_frame.shot != prev_frame.shot ? 1 : 0, turn, move, cur_frame.prims.size(),
                   static_cast<int>(cur_frame.order));
    s_stat_camera_cuts += plan->cut ? 1 : 0;
    s_last_serial = cur_frame.serial;
    s_last_part = part;
    s_last_rest = have && cos_angle >= rest_cos;  // (no camera found: not known to be at rest)
  }
  // SKIES_INTERP_CUT_LOG=1: whose draws have no partner, by the function of their object (the three with the most)
  static const bool cut_log = std::getenv("SKIES_INTERP_CUT_LOG") != nullptr;
  if (cut_log)
  {
    std::unordered_map<u32, u32> alone;
    u32 count = 0;
    for (size_t i = 0; i < cur_frame.prims.size(); ++i)
      if (!partner[i] && !moved_prim[i])
        ++count, ++alone[cur_frame.prims[i].func];
    std::string most;
    for (int n = 0; n < 3 && !alone.empty(); ++n)
    {
      const auto top = std::max_element(alone.begin(), alone.end(), [](const auto& x, const auto& y) { return x.second < y.second; });
      char text[32];
      std::snprintf(text, sizeof(text), " %08x:%u", top->first, top->second);
      most += text;
      alone.erase(top);
    }
    if (count >= 50)
      Log("[cutlog] %llu alone %u of %zu, by function%s\n", static_cast<unsigned long long>(cur_frame.serial), count, cur_frame.prims.size(),
          most.c_str());
  }
  // SKIES_INTERP_CUT_LOG=2: every picture with such draws, every function: "function:N", then for the N draws' objects that
  // drew in the picture before too ":of them/draws before>draws now"
  static const bool full_log = cut_log && std::getenv("SKIES_INTERP_CUT_LOG")[0] == '2';
  if (full_log)
  {
    struct Count
    {
      u32 alone = 0, known = 0, before = 0, now = 0;
    };
    std::map<std::pair<u32, u32>, Count> objects;  // by task and function
    for (const Prim& prim : prev_frame.prims)
      ++objects[{prim.task, prim.func}].before;
    for (size_t i = 0; i < cur_frame.prims.size(); ++i)
    {
      Count& count = objects[{cur_frame.prims[i].task, cur_frame.prims[i].func}];
      ++count.now, count.alone += partner[i] || moved_prim[i] ? 0 : 1;
    }
    std::map<u32, Count> functions;
    for (const auto& [object, count] : objects)
    {
      if (count.alone == 0)
        continue;
      Count& sum = functions[object.second];
      sum.alone += count.alone;
      if (count.before != 0)
        sum.known += count.alone, sum.before += count.before, sum.now += count.now;
    }
    std::string text;
    for (const auto& [function, count] : functions)
    {
      char part[80];
      std::snprintf(part, sizeof(part), " %08x:%u:%u/%u>%u", function, count.alone, count.known, count.before, count.now);
      text += part;
    }
    if (!functions.empty())
      Log("[cutlog] %llu lonely%s%s\n", static_cast<unsigned long long>(cur_frame.serial), plan->cut ? " (cut)" : "", text.c_str());
  }
  // (not the letters that took others' place: a page whose text changed is still the same picture)
  plan->total = cur_frame.prims.size() - standing_letters;
  for (const Load& load : cur_frame.loads)
    plan->total += IsColourLoad(load.address, load.count) ? 0 : 1;
  plan->before = prev_frame.prims.size();
  for (const Load& load : prev_frame.loads)
    plan->before += IsColourLoad(load.address, load.count) ? 0 : 1;
  s_stat_loads += cur_frame.loads.size();
  s_stat_prims += cur_frame.prims.size();
  s_stat_draws += cur_frame.draws.size();
  DecideTurn(cur_frame, prev_frame, plan);
  FindFlat(cur_frame, prev_frame, plan);
}

// [Skies] In the Grendel close-up the hands move far enough to fail the usual jump test. Use
// the model's draw order only if the vertex layout and indexed texture coordinates still agree.
// One contiguous group can enter the view. Keep the whole-pose fallback if the match is uncertain.
void MatchGrendel(const Frame& cur, const Frame& prev, BlendPlan* plan)
{
  const auto& pose = plan->pose;
  const Prim& actor = cur.prims[pose.front()];
  auto& from = plan->pose_from;
  for (const Prim& p : prev.prims)
    if (p.task == actor.task)
      from.push_back(&p);
  if (from.empty() || from.size() > pose.size())
  {
    from.clear();
    return;
  }
  const auto uv = [](const Frame& frame, const Prim& p) -> const ArrayCopy* {
    const Draw& draw = frame.draws[p.draw];
    for (u32 i = draw.arrays_begin; i < draw.arrays_end; ++i)
      if (frame.array_copies[i].array == 4)
        return &frame.array_copies[i];
    return nullptr;
  };
  const auto same = [&](size_t i, size_t j) {
    const Prim& a = cur.prims[pose[i]];
    const Prim& b = *from[j];
    if (a.key != b.key || a.texture != b.texture || a.func != b.func || a.model != b.model ||
        a.part != b.part || a.normal_xyz != b.normal_xyz || !b.in_view || a.num_vertices != b.num_vertices || a.vertex_size != b.vertex_size ||
        a.pos_offset != b.pos_offset || a.pos_count != b.pos_count || a.pos_format != b.pos_format)
      return false;
    const ArrayCopy *x = uv(cur, a), *y = uv(prev, b);
    if (!x || !y || x->idx_size != y->idx_size || x->idx_off != y->idx_off || x->stride != y->stride ||
        x->tex_format != y->tex_format || x->elems != y->elems || x->frac != y->frac ||
        x->lo != y->lo || x->size != y->size || !x->size ||
        std::memcmp(cur.array_data.data() + x->data_offset, prev.array_data.data() + y->data_offset, x->size))
      return false;
    for (u32 v = 0; v < a.num_vertices; ++v)
    {
      const u32 at = v * a.vertex_size + x->idx_off;
      if (std::memcmp(cur.stream.data() + a.data_offset + at, prev.stream.data() + b.data_offset + at, x->idx_size))
        return false;
    }
    return true;
  };
  size_t first = 0;
  while (first < from.size() && same(first, first))
    ++first;
  if (pose.size() == from.size() && first == from.size())
    return;
  const size_t added = pose.size() - from.size();
  // Reject a missing suffix, a large change, or an ambiguous boundary between identical strips.
  if (!added || added > from.size() / 10 || first == 0 || first == from.size() || same(first + added - 1, first - 1))
  {
    from.clear();
    return;
  }
  for (size_t i = first; i < from.size(); ++i)
    if (!same(i + added, i))
    {
      from.clear();
      return;
    }
  for (size_t i = first; i < first + added; ++i)
  {
    const Prim& extra = cur.prims[pose[i]];
    if (extra.part != actor.part || extra.texture != cur.prims[pose[first]].texture)
    {
      from.clear();
      return;
    }
  }
  from.insert(from.begin() + first, added, nullptr);

  // A small piece appears near the moving arm. Estimate its earlier position from the
  // closest matched vertex, with camera motion removed. Move the entire piece together.
  const auto point = [](const Frame& frame, const Prim& p, u32 v) -> std::array<double, 3> {
    const u8* q = frame.stream.data() + p.data_offset + v * p.vertex_size + p.pos_offset;
    return {ReadFloat(q), ReadFloat(q + 4), ReadFloat(q + 8)};
  };
  std::array<double, 3> centre{};
  u32 count = 0;
  for (size_t i = first; i < first + added; ++i)
  {
    const Prim& p = cur.prims[pose[i]];
    for (u32 v = 0; v < p.num_vertices; ++v)
    {
      const auto x = point(cur, p, v);
      for (u32 k = 0; k < 3; ++k)
        centre[k] += x[k];
      ++count;
    }
  }
  if (!count)
  {
    from.clear();
    return;
  }
  for (double& x : centre)
    x /= count;
  double best = 1e30;
  for (size_t i = 0; i < pose.size(); ++i)
  {
    if (!from[i])
      continue;
    const Prim& p = cur.prims[pose[i]];
    for (u32 v = 0; v < p.num_vertices; ++v)
    {
      const auto x = point(cur, p, v);
      double distance = 0.0;
      for (u32 k = 0; k < 3; ++k)
        distance += (x[k] - centre[k]) * (x[k] - centre[k]);
      if (distance < best)
      {
        best = distance;
        const auto old = TurnForward(plan->turn, point(prev, *from[i], v));
        for (u32 k = 0; k < 3; ++k)
          plan->pose_shift[k] = old[k] - x[k];
      }
    }
  }
  // Do not attach an isolated object to a distant part of the model.
  if (!(best < 0.01 * centre[2] * centre[2]))
    from.clear();
}


// [Skies] What a fast camera turn takes along. Between two pictures every point went a straight way, in the camera's view:
// in a turn of 50 degrees the whole world came 10% nearer to the axis in the middle, and what turns by itself as well by
// another part (the ring under a fighter, two layers turning against each other: it was drawn as two rings). So where the
// game's own camera is known, a point is blended in the world, and the camera goes its part of the turn (ApplyPlan). An
// object goes with it when the camera's motion explains three quarters of how its draws moved (as squares; a gauge or a
// menu stays where it is); SKIES_INTERP_TURN=0 turns it off (to compare).
void DecideTurn(const Frame& cur_frame, const Frame& prev_frame, BlendPlan* plan)
{
  static const bool on = [] {
    const char* env = std::getenv("SKIES_INTERP_TURN");
    return !env || env[0] != '0';
  }();
  plan->turn = Turn{};
  plan->turn_new.clear();
  plan->pose.clear();
  plan->pose_from.clear();
  if (!on || plan->cut || !cur_frame.view_known || !prev_frame.view_known || cur_frame.camera_mode != prev_frame.camera_mode)
    return;
  plan->turn = MakeTurn(ViewMotion(cur_frame.view, prev_frame.view));
  const Turn& turn = plan->turn;
  if (!turn.on)
    return;
  struct Way
  {
    double miss = 0.0, move = 0.0;
  };
  static std::unordered_map<u64, Way> ways;  // by object; a draw or a matrix of no known object by itself
  ways.clear();
  const auto add = [&](Way* way, const std::array<double, 3>& c, const std::array<double, 3>& p) {
    const std::array<double, 3> f = TurnForward(turn, p);
    for (u32 k = 0; k < 3; ++k)
      way->miss += (f[k] - c[k]) * (f[k] - c[k]), way->move += (p[k] - c[k]) * (p[k] - c[k]);
  };
  const auto point = [](const Frame& frame, const Prim& prim, u32 v) -> std::array<double, 3> {
    const u8* q = frame.stream.data() + prim.data_offset + v * prim.vertex_size + prim.pos_offset;
    return {ReadFloat(q), ReadFloat(q + 4), ReadFloat(q + 8)};
  };
  constexpr u32 POINTS = 8;  // looked at in a draw
  const auto own = [](u32 task, u64 kind, size_t i) { return task != 0 ? u64{task} : (kind << 32) | i; };
  plan->turn_prims.assign(plan->prims.size(), 0);
  for (size_t i = 0; i < plan->prims.size(); ++i)
  {
    const BlendPlan::PrimPair& pair = plan->prims[i];
    const Prim& prim = cur_frame.prims[pair.index];
    if (prim.pos_format != FORMAT_FLOAT || prim.pos_count != 3 || prim.num_vertices == 0)
      continue;
    Way way;
    const std::array<double, 3> c0 = point(cur_frame, prim, 0), p0 = point(prev_frame, *pair.old, 0);
    double size = 0.0, shape = 0.0;
    const u32 step = std::max<u32>(1, prim.num_vertices / POINTS);
    for (u32 v = 0; v < prim.num_vertices; v += step)
    {
      const std::array<double, 3> c = point(cur_frame, prim, v), p = point(prev_frame, *pair.old, v);
      add(&way, c, p);
      for (u32 k = 0; k < 3; ++k)
      {
        const double was = p[k] - p0[k], is = c[k] - c0[k];
        size = std::max(size, std::fabs(is)), shape = std::max(shape, std::fabs(is - was));
      }
    }
    // (the points of a draw under a matrix of its own aren't in the view: they stay, or move by themselves)
    if (way.miss >= way.move)
      continue;
    plan->turn_prims[i] = size > 0.0 && shape < 0.005 * size ? 2 : 1;
    Way& sum = ways[own(prim.task, 1, i)];
    sum.miss += way.miss, sum.move += way.move;
  }
  plan->turn_loads.assign(plan->loads.size(), 0);
  for (size_t i = 0; i < plan->loads.size(); ++i)
  {
    const Load& load = *plan->loads[i].first;
    if (load.address >= XFMEM_POSMATRICES_END || load.address % 4 != 0 || load.count % 12 != 0)
      continue;
    const u8* cur = cur_frame.stream.data() + load.data_offset;
    const u8* prev = prev_frame.stream.data() + plan->loads[i].second->data_offset;
    if (load.count == 12 && (IdentityMatrix(cur, 12) || IdentityMatrix(prev, 12)))
      continue;
    Way way;
    for (u32 m = 0; m < load.count; m += 12)
      add(&way, {ReadFloat(cur + (m + 3) * 4), ReadFloat(cur + (m + 7) * 4), ReadFloat(cur + (m + 11) * 4)},
          {ReadFloat(prev + (m + 3) * 4), ReadFloat(prev + (m + 7) * 4), ReadFloat(prev + (m + 11) * 4)});
    if (way.move == 0.0)
      continue;
    plan->turn_loads[i] = 1;
    Way& sum = ways[own(load.task, 2, i)];
    sum.miss += way.miss, sum.move += way.move;
  }
  // In a swing around the ship: a matrix that isn't blended (a new section's, or one too far from its place before for
  // Blendable) goes along when the picture before has one of its kind that the camera's turn takes to a place of this kind
  if (NewcomersMode() != 0 && NewcomersMode() != 3 && CountsSwings() && turn.angle * 57.29578 < 60.0 && SwingsAround(cur_frame, prev_frame))
  {
    const auto place = [](const Frame& frame, const Load& load) -> std::array<double, 3> {
      const u8* q = frame.stream.data() + load.data_offset;
      return {ReadFloat(q + 12), ReadFloat(q + 28), ReadFloat(q + 44)};
    };
    const auto of_object = [](const Frame& frame, const Load& load) {
      return load.task != 0 && load.count == 12 && load.address % 4 == 0 && load.address < XFMEM_POSMATRICES_END &&
             !IdentityMatrix(frame.stream.data() + load.data_offset, 12);
    };
    static std::vector<u8> known;
    static std::unordered_map<u32, bool> kinds;  // by the object's function
    known.assign(cur_frame.loads.size(), 0);
    kinds.clear();
    for (const auto& pair : plan->loads)
      known[static_cast<size_t>(pair.first - cur_frame.loads.data())] = 1;
    for (size_t i = 0; i < cur_frame.loads.size(); ++i)
      if (!known[i] && of_object(cur_frame, cur_frame.loads[i]))
        plan->turn_new.push_back(static_cast<u32>(i)), kinds[cur_frame.loads[i].func] = false;
    for (const Load& old : prev_frame.loads)
    {
      const auto kind = kinds.find(old.func);
      if (kind == kinds.end() || kind->second || !of_object(prev_frame, old))
        continue;
      const std::array<double, 3> p = place(prev_frame, old), f = TurnForward(turn, p);
      for (size_t i = 0; i < cur_frame.loads.size() && !kind->second; ++i)
      {
        const Load& load = cur_frame.loads[i];
        if (load.func != old.func || !of_object(cur_frame, load))
          continue;
        const std::array<double, 3> c = place(cur_frame, load);
        const double miss = std::hypot(f[0] - c[0], f[1] - c[1], f[2] - c[2]), move = std::hypot(p[0] - c[0], p[1] - c[1], p[2] - c[2]);
        kind->second = move > 0.1 * std::hypot(c[0], c[1], c[2]) && miss < 0.05 * move;
      }
    }
    std::erase_if(plan->turn_new, [&](u32 i) { return !kinds[cur_frame.loads[i].func]; });
  }
  plan->turn_moved.assign(plan->moved.size(), 0);
  for (size_t i = 0; i < plan->moved.size(); ++i)
  {
    const BlendPlan::Moved& moved = plan->moved[i];
    const Prim& prim = cur_frame.prims[moved.index];
    if (prim.num_vertices == 0)
      continue;
    Way& sum = ways[own(prim.task, 3, i)];
    const u32 step = std::max<u32>(1, prim.num_vertices / POINTS);
    for (u32 v = 0; v < prim.num_vertices; v += step)
    {
      const std::array<double, 3> c = point(cur_frame, prim, v);
      const float cf[3] = {static_cast<float>(c[0]), static_cast<float>(c[1]), static_cast<float>(c[2])};
      const std::array<float, 3> p = MoveBack(moved, cf);
      add(&sum, c, {p[0], p[1], p[2]});
    }
    plan->turn_moved[i] = 1;
  }
  const auto follows = [&](u64 object) {
    const Way& way = ways[object];
    return way.miss < 0.25 * way.move;
  };
  u32 with = 0, without = 0;
  const auto settle = [&](u8* kind, u64 object) {
    if (*kind != 0)
      follows(object) ? ++with : (*kind = 0, ++without);
  };
  for (size_t i = 0; i < plan->prims.size(); ++i)
    settle(&plan->turn_prims[i], own(cur_frame.prims[plan->prims[i].index].task, 1, i));
  for (size_t i = 0; i < plan->loads.size(); ++i)
    settle(&plan->turn_loads[i], own(plan->loads[i].first->task, 2, i));
  for (size_t i = 0; i < plan->moved.size(); ++i)
    settle(&plan->turn_moved[i], own(cur_frame.prims[plan->moved[i].index].task, 3, i));
  // The camera on its way through somebody: beside a fighter in both pictures and inside the body in the middle, which
  // filled the whole picture. No in-between then, as at a cut
  struct Near
  {
    double old = 1e9, middle = 1e9, now = 1e9;
  };
  static std::unordered_map<u32, Near> near;
  near.clear();
  const std::array<double, 12> half = TurnPart(turn, 0.5);
  for (size_t i = 0; i < plan->prims.size(); ++i)
  {
    const Prim& prim = cur_frame.prims[plan->prims[i].index];
    if (plan->turn_prims[i] == 0 || prim.task == 0)
      continue;
    Near& at = near[prim.task];
    const u32 step = std::max<u32>(1, prim.num_vertices / POINTS);
    for (u32 v = 0; v < prim.num_vertices; v += step)
    {
      const std::array<double, 3> c = point(cur_frame, prim, v), p = point(prev_frame, *plan->prims[i].old, v), f = TurnForward(turn, p);
      double m[3];
      for (u32 k = 0; k < 3; ++k)
        m[k] = half[k * 4 + 3] + 0.5 * (half[k * 4] * (c[0] + f[0]) + half[k * 4 + 1] * (c[1] + f[1]) + half[k * 4 + 2] * (c[2] + f[2]));
      at.old = std::min(at.old, std::hypot(p[0], p[1], p[2])), at.now = std::min(at.now, std::hypot(c[0], c[1], c[2]));
      at.middle = std::min(at.middle, std::hypot(m[0], m[1], m[2]));
    }
  }
  constexpr double BESIDE = 8.0;  // (a person is 15 to 20 tall)
  bool through = false;
  for (const auto& [task, at] : near)
    through |= std::min(at.old, at.now) < BESIDE && at.middle < 0.5 * std::min(at.old, at.now);
  if (through)
    plan->cut = true;
  // [Skies] Grendel raises both arms during a fast pan (#60). A jump takes the arm and chest textures
  // to the new pose while the waist still blends. Keep the actor together, including the strips
  // that just came into view. Carry one pose with the camera if the two poses cannot be matched.
  if (!plan->cut && cur_frame.grendel_shot && prev_frame.grendel_shot && !plan->triggers.empty())
  {
    static const bool together = [] {
      const char* env = std::getenv("SKIES_INTERP_GRENDEL");
      return !env || env[0] != '0';
    }();
    if (together)
      for (const auto& pair : plan->prims)
      {
        const Prim& p = cur_frame.prims[pair.index];
        // fldAct_man in the US, European and Japanese executables. A high part bit means that the
        // model test was skipped. Require a single model for the task and direct view-space geometry.
        if (!pair.jumps || !p.task || !p.model || !(p.part & 0x80000000u) ||
            (p.func != 0x800F87A0 && p.func != 0x800F8E04 && p.func != 0x800F8780) ||
            p.task != pair.old->task || p.model != pair.old->model || p.func != pair.old->func)
          continue;
        for (size_t i = 0; i < cur_frame.prims.size(); ++i)
        {
          const Prim& q = cur_frame.prims[i];
          if (q.task != p.task)
            continue;
          if (q.func != p.func || q.model != p.model || !q.in_view || q.pos_format != FORMAT_FLOAT || q.pos_count != 3)
          {
            plan->pose.clear();
            break;
          }
          plan->pose.push_back(static_cast<u32>(i));
        }
        break;
      }
  }
  static const bool cut_log = std::getenv("SKIES_INTERP_CUT_LOG") != nullptr;
  if (!plan->pose.empty())
  {
    static const bool smooth = [] {
      const char* env = std::getenv("SKIES_INTERP_GRENDEL_SMOOTH");
      return !env || env[0] != '0';
    }();
    if (smooth)
      MatchGrendel(cur_frame, prev_frame, plan);
    if (cut_log)
      Log("[grendel] %llu matched %zu/%zu strips, direct normals %d\n", static_cast<unsigned long long>(cur_frame.serial),
          static_cast<size_t>(std::count_if(plan->pose_from.begin(), plan->pose_from.end(), [](const Prim* p) { return p != nullptr; })),
          plan->pose.size(), cur_frame.prims[plan->pose.front()].normal_xyz);
  }
  if (cut_log && !plan->pose.empty())
    Log("[cutlog] %llu Grendel: %zu strips follow the view\n", static_cast<unsigned long long>(cur_frame.serial),
        plan->pose.size());
  if (cut_log)
    Log("[cutlog] %llu turn %.1f degrees: %u draws and matrices with it, %u not, %zu new matrices%s\n",
        static_cast<unsigned long long>(cur_frame.serial), turn.angle * 57.29578, with, without, plan->turn_new.size(),
        through ? ", through somebody" : "");
}

// [Skies] Somebody who turns round in one step: every point goes a straight way, so in the middle all of them meet on the
// axis and the body is a few lines (a fighter who begins the next action). Found by the area of the triangles: a turn of
// 60 degrees leaves 87% of it, 120 half, 180 nothing. Such an in-between isn't shown, as at a cut; never two in a row, so
// what spins on and on keeps every second one. SKIES_INTERP_FLAT=1; =2 only says it in the log.
void FindFlat(const Frame& cur_frame, const Frame& prev_frame, BlendPlan* plan)
{
  static const int mode = [] {
    const char* env = std::getenv("SKIES_INTERP_FLAT");
    return env ? std::atoi(env) : 0;
  }();
  static u64 s_held = 0;  // the last picture without one
  if (mode == 0 || plan->cut || cur_frame.camera_mode != 7 || prev_frame.camera_mode != 7)
    return;
  constexpr double FLAT = 0.4;   // of the smaller of the two areas
  constexpr u32 DRAWS = 6;       // of one object: a body, not a leaf
  constexpr u32 TRIANGLES = 8;   // looked at in a draw
  struct Body
  {
    double old = 0.0, middle = 0.0, now = 0.0;
    u32 draws = 0, func = 0;
  };
  static std::unordered_map<u32, Body> bodies;
  bodies.clear();
  using Point = std::array<double, 3>;
  const auto point = [](const Frame& frame, const Prim& prim, u32 v) -> Point {
    const u8* q = frame.stream.data() + prim.data_offset + v * prim.vertex_size + prim.pos_offset;
    return {ReadFloat(q), ReadFloat(q + 4), ReadFloat(q + 8)};
  };
  const auto area = [](const Point& a, const Point& b, const Point& c) {
    const double u[3] = {b[0] - a[0], b[1] - a[1], b[2] - a[2]}, w[3] = {c[0] - a[0], c[1] - a[1], c[2] - a[2]};
    return std::hypot(u[1] * w[2] - u[2] * w[1], u[2] * w[0] - u[0] * w[2], u[0] * w[1] - u[1] * w[0]);
  };
  const bool turns = plan->turn.on && plan->turn_prims.size() == plan->prims.size();
  for (size_t i = 0; i < plan->prims.size(); ++i)
  {
    const BlendPlan::PrimPair& pair = plan->prims[i];
    const Prim& prim = cur_frame.prims[pair.index];
    if (prim.task == 0 || prim.pos_format != FORMAT_FLOAT || prim.pos_count != 3 || prim.num_vertices < 3)
      continue;
    Body& body = bodies[prim.task];
    body.func = prim.func;
    ++body.draws;
    const u32 step = std::max<u32>(1, (prim.num_vertices - 2) / TRIANGLES);
    for (u32 v = 0; v + 2 < prim.num_vertices; v += step)
    {
      Point c[3], p[3], m[3];
      for (u32 k = 0; k < 3; ++k)
      {
        c[k] = point(cur_frame, prim, v + k), p[k] = point(prev_frame, *pair.old, v + k);
        // (with the camera's own turn taken out, as ApplyPlan does; what is left of the middle's place doesn't change its area)
        const Point f = turns && plan->turn_prims[i] != 0 ? TurnForward(plan->turn, p[k]) : p[k];
        m[k] = {0.5 * (c[k][0] + f[0]), 0.5 * (c[k][1] + f[1]), 0.5 * (c[k][2] + f[2])};
      }
      const double old = area(p[0], p[1], p[2]), now = area(c[0], c[1], c[2]), middle = area(m[0], m[1], m[2]);
      if (std::isfinite(old) && std::isfinite(now) && std::isfinite(middle))
        body.old += old, body.now += now, body.middle += middle;
    }
  }
  for (const auto& [task, body] : bodies)
  {
    const double least = std::min(body.old, body.now);
    if (body.draws < DRAWS || least <= 0.0 || body.middle >= FLAT * least)
      continue;
    const bool holds = mode == 1 && s_held + 1 != cur_frame.serial;
    Log("[interp] %llu: %08x of %08x squashed to %.0f%% in between, %u draws%s\n", static_cast<unsigned long long>(cur_frame.serial),
        task, body.func, 100.0 * body.middle / least, body.draws, holds ? ": not shown" : "");
    if (holds)
    {
      plan->cut = true;
      s_held = cur_frame.serial;
      return;
    }
  }
}

// The blend at t: the plan's matrices and positions written into a copy of the current stream. False
// when too few loads and draws have a partner in the previous frame to be worth it (a scene change).

u8 BlendByte(u8 prev, u8 cur, float t)
{
  return static_cast<u8>(std::clamp(std::lround(prev + (static_cast<float>(cur) - prev) * t), 0l, 255l));
}

// [Skies] A direct vertex colour (CP colour 0 or 1) blended like the position: per channel, for the formats of whole
// bytes and the 16-bit ones (RGB565, RGBA4444); RGBA6666 is left.
void BlendVertexColour(u8 format, const u8* cur, const u8* prev, u8* dst, float t)
{
  switch (format)
  {
  case 1:  // RGB8
  case 2:  // RGBX8
  case 5:  // RGBA8
  {
    const int n = format == 1 ? 3 : 4;
    for (int k = 0; k < n; ++k)
      dst[k] = BlendByte(prev[k], cur[k], t);
    break;
  }
  case 0:  // RGB565
  {
    const u32 c = BE16(cur), p = BE16(prev);
    const auto channel = [&](int shift, int bits) {
      const float max = static_cast<float>((1 << bits) - 1);
      const float cv = static_cast<float>((c >> shift) & ((1 << bits) - 1)), pv = static_cast<float>((p >> shift) & ((1 << bits) - 1));
      return static_cast<u32>(std::clamp(std::lround(pv + (cv - pv) * t), 0l, static_cast<long>(max)));
    };
    const u32 v = (channel(11, 5) << 11) | (channel(5, 6) << 5) | channel(0, 5);
    dst[0] = static_cast<u8>(v >> 8);
    dst[1] = static_cast<u8>(v);
    break;
  }
  case 3:  // RGBA4444
  {
    const u32 c = BE16(cur), p = BE16(prev);
    u32 v = 0;
    for (int shift = 0; shift < 16; shift += 4)
    {
      const float cv = static_cast<float>((c >> shift) & 15), pv = static_cast<float>((p >> shift) & 15);
      v |= static_cast<u32>(std::clamp(std::lround(pv + (cv - pv) * t), 0l, 15l)) << shift;
    }
    dst[0] = static_cast<u8>(v >> 8);
    dst[1] = static_cast<u8>(v);
    break;
  }
  default:
    break;
  }
}

// A texture coordinate component of a ComponentFormat with `frac` fraction bits, as a float, and back
float ReadTexComponent(u8 format, u8 frac, const u8* q)
{
  const float unit = frac ? 1.0f / static_cast<float>(1u << frac) : 1.0f;
  switch (format)
  {
  case FORMAT_FLOAT: return ReadFloat(q);
  case FORMAT_SHORT: return static_cast<float>(static_cast<s16>(BE16(q))) * unit;
  case FORMAT_USHORT: return static_cast<float>(BE16(q)) * unit;
  case FORMAT_BYTE: return static_cast<float>(static_cast<s8>(q[0])) * unit;
  default: return static_cast<float>(q[0]) * unit;
  }
}

void WriteTexComponent(u8 format, u8 frac, u8* q, float value)
{
  if (format == FORMAT_FLOAT)
    return WriteFloat(q, value);
  const long raw = std::lround(value * static_cast<float>(1u << frac));
  switch (format)
  {
  case FORMAT_SHORT:
  case FORMAT_USHORT:
  {
    const long r = std::clamp(raw, format == FORMAT_SHORT ? -32768l : 0l, format == FORMAT_SHORT ? 32767l : 65535l);
    q[0] = static_cast<u8>(r >> 8);
    q[1] = static_cast<u8>(r);
    break;
  }
  case FORMAT_BYTE: q[0] = static_cast<u8>(std::clamp(raw, -128l, 127l)); break;
  default: q[0] = static_cast<u8>(std::clamp(raw, 0l, 255l)); break;
  }
}

// [Skies] Whether a draw's texture coordinates stepped rather than moved: one of them moved more than half a texture (a
// scroll that wrapped), or all its vertices moved by the same offset, a quarter or more of the part of the texture the
// draw shows (a flipbook cell: the pyramid's torch flames and glows step through 0.25-wide cells; blended halfway they
// showed the gap between two cells, the flames split and the glow gone). c and p: per vertex, elems coordinates each.
bool TexStepped(const std::vector<float>& c, const std::vector<float>& p, u32 elems)
{
  if (elems == 0 || c.empty())
    return false;
  const size_t vertices = c.size() / elems;
  for (size_t i = 0; i < c.size(); ++i)
    if (!(std::fabs(c[i] - p[i]) <= 0.5f))
      return true;
  for (u32 k = 0; k < elems; ++k)
  {
    float lo = 1e30f, hi = -1e30f, dlo = 1e30f, dhi = -1e30f;
    for (size_t v = 0; v < vertices; ++v)
    {
      const float a = c[v * elems + k], b = p[v * elems + k];
      lo = std::min({lo, a, b});
      hi = std::max({hi, a, b});
      dlo = std::min(dlo, a - b);
      dhi = std::max(dhi, a - b);
    }
    const float span = hi - lo, shift = 0.5f * (dlo + dhi);
    if (vertices >= 2 && dhi - dlo <= 0.05f * span + 1.0f / 256.0f && std::fabs(shift) >= 0.25f * (span - std::fabs(shift)) &&
        std::fabs(shift) > 1.0f / 256.0f)
      return true;
  }
  return false;
}

// A paired draw's direct texture coordinates (vertex data) blended, vertex by vertex; a coordinate that moved by more
// than half a texture, or a flipbook step (TexStepped), takes the previous frame's value for the first half of the
// way and the current frame's after
// [Skies] What ApplyPlan decides without t, for a plan (by its version), decided at its first blend: at the display's
// rate a frame pair is blended at several t, and deciding these again at each cost the JP battle start 0.14 ms an
// in-between more than v0.93's blend (#24 display rate). The same tests on the same data: the same pictures.
struct ApplyDecisions
{
  u64 version = 0;
  std::vector<u8> unchanged_load;           // by plan.loads index: UnchangedLoad
  std::vector<u8> collapsed, blends, turning;  // by plan.prims index
  size_t collapsed_count = 0;
  std::vector<u32> colours_off_before, colours_off_after;  // the objects whose colours stay (t < 0.5, t >= 0.5), sorted
  std::vector<u8> moved_by_jump, moved_turning;  // by plan.moved index: snapped with a jumping / turning draw's group
  // Per plan.prims index, the array copies and direct texture units that changed (an entries range), and whether its
  // direct colours 0 / 1 changed at all
  struct ArrayEntry
  {
    u32 copy;               // cur_frame.array_copies index
    const ArrayCopy* prev;  // its partner copy
    bool wrapped;           // TexStepped (texture coordinates)
  };
  struct TexEntry
  {
    u8 unit;
    bool wrapped;
  };
  std::vector<ArrayEntry> arrays;
  std::vector<TexEntry> texs;
  std::vector<std::array<u32, 4>> ranges;  // arrays begin, end, texs begin, end
  std::vector<u8> colour_changed;           // bit c: direct colour c changed in some vertex
};

// A paired draw's direct texture coordinates (vertex data) blended, vertex by vertex; a coordinate that moved by more
// than half a texture, or a flipbook step (TexStepped), takes the previous frame's value for the first half of the
// way and the current frame's after. Decide: the units that changed (unchanged coordinates, most draws', blend to
// themselves: the copy holds them; not for floats that are -0, infinite or not a number, which the blend writes
// otherwise) and whether each stepped.
void DecideDirectTexture(const Frame& cur_frame, const Frame& prev_frame, const Prim& prim, const Prim& old,
                         std::vector<ApplyDecisions::TexEntry>* out)
{
  for (u32 u = 0; u < 4; ++u)
  {
    const Prim::TexAttr& a = prim.tex[u];
    const Prim::TexAttr& b = old.tex[u];
    if (a.off == 0xFF || b.off != a.off || b.elems != a.elems || b.format != a.format || b.frac != a.frac)
      continue;
    const u32 comp = a.format <= FORMAT_BYTE ? 1u : a.format <= FORMAT_SHORT ? 2u : 4u;
    const u8* cur = cur_frame.stream.data() + prim.data_offset + a.off;
    const u8* prev = prev_frame.stream.data() + old.data_offset + a.off;
    bool same = true;
    for (u32 v = 0; v < prim.num_vertices && same; ++v)
    {
      const u8* c = cur + v * prim.vertex_size;
      same = SameBytes(c, prev + v * prim.vertex_size, a.elems * comp);
      for (u32 k = 0; k < a.elems && same && a.format == FORMAT_FLOAT; ++k)
      {
        const u32 word = BE32(c + k * 4);
        same = word != 0x80000000u && std::isfinite(std::bit_cast<float>(word));
      }
    }
    if (same)
      continue;
    static std::vector<float> cv, pv;
    cv.clear();
    pv.clear();
    for (u32 v = 0; v < prim.num_vertices; ++v)
      for (u32 k = 0; k < a.elems; ++k)
      {
        cv.push_back(ReadTexComponent(a.format, a.frac, cur + v * prim.vertex_size + k * comp));
        pv.push_back(ReadTexComponent(a.format, a.frac, prev + v * prim.vertex_size + k * comp));
      }
    out->push_back({static_cast<u8>(u), TexStepped(cv, pv, a.elems)});
  }
}

void BlendDirectTexture(const Frame& cur_frame, const Frame& prev_frame, const Prim& prim, const Prim& old, u8* out, float t,
                        const ApplyDecisions::TexEntry* first, const ApplyDecisions::TexEntry* last)
{
  for (const ApplyDecisions::TexEntry* e = first; e != last; ++e)
  {
    const Prim::TexAttr& a = prim.tex[e->unit];
    const u32 comp = a.format <= FORMAT_BYTE ? 1u : a.format <= FORMAT_SHORT ? 2u : 4u;
    const u8* cur = cur_frame.stream.data() + prim.data_offset + a.off;
    const u8* prev = prev_frame.stream.data() + old.data_offset + a.off;
    const bool wrapped = e->wrapped;
    if (wrapped && t >= 0.5f)
      continue;
    for (u32 v = 0; v < prim.num_vertices; ++v)
      for (u32 k = 0; k < a.elems; ++k)
      {
        const u32 at = v * prim.vertex_size + k * comp;
        const float c = ReadTexComponent(a.format, a.frac, cur + at), p = ReadTexComponent(a.format, a.frac, prev + at);
        WriteTexComponent(a.format, a.frac, out + prim.data_offset + a.off + at, wrapped ? p : p + (c - p) * t);
      }
  }
}

// [Skies] The arrays' copies the replay reads (with blended colours and texture coordinates, when a draw's were
// blended: the pyramid's torch glow quads take their texture coordinates from an indexed array that changes every
// frame); empty when none was
std::vector<u8> s_blended_arrays;
bool s_arrays_blended = false;
// Which of the frame's array copies were blended (by Frame::array_copies index): only those are copied into
// s_blended_arrays and read from it (copying all the array data for each in-between cost the Pocket 5 ~0.5 ms)
std::vector<u8> s_copy_blended;

// A paired draw's indexed colours and float texture coordinates, vertex by vertex: the element a vertex of the current
// draw reads, and the one its partner read. Decide: the copies that changed (nothing to blend when every vertex reads
// the same bytes in both frames: most draws, the map's texture coordinates; blending them cost the Pocket 5 1.75 ms an
// in-between) and whether texture coordinates stepped (a flipbook cell or a wrapped scroll, TexStepped).
u32 ArraySpan(const ArrayCopy& ac)
{
  const u32 comp = ac.tex_format <= FORMAT_BYTE ? 1u : ac.tex_format <= FORMAT_SHORT ? 2u : 4u;
  return ac.kind == 2 ? ac.elems * comp : (ac.colour_format == 1 ? 3u : ac.colour_format == 0 || ac.colour_format == 3 ? 2u : 4u);
}

// The byte offset in a copy of the element vertex v (of a draw whose vertex data is at `stream`) reads, or ~0 if it lies
// outside the copy
u32 ArrayWhere(const u8* stream, u32 vertex_size, const ArrayCopy& copy, u32 span, u32 v)
{
  const u8* q = stream + v * vertex_size + copy.idx_off;
  const u32 index = copy.idx_size == 1 ? q[0] : BE16(q);
  const u64 at = static_cast<u64>(index) * copy.stride;
  return at < copy.lo || at - copy.lo + span > copy.size ? ~0u : static_cast<u32>(at - copy.lo);
}

void DecideArrays(const Frame& cur_frame, const Frame& prev_frame, const Prim& prim, const Prim& old,
                  std::vector<ApplyDecisions::ArrayEntry>* out)
{
  const Draw* cd = &cur_frame.draws[prim.draw];
  const Draw* pd = &prev_frame.draws[old.draw];
  for (u32 i = cd->arrays_begin; i < cd->arrays_end; ++i)
  {
    const ArrayCopy& ac = cur_frame.array_copies[i];
    if (ac.kind == 0)
      continue;
    const ArrayCopy* bc = nullptr;
    for (u32 j = pd->arrays_begin; j < pd->arrays_end; ++j)
      if (prev_frame.array_copies[j].array == ac.array)
        bc = &prev_frame.array_copies[j];
    if (!bc || bc->kind != ac.kind || bc->idx_off != ac.idx_off || bc->idx_size != ac.idx_size || bc->stride != ac.stride ||
        bc->colour_format != ac.colour_format || bc->elems != ac.elems || bc->tex_format != ac.tex_format || bc->frac != ac.frac || ac.stride == 0)
      continue;
    const u32 comp = ac.tex_format <= FORMAT_BYTE ? 1u : ac.tex_format <= FORMAT_SHORT ? 2u : 4u;
    const u32 span = ArraySpan(ac);
    const u8* cur_stream = cur_frame.stream.data() + prim.data_offset;
    const u8* prev_stream = prev_frame.stream.data() + old.data_offset;
    bool same = true;
    const u8* cur_data = cur_frame.array_data.data() + ac.data_offset;
    const u8* prev_data = prev_frame.array_data.data() + bc->data_offset;
    for (u32 v = 0; v < prim.num_vertices && same; ++v)
    {
      const u32 a = ArrayWhere(cur_stream, prim.vertex_size, ac, span, v), b = ArrayWhere(prev_stream, prim.vertex_size, *bc, span, v);
      same = a == ~0u || b == ~0u || SameBytes(cur_data + a, prev_data + b, span);
    }
    if (same)
      continue;
    bool wrapped = false;
    if (ac.kind == 2)
    {
      static std::vector<float> cv, pv;
      cv.clear();
      pv.clear();
      for (u32 v = 0; v < prim.num_vertices; ++v)
      {
        const u32 a = ArrayWhere(cur_stream, prim.vertex_size, ac, span, v), b = ArrayWhere(prev_stream, prim.vertex_size, *bc, span, v);
        if (a == ~0u || b == ~0u)
          continue;
        for (u32 k = 0; k < ac.elems; ++k)
        {
          cv.push_back(ReadTexComponent(ac.tex_format, ac.frac, cur_data + a + k * comp));
          pv.push_back(ReadTexComponent(ac.tex_format, ac.frac, prev_data + b + k * comp));
        }
      }
      wrapped = TexStepped(cv, pv, ac.elems);
    }
    out->push_back({i, bc, wrapped});
  }
}

// Blend the decided copies at t into s_blended_arrays; a texture coordinate copy that stepped takes the previous frame's
// coordinates for the first half of the way and the current frame's after (the picture changes at the middle, as a
// frame of the game would); colour copies only when `colours`
void BlendArrays(const Frame& cur_frame, const Frame& prev_frame, const Prim& prim, const Prim& old, float t, bool colours,
                 const ApplyDecisions::ArrayEntry* first, const ApplyDecisions::ArrayEntry* last)
{
  for (const ApplyDecisions::ArrayEntry* e = first; e != last; ++e)
  {
    const u32 i = e->copy;
    const ArrayCopy& ac = cur_frame.array_copies[i];
    const ArrayCopy* bc = e->prev;
    if (ac.kind == 1 && !colours)
      continue;
    const u32 comp = ac.tex_format <= FORMAT_BYTE ? 1u : ac.tex_format <= FORMAT_SHORT ? 2u : 4u;
    const u32 span = ArraySpan(ac);
    const u8* cur_stream = cur_frame.stream.data() + prim.data_offset;
    const u8* prev_stream = prev_frame.stream.data() + old.data_offset;
    const bool step_prev = ac.kind == 2 && e->wrapped && t < 0.5f;
    if (ac.kind == 2 && e->wrapped && !step_prev)
      continue;
    for (u32 v = 0; v < prim.num_vertices; ++v)
    {
      const u32 a = ArrayWhere(cur_stream, prim.vertex_size, ac, span, v), b = ArrayWhere(prev_stream, prim.vertex_size, *bc, span, v);
      if (a == ~0u || b == ~0u)
        continue;
      if (!s_copy_blended[i])
      {
        if (s_blended_arrays.size() < cur_frame.array_data.size())
          s_blended_arrays.resize(cur_frame.array_data.size());
        std::memcpy(s_blended_arrays.data() + ac.data_offset, cur_frame.array_data.data() + ac.data_offset, ac.size);
        s_copy_blended[i] = 1;
        s_arrays_blended = true;
      }
      const u8* cur = cur_frame.array_data.data() + ac.data_offset + a;
      const u8* prev = prev_frame.array_data.data() + bc->data_offset + b;
      u8* dst = s_blended_arrays.data() + ac.data_offset + a;
      if (ac.kind == 2 && step_prev)
      {
        std::memcpy(dst, prev, span);
      }
      else if (ac.kind == 2)
      {
        for (u32 k = 0; k < ac.elems; ++k)
        {
          const float c = ReadTexComponent(ac.tex_format, ac.frac, cur + k * comp), p = ReadTexComponent(ac.tex_format, ac.frac, prev + k * comp);
          WriteTexComponent(ac.tex_format, ac.frac, dst + k * comp, p + (c - p) * t);
        }
      }
      else
      {
        BlendVertexColour(ac.colour_format, cur, prev, dst, t);
      }
    }
  }
}

// [Skies] A load whose words are the same in both frames, where blending them (and KeepMatrixScale) writes back the
// bytes the copy holds: no float word is -0 (p + (c - p) t gives +0), infinite or not a number, or so large that its
// square overflows (KeepMatrixScale's lengths); colours blend to themselves. Most of a still scene's matrices.
bool UnchangedLoad(const Load& load, const u8* cur, const u8* prev)
{
  if (std::memcmp(cur, prev, load.count * 4u) != 0)
    return false;
  for (u32 i = 0; i < load.count; ++i)
  {
    if (load.address + i >= XFMEM_SETPROJECTION + 6 || WordKind(load.address + i) != Word::Float)
      continue;
    const u32 word = BE32(cur + i * 4);
    const float value = std::bit_cast<float>(word);
    if (word == 0x80000000u || !(std::fabs(value) < 1e18f))
      return false;
  }
  return true;
}

// The lights' position and direction words of `load` (LightVectorWord): the previous frame's taken into the current
// frame's view by `cam` (cur = R^T (prev - to) + from, a direction by R^T alone), then blended. `out` holds the load's
// words.
void BlendLightVectors(const Load& load, const u8* cur, const u8* prev, const BlendPlan::Moved& cam, float t, u8* out)
{
  const float* r = cam.r.data();
  for (u32 base = load.address & ~15u; base < load.address + load.count; base += 16)
  {
    for (const u32 at : {10u, 13u})
    {
      if (base + at < load.address || base + at + 3 > load.address + load.count)
        continue;
      const u32 w = base + at - load.address;
      float p[3], c[3], q[3];
      for (int k = 0; k < 3; ++k)
      {
        c[k] = ReadFloat(cur + (w + k) * 4);
        p[k] = ReadFloat(prev + (w + k) * 4) - (at == 10 ? cam.to[k] : 0.0f);
      }
      bool finite = true;
      for (int k = 0; k < 3; ++k)
      {
        q[k] = r[k] * p[0] + r[3 + k] * p[1] + r[6 + k] * p[2] + (at == 10 ? cam.from[k] : 0.0f);
        finite = finite && std::isfinite(q[k]) && std::isfinite(c[k]);
      }
      if (finite)
        for (int k = 0; k < 3; ++k)
          WriteFloat(out + (w + k) * 4, q[k] + (c[k] - q[k]) * t);
    }
  }
}

bool ApplyPlan(const Frame& cur_frame, const Frame& prev_frame, const BlendPlan& plan, std::vector<u8>* out, float t)
{
  // [Skies] A camera cut has no in-between: nothing to blend (at the display's rate, at every refresh)
  if (plan.cut)
  {
    s_arrays_blended = false;
    return false;
  }
  static ApplyDecisions d;
  if (d.version != plan.version || plan.version == 0)
  {
    d.version = plan.version;
    d.unchanged_load.resize(plan.loads.size());
    for (size_t k = 0; k < plan.loads.size(); ++k)
    {
      const Load& load = *plan.loads[k].first;
      d.unchanged_load[k] = UnchangedLoad(load, cur_frame.stream.data() + load.data_offset,
                                          prev_frame.stream.data() + plan.loads[k].second->data_offset);
    }
    // (a light's position and direction are carried by its object's or the camera's motion even when unchanged:
    // BlendLightVectors)
    for (const BlendPlan::Moved& move : plan.light_moves)
      if (move.index < d.unchanged_load.size())
        d.unchanged_load[move.index] = 0;
    // Draws turning round in one frame (Collapses) snap with their texture's group too. [Skies] Decided at the middle
    // (t = 0.5) for every t, as KeepMatrixScale, to the previous frame's places before the middle and the current
    // frame's after: at the display's rate the pictures stepped new -> shrunken -> new.
    static std::vector<u64> collapsing;
    static std::vector<BlendPlan::Trigger> collapse_triggers;
    collapse_triggers.clear();
    collapsing.clear();
    d.collapsed.assign(plan.prims.size(), 0);
    d.collapsed_count = 0;
    for (size_t i = 0; i < plan.prims.size(); ++i)
    {
      const BlendPlan::PrimPair& pair = plan.prims[i];
      if (!pair.check_collapse)
        continue;
      const Prim& prim = cur_frame.prims[pair.index];
      if (Collapses(cur_frame.stream.data() + prim.data_offset, prev_frame.stream.data() + pair.old->data_offset, prim,
                    0.5f))
      {
        d.collapsed[i] = 1;
        collapsing.push_back(prim.texture);
        collapse_triggers.push_back(MakeTrigger(cur_frame, prim));
        ++d.collapsed_count;
      }
    }
    std::sort(collapsing.begin(), collapsing.end());
    // (by_jump: a jumping draw's group, which shows the current frame at every t; else a turning one's)
    const auto group_snaps_texture = [&](u64 texture, bool by_jump) {
      return by_jump ? std::binary_search(plan.jumping_textures.begin(), plan.jumping_textures.end(), texture)
                     : std::binary_search(collapsing.begin(), collapsing.end(), texture);
    };
    // [Skies] Local snapping (issue #18): a trigger snaps the draws with its texture of the same object (the battle
    // transition task's shatter card stays whole), or, for draws of no object (task 0: the pyramid's ~140 flame quads,
    // their glows), only those near it. Snapping every flame on that picture drew them all a frame ahead.
    static const bool local_snap = [] {
      const char* env = std::getenv("SKIES_INTERP_LOCAL_SNAP");
      return !env || env[0] != '0';
    }();
    const auto group_snaps_prim = [&](const Prim& prim, bool by_jump) {
      if (!local_snap)
        return group_snaps_texture(prim.texture, by_jump);
      if (!group_snaps_texture(prim.texture, by_jump))
        return false;
      const BlendPlan::Trigger self = MakeTrigger(cur_frame, prim);
      const auto near = [&](const BlendPlan::Trigger& tr) {
        if (tr.texture != prim.texture)
          return false;
        if (tr.task != 0 || prim.task != 0)
          return tr.task == prim.task;
        const float dx = tr.at[0] - self.at[0], dy = tr.at[1] - self.at[1], dz = tr.at[2] - self.at[2];
        const float length = std::sqrt(tr.at[0] * tr.at[0] + tr.at[1] * tr.at[1] + tr.at[2] * tr.at[2]);
        const float radius = std::max(50.0f, 0.15f * length);
        return dx * dx + dy * dy + dz * dz <= radius * radius;
      };
      return by_jump ? std::any_of(plan.triggers.begin(), plan.triggers.end(), near)
                     : std::any_of(collapse_triggers.begin(), collapse_triggers.end(), near);
    };
    // [Skies] Which pairs blend (not jumping, turning round or snapped with their group); a turning one before the
    // middle is held (the previous frame's)
    d.blends.assign(plan.prims.size(), 0);
    d.turning.assign(plan.prims.size(), 0);
    for (size_t i = 0; i < plan.prims.size(); ++i)
    {
      const BlendPlan::PrimPair& pair = plan.prims[i];
      const Prim& prim = cur_frame.prims[pair.index];
      // (A letter's texture here is unit 0's, what was drawn before the text. A window's piece with that texture that
      // jumped held the letters within 50 units of it, and a row of a sliding menu fell apart: "Hp11/17 1117".)
      if (pair.whole)
      {
        d.blends[i] = 1;
        continue;
      }
      if (pair.jumps || group_snaps_prim(prim, true))
        continue;
      d.turning[i] = d.collapsed[i] || group_snaps_prim(prim, false);
      d.blends[i] = !d.turning[i];
    }
    // [Skies] Colours blend all or nothing per object (task; task 0, the 2D layers and other draws of no object, as
    // one): only when every draw of it with colours (direct, or read from an indexed colour array) has a same-texture
    // partner that blends (or is held, before the middle). A 2D screen fading in from black (the first battle's
    // results) had most of its tiles blended halfway dark and the rest, unpaired or snapped, at full brightness.
    d.colours_off_before.clear();
    d.colours_off_after.clear();
    if (ColourMask() & 12)
    {
      const auto indexed_colours = [&](const Prim& prim) {
        const Draw& draw = cur_frame.draws[prim.draw];
        for (u32 k = draw.arrays_begin; k < draw.arrays_end; ++k)
          if (cur_frame.array_copies[k].kind == 1)
            return true;
        return false;
      };
      static std::vector<u8> colour_partner;  // by cur_frame.prims index
      for (const bool before : {true, false})
      {
        colour_partner.assign(cur_frame.prims.size(), 0);
        for (size_t i = 0; i < plan.prims.size(); ++i)
        {
          const BlendPlan::PrimPair& pair = plan.prims[i];
          const Prim& prim = cur_frame.prims[pair.index];
          bool ok = (d.blends[i] || (d.turning[i] && before)) && (prim.texture == pair.old->texture || prim.letter != 0);
          for (int c = 0; c < 2 && ok; ++c)
            ok = prim.col_off[c] == 0xFF || (pair.old->col_off[c] == prim.col_off[c] && pair.old->col_fmt[c] == prim.col_fmt[c]);
          colour_partner[pair.index] = ok;
        }
        std::vector<u32>& off = before ? d.colours_off_before : d.colours_off_after;
        for (size_t i = 0; i < cur_frame.prims.size(); ++i)
        {
          const Prim& prim = cur_frame.prims[i];
          if (colour_partner[i])
            continue;
          const bool direct = ((ColourMask() & 4) && (prim.col_off[0] != 0xFF || prim.col_off[1] != 0xFF));
          if (direct || ((ColourMask() & 8) && indexed_colours(prim)))
            off.push_back(prim.task);
        }
        std::sort(off.begin(), off.end());
        off.erase(std::unique(off.begin(), off.end()), off.end());
      }
    }
    // What changed in each pair that can blend or be held: array copies, direct texture units, direct colours
    d.arrays.clear();
    d.texs.clear();
    d.ranges.assign(plan.prims.size(), {0, 0, 0, 0});
    d.colour_changed.assign(plan.prims.size(), 0);
    for (size_t i = 0; i < plan.prims.size(); ++i)
    {
      if (!d.blends[i] && !d.turning[i])
        continue;
      const BlendPlan::PrimPair& pair = plan.prims[i];
      const Prim& prim = cur_frame.prims[pair.index];
      const Prim& old = *pair.old;
      if (prim.texture != old.texture)
        continue;
      d.ranges[i][0] = static_cast<u32>(d.arrays.size());
      if (ColourMask() & 8)
        DecideArrays(cur_frame, prev_frame, prim, old, &d.arrays);
      d.ranges[i][1] = static_cast<u32>(d.arrays.size());
      d.ranges[i][2] = static_cast<u32>(d.texs.size());
      if (ColourMask() & 16)
        DecideDirectTexture(cur_frame, prev_frame, prim, old, &d.texs);
      d.ranges[i][3] = static_cast<u32>(d.texs.size());
      for (int c = 0; c < 2; ++c)
        if (prim.col_off[c] != 0xFF && old.col_off[c] == prim.col_off[c] && old.col_fmt[c] == prim.col_fmt[c])
        {
          // (a colour that didn't change blends to itself: the copy holds it)
          const u32 size = prim.col_fmt[c] == 0 || prim.col_fmt[c] == 3 ? 2u : prim.col_fmt[c] == 1 || prim.col_fmt[c] == 4 ? 3u : 4u;
          for (u32 v = 0; v < prim.num_vertices; ++v)
          {
            const u32 at = v * prim.vertex_size + prim.col_off[c];
            if (!SameBytes(cur_frame.stream.data() + prim.data_offset + at, prev_frame.stream.data() + old.data_offset + at, size))
            {
              d.colour_changed[i] |= static_cast<u8>(1 << c);
              break;
            }
          }
        }
    }
    d.moved_by_jump.assign(plan.moved.size(), 0);
    d.moved_turning.assign(plan.moved.size(), 0);
    for (size_t m = 0; m < plan.moved.size(); ++m)
    {
      const Prim& prim = cur_frame.prims[plan.moved[m].index];
      d.moved_by_jump[m] = group_snaps_prim(prim, true);
      d.moved_turning[m] = group_snaps_prim(prim, false);
    }
  }
  s_stat_collapsed += d.collapsed_count;

  out->assign(cur_frame.stream.begin(), cur_frame.stream.end());
  s_arrays_blended = false;
  s_copy_blended.assign(cur_frame.array_copies.size(), 0);
  size_t paired = 0;
  // [Skies] A fast camera turn: a point between its two places in the world, seen from the camera its part of the way back
  const std::array<double, 12> part = plan.turn.on ? TurnPart(plan.turn, 1.0 - t) : std::array<double, 12>{};
  const auto seen = [&](const std::array<double, 3>& w) -> std::array<double, 3> {
    return {part[0] * w[0] + part[1] * w[1] + part[2] * w[2] + part[3], part[4] * w[0] + part[5] * w[1] + part[6] * w[2] + part[7],
            part[8] * w[0] + part[9] * w[1] + part[10] * w[2] + part[11]};
  };
  const auto between = [&](const std::array<double, 3>& c, const std::array<double, 3>& p, double way) -> std::array<double, 3> {
    const std::array<double, 3> f = TurnForward(plan.turn, p);
    return seen({f[0] + (c[0] - f[0]) * way, f[1] + (c[1] - f[1]) * way, f[2] + (c[2] - f[2]) * way});
  };
  std::vector<u8> turned_matrix;
  auto light_move = plan.light_moves.begin();
  for (size_t li = 0; li < plan.loads.size(); ++li)
  {
    const u32 pair_index = static_cast<u32>(li);
    const Load& load = *plan.loads[li].first;
    const u8* cur = cur_frame.stream.data() + load.data_offset;
    const u8* prev = prev_frame.stream.data() + plan.loads[li].second->data_offset;
    paired += IsColourLoad(load.address, load.count) ? 0 : 1;
    if (d.unchanged_load[li])
      continue;
    const bool turned = plan.turn.on && plan.turn_loads[li] != 0;
    if (turned)
    {
      // (the previous matrices in the current view)
      turned_matrix.assign(prev, prev + load.count * 4);
      for (u32 m = 0; m < load.count; m += 12)
        for (u32 col = 0; col < 4; ++col)
        {
          const u8* q = prev + (m + col) * 4;
          std::array<double, 3> f = {ReadFloat(q), ReadFloat(q + 16), ReadFloat(q + 32)};
          if (col < 3)
            for (u32 k = 0; k < 3; ++k)
              f[k] += plan.turn.move[k];  // (a direction: turned only)
          f = TurnForward(plan.turn, f);
          for (u32 k = 0; k < 3; ++k)
            WriteFloat(turned_matrix.data() + (m + col + k * 4) * 4, static_cast<float>(f[k]));
        }
      prev = turned_matrix.data();
    }
    for (u32 i = 0; i < load.count; ++i)
    {
      // The projection type (the word after the six parameters) isn't a float.
      if (load.address + i >= XFMEM_SETPROJECTION + 6)
        continue;
      const Word kind = WordKind(load.address + i);
      if (kind == Word::Keep || LightVectorWord(load.address + i))
        continue;
      if (kind == Word::Colour)
      {
        for (int k = 0; k < 4; ++k)
          out->data()[load.data_offset + i * 4 + k] = BlendByte(prev[i * 4 + k], cur[i * 4 + k], t);
        continue;
      }
      const float c = ReadFloat(cur + i * 4), p = ReadFloat(prev + i * 4);
      WriteFloat(out->data() + load.data_offset + i * 4, p + (c - p) * t);
    }
    KeepMatrixScale(load, cur, prev, t, out->data() + load.data_offset);
    for (u32 m = 0; turned && m < load.count; m += 12)
      for (u32 col = 0; col < 4; ++col)
      {
        u8* q = out->data() + load.data_offset + (m + col) * 4;
        std::array<double, 3> w = seen({ReadFloat(q), ReadFloat(q + 16), ReadFloat(q + 32)});
        for (u32 k = 0; k < 3; ++k)
          WriteFloat(q + k * 16, static_cast<float>(w[k] - (col < 3 ? part[k * 4 + 3] : 0.0)));
      }
    while (light_move != plan.light_moves.end() && light_move->index < pair_index)
      ++light_move;
    if (light_move != plan.light_moves.end() && light_move->index == pair_index)
      BlendLightVectors(load, cur, prev, *light_move, t, out->data() + load.data_offset);
  }
  // (a new section stands still in the world: only the camera's part of the way back)
  if (plan.turn.on)
    for (const u32 i : plan.turn_new)
    {
      const u32 at = cur_frame.loads[i].data_offset;
      for (u32 col = 0; col < 4; ++col)
      {
        const u8* q = cur_frame.stream.data() + at + col * 4;
        const std::array<double, 3> w = seen({ReadFloat(q), ReadFloat(q + 16), ReadFloat(q + 32)});
        for (u32 k = 0; k < 3; ++k)
          WriteFloat(out->data() + at + (col + k * 4) * 4, static_cast<float>(w[k] - (col < 3 ? part[k * 4 + 3] : 0.0)));
      }
    }
  const std::vector<u32>& colours_off = t < 0.5f ? d.colours_off_before : d.colours_off_after;
  for (size_t i = 0; i < plan.prims.size(); ++i)
  {
    const BlendPlan::PrimPair& pair = plan.prims[i];
    const Prim& prim = cur_frame.prims[pair.index];
    const Prim& old = *pair.old;
    // (a turning draw before the middle is held whole: its positions, colours and texture coordinates, direct and from
    // the arrays, the previous frame's, as a blend at t = 0)
    const bool hold = d.turning[i] && t < 0.5f;
    if (!d.blends[i] && !hold)
      continue;
    if (!hold)
      ++paired, ++s_stat_prims_blended;
    const float tb = hold ? 0.0f : t;
    const bool colours = !std::binary_search(colours_off.begin(), colours_off.end(), prim.task);
    s_stat_colours_held += colours ? 0 : 1;
    const std::array<u32, 4>& r = d.ranges[i];
    if ((ColourMask() & 8) && prim.texture == old.texture)
      BlendArrays(cur_frame, prev_frame, prim, old, tb, colours, d.arrays.data() + r[0], d.arrays.data() + r[1]);
    if ((ColourMask() & 16) && prim.texture == old.texture)
      BlendDirectTexture(cur_frame, prev_frame, prim, old, out->data(), tb, d.texs.data() + r[2], d.texs.data() + r[3]);
    if ((ColourMask() & 4) && prim.texture == old.texture && colours)
      for (int c = 0; c < 2; ++c)
        if ((d.colour_changed[i] >> c) & 1)
        {
          const u32 size = prim.col_fmt[c] == 0 || prim.col_fmt[c] == 3 ? 2u : prim.col_fmt[c] == 1 || prim.col_fmt[c] == 4 ? 3u : 4u;
          for (u32 v = 0; v < prim.num_vertices; ++v)
          {
            const u32 at = v * prim.vertex_size + prim.col_off[c];
            const u8* cur = cur_frame.stream.data() + prim.data_offset + at;
            const u8* prev = prev_frame.stream.data() + old.data_offset + at;
            if (!SameBytes(cur, prev, size))
              BlendVertexColour(prim.col_fmt[c], cur, prev, out->data() + prim.data_offset + at, tb);
          }
        }
    if (plan.turn.on && plan.turn_prims[i] != 0)
    {
      const auto place = [&](const Frame& frame, u32 first, u32 v) -> std::array<double, 3> {
        const u8* q = frame.stream.data() + first + v * prim.vertex_size + prim.pos_offset;
        return {ReadFloat(q), ReadFloat(q + 4), ReadFloat(q + 8)};
      };
      std::array<double, 3> shift{};
      const bool facing = plan.turn_prims[i] == 2;
      if (facing)
      {
        std::array<double, 3> c{}, p{};
        for (u32 v = 0; v < prim.num_vertices; ++v)
        {
          const std::array<double, 3> cv = place(cur_frame, prim.data_offset, v), pv = place(prev_frame, old.data_offset, v);
          for (u32 k = 0; k < 3; ++k)
            c[k] += cv[k] / prim.num_vertices, p[k] += pv[k] / prim.num_vertices;
        }
        const std::array<double, 3> b = between(c, p, tb);
        for (u32 k = 0; k < 3; ++k)
          shift[k] = b[k] - c[k];
      }
      for (u32 v = 0; v < prim.num_vertices; ++v)
      {
        const std::array<double, 3> c = place(cur_frame, prim.data_offset, v);
        const std::array<double, 3> b = facing ? std::array<double, 3>{c[0] + shift[0], c[1] + shift[1], c[2] + shift[2]}
                                               : between(c, place(prev_frame, old.data_offset, v), tb);
        u8* dst = out->data() + prim.data_offset + v * prim.vertex_size + prim.pos_offset;
        for (u32 k = 0; k < 3; ++k)
          WriteFloat(dst + k * 4, static_cast<float>(b[k]));
      }
      continue;
    }
    // [Skies] A flat draw's depth is only its order. The camp menu's lists swap theirs at a tab change (hidden behind a
    // blank window, open before it): halfway both lay behind the window, one in-between showed an empty list. So the depth
    // is the current frame's. SKIES_INTERP_FLAT_DEPTH=1: blended, as before (to compare).
    static const bool blends_depth = [] {
      const char* env = std::getenv("SKIES_INTERP_FLAT_DEPTH");
      return env && env[0] == '1';
    }();
    const bool order = prim.on_screen && old.on_screen && !blends_depth;
    for (u32 v = 0; v < prim.num_vertices; ++v)
    {
      const u32 at = v * prim.vertex_size + prim.pos_offset;
      const u8* cur = cur_frame.stream.data() + prim.data_offset + at;
      const u8* prev = prev_frame.stream.data() + old.data_offset + at;
      u8* dst = out->data() + prim.data_offset + at;
      if (prim.pos_format == FORMAT_FLOAT)
      {
        for (u32 k = 0; k < prim.pos_count; ++k)
        {
          const float c = ReadFloat(cur + k * 4), p = ReadFloat(prev + k * 4);
          WriteFloat(dst + k * 4, k == 2 && order ? c : p + (c - p) * tb);
        }
      }
      else if (prim.pos_format == FORMAT_SHORT || prim.pos_format == FORMAT_USHORT)
      {
        const bool is_signed = prim.pos_format == FORMAT_SHORT;
        for (u32 k = 0; k < prim.pos_count; ++k)
        {
          const u32 cu = BE16(cur + k * 2), pu = BE16(prev + k * 2);
          const float c = is_signed ? static_cast<s16>(cu) : static_cast<float>(cu);
          const float pf = is_signed ? static_cast<s16>(pu) : static_cast<float>(pu);
          const s32 value = static_cast<s32>(std::lround(pf + (c - pf) * tb));
          dst[k * 2] = static_cast<u8>(value >> 8);
          dst[k * 2 + 1] = static_cast<u8>(value);
        }
      }
      else
      {
        const bool is_signed = prim.pos_format == FORMAT_BYTE;
        for (u32 k = 0; k < prim.pos_count; ++k)
        {
          const float c = is_signed ? static_cast<s8>(cur[k]) : static_cast<float>(cur[k]);
          const float pf = is_signed ? static_cast<s8>(prev[k]) : static_cast<float>(prev[k]);
          dst[k] = static_cast<u8>(static_cast<s32>(std::lround(pf + (c - pf) * tb)));
        }
      }
    }
  }
  u32 newcomers_drawn = 0, newcomers_held = 0;
  for (size_t m = 0; m < plan.moved.size(); ++m)
  {
    const BlendPlan::Moved& move = plan.moved[m];
    const Prim& prim = cur_frame.prims[move.index];
    // (snapped with a turning draw's group: the motion's previous places before the middle, the current ones after)
    const bool turning_group = d.moved_turning[m];
    if (move.newcomer)
      ++(d.moved_by_jump[m] || (turning_group && t >= 0.5f) ? newcomers_held : newcomers_drawn);
    if (d.moved_by_jump[m] || (turning_group && t >= 0.5f))
      continue;
    ++s_stat_moved;
    const float tt = turning_group ? 0.0f : t;
    for (u32 v = 0; v < prim.num_vertices; ++v)
    {
      const u32 at = prim.data_offset + v * prim.vertex_size + prim.pos_offset;
      const float c[3] = {ReadFloat(cur_frame.stream.data() + at), ReadFloat(cur_frame.stream.data() + at + 4),
                          ReadFloat(cur_frame.stream.data() + at + 8)};
      const std::array<float, 3> p = MoveBack(move, c);
      if (plan.turn.on && plan.turn_moved[m] != 0)
      {
        const std::array<double, 3> b = between({c[0], c[1], c[2]}, {p[0], p[1], p[2]}, tt);
        for (u32 k = 0; k < 3; ++k)
          WriteFloat(out->data() + at + k * 4, static_cast<float>(b[k]));
        continue;
      }
      for (u32 k = 0; k < 3; ++k)
        WriteFloat(out->data() + at + k * 4, p[k] + (c[k] - p[k]) * tt);
    }
  }
  for (size_t i = 0; i < plan.pose.size(); ++i)
  {
    const Prim& prim = cur_frame.prims[plan.pose[i]];
    const Prim* old = plan.pose_from.empty() ? nullptr : plan.pose_from[i];
    for (u32 v = 0; v < prim.num_vertices; ++v)
    {
      const u32 at = prim.data_offset + v * prim.vertex_size + prim.pos_offset;
      const u8* q = cur_frame.stream.data() + at;
      std::array<double, 3> c{ReadFloat(q), ReadFloat(q + 4), ReadFloat(q + 8)};
      std::array<double, 3> pos;
      if (old)
      {
        const u8* p = prev_frame.stream.data() + old->data_offset + v * old->vertex_size + old->pos_offset;
        pos = between(c, {ReadFloat(p), ReadFloat(p + 4), ReadFloat(p + 8)}, t);
        // The normal is also in view space. Keep the lighting with the moving limb.
        if (prim.normal_xyz && old->normal_xyz && t < 1)
        {
          std::array<double, 3> n{};
          double length2 = 0;
          for (u32 k = 0; k < 3; ++k)
          {
            const u32 off = 12 + k * 4;
            n[k] = std::lerp(ReadFloat(p + off), ReadFloat(q + off), t);
            length2 += n[k] * n[k];
          }
          if (length2 > 1e-6)
          {
            const double scale = t == 0 ? 1.0 : 1.0 / std::sqrt(length2);
            for (u32 k = 0; k < 3; ++k)
              WriteFloat(out->data() + at + 12 + k * 4, static_cast<float>(n[k] * scale));
          }
        }
      }
      else
      {
        if (!plan.pose_from.empty())
          for (u32 k = 0; k < 3; ++k)
            c[k] += plan.pose_shift[k] * (1.0 - t);
        pos = seen(c);
      }
      for (u32 k = 0; k < 3; ++k)
        WriteFloat(out->data() + at + k * 4, static_cast<float>(pos[k]));
    }
  }

  if (StrictTest())
  {
    // A new position or texture matrix zeroed (its draws collapse to a point); a new draw's vertices all at its first
    for (const u32 i : plan.new_loads)
    {
      const Load& load = cur_frame.loads[i];
      if ((load.count == 12 || load.count == 9) && IdentityMatrix(cur_frame.stream.data() + load.data_offset, load.count))
        continue;  // used by the draws after it too: their own positions hide new ones
      if (load.address < XFMEM_POSMATRICES_END)
        for (u32 w = 0; w < load.count && load.address + w < XFMEM_POSMATRICES_END; ++w)
          WriteFloat(out->data() + load.data_offset + w * 4, 0.0f);
    }
    for (const u32 i : plan.new_prims)
    {
      const Prim& prim = cur_frame.prims[i];
      const u32 size = prim.pos_format == FORMAT_FLOAT ? 4u : (prim.pos_format >= FORMAT_USHORT ? 2u : 1u);
      const u8* first = out->data() + prim.data_offset + prim.pos_offset;
      for (u32 v = 1; v < prim.num_vertices; ++v)
        std::memmove(out->data() + prim.data_offset + v * prim.vertex_size + prim.pos_offset, first, size * prim.pos_count);
    }
  }
  // At least half have a partner: of this picture's, or of those of the picture before. In a smooth camera move a large object
  // comes into the picture (a ship's deck, 792 of 1031 draws), and all that was there before still moves on. Not when next to
  // nothing was there (a sixth): a scene that comes out of the black.
  static const bool grown = [] {
    const char* v = std::getenv("SKIES_INTERP_GROWN");
    return !v || v[0] != '0';
  }();
  const bool enough = plan.total != 0 && (paired * 2 >= plan.total || (grown && paired * 6 >= plan.total && paired * 2 >= plan.before));
  static const bool cut_log = std::getenv("SKIES_INTERP_CUT_LOG") != nullptr;
  if (cut_log && !enough)
    Log("[cutlog] %llu no in-between: %zu of %zu draws paired, %zu before\n", static_cast<unsigned long long>(cur_frame.serial),
        static_cast<size_t>(paired), static_cast<size_t>(plan.total), static_cast<size_t>(plan.before));
  if (cut_log && enough && paired * 2 < plan.total)
    Log("[cutlog] %llu grown: %zu of %zu draws paired, %zu before%s\n", static_cast<unsigned long long>(cur_frame.serial),
        static_cast<size_t>(paired), static_cast<size_t>(plan.total), static_cast<size_t>(plan.before), plan.cut ? " (cut)" : "");
  if (enough && !plan.cut)
    s_newcomers_drawn += newcomers_drawn, s_newcomers_held += newcomers_held;
  return enough && !plan.cut;
}

// [Skies] What the battle's own camera has just done for the next picture. Its view stands in the second place of the
// camera block (+0x44; an attack's or spell's in the first, +0x40, goes before it), and behind the view a pointer to its
// notes: what it is busy with, the fighter, the angle around it, the steps left of a glide and where it is in its work.
// The same offsets on the three discs.
OrderStep NextOrderStep(const TuningDisc* disc)
{
  struct Notes
  {
    u32 at = 0;
    int busy = 0, fighter = 0, stage = 0, steps_left = 0;
    float around = 0.0f;
    bool due = false;  // the next step puts it somewhere else
  };
  constexpr int ORDERS = 1;                                             // busy with
  constexpr int GLIDE_ONE = 2, GLIDE_ALL = 3, AT_ONE = 4, AT_ALL = 5;  // the stages of that
  constexpr float FASTEST = 10.0f;  // degrees: by stick or trigger at most 8.5 a step, more is the reset (L and R)
  static Notes s_last;
  const Notes last = std::exchange(s_last, Notes{});
  const auto in_ram = [](u32 at) { return at >= 0x80003000u && at < 0x817FFF00u && at % 4 == 0; };
  const u32 view = Read32(disc->battle_camera + 0x44);
  const u32 at = in_ram(view) ? Read32(view + 0x6C) : 0;
  if (!in_ram(at))
    return OrderStep::None;
  Notes now;
  const u32 head = Read32(at);
  now.at = at;
  now.busy = static_cast<s8>(head >> 24);
  now.fighter = static_cast<s16>(head & 0xFFFF);
  now.around = std::bit_cast<float>(Read32(at + 0x08));
  now.steps_left = static_cast<s16>(Read32(at + 0x2C) >> 16);
  now.stage = static_cast<s16>(Read32(at + 0x30) >> 16);
  const auto glides = [](const Notes& n) { return n.busy == ORDERS && (n.stage == GLIDE_ONE || n.stage == GLIDE_ALL); };
  OrderStep step = OrderStep::None;
  if (glides(now))
  {
    // (A goes to the end at once: none left, and more than one before)
    const bool last_step = last.at == at && glides(last) && last.steps_left <= 1;
    step = now.steps_left > 0 || last_step ? OrderStep::Glides : OrderStep::Jumps;
    now.due = last.at == at && glides(last) && (last.due || now.fighter != last.fighter);
  }
  else if (last.at != at)
  {
    // (a new fight)
  }
  else if (now.busy == ORDERS && last.busy == ORDERS)
  {
    const float turned = std::fabs(std::remainder(now.around - last.around, 360.0f));
    if (last.due || (now.stage == AT_ONE && now.fighter != last.fighter) || (now.stage == last.stage && turned > FASTEST))
      step = OrderStep::Jumps;
    now.due = now.stage == AT_ONE && last.stage == AT_ALL;  // back from the view of all, without a glide
  }
  else if (now.busy != last.busy || now.stage != last.stage)
    step = OrderStep::Jumps;
  s_last = now;
  return Read32(disc->battle_camera + 0x40) == 0 ? step : OrderStep::None;
}

// [Skies] The camera the game drew this picture with: the field's (towns, dungeons, cutscenes, ship battles, world map) or
// the battle's
void NoteCamera(Frame* frame)
{
  static u32 s_next_shot = 0;  // read at a picture's end, the battle's camera in charge is the next picture's
  static OrderStep s_next_order = OrderStep::None;  // and so are its notes
  const TuningDisc* disc = FindTuningDisc(ModuleGameId());
  if (!disc)
    return;
  const auto read = [](u32 address) { return std::bit_cast<float>(Read32(address)); };
  const u32 game = Read32(disc->mode);
  u32 eye = 0;
  if (game == 6)
  {
    const u32 mode = Read32(disc->camera);
    if (mode < 2 || mode > 10)
      return;
    eye = disc->camera + 0x10;
    const double turn = 6.283185307179586 / 65536.0, p = (Read32(disc->camera + 0x1C) & 0xFFFF) * turn,
                 y = (Read32(disc->camera + 0x20) & 0xFFFF) * turn;
    frame->look[0] = std::sin(y) * std::cos(p), frame->look[1] = std::sin(p), frame->look[2] = std::cos(y) * std::cos(p);
  }
  else if (game == 7)
  {
    const u32 state = Read32(disc->battle_state);
    frame->shot = s_next_shot;
    s_next_shot = Read32(disc->battle_camera + 0x40);
    frame->order = std::exchange(s_next_order, NextOrderStep(disc));
    if (state < 4 || state > 7)
      return;
    // Capture the actor function while the game is in its opening phase.
    if (Read32(disc->phase) == 0)
      frame->entry_task = BattleEntryActor(disc);
    eye = disc->battle_camera + 0x4C;
    for (u32 k = 0; k < 3; ++k)
      frame->look[k] = read(disc->battle_camera + 0x20 + 4 * k);
    const double length = std::sqrt(frame->look[0] * frame->look[0] + frame->look[1] * frame->look[1] + frame->look[2] * frame->look[2]);
    if (!(length > 0.9 && length < 1.1))
      return;
    for (double& v : frame->look)
      v /= length;
  }
  else
    return;
  for (u32 k = 0; k < 3; ++k)
  {
    frame->eye[k] = read(eye + 4 * k);
    if (!std::isfinite(frame->eye[k]))
      return;
  }
  frame->camera_mode = game;
  // Same patch marker and last field camera command as HeldCut in video.cpp.
  frame->grendel_shot = game == 6 && Read32(disc->map) == 215 &&
      Read32(0x80002A00) == 0x57534346 && Read32(0x80002BE0) == 0xAE916B93;
  // The world map's follow camera (camera.c's too): the manager copies the eye from the field camera's object, and the ship
  // stands 0x58 before it there
  constexpr u32 WORLD_MAP = 0x63, FOLLOWS = 2;
  if (const u32 from = Read32(disc->camera + 8);
      game == 6 && Read32(disc->map) == WORLD_MAP && Read32(disc->camera) == FOLLOWS && from >= 0x80003058u && from < 0x817FFF00u && from % 4 == 0)
  {
    frame->around = true;
    for (u32 k = 0; k < 3; ++k)
      frame->pivot[k] = read(from - 0x58 + 4 * k), frame->around &= std::isfinite(frame->pivot[k]);
  }
  const u32 view = game == 7 ? disc->battle_camera : Read32(disc->view_pointer);
  if (view < 0x80003000u || view >= 0x817FFF00u || view % 4)
    return;
  for (u32 k = 0; k < 12; ++k)
    frame->view[k] = read(view + 4 * k);
  // (three rows of length 1 at right angles, or it isn't a view)
  bool good = true;
  for (u32 a = 0; a < 3; ++a)
    for (u32 b = a; b < 3; ++b)
    {
      const double* x = frame->view + a * 4;
      const double* y = frame->view + b * 4;
      good &= std::fabs(x[0] * y[0] + x[1] * y[1] + x[2] * y[2] - (a == b ? 1.0 : 0.0)) < 0.001;
    }
  frame->view_known = good && std::isfinite(frame->view[3] + frame->view[7] + frame->view[11]);
}

double s_plan_ms = 0.0;  // the last blend's BuildPlan (SKIES_LATE_TRACE)

bool BuildBlendedStream(const Frame& cur_frame, const Frame& prev_frame, std::vector<u8>* out, float t)
{
  static BlendPlan plan;
  s_plan_ms = 0.0;
  if (plan.cur_serial != cur_frame.serial || plan.prev_serial != prev_frame.serial || cur_frame.serial == 0)
  {
    const auto t0 = Clock::now();
    BuildPlan(cur_frame, prev_frame, &plan);
    s_plan_ms = Ms(t0);
    plan.cur_serial = cur_frame.serial;
    plan.prev_serial = prev_frame.serial;
  }
  return ApplyPlan(cur_frame, prev_frame, plan, out, t);
}


// ---- recording -----------------------------------------------------------------------------------

u32 ComponentSize(u32 format)
{
  return format <= FORMAT_BYTE ? 1 : format <= FORMAT_SHORT ? 2 : 4;
}

// An XF load, immediate or turned into one, at the stream's end (its data after the 5-byte header).
void NoteXF(u16 address, u8 count)
{
  bool relevant = false;
  for (u32 i = 0; i < count && !relevant; ++i)
    relevant = IsMatrixOrProjection(address + i) ||
               (((address + i >= XFMEM_LIGHTS && address + i < XFMEM_LIGHTS_END && (ColourMask() & 1)) ||
                 (address + i >= XFMEM_AMBIENT0 && address + i <= XFMEM_MATERIAL1 && (ColourMask() & 2))) &&
                WordKind(address + i) != Word::Keep);
  if (!relevant)
    return;
  s_unkeyed.push_back(s_current->loads.size());
  s_current->loads.push_back(Load{static_cast<u32>(s_current->stream.size() + 5), address, count, 0});
}

// [Skies] Which letter a draw shows (Prim::letter), 0 if it isn't one. TextDrawGlyph fills one of 512 pictures of 24x24 I4
// in turn, binds it to texture unit 7 and draws one quad. The place in the ring says nothing, so it is the picture itself
// (288 bytes, a letter's are there before its quad) and the corner's texture coordinate (two letters share a picture).
u64 NoteLetter(const Prim& prim, const u8* vertex)
{
  const u32* bp = DffBp();
  const Prim::TexAttr& tex = prim.tex[0];
  if (!PairsText() || !prim.on_screen || prim.num_vertices != 4 || prim.pos_format != FORMAT_FLOAT || prim.pos_count != 3 ||
      tex.off == 0xFF || tex.format != FORMAT_FLOAT || tex.elems != 2 || (bp[0x28] & 7) != 7 ||
      (bp[0xAB] & 0xFFFFFF) != (23u | (23u << 10)))
    return 0;
  const u8* picture = RamPtr((bp[0xB7] & 0xFFFFFF) << 5, 0x120);
  if (!picture)
    return 0;
  u64 name = 0;
  for (u32 at = 0; at < 0x120; at += 8)
  {
    u64 word;
    std::memcpy(&word, picture + at, 8);
    name = (std::rotl(name, 5) ^ word) * 0x9E3779B97F4A7C15u;
  }
  name = (name ^ BE32(vertex + tex.off)) * 0x9E3779B97F4A7C15u;
  return name | 1;
}

// A draw: its key, its direct positions, and the arrays it reads by index (copied: the replay
// would otherwise read RAM the game changed, as the Dolphin build's RecordArrays).
void NoteDraw(const u8* p, u32 len)
{
  Frame& frame = *s_current;
  const u32* cp = DffCp();
  const u32 vat = p[0] & 7;
  const u16 num_vertices = BE16(p + 1);
  const u8* vertex_data = p + 3;
  const u32 size = len - 3;
  const u32 vcd_lo = cp[0x50], vcd_hi = cp[0x60];
  const u32 va = cp[0x70 + vat], vb = cp[0x80 + vat], vc = cp[0x90 + vat];
  const u32 texture = DffBp()[0x94] & 0xFFFFFF;  // texture unit 0's image address (TX_SETIMAGE3)
  const u64 key = (u64{vat} << 56) ^ (u64{num_vertices} << 32) ^ (u64{size} << 8) ^ (u64{texture} << 20);

  // The attributes in vertex order: their CP array, how they're sent (0 not, 1 direct, 2 index8,
  // 3 index16), their direct size, the bytes one index reads, and indices per vertex.
  struct Indexed
  {
    u8 array;
    u32 offset;
    u8 index_size;
    u8 count;
    u32 span;
  };
  std::array<Indexed, 12> indexed;
  size_t n = 0;
  u32 offset = (vcd_lo & 1) ? 1 : 0;
  for (u32 i = 0; i < 8; ++i)
    offset += (vcd_lo >> (1 + i)) & 1;
  const u8 pos_offset = static_cast<u8>(offset);
  u8 direct_at[12];
  std::memset(direct_at, 0xFF, sizeof direct_at);
  const auto add = [&](u8 array, u32 type, u32 direct, u32 span, u8 count) {
    if (type == 1)
      direct_at[array] = static_cast<u8>(std::min(offset, 0xFEu));
    if (type >= 2)
    {
      indexed[n++] = Indexed{array, offset, static_cast<u8>(type == 3 ? 2 : 1), count, span};
      offset += (type == 3 ? 2 : 1) * count;
    }
    else if (type == 1)
    {
      offset += direct;
    }
  };
  const u32 pos_type = (vcd_lo >> 9) & 3;
  const u32 pos_format = (va >> 1) & 7;
  const u32 pos_count = (va & 1) ? 3 : 2;
  add(0, pos_type, pos_count * ComponentSize(pos_format), pos_count * ComponentSize(pos_format), 1);
  const u32 nrm_type = (vcd_lo >> 11) & 3;
  const bool nbt = (va >> 9) & 1;
  const u32 nrm_size = ComponentSize((va >> 10) & 7);
  const bool index3 = nbt && (va >> 31);
  add(1, nrm_type, (nbt ? 9 : 3) * nrm_size, 9 * nrm_size, index3 ? 3 : 1);
  static constexpr u32 COLOR_SIZE[8] = {2, 3, 4, 2, 3, 4, 4, 4};
  add(2, (vcd_lo >> 13) & 3, COLOR_SIZE[(va >> 14) & 7], COLOR_SIZE[(va >> 14) & 7], 1);
  add(3, (vcd_lo >> 15) & 3, COLOR_SIZE[(va >> 18) & 7], COLOR_SIZE[(va >> 18) & 7], 1);
  const u32 tex_elems[8] = {(va >> 21) & 1, vb & 1, (vb >> 9) & 1, (vb >> 18) & 1,
                            (vb >> 27) & 1, (vc >> 5) & 1, (vc >> 14) & 1, (vc >> 23) & 1};
  const u32 tex_fmt[8] = {(va >> 22) & 7, (vb >> 1) & 7, (vb >> 10) & 7, (vb >> 19) & 7,
                          (vb >> 28) & 7, (vc >> 6) & 7, (vc >> 15) & 7, (vc >> 24) & 7};
  for (u32 i = 0; i < 8; ++i)
  {
    const u32 bytes = (tex_elems[i] ? 2 : 1) * ComponentSize(tex_fmt[i]);
    add(static_cast<u8>(4 + i), (vcd_hi >> (2 * i)) & 3, bytes, bytes, 1);
  }

  Draw draw{static_cast<u32>(frame.stream.size()), len, static_cast<u32>(frame.array_copies.size()), 0};
  const u32 draw_index = static_cast<u32>(frame.draws.size());
  const auto from_ram = [&](u8 array) { frame.ram_arrays.push_back({draw_index, array, cp[0xA0 + array]}); };
  // A layout that doesn't add up means a format read differently here: leave the draw alone.
  if (num_vertices != 0 && offset * num_vertices == size)
  {
    for (size_t c = 0; c < n; ++c)
    {
      const Indexed& item = indexed[c];
      const u32 all_ones = item.index_size == 1 ? 0xFFu : 0xFFFFu;
      u32 lo_index = all_ones, hi_index = 0;
      bool skip_index = false;
      for (u32 v = 0; v < num_vertices; ++v)
      {
        const u8* q = vertex_data + v * offset + item.offset;
        for (u32 k = 0; k < item.count; ++k)
        {
          const u32 index = item.index_size == 1 ? q[k] : BE16(q + 2 * k);
          skip_index = skip_index || index == all_ones;
          lo_index = std::min(lo_index, index);
          hi_index = std::max(hi_index, index);
        }
      }
      // The loader reads a skipped position too, outside any range worth copying: leave that
      // array in RAM for this draw.
      if (skip_index && item.array == 0)
      {
        from_ram(item.array);
        continue;
      }
      const u32 stride = cp[0xB0 + item.array] & 0xFF;
      const u32 lo = lo_index * stride;
      const u32 bytes = (hi_index - lo_index) * stride + item.span;
      const u32 base = cp[0xA0 + item.array];
      const u8* data = bytes > 1024 * 1024 ? nullptr : RamPtr(base + lo, bytes);
      if (!data)
      {
        from_ram(item.array);
        continue;
      }
      frame.array_copies.push_back(
          ArrayCopy{item.array, static_cast<u32>(frame.array_data.size()), lo, bytes, base});
      {
        ArrayCopy& added = frame.array_copies.back();
        added.idx_off = static_cast<u8>(item.offset);
        added.idx_size = item.index_size;
        added.stride = stride;
        if (item.array == 2 || item.array == 3)
        {
          added.kind = item.count == 1 ? 1 : 0;
          added.colour_format = static_cast<u8>((va >> (item.array == 2 ? 14 : 18)) & 7);
        }
        else if (item.array >= 4 && item.array != 8 && item.count == 1)
        {
          // The VAT's fraction bits of each coordinate (texture 4's straddle two words: left alone)
          static constexpr u32 SHIFT_AT[8] = {25, 4, 13, 22, 0, 9, 18, 27};
          const u32 unit = item.array - 4;
          const u32 word = unit == 0 ? va : unit < 4 ? vb : vc;
          added.kind = 2;
          added.elems = tex_elems[unit] ? 2 : 1;
          added.tex_format = static_cast<u8>(tex_fmt[unit]);
          added.frac = static_cast<u8>(tex_fmt[unit] == FORMAT_FLOAT ? 0 : (word >> SHIFT_AT[unit]) & 31);
        }
      }
      frame.array_data.insert(frame.array_data.end(), data, data + bytes);
    }
  }
  else
  {
    for (size_t c = 0; c < n; ++c)
      from_ram(indexed[c].array);
  }
  draw.arrays_end = static_cast<u32>(frame.array_copies.size());
  frame.draws.push_back(draw);

  if (pos_type == 1 && num_vertices != 0)
  {
    const InterpObject& object = s_in_dl ? s_dl_task : s_top_task;
    const u32 task = PairName(object);
    const u32 ordinal = !task ? 0u : s_in_dl ? 0x80000000u | (s_dl_block << 12) | (s_dl_draw & 0xFFFu) : s_task_draws[task]++;
    s_dl_draw += s_in_dl ? 1 : 0;
    frame.prims.push_back(Prim{static_cast<u32>(frame.stream.size() + 3), num_vertices,
                               static_cast<u16>(size / num_vertices), pos_offset,
                               static_cast<u8>(pos_format), static_cast<u8>(pos_count), key, texture,
                               task, task ? Read32(object.task) : 0u, ordinal});
    frame.prims.back().draw = static_cast<u32>(frame.draws.size() - 1);
    frame.prims.back().normal_xyz = nrm_type == 1 && !nbt && ((va >> 10) & 7) == FORMAT_FLOAT &&
        direct_at[1] == pos_offset + 12 && size / num_vertices >= pos_offset + 24u;
    frame.prims.back().part = object.part;
    frame.prims.back().model = object.model;
    if (!s_in_dl && task != 0 && object.corners != 0)
    {
      if (frame.shapes.empty())
        s_shapes.clear(), s_shape_name = 0;
      if (const u64 name = (u64{task} << 32) | object.corners; name != s_shape_name)
      {
        const auto [at, first] = s_shapes.try_emplace(name, static_cast<u32>(frame.shapes.size()));
        if (first)
          frame.shapes.push_back({task, object.corners, object.corners_sent});
        s_shape_name = name;
        s_shape_at = at->second;
      }
      Frame::Shape& shape = frame.shapes[s_shape_at];
      shape.repeated |= shape.sent != object.corners_sent;
      frame.prims.back().shape = s_shape_at + 1;
      frame.prims.back().shape_strip = shape.strips++;
    }
    frame.prims.back().on_screen = DffXfRegs()[0x26] != 0;
    if (NewcomersMode() != 0 && !(vcd_lo & 1) && DffXfRegs()[0x26] == 0)
    {
      // (the position matrix of the draw: CP 0x30's low six bits, in rows of four words)
      const u32 at = (cp[0x30] & 63) * 4;
      bool unit = at + 12 <= XFMEM_POSMATRICES_END;
      for (u32 w = 0; w < 12 && unit; ++w)
        unit = std::fabs(std::bit_cast<float>(DffXfMem()[at + w]) - (w % 5 == 0 ? 1.0f : 0.0f)) <= 1e-5f;
      frame.prims.back().in_view = unit;
    }
    if (s_in_dl && s_dl_replayed && task != 0 && p >= s_dl_start && static_cast<size_t>(p - s_dl_start) < s_dl_replayed->size)
    {
      const u32 at = static_cast<u32>(p - s_dl_start);
      while (s_dl_part_at < s_dl_replayed->parts_end && s_dl_parts[s_dl_part_at].at <= at)
        ++s_dl_part_at;
      if (s_dl_part_at > s_dl_replayed->parts_begin)
      {
        frame.prims.back().late_part = s_dl_parts[s_dl_part_at - 1].part;
        frame.prims.back().late_model = s_dl_parts[s_dl_part_at - 1].model;
      }
    }
    frame.prims.back().col_off[0] = direct_at[2];
    frame.prims.back().col_off[1] = direct_at[3];
    frame.prims.back().col_fmt[0] = static_cast<u8>((va >> 14) & 7);
    frame.prims.back().col_fmt[1] = static_cast<u8>((va >> 18) & 7);
    for (u32 u = 0; u < 4; ++u)
    {
      static constexpr u32 SHIFT_AT[4] = {25, 4, 13, 22};
      Prim::TexAttr& attr = frame.prims.back().tex[u];
      attr.off = direct_at[4 + u];
      attr.elems = tex_elems[u] ? 2 : 1;
      attr.format = static_cast<u8>(tex_fmt[u]);
      attr.frac = static_cast<u8>(tex_fmt[u] == FORMAT_FLOAT ? 0 : ((u == 0 ? va : vb) >> SHIFT_AT[u]) & 31);
    }
    frame.prims.back().letter = NoteLetter(frame.prims.back(), vertex_data);
  }
  // Not the vertex data itself: CPU-skinned models change it every frame.
  const InterpObject load_object = TasksOn() ? (s_in_dl ? s_dl_task : s_top_task) : InterpObject{};
  const u32 load_task = PairName(load_object);
  const u32 load_func = load_task ? Read32(load_object.task) : 0u;
  for (size_t index : s_unkeyed)
  {
    frame.loads[index].key = key;
    frame.loads[index].texture = texture;
    frame.loads[index].prim = (pos_type == 1 && num_vertices != 0) ? static_cast<u32>(frame.prims.size() - 1) : ~0u;
    frame.loads[index].task = load_task;
    frame.loads[index].func = load_func;
  }
  s_unkeyed.clear();
}

// Interpolation only where it fits (the Dolphin build's ReplayFits): a scene whose work plus replay
// doesn't fit its real-time budget would slow the game down. The work is the video thread's: its
// time on the stream and the host's work, without the waits in Aurora's present calls (VideoBusy);
// with SKIES_VIDEO_THREAD=0, the one thread's wall time less the throttle's sleep and those waits
// (the single-core budget). Each frame measures that work (without the replay) and the replay's
// cost; replays stop while the two together don't fit (95% of the budget, averaged over about ten
// frames) and come back after a second that would have fit with room (88%). The frames in between
// show at the game's own rate, at full speed. The replay's cost is only known from replays, so while
// they're off one is made now and then to measure it again: after a second, then after twice as long each
// time, up to 30 s. Without it one slow moment (a battle's start) kept 60 fps off for the rest of the game.
// SKIES_INTERP_ADAPTIVE=0: always (to measure the full cost).
// That work leaves out the waits for the GPU (Aurora's present calls), so a GPU that can't draw the
// in-betweens never stopped them: the Pocket 5 drew them all, 200 ms behind the clock, with the game at
// 0.7-0.85x and gaps in the sound. So the clock counts too: a quarter of a second behind it without catching
// up (a loading hitch does) stops them, for a second, then twice as long each time they fall behind again
// within ten seconds of coming back, up to 30 s. SKIES_INTERP_LATE_MS=N: how far behind (0: the clock doesn't count).
constexpr u32 TRIAL_FIRST = 30, TRIAL_LAST = 900;  // frames
constexpr u32 LATE_FRAMES = 8, LATE_AGAIN = 3;  // in a row; the second soon after coming back
constexpr double LATE_MS = 40.0;
struct Budget
{
  bool have_last = false;
  Clock::time_point last_time;
  Clock::duration last_idle{};  // the throttle's sleeps and Aurora's present waits, so far (one thread)
  u64 last_cycles = 0;
  double last_replay = 0.0;  // seconds the previous frame's replay took
  double replay = 0.0;       // recent replay cost
  double work = 0.0;         // recent game work per frame
  bool on = true;
  u32 fitting = 0;  // frames in a row that would have fit while off
  u32 frames = 0;  // since replays went on or off
  u32 trial_at = 0;  // while off: the frame of the next single replay
  u32 trial_wait = TRIAL_FIRST;
  bool trial = false;  // that replay is due, its cost not counted yet
  u32 trial_tries = 0;  // frames it found nothing to blend in (the one before wasn't recorded)
  double frame = 0.0;  // recent real-time budget per frame, seconds
  u32 late = 0;  // frames in a row behind the clock
  double late_from = 0.0;  // how far, ms, at the first of them
  u32 late_hold = 0;  // off because of that: the frame they may come back at
  u32 late_wait = TRIAL_FIRST;
  bool display = false;  // FrameMode 2: video.cpp makes fewer pictures instead (InterpDisplayAllowed)
};
Budget s_budget;
u64 s_skipped = 0;

// late_ms: how far behind its guest time the frame's copy came
bool ReplayFits(u64 cycles, double late_ms)
{
  static const double late_limit = [] {
    const char* env = std::getenv("SKIES_INTERP_LATE_MS");
    return env ? std::atof(env) : LATE_MS;
  }();
  static const bool adaptive = [] {
    const char* env = std::getenv("SKIES_INTERP_ADAPTIVE");
    return !env || env[0] != '0';
  }();
  Budget& b = s_budget;
  const bool threaded = VideoThreaded();
  const Clock::time_point now = threaded ? Clock::time_point(VideoBusy()) : Clock::now();
  const Clock::duration idle = threaded ? Clock::duration{} : ThrottleIdle() + VideoPresentTime();
  const Budget previous = b;
  b.have_last = true;
  b.last_time = now;
  b.last_idle = idle;
  b.last_cycles = cycles;
  b.last_replay = 0.0;
  if (!adaptive || !Throttled())
    return true;  // no frame limit: any frame rate is full speed
  if (!previous.have_last || cycles <= previous.last_cycles)
    return b.on;
  const double wall = std::chrono::duration<double>(now - previous.last_time).count();
  const double slept = std::chrono::duration<double>(idle - previous.last_idle).count();
  const double work = std::max(wall - slept - previous.last_replay, 0.0);
  const double budget = static_cast<double>(cycles - previous.last_cycles) / CPU_HZ;
  if (budget > 0.25)
    return b.on;  // a long gap (loading, a pause): says nothing about the scene
  // Averaged over about ten frames: the throttle catches up after a single slow frame. The budget too: where the scene
  // changes (into and out of a fight, another place) two pictures can come 0.5 to 9 ms apart, which the average work never
  // fits, and 60 fps went off for a second.
  b.frame = b.frame == 0.0 ? budget : b.frame * 0.9 + budget * 0.1;
  b.work = b.work == 0.0 ? work : b.work * 0.9 + work * 0.1;
  // FrameMode 2: the in-betweens adapt (every few refreshes), so only the frame's own work counts here
  const double need = b.work + (b.display ? 0.0 : b.replay);
  ++b.frames;
  if (b.on && b.frames == 300)
    b.trial_wait = b.late_wait = TRIAL_FIRST;  // on for ten seconds: the next time off starts over
  const u32 late_frames = b.on && b.late_wait != TRIAL_FIRST ? LATE_AGAIN : LATE_FRAMES;
  if (late_limit <= 0.0 || late_ms < late_limit)
    b.late = 0;
  else if (++b.late == 1)
    b.late_from = late_ms;
  else if (b.late >= late_frames && late_ms < b.late_from - 5.0)
    b.late = 0;  // catching up: counted again from here
  if (b.on && need > 0.95 * b.frame)
  {
    b.on = false;
    b.fitting = 0;
    b.frames = 0;
    b.trial = false;
    b.trial_at = b.trial_wait;
    Log("[interp] replays off: %.1f ms of work and %.1f of replay in a %.1f ms frame\n", b.work * 1e3,
        b.replay * 1e3, b.frame * 1e3);
  }
  else if (b.on && b.late >= late_frames)
  {
    b.on = false;
    b.fitting = 0;
    b.frames = 0;
    b.trial = false;
    b.trial_at = b.late_hold = b.late_wait;
    b.late_wait = std::min(b.late_wait * 2, TRIAL_LAST);
    Log("[interp] replays off: %.0f ms behind the clock (%.1f ms of work and %.1f of replay in a %.1f ms frame)\n",
        late_ms, b.work * 1e3, b.replay * 1e3, b.frame * 1e3);
  }
  else if (!b.on)
  {
    const bool held = b.frames < b.late_hold || b.late != 0;
    b.fitting = need < 0.88 * b.frame && !held ? b.fitting + 1 : 0;
    if (b.fitting >= 30)
    {
      b.on = true;
      b.frames = 0;
      b.late_hold = 0;
      b.trial = false;
      Log("[interp] replays on again\n");
    }
    else if (b.fitting == 0 && b.frames >= b.trial_at)
    {
      b.trial_wait = std::min(b.trial_wait * 2, TRIAL_LAST);
      b.trial_at = b.frames + b.trial_wait;
      b.trial = !b.display && b.work < 0.88 * b.frame;  // else the work alone doesn't fit
      b.trial_tries = 0;
    }
  }
  return b.on || b.trial;
}

// blended: false when there was nothing to blend, which says nothing about a replay's cost to a trial
void CountReplay(double seconds, bool blended = true)
{
  Budget& b = s_budget;
  b.last_replay = seconds;
  if (b.trial && !blended)
  {
    b.trial = ++b.trial_tries < 6;
    return;
  }
  b.replay = b.replay == 0.0 || b.trial ? seconds : b.replay * 0.8 + seconds * 0.2;
  b.trial = false;
}

// Frames are recorded for the replays: from two before one (the previous frame is needed too)
bool RecordWanted()
{
  const Budget& b = s_budget;
  return b.on || b.trial || b.fitting >= 28 || b.frames + 2 >= b.trial_at;
}

int Mode()
{
  static const int env = [] {
    const char* v = std::getenv("SKIES_INTERP");
    return v ? std::atoi(v) : -1;
  }();
  static const SettingHeld held{};
  const int mode = env >= 0 ? env : SettingGet(SettingFile::Main, "Skies", "FrameMode", -1, held);
  return std::clamp(mode, 0, 2);
}

bool Wanted()
{
  return Mode() >= 1 && !MenuInterpHeld();
}

#ifdef SKIES_STANDALONE_AURORA
// The replay draws' array copies stay put until Aurora has parsed them (leaving the replay context
// drains its FIFO): a bump arena, reset at each replay. Aurora reads an array from its base, so a
// copy sits `lo` bytes into its buffer.
std::vector<std::vector<u8>> s_arena;
size_t s_arena_chunk = 0, s_arena_used = 0;
constexpr size_t ARENA_CHUNK = 4u << 20;

u8* ArenaAlloc(size_t bytes)
{
  if (s_arena.empty())
    s_arena.emplace_back(ARENA_CHUNK);
  if (s_arena_used + bytes > s_arena[s_arena_chunk].size())
  {
    ++s_arena_chunk;
    s_arena_used = 0;
    if (s_arena_chunk >= s_arena.size())
      s_arena.emplace_back(std::max(ARENA_CHUNK, bytes));
    else if (s_arena[s_arena_chunk].size() < bytes)
      s_arena[s_arena_chunk].resize(bytes);
  }
  u8* p = s_arena[s_arena_chunk].data() + s_arena_used;
  s_arena_used += (bytes + 63) & ~size_t{63};
  return p;
}

void Feed(const u8* data, size_t size)
{
  if (size == 0)
    return;
  aurora_backend_write_raw(data, static_cast<u32>(size));
  aurora_backend_drain_if_over(64 * 1024);
}

void PushBE(std::vector<u8>& out, u64 value, int bytes)
{
  for (int shift = 8 * (bytes - 1); shift >= 0; shift -= 8)
    out.push_back(static_cast<u8>(value >> shift));
}

// Replays the blended stream of `frame` into Aurora's replay context; keeps the in-between picture
// in `slot` just before the stream's own XFB copy (its last command).
bool Replay(const Frame& frame, const std::vector<u8>& stream, int slot)
{
  s_arena_chunk = 0;
  s_arena_used = 0;
  auto t0 = Clock::now();
  aurora_backend_replay_context(1);
  s_ms[2] += Ms(t0);
  t0 = Clock::now();
  if (!aurora_backend_in_replay_context())
  {
    static int s_logged = 0;
    if (s_logged++ < 5)
      Log("[interp] Aurora's replay context could not be entered: no in-between picture\n");
    return false;
  }
  aurora_backend_replay_texture_frame(frame.texture_frame);
  static std::vector<u8> cmd;
  cmd.clear();
  DffRegisterCommands(frame.start, cmd);
  Feed(cmd.data(), cmd.size());
  size_t pos = 0;
  // Aurora copies each vertex's elements out as it parses the draw (aurora_deref_indexed), at base + index * stride, all
  // of them inside the copy: it reads the copy where it is, through the base the copy's first byte (lo) belongs to.
  // With AURORA_NO_DEREF it uploads an array from its base: a buffer of its own
  static const bool in_place = std::getenv("AURORA_NO_DEREF") == nullptr;
  auto ram = frame.ram_arrays.begin();
  for (u32 index = 0; index < frame.draws.size(); ++index)
  {
    const Draw& draw = frame.draws[index];
    // GX_AURORA_LOAD_ARRAYBASE (0x50, sub 0x0010 + array): u64 host address, u32 size, u8
    // little-endian flag
    cmd.clear();
    for (u32 i = draw.arrays_begin; i < draw.arrays_end; ++i)
    {
      const ArrayCopy& copy = frame.array_copies[i];
      const bool blended = s_arrays_blended && i < s_copy_blended.size() && s_copy_blended[i];
      const u8* data = (blended ? s_blended_arrays : frame.array_data).data() + copy.data_offset;
      size_t bytes = static_cast<size_t>(copy.lo) + copy.size;
      uintptr_t base = reinterpret_cast<uintptr_t>(data) - copy.lo;
      if (!in_place)
      {
        bytes += 64;
        u8* buffer = ArenaAlloc(bytes);
        std::memcpy(buffer + copy.lo, data, copy.size);
        base = reinterpret_cast<uintptr_t>(buffer);
      }
      u8 load[16] = {0x50, 0x00, static_cast<u8>(0x10 + copy.array)};
      for (int k = 0; k < 8; ++k)
        load[3 + k] = static_cast<u8>(static_cast<u64>(base) >> (56 - 8 * k));
      for (int k = 0; k < 4; ++k)
        load[11 + k] = static_cast<u8>(static_cast<u32>(bytes) >> (24 - 8 * k));
      cmd.insert(cmd.end(), load, load + 16);
    }
    // The guest base (CP 0xA0 + array) for a draw that reads RAM: an earlier draw's copy may stand in its place
    for (; ram != frame.ram_arrays.end() && ram->draw == index; ++ram)
    {
      cmd.push_back(0x08);
      cmd.push_back(static_cast<u8>(0xA0 + ram->array));
      PushBE(cmd, ram->guest_base, 4);
    }
    if (cmd.empty())
      continue;  // goes in with the draws around it
    Feed(stream.data() + pos, draw.offset - pos);
    Feed(cmd.data(), cmd.size());
    pos = draw.offset;
  }
  // The XFB copy closes the stream (5 bytes, BP 0x52): the picture is kept before it goes in, and
  // its EFB clear leaves the spare EFB as the next replay expects it.
  const size_t copy_at = stream.size() >= 5 ? stream.size() - 5 : stream.size();
  Feed(stream.data() + pos, copy_at > pos ? copy_at - pos : 0);
  s_ms[3] += Ms(t0);
  t0 = Clock::now();
  const u8* const copy = stream.data() + copy_at;  // the trigger's bit 11: with a clear
  const bool clears = stream.size() >= 5 && copy[0] == 0x61 && copy[1] == 0x52 && (copy[3] & 0x08) != 0;
  const bool kept = aurora_backend_keep_picture_before_copy(slot, clears ? 1 : 0) != 0;
  s_ms[4] += Ms(t0);
  t0 = Clock::now();
  Feed(stream.data() + std::max(pos, copy_at), stream.size() - std::max(pos, copy_at));
  aurora_backend_replay_context(0);
  s_ms[5] += Ms(t0);
  return kept;
}
#endif
}  // namespace

// [Skies] The object with the model it is drawing: the last one it tested (ws_part), or where its corners are (NoteShape)
static InterpObject WithPart(u32 task)
{
  InterpObject object{task, 0, 0, SparkOf(task)};
  if (task && Read32(WS_PART) != 0 && Read32(WS_PART) == RunningTask())
  {
    object.part = Read32(WS_PART + 8);
    object.model = Read32(WS_PART + 12);
  }
  if (task && object.part == 0)
    NoteShape(object);
  return object;
}

void InterpDisplayListRecorded(u32 base)
{
  if (s_on_game && s_recording && TasksOn())
  {
    const u32 task = DrawTask();
    RecordedBlock& block = s_dl_tasks[base & 0x01FFFFFFu];
    const u32 parts = static_cast<u32>(s_dl_parts.size());
    const InterpObject object = WithPart(task);
    block = {object, task ? s_task_blocks[PairName(object)]++ : 0u, parts, parts, 0};
    s_dl_recorded = &block;
    s_dl_recorded_base = base;
    const u32 owner = Read32(WS_PART);
    s_dl_last_part = owner ? Read32(WS_PART + 8) : 0;
    // A fighter can start recording before publishing its own first model.
    // An equal part number left by another task must not suppress that burst.
    if (s_dl_last_part && task && owner != task && BattleEntryEnabled())
    {
      const TuningDisc* disc = FindTuningDisc(ModuleGameId());
      if (disc && Read32(task) == BattleEntryActor(disc) && Read32(disc->mode) == 7 && Read32(disc->phase) == 0)
        s_dl_last_part = 0;
    }
  }
  else
    s_dl_recorded = nullptr;
}

void InterpDisplayListBurst(u32 end)
{
  if (!s_dl_recorded || end <= s_dl_recorded_base)
    return;
  s_dl_recorded->size = end - s_dl_recorded_base;
  const u32 task = Read32(WS_PART);
  if (task == 0 || task != s_dl_recorded->object.task)
    return;
  const u32 part = Read32(WS_PART + 8);
  if (part == s_dl_last_part)
    return;
  s_dl_last_part = part;
  s_dl_parts.push_back({s_dl_recorded->size, part, Read32(WS_PART + 12)});
  s_dl_recorded->parts_end = static_cast<u32>(s_dl_parts.size());
}

void InterpDisplayListCall(u32 address, int depth, bool begin)
{
  if (depth != 0)
    return;
  s_in_dl = begin;
  s_dl_task = {};
  s_dl_block = 0;
  s_dl_draw = 0;
  s_dl_replayed = nullptr;
  if (!begin)
    return;
  const auto it = s_dl_tasks.find(address & 0x01FFFFFFu);
  if (it != s_dl_tasks.end())
  {
    s_dl_task = it->second.object;
    s_dl_block = it->second.block;
    s_dl_replayed = &it->second;
    s_dl_start = RamPtr(address, 32);
    s_dl_part_at = it->second.parts_begin;
  }
}

InterpObject InterpDrawTask()
{
  if (!s_on_game || !s_recording || !TasksOn())
    return {};
  // At every 32-byte FIFO burst: while the same function (stack pointer, the two innermost return
  // addresses) is writing, the answer can't have changed
  static u32 last_sp = 0, last_ret = 0, last_ret2 = 0, last_running = 0, last_task = 0;
  static bool last_deferred = false;
  const u32 sp = g_cpu.gpr[1];
  const u32 back = sp >= 0x80000000u && sp < 0x81800000u ? Read32(sp) : 0;
  const bool back_ok = back >= 0x80000000u && back < 0x81800000u;
  const u32 ret = back_ok ? Read32(back + 4) : 0;
  const u32 back2 = back_ok ? Read32(back) : 0;
  const u32 ret2 = back2 >= 0x80000000u && back2 < 0x81800000u ? Read32(back2 + 4) : 0;
  const u32 running = RunningTask();
  // In the deferred pass the running task stays as it was while the deferred ones change (same stack, same callers):
  // asked again each time there
  if (sp != last_sp || ret != last_ret || ret2 != last_ret2 || running != last_running || last_deferred)
  {
    last_sp = sp;
    last_ret = ret;
    last_ret2 = ret2;
    last_running = running;
    last_task = DrawTask(&last_deferred);
  }
  return WithPart(last_task);
}

void InterpTopLevelTask(const InterpObject& object)
{
  s_top_task = object;
}

// InterpCommand while a frame is recorded
SKIES_NOINLINE static void RecordCommand(const u8* p, u32 len)
{
  Frame& frame = *s_current;
  switch (p[0])
  {
  case 0x40:
    return;  // the display list's commands come through here one by one
  case 0x10:
  {
    const u32 head = BE32(p + 1);
    NoteXF(static_cast<u16>(head & 0xFFFF), static_cast<u8>(((head >> 16) & 0xF) + 1));
    break;
  }
  case 0x20:
  case 0x28:
  case 0x30:
  case 0x38:
  {
    // An indexed XF load (array 12..15: index << 16 | (count - 1) << 12 | address): the replay
    // would read the matrix from RAM again, which by then holds the next frame's. Recorded as an
    // immediate load of the values read now, which can also be blended.
    const u32 value = BE32(p + 1);
    const u32 array = 12 + ((p[0] - 0x20) >> 3);
    const u32 index = value >> 16, address = value & 0xFFF, count = ((value >> 12) & 0xF) + 1;
    const u32* cp = DffCp();
    const u8* src = RamPtr(cp[0xA0 + array] + index * (cp[0xB0 + array] & 0xFF), count * 4);
    if (!src)
      break;  // recorded as it is
    NoteXF(static_cast<u16>(address), static_cast<u8>(count));
    const u32 header = ((count - 1) << 16) | address;
    const u8 command[5] = {0x10, static_cast<u8>(header >> 24), static_cast<u8>(header >> 16), static_cast<u8>(header >> 8),
                           static_cast<u8>(header)};
    frame.stream.Append(command, 5);
    frame.stream.Append(src, count * 4);  // already big-endian
    return;
  }
  case 0x61:
    // An EFB copy to a texture (not the display copy): note where, for the strict test (a draw that shows it)
    if (p[1] == 0x52 && !(p[3] & 0x40))
      frame.copies.push_back({DffBp()[0x4B] & 0xFFFFFF, static_cast<u32>(frame.prims.size())});
    break;
  default:
    if (p[0] & 0x80)
      NoteDraw(p, len);
    break;
  }
  frame.stream.Append(p, len);
  if (frame.stream.size() + frame.array_data.size() > MAX_RECORDED_BYTES)
  {
    frame.Clear();  // an empty frame is never replayed
    s_recording = false;
  }
}

// Every command comes here, 60 fps on or not: only the question, so that a "no" costs no stack
void InterpCommand(const u8* p, u32 len)
{
  if (s_recording)
    RecordCommand(p, len);
}

void InterpAudioPush(int queue_ms)
{
  if (!AudioAdaptive() || !s_on_game || !Throttled())
    return;
  using namespace std::chrono;
  const auto now = Clock::now();
  s_audio_pressure.Push(queue_ms, duration_cast<microseconds>(now - WallForGuest(Now())).count(),
                        duration_cast<microseconds>(now.time_since_epoch()).count());
}

namespace
{
// [Skies] An in-between shows a bit of what only the picture before had at its edge; a model the game has left out since is
// missing there. The game patch's ws_edge (ws52; a free word in earlier ones) lets the game leave models out later by a
// factor: as much as the last turn makes for the in-between that is furthest from the new picture. 1: as the game has it
// (the camera stands still), 0: no in-betweens (the game doesn't number its models either, ws_part). frame: the picture just recorded, or null.
// Since ws56 the patch sees the turn itself, in time for the picture it happens in (turn.c): it gets how far back the
// furthest in-between lies and the picture's number (WS_TURN, its third word says that the patch can).
void WidenEdges(const Frame* frame)
{
  static const bool on = [] {
    const char* env = std::getenv("SKIES_INTERP_EDGE");
    return !env || env[0] != '0';
  }();
  static double s_view[12];
  static u32 s_mode = 0;  // the last picture's, 0: its view isn't known
  float edge = frame ? 1.0f : 0.0f;
  const TuningDisc* disc = FindTuningDisc(ModuleGameId());
  const bool itself = Read32(WS_TURN + 8) == 1;
  if (frame)
    ++(itself ? g_in_use.edge_patch : g_in_use.edge_own);
  if (itself)
  {
    // (SKIES_INTERP_EDGE=2, a test: for the whole turn. The in-betweens have to be the same. 10 to 99: for so many hundredths)
    static const float test = [] {
      const char* env = std::getenv("SKIES_INTERP_EDGE");
      const int value = env ? std::atoi(env) : 0;
      return value == 2 ? 1.0f : value >= 10 && value <= 99 ? value / 100.0f : 0.0f;
    }();
    const float share = on && frame ? (test > 0.0f ? test : Mode() == 2 ? 1.0f : 0.5f) : 0.0f;
    if (Read32(WS_TURN) != std::bit_cast<u32>(share))
      Write32(WS_TURN, std::bit_cast<u32>(share));
    if (frame)
      Write32(WS_TURN + 4, Read32(WS_TURN + 4) + 1);
  }
  if (!itself && on && disc && frame && frame->view_known && s_mode == frame->camera_mode)
  {
    const BlendPlan::Moved motion = ViewMotion(frame->view, s_view);
    const double turn = std::acos(std::clamp(0.5 * (static_cast<double>(motion.r[0]) + motion.r[4] + motion.r[8] - 1.0), -1.0, 1.0));
    const auto read = [&](u32 at) { return std::fabs(static_cast<double>(std::bit_cast<float>(Read32(disc->view_sides + at)))); };
    const double across = read(0x08) / read(0x28), up = read(0x10) / read(0x2C);  // the tangents of half the view's angles
    // (from 0.1 degrees on; over 50 it is another shot)
    if (turn > 0.0017 && turn < 0.873 && across > 0.05 && across < 20.0 && up > 0.05 && up < 20.0)
    {
      const double back = turn * (Mode() == 2 ? 1.0 : 0.5);
      const auto wider = [&](double side) { return std::tan(std::min(std::atan(side) + back, 1.5)) / side; };
      edge = static_cast<float>(std::min(std::max(wider(across), wider(up)), 1.6));
    }
  }
  s_mode = frame && frame->view_known ? frame->camera_mode : 0;
  if (s_mode)
    std::copy(std::begin(frame->view), std::end(frame->view), s_view);
  if (frame && Read32(WS_PART) != 0)
    Write32(WS_PART, 0);  // the models of each picture are numbered from 1
  if (Read32(WS_EDGE) != std::bit_cast<u32>(edge))
    Write32(WS_EDGE, std::bit_cast<u32>(edge));
}
}  // namespace

// A battle at speed holds 60 fps off, and its commands, special attacks and end bring it back: without the picture before,
// the first two in-betweens were missing and three pictures in a row stood about 33 ms. So the pictures at speed are
// recorded too, where the game's thread has time for it: it slept 40% of the last half second (then until it is under 25%).
// At normal speed 60%, since 2x takes twice the work. In the first second at speed the share still has the slower pictures before
// in it, so what began without starts only after that. On the way up (menu.cpp) the answer from normal speed stays.
// SKIES_INTERP_SWITCH=0: not, and off at once when a battle speeds up (menu.cpp).
static bool s_time_to_spare = false;  // the game's thread: as said above
static double s_slept_share = 0.0;    // of the last half second

static bool InterpSwitchSmooth()
{
  static const bool on = [] {
    const char* env = std::getenv("SKIES_INTERP_SWITCH");
    return !env || env[0] != '0';
  }();
  return on;
}

static bool KeepHistory()
{
  double& share = s_slept_share;
  static Clock::time_point last{}, held_since{};
  static Clock::duration last_idle{};
  const auto now = Clock::now();
  const auto idle = ThrottleIdle();
  const double passed = std::chrono::duration<double>(now - last).count();
  const double slept = std::chrono::duration<double>(idle - last_idle).count();
  last = now;
  last_idle = idle;
  if (passed <= 0.0 || passed > 0.25 || slept < 0.0)  // the first time, a load or a pause
    share = 0.0;
  else
    share += (std::min(slept / passed, 1.0) - share) * std::min(passed / 0.5, 1.0);
  if (!MenuInterpHeld())
    held_since = now;
  if (MenuClimbs())
    ;  // as it was at normal speed
  else if (!MenuInterpHeld())
    s_time_to_spare = share > 0.6;
  else if (s_time_to_spare)
    s_time_to_spare = share > 0.25;
  else
    s_time_to_spare = share > 0.4 && now - held_since > std::chrono::seconds(1);
  static const bool trace = std::getenv("SKIES_SOUND_TRACE") != nullptr;
  static bool was_held = false;
  if (trace && MenuInterpHeld() != was_held)
    Log("[interp] battle or field at speed %s, the game's thread slept %.0f%%\n", was_held ? "ends" : "starts", share * 100);
  was_held = MenuInterpHeld();
  return InterpSwitchSmooth() && s_time_to_spare && Mode() == 1 && MenuBattleHeld() && Throttled() && VideoThreaded();
}

// Whether 60 fps may stay on the way up to 2x: only with time to spare (a phone or a Steam Deck needs its processor there).
// 55% at normal speed leaves about a fifth at the climb's last step.
bool InterpClimbSpare()
{
  return InterpSwitchSmooth() && s_slept_share > 0.55;
}

InterpHandoff InterpFrameEndGame()
{
  InterpHandoff handoff;
  handoff.wanted = Wanted();
  const bool records = KeepHistory() || handoff.wanted;
  handoff.display = handoff.wanted && Mode() == 2 && VideoThreaded();  // the timeline is the video thread's
  handoff.cycles = g_cycles;
  handoff.copy_clears = GpuXfbCopyClears();
  if (records != s_on_game)
  {
    s_on_game = records;
    InterpReset();
  }
  if (!s_on_game)
  {
    WidenEdges(nullptr);
    return handoff;
  }
  if (!s_current)
    s_current = TakeFrame();
  // The render worker still owns presentation and frame rotation. Do not
  // change the user's frame mode or drop a real frame to relieve pressure.
  bool limited = false;
  if (AudioAdaptive() && handoff.wanted && !handoff.display && Throttled() && VideoThreaded())
  {
    const auto now = std::chrono::duration_cast<std::chrono::microseconds>(
        Clock::now().time_since_epoch()).count();
    // SKIES_INTERP_AUDIO_RETRY=N: frames until the first try to bring them back (90: as in v0.95)
    static const unsigned first_wait = [] {
      const char* env = std::getenv("SKIES_INTERP_AUDIO_RETRY");
      const int n = env ? std::atoi(env) : 0;
      return n > 0 ? static_cast<unsigned>(n) : AudioPressure{}.first_wait;
    }();
    s_audio_pressure.first_wait = first_wait;
    // SKIES_INTERP_LONE_HOLD=N: frames without them at least after a lone stop (12: as up to v0.95.5)
    static const unsigned lone_hold = [] {
      const char* env = std::getenv("SKIES_INTERP_LONE_HOLD");
      const int n = env ? std::atoi(env) : 0;
      return n > 0 ? static_cast<unsigned>(n) : AudioPressure{}.lone_hold;
    }();
    s_audio_pressure.lone_hold = lone_hold;
    limited = s_audio_pressure.Frame(now, std::chrono::duration_cast<std::chrono::microseconds>(
                                               ThrottleIdle()).count());
    static bool was_limited = false;
    // (LogLater: the game is late just now)
    if (limited && !was_limited)
      LogLater("[interp] in-betweens off for the sound at %.3f s (%d ms of sound left, %.1f ms late)\n",
               static_cast<double>(g_cycles) / CPU_HZ, s_audio_pressure.low_queue_ms,
               static_cast<double>(s_audio_pressure.low_late_us) / 1000);
    else if (was_limited && !limited)
      LogLater("[interp] in-betweens on again after the sound at %.3f s (%u frames, %lld us to spare)\n",
               static_cast<double>(g_cycles) / CPU_HZ, s_audio_pressure.age,
               static_cast<long long>(s_audio_pressure.spare_us));
    was_limited = limited;
  }
  else
  {
    s_audio_pressure = {};
    s_fresh_needed = 0;
  }
  if (limited)
    s_fresh_needed = 2;
  s_unkeyed.clear();
  s_dl_tasks.clear();
  s_dl_parts.clear();
  s_dl_recorded = nullptr;
  s_dl_replayed = nullptr;
  s_task_blocks.clear();
  s_task_draws.clear();
  handoff.complete = !limited && s_recording && s_current->has_start && !s_current->stream.empty();
  if (s_fresh_needed)
  {
    // Never blend across a break. Rotate() keeps the first new complete frame.
    if (handoff.complete)
      --s_fresh_needed;
    else
      s_fresh_needed = 2;
    handoff.real_only = s_fresh_needed != 0;
  }
  s_current->serial = ++s_serial;
  NoteCamera(s_current);
  s_current->results = ResultsOpen();
  PieceLog(*s_current);
  WidenEdges(limited ? nullptr : s_current);
  handoff.frame = s_current;
  // The next frame starts with the registers as they are now (this XFB copy done)
  s_current = TakeFrame();
  DffSnapshot(s_current->start);
  s_current->has_start = true;
  // Recorded while replays run, and from two frames before they would come back (a replay needs two)
  s_recording = !limited && s_record_wanted.load(std::memory_order_relaxed);
  return handoff;
}

namespace
{
// The frame between its end and its replay (the video thread)
struct Pending
{
  Frame* frame = nullptr;
  bool complete = false;
  bool replay = false;  // the real picture kept: replay into real_slot + 1
  int real_slot = 0;
  double keep_seconds = 0.0;
  bool display = false;  // for the timeline (FrameMode 2) instead
  u64 id = 0;
};
Pending s_pending;

// FrameMode 2: the recent recordings, oldest first, for the timeline's blends (each with the one before)
struct DisplayFrame
{
  Frame* frame;
  bool complete;
  u64 id;
};
std::deque<DisplayFrame> s_display;
bool s_display_mode = false;   // the frames go to s_display
double s_display_replay = 0.0;  // replay seconds since the last frame end (the budget's)
u32 s_display_replays = 0;      // and how many
double s_display_cost = 0.0;    // seconds per replay (recent)
// In-betweens per frame that fit beside the frame's work (85% of the frame's time, the rest the video
// thread's work on the stream): video.cpp makes pictures every few refreshes when all of them don't
std::atomic<double> s_display_allowed{1e9};

void DisplayClear()
{
  for (DisplayFrame& f : s_display)
    GiveBack(f.frame);
  s_display.clear();
}

// The frame becomes the next one's previous (a recording cut short can't be blended with)
void Rotate(Frame* frame, bool complete)
{
  GiveBack(s_previous);
  s_previous = nullptr;
  if (complete)
    s_previous = frame;
  else
    GiveBack(frame);
  s_record_wanted.store(RecordWanted(), std::memory_order_relaxed);
}

void LogStats()
{
  if ((s_frames % 600) != 0)
    return;
  static const bool s_stats = std::getenv("SKIES_INTERP_STATS") != nullptr;
  Log("[interp] %llu of %llu frames interpolated (%llu skipped to keep full speed)\n",
      static_cast<unsigned long long>(s_interpolated), static_cast<unsigned long long>(s_frames),
      static_cast<unsigned long long>(s_skipped));
  if (NewcomersMode() != 0)
  {
    std::string text;
    for (u32 k = 0; k < NEW_COUNT; ++k)
      text += std::string(k ? ", " : " ") + NEWCOMER_NAMES[k] + " " + std::to_string(s_newcomers[k]);
    Log("[newcomers]%s:%s; first of their kind %llu; in the in-betweens %llu, held by their texture %llu\n",
        NewcomersMode() == 3 ? " (only counted)" : "", text.c_str(), static_cast<unsigned long long>(s_newcomers_first),
        static_cast<unsigned long long>(s_newcomers_drawn), static_cast<unsigned long long>(s_newcomers_held));
    std::fill(std::begin(s_newcomers), std::end(s_newcomers), 0);
    s_newcomers_first = s_newcomers_drawn = s_newcomers_held = 0;
  }
  if (s_stats && s_stat_same_piece != 0)
    Log("[interp] %llu draws not taken for new ones: the same strip of the same model\n", static_cast<unsigned long long>(s_stat_same_piece));
  if (s_stats && s_stat_own_place != 0)
    Log("[interp] %llu draws kept their own old place: another piece's lay nearer by the object's motion\n", static_cast<unsigned long long>(s_stat_own_place));
  s_stat_same_piece = s_stat_own_place = 0;
  if (s_stats)
  {
    Log("[interp] per blend %.1f draws, %.1f matrix loads (%.1f blended, %.1f changed), %.1f with "
        "positions (%.1f blended, %.1f changed, %.2f paired across a texture change, %.2f snapped turning, %.2f matrices snapped turning, %.1f with their object, %.1f paired by number, %.1f by part, %.2f of a fading object by it, %.2f moved with their object, %.2f re-paired by it, %.2f re-paired by its or the camera's motion, %.2f kept apart, %.2f load groups by object, %.2f colours held, %.2f jumps explained, %.2f new pieces, %.2f of new trail copies, %.3f camera cuts); ms per frame: keep real %.2f, blend %.2f, enter "
        "%.2f, feed %.2f, keep in-between %.2f, leave %.2f\n",
        s_stat_draws / 600.0, s_stat_loads / 600.0, s_stat_loads_blended / 600.0,
        s_stat_words_changed / 600.0, s_stat_prims / 600.0, s_stat_prims_blended / 600.0,
        s_stat_prims_changed / 600.0, s_stat_repaired / 600.0, s_stat_collapsed / 600.0, s_stat_matrix_snaps / 600.0,
        s_stat_tasked / 600.0, s_stat_by_number / 600.0, s_stat_by_part / 600.0, s_stat_by_fade / 600.0, s_stat_moved / 600.0, s_stat_rigid_repaired / 600.0, s_stat_camera_paired / 600.0, s_stat_kept_apart / 600.0, s_stat_loads_by_object / 600.0, s_stat_colours_held / 600.0, s_stat_jumps_explained / 600.0, s_stat_new_pieces / 600.0, s_stat_copies / 600.0, s_stat_camera_cuts / 600.0, s_ms[0] / 600, s_ms[1] / 600, s_ms[2] / 600, s_ms[3] / 600,
        s_ms[4] / 600, s_ms[5] / 600);
  }
  s_stat_loads = s_stat_prims = s_stat_loads_blended = s_stat_prims_blended = s_stat_words_changed =
      s_stat_draws = s_stat_prims_changed = s_stat_repaired = s_stat_collapsed = s_stat_matrix_snaps =
      s_stat_tasked = s_stat_by_number = s_stat_by_part = s_stat_by_fade = s_stat_moved = s_stat_rigid_repaired = s_stat_camera_paired = s_stat_kept_apart = s_stat_loads_by_object = s_stat_colours_held = s_stat_jumps_explained = s_stat_new_pieces = s_stat_copies = s_stat_camera_cuts = 0;
  std::fill(std::begin(s_ms), std::end(s_ms), 0.0);
}
}  // namespace

int InterpFrameEndVideo(const InterpHandoff& handoff, int real_slot, u64 id, double late_ms, bool late)
{
  Frame* const frame = static_cast<Frame*>(handoff.frame);
  // A replay that never came (no frame end can pass the next one's without it, but a state load)
  if (s_pending.frame)
    InterpReplayVideo();
  if (handoff.wanted != s_on || (handoff.wanted && handoff.display != s_display_mode))
  {
    s_on = handoff.wanted;
    // The picture before, recorded at speed (KeepHistory), stays: this one's in-between needs it
    Frame* const before = s_on && !handoff.display && s_previous && frame && s_previous->serial + 1 == frame->serial ?
                              std::exchange(s_previous, nullptr) : nullptr;
    InterpResetVideo();
    s_previous = before;
    s_display_mode = handoff.wanted && handoff.display;
    Log("[interp] frame interpolation %s\n", !s_on ? "off" : s_display_mode ? "on (display rate)" : "on");
  }
  if (!s_on)
  {
    Rotate(frame, handoff.complete);  // (no frame: nothing recorded, and the last one goes)
    return -1;
  }
  ++s_frames;
  s_budget.display = s_display_mode;
  if (s_display_mode)
  {
    // The in-betweens since the last frame end are its replay cost. The timeline's replays run outside
    // the video thread's items, so its busy time (the work) doesn't hold them: nothing to take off it.
    CountReplay(s_display_replay);
    s_budget.last_replay = 0.0;
    if (s_display_replays != 0)
    {
      const double cost = s_display_replay / s_display_replays;
      s_display_cost = s_display_cost == 0.0 ? cost : s_display_cost * 0.8 + cost * 0.2;
    }
    s_display_replay = 0.0;
    s_display_replays = 0;
  }
  // While replays don't fit, the frame is presented as at 30 fps (-1)
  const bool fits = ReplayFits(handoff.cycles, late_ms) && !late && !handoff.real_only;
  if (!fits)
    ++s_skipped;
  if (s_display_mode && s_display_cost > 0.0 && s_budget.frame > 0.0 && Throttled())
    s_display_allowed.store(std::max(0.85 * s_budget.frame - s_budget.work, 0.0) / s_display_cost,
                            std::memory_order_relaxed);
  else if (!s_display_mode || !Throttled())
    s_display_allowed.store(1e9, std::memory_order_relaxed);
  s_pending = Pending{frame, handoff.complete, false, real_slot, 0.0, s_display_mode, id};
#ifdef SKIES_STANDALONE_AURORA
  if (fits)
  {
    const auto t0 = Clock::now();
    s_pending.replay = aurora_backend_keep_picture_before_copy(real_slot, handoff.copy_clears ? 1 : 0) != 0;
    s_pending.keep_seconds = std::chrono::duration<double>(Clock::now() - t0).count();
    s_ms[0] += s_pending.keep_seconds * 1e3;
  }
  frame->texture_frame = aurora_backend_texture_frame();
#else
  (void)real_slot;
#endif
  if (s_pending.replay && s_pending.display)
  {
    // For the timeline at once (its first pictures come before the next frame's tokens would pass); sorted
    // at its first blend
    s_display.push_back(DisplayFrame{frame, handoff.complete, id});
    while (s_display.size() > 4)
    {
      GiveBack(s_display.front().frame);
      s_display.pop_front();
    }
    s_record_wanted.store(RecordWanted(), std::memory_order_relaxed);
    LogStats();
    s_pending = {};
    return 0;
  }
  if (!s_pending.replay)
  {
    // Nothing to replay: the frame is only the next one's previous
    if (fits)
      CountReplay(s_pending.keep_seconds, false);
    LogStats();
    Rotate(frame, handoff.complete);
    s_pending = {};
    return -1;
  }
  return 0;
}

void InterpSkipVideo(const InterpHandoff& handoff)
{
  if (s_pending.frame)
    InterpReplayVideo();
  GiveBack(static_cast<Frame*>(handoff.frame));
}

int InterpReplayVideo()
{
  if (!s_pending.frame)
    return -1;
  const Pending pending = s_pending;
  s_pending = {};
  int result = 0;
#ifdef SKIES_STANDALONE_AURORA
  const auto start = Clock::now();
  if (pending.complete && s_previous)
  {
    // SKIES_INTERP_STALL=FROM-TO:MS: the replays of those frames take that much longer (tests: ReplayFits)
    static const auto stall = [] {
      struct { unsigned long long from = 1, to = 0; int ms = 0; } s;
      if (const char* v = std::getenv("SKIES_INTERP_STALL"))
        std::sscanf(v, "%llu-%llu:%d", &s.from, &s.to, &s.ms);
      return s;
    }();
    if (s_frames >= stall.from && s_frames <= stall.to)
      std::this_thread::sleep_for(std::chrono::milliseconds(stall.ms));
    // SKIES_LATE_TRACE=1 (video.cpp): what each in-between cost, ms
    static const bool trace = std::getenv("SKIES_LATE_TRACE") != nullptr;
    double before[6];
    std::copy(std::begin(s_ms), std::end(s_ms), before);
    Sort(*s_previous);
    Sort(*pending.frame);
    const double sort_ms = Ms(start);
    static std::vector<u8> blended;
    auto t0 = Clock::now();
    const bool blend = BuildBlendedStream(*pending.frame, *s_previous, &blended, DefaultT());
    s_ms[1] += Ms(t0);
    if (blend && Replay(*pending.frame, blended, pending.real_slot + 1))
    {
      result = 1;
      ++s_interpolated;
    }
    if (trace)
    {
      size_t vertices = 0;
      for (const Prim& prim : pending.frame->prims)
        vertices += prim.num_vertices;
      // The blend itself, to compare two builds frame by frame
      u64 digest = 0xCBF29CE484222325ull;
      const auto add = [&digest](const std::vector<u8>& bytes) {
        for (u8 byte : bytes)
          digest = (digest ^ byte) * 0x100000001B3ull;
        digest = (digest ^ bytes.size()) * 0x100000001B3ull;
      };
      if (blend)
      {
        add(blended);
        add(s_copy_blended);
        // Only the blended copies' own bytes: the rest of s_blended_arrays is left over from earlier in-betweens (it is
        // never cleared) and Replay doesn't read it; it differs between equal runs that skipped different in-betweens
        for (size_t i = 0; s_arrays_blended && i < s_copy_blended.size(); ++i)
          if (s_copy_blended[i])
          {
            const ArrayCopy& ac = pending.frame->array_copies[i];
            for (u32 k = 0; k < ac.size; ++k)
              digest = (digest ^ s_blended_arrays[ac.data_offset + k]) * 0x100000001B3ull;
            digest = (digest ^ ac.size) * 0x100000001B3ull;
          }
      }
      Log("[late-trace] frame %llu: sort %.2f plan %.2f apply %.2f feed %.2f keep %.2f; %zu draws %zu loads %zu vertices "
          "%zu stream %zu array bytes; blend %016llx\n",
          static_cast<unsigned long long>(pending.id), sort_ms, s_plan_ms, s_ms[1] - before[1] - s_plan_ms,
          s_ms[3] - before[3], s_ms[4] - before[4], pending.frame->draws.size(), pending.frame->loads.size(), vertices,
          pending.frame->stream.size(), pending.frame->array_data.size(), static_cast<unsigned long long>(digest));
    }
  }
  CountReplay(pending.keep_seconds + std::chrono::duration<double>(Clock::now() - start).count(), result == 1);
#endif
  LogStats();
  Rotate(pending.frame, pending.complete);
  return result;
}

void InterpReset()
{
  s_audio_pressure = {};
  s_fresh_needed = 0;
  if (s_current)
    s_current->Clear();
  s_unkeyed.clear();
  s_recording = false;  // until the next frame end gives a start
}

void InterpResetVideo()
{
  GiveBack(s_pending.frame);
  s_pending = {};
  GiveBack(s_previous);
  s_previous = nullptr;
  DisplayClear();
  s_display_replay = 0.0;
  s_display_replays = 0;
}

int InterpMode()
{
  return Mode();
}

double InterpDisplayAllowed()
{
  return s_display_allowed.load(std::memory_order_relaxed);
}

int InterpDisplayReplay(u64 id, float t, int slot)
{
#ifdef SKIES_STANDALONE_AURORA
  const DisplayFrame* cur = nullptr;
  const DisplayFrame* prev = nullptr;
  for (size_t i = 1; i < s_display.size(); ++i)
  {
    if (s_display[i].id == id && s_display[i - 1].id + 1 == id)
    {
      cur = &s_display[i];
      prev = &s_display[i - 1];
    }
  }
  if (!cur)
    return -1;  // not here (yet)
  if (!cur->complete || !prev->complete)
    return -2;
  const auto start = Clock::now();
  Sort(*cur->frame);   // once each (Sort returns when sorted)
  Sort(*prev->frame);
  static std::vector<u8> blended;
  auto t0 = Clock::now();
  const bool blend = BuildBlendedStream(*cur->frame, *prev->frame, &blended, std::clamp(t, 0.0f, 1.0f));
  s_ms[1] += Ms(t0);
  int result = blend ? -4 : -3;  // -3: too different (a scene change), -4: no replay context
  if (blend && Replay(*cur->frame, blended, slot))
  {
    result = 1;
    ++s_interpolated;
  }
  s_display_replay += std::chrono::duration<double>(Clock::now() - start).count();
  ++s_display_replays;
  return result;
#else
  (void)id, (void)t, (void)slot;
  return 0;
#endif
}

void InterpDisplayDrop(u64 id)
{
  while (!s_display.empty() && s_display.front().id < id)
  {
    GiveBack(s_display.front().frame);
    s_display.pop_front();
  }
}
}  // namespace host
