// The memory card in slot A (EXI channel 0, device 0) over a GCI folder, as Dolphin's
// EXI_DeviceMemoryCard.cpp + GCMemcardDirectory.cpp: the same <user>/GC/<region>/Card A folder and
// file names the Dolphin build uses, so saves carry over both ways.
//
// Unlike GCMemcardDirectory, which maps card blocks onto per-save buffers, this keeps the whole
// card as one image (a 2043-block card is 16 MB): the current game's GCI files are laid out in it
// at startup, the SDK's CARD library reads and programs it as flash, and a flush walks the newest
// directory + block map and writes back every save that changed (a save that is gone becomes
// <file>.deleted, as Dolphin does). Flushes run when a block is written, before the game hears that it is, if the save is
// whole by then (SaveWhole), else a second after the last one, and at exit.
// SPDX-License-Identifier: GPL-3.0-or-later
#include "host.h"
#include "state.h"
#include "tuning_disc.h"

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace host
{
void ExiTransferComplete(u32 channel);  // hw_exi.cpp
void ExiUpdateInterrupts();

namespace
{
namespace fs = std::filesystem;

constexpr u32 BLOCK_SIZE = 0x2000;
constexpr u32 SYSTEM_BLOCKS = 5;  // header, directory x2, block map x2
constexpr u32 DENTRY_SIZE = 0x40;
constexpr u32 DIRLEN = 0x7F;
constexpr u16 SIZE_MBITS = 0x80;  // Memory Card 2043, Dolphin's default
constexpr u32 CARD_BYTES = SIZE_MBITS * 1024 * 1024 / 8;
constexpr u32 CARD_BLOCKS = CARD_BYTES / BLOCK_SIZE;
constexpr u16 CARD_ID = 0xC221;  // a Nintendo-brand card

// EXI_DeviceMemoryCard.cpp
constexpr u8 MC_STATUS_BUSY = 0x80, MC_STATUS_UNLOCKED = 0x40, MC_STATUS_ERASEERROR = 0x10,
             MC_STATUS_PROGRAMEERROR = 0x08, MC_STATUS_READY = 0x01;
constexpr u32 READ_CYCLES_PER_BYTE = CPU_HZ / (512 * 1024);
constexpr u32 WRITE_CYCLES_PER_BYTE = CPU_HZ / static_cast<u32>(96.125f * 1024.0f);
constexpr u64 FLUSH_DELAY = CPU_HZ;  // one guest second after the last write: whatever the card holds
// Before that only whole saves (CmdDone): on the disk before the game says so. An app that is left (Android) stands still and may
// be ended without a word, so nothing may wait here for a later moment.

enum Command : u8
{
  NintendoID = 0x00,
  ReadArray = 0x52,
  ArrayToBuffer = 0x53,
  SetInterrupt = 0x81,
  WriteBuffer = 0x82,
  ReadStatus = 0x83,
  ReadID = 0x85,
  ReadErrorBuffer = 0x86,
  WakeUp = 0x87,
  Sleep = 0x88,
  ClearStatus = 0x89,
  SectorErase = 0xF1,
  PageProgram = 0xF2,
  ExtraByteProgram = 0xF3,
  ChipErase = 0xF4,
};

bool s_present = false;
std::vector<u8> s_card;  // CARD_BYTES
fs::path s_folder;

u8 s_command = NintendoID;
u8 s_status = 0;
u32 s_position = 0;
u32 s_address = 0;
u8 s_interrupt_switch = 0;
bool s_interrupt_set = false;
u8 s_program[128];
u64 s_last_access = 0;  // guest cycles at the last chip select
u64 s_quick_reads = 0;  // reads the save menu got faster than the card gives them (QuickRead)
u64 s_last_write = 0;   // and at the last write (not in a state: only looked at after a write of this run)

// Saves known to be on disk: identity (game code, maker, file name) -> file and its contents.
struct SaveFile
{
  fs::path path;
  std::vector<u8> bytes;  // the GCI as last read or written
};
std::map<std::string, SaveFile> s_files;
std::map<std::string, std::vector<u8>> s_kept;  // the file each save last had put aside (KeepAside): not twice while a write fails

// A save the disk didn't take: tried again every RETRY from CardFrameEnd. On the wall clock and in no
// save state: a state holding the retry would put its old card over a newer save.
enum class Result
{
  Good,
  Failed,
  Middle,  // a save half written on the card: neither
};
constexpr std::chrono::seconds RETRY{10};
bool s_dirty = false;    // the game wrote to the card since the last good flush
bool s_block_end = false;  // the write the card is busy with ended a block (not in a state, as s_dirty)
bool s_unsaved = false;  // the last flush failed
bool s_told = false;     // the player knows about this one
bool s_no_older = false;  // a save that failed has no file yet
bool s_second = false;     // a save went into a file of its own (Flush): to be told
bool s_no_folder = false;  // the card's folder can't be used: said at the first picture
std::chrono::steady_clock::time_point s_retry_at{};
u32 s_written = 0, s_failed = 0, s_retried = 0;

void Put16(u8* p, u16 v)
{
  p[0] = static_cast<u8>(v >> 8);
  p[1] = static_cast<u8>(v);
}

// GCMemcard.cpp CalculateMemcardChecksums: big-endian 16-bit sums; 0xFFFF reads as 0.
void Checksums(const u8* data, u32 size, u8* out)
{
  u16 sum = 0, inv = 0;
  for (u32 i = 0; i < size; i += 2)
  {
    const u16 d = BE16(data + i);
    sum = static_cast<u16>(sum + d);
    inv = static_cast<u16>(inv + (d ^ 0xFFFF));
  }
  Put16(out, sum == 0xFFFF ? 0 : sum);
  Put16(out + 2, inv == 0xFFFF ? 0 : inv);
}

u8* Block(u32 index)
{
  return s_card.data() + index * BLOCK_SIZE;
}

// Header.m_checksum covers m_data + m_unused_1 (0x000..0x1FC); BAT covers 0x004..end;
// Directory covers 0x0000..0x1FFC.
void FixHeaderChecksums(u8* h)
{
  Checksums(h, 0x1FC, h + 0x1FC);
}
void FixDirChecksums(u8* d)
{
  Checksums(d, 0x1FFC, d + 0x1FFC);
}
void FixBatChecksums(u8* b)
{
  Checksums(b + 4, BLOCK_SIZE - 4, b);
}

std::string Identity(const u8* dentry)
{
  // game code + maker + file name (Memcard::HasSameIdentity)
  std::string id(reinterpret_cast<const char*>(dentry), 6);
  id.append(reinterpret_cast<const char*>(dentry + 8), 0x20);
  return id;
}

// Memcard::GenerateFilename + Common::EscapeFileName
std::string GciName(const u8* dentry)
{
  auto field = [](const u8* p, size_t n) {
    std::string s;
    for (size_t i = 0; i < n && p[i]; ++i)
      s += static_cast<char>(p[i]);
    return s;
  };
  const std::string raw = field(dentry + 4, 2) + '-' + field(dentry, 4) + '-' + field(dentry + 8, 0x20);
  std::string name;
  for (size_t i = 0; i < raw.size(); ++i)
  {
    const char c = raw[i];
    if (c == '_' && i + 1 < raw.size() && raw[i + 1] == '_')
    {
      name += "__5f____5f__";
      ++i;
    }
    else if (static_cast<unsigned char>(c) <= 0x1F || std::strchr("\"*/:<>?\\|\x7f", c))
    {
      char esc[8];
      std::snprintf(esc, sizeof(esc), "__%02x__", static_cast<unsigned char>(c));
      name += esc;
    }
    else
      name += c;
  }
  return name + ".gci";
}

bool ReadFile(const fs::path& path, std::vector<u8>& out)
{
  std::ifstream f(path, std::ios::binary);
  if (!f)
    return false;
  out.assign(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
  return true;
}

// SKIES_CARD_FAIL=N: the first N writes fail (tests)
bool TestFail()
{
  static int s_left = [] {
    const char* v = std::getenv("SKIES_CARD_FAIL");
    return v ? std::atoi(v) : 0;
  }();
  return s_left > 0 && s_left-- > 0;
}

bool WriteStaged(const fs::path& path, const std::vector<u8>& bytes)
{
  const fs::path staged = path.string() + ".tmp";
  std::error_code ec;
  bool wrote = false;
  {
    std::ofstream f(staged, std::ios::binary | std::ios::trunc);
    f.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    f.close();  // writes the rest: a full disk shows here
    wrote = static_cast<bool>(f);
  }
  if (!wrote)
  {
    fs::remove(staged, ec);  // closed by now: Windows can't remove an open file
    return false;
  }
  fs::rename(staged, path, ec);  // if only this fails the .tmp stays: it is the whole new save
  return !ec;
}

bool WriteFileAtomic(const fs::path& path, const std::vector<u8>& bytes)
{
  return !TestFail() && WriteStaged(path, bytes);
}

// Memcard::InitializeHeaderData: the serial is the SRAM flash ID scrambled by the format time.
void FormatHeader(const u8* flash_id, bool shift_jis, u64 format_time)
{
  u8* h = Block(0);
  std::memset(h, 0xFF, BLOCK_SIZE);
  u64 rand = format_time;
  for (int i = 0; i < 12; ++i)
  {
    rand = ((rand * 0x41c64e6dull) + 0x3039ull) >> 16;
    h[i] = static_cast<u8>(flash_id[i] + static_cast<u32>(rand));
    rand = ((rand * 0x41c64e6dull) + 0x3039ull) >> 16;
    rand &= 0x7fffull;
  }
  for (int i = 0; i < 8; ++i)
    h[12 + i] = static_cast<u8>(format_time >> (56 - 8 * i));
  std::memset(h + 20, 0, 4);  // SRAM rtc bias (0)
  std::memset(h + 24, 0, 4);  // SRAM language (English)
  std::memset(h + 28, 0, 4);  // DTV status
  Put16(h + 32, 0);           // device ID
  Put16(h + 34, SIZE_MBITS);
  Put16(h + 36, shift_jis ? 1 : 0);
  FixHeaderChecksums(h);
}

// Sram.cpp SetCardFlashID: the SRAM keeps the unscrambled flash ID the CARD library checks the
// header's serial against.
void SetSramFlashId(u8* sram, const u8* header)
{
  u64 rand = 0;
  for (int i = 0; i < 8; ++i)
    rand = (rand << 8) | header[12 + i];
  u8 sum = 0;
  for (int i = 0; i < 12; ++i)
  {
    rand = ((rand * 0x41c64e6dull) + 0x3039ull) >> 16;
    sram[0x18 + i] = static_cast<u8>(header[i] - static_cast<u8>(rand));
    sum = static_cast<u8>(sum + sram[0x18 + i]);
    rand = ((rand * 0x41c64e6dull) + 0x3039ull) >> 16;
    rand &= 0x7fffull;
  }
  sram[0x3E] = sum ^ 0xFF;
}

// A free name for a file put aside: NAME.gci.replaced, then .replaced2, .replaced3 ... Never .gci at the end: no start loads
// one, or offers it as the newest save. None is ever written over or deleted.
fs::path AsideName(const fs::path& name, const char* ending)
{
  std::error_code ec;
  fs::path kept = name.string() + ending;
  for (int n = 2; fs::exists(fs::symlink_status(kept, ec)); ++n)
    kept = name.string() + ending + std::to_string(n);
  return kept;
}

// The same save, but for the card block it begins at (LoadFolder gives each a new one)
bool SameSave(const std::vector<u8>& a, const std::vector<u8>& b)
{
  return a.size() == b.size() && a.size() >= DENTRY_SIZE && std::equal(a.begin(), a.begin() + 0x36, b.begin()) &&
         std::equal(a.begin() + 0x38, a.end(), b.begin() + 0x38);
}

// SKIES_CARD_KEEP_FAIL=N: the first N files can't be put aside (tests)
bool TestKeepFail()
{
  static int s_left = [] {
    const char* v = std::getenv("SKIES_CARD_KEEP_FAIL");
    return v ? std::atoi(v) : 0;
  }();
  return s_left > 0 && s_left-- > 0;
}

// The file a save is about to be written over isn't the one this run knows: a loaded state took the card back to an older time.
// It is copied beside itself first. False when that didn't work: then nothing may be written over it.
bool KeepAside(const fs::path& path, const std::string& id, const std::vector<u8>& there)
{
  const auto last = s_kept.find(id);
  if (last != s_kept.end() && last->second == there)
    return true;
  const fs::path kept = AsideName(path, ".replaced");
  if (TestKeepFail() || !WriteStaged(kept, there))
  {
    Log("[card] %s is there from another time and can't be put aside\n", path.filename().string().c_str());
    return false;
  }
  std::error_code ec, ignored;
  const fs::file_time_type date = fs::last_write_time(path, ec);
  if (!ec)
    fs::last_write_time(kept, date, ignored);
  s_kept[id] = there;
  Log("[card] %s is there from another time: kept as %s\n", path.filename().string().c_str(),
      kept.filename().string().c_str());
  return true;
}

// The game makes a save in steps: the old one is deleted, a new one created, filled, and at the very end its entry gets the
// picture and the text (docs/save.md of the decomp). Only then it is whole: the text's place is set, and the XOR over its data is
// right. A file of another shape (none is known) counts as whole.
bool SaveWhole(const std::vector<u8>& bytes)
{
  constexpr size_t PAYLOAD = DENTRY_SIZE + 0x1440, PAYLOAD_SIZE = 0x3200;
  const char* const name = reinterpret_cast<const char*>(bytes.data() + 8);
  if (bytes.size() != DENTRY_SIZE + 3 * size_t(BLOCK_SIZE) ||
      (std::strncmp(name, "SA_LEGENDS.", 11) != 0 && std::strncmp(name, "EA_LEGEND.", 10) != 0))
    return true;
  if (BE32(bytes.data() + 0x3C) == 0xFFFFFFFF || std::memcmp(bytes.data() + PAYLOAD, "EA_LEGEND v1.01", 16) != 0)
    return false;
  u32 sum = 0;
  for (size_t at = 0; at < PAYLOAD_SIZE; at += 4)
    sum ^= BE32(bytes.data() + PAYLOAD + at);
  return sum == 0;
}

// Up to v0.95.1 a save made after an older state was loaded could land in a second file, the save's own name with one more 0
// at the end (...LEGENDS.0000.gci), and the next start took the first of the two: the old one
bool HasExtraZeros(const fs::path& path, const std::string& own_name)
{
  const std::string own = fs::path(own_name).stem().string(), stem = path.stem().string();
  return path.extension() == ".gci" && stem.size() > own.size() && stem.size() <= own.size() + 10 &&
         stem.compare(0, own.size(), own) == 0 && stem.find_first_not_of('0', own.size()) == std::string::npos;
}

// Two such files of one save: the newer one gets the save's own name, the other is kept beside it as .older. Nothing is
// deleted. The file's date decides. The time inside the save can't: after a state was loaded the game's clock goes on from
// the state's time, so the newer save may hold the earlier time. Only files dated within 10 seconds of each other (a folder
// that was copied) go by the time inside.
void MergeDoubles(const std::string& game_code)
{
  struct Copy
  {
    fs::path path;
    fs::file_time_type date;
    u32 stamp;
  };
  std::map<std::string, std::vector<Copy>> saves;  // the save's own file name -> its files
  std::error_code ec;
  for (const auto& entry : fs::directory_iterator(s_folder, ec))
  {
    std::error_code file_ec;
    if (!entry.is_regular_file(file_ec) || entry.path().extension() != ".gci")
      continue;
    u8 dentry[DENTRY_SIZE];
    std::ifstream f(entry.path(), std::ios::binary);
    if (!f.read(reinterpret_cast<char*>(dentry), DENTRY_SIZE) || std::memcmp(dentry, game_code.data(), 4) != 0)
      continue;
    const u16 count = BE16(dentry + 0x38);
    if (count == 0 || fs::file_size(entry.path(), file_ec) != DENTRY_SIZE + size_t(count) * BLOCK_SIZE)
      continue;
    const std::string own = GciName(dentry);
    if (entry.path().filename() != fs::path(own) && !HasExtraZeros(entry.path(), own))
      continue;
    const fs::file_time_type date = entry.last_write_time(file_ec);
    if (file_ec)
      return;  // no date, no choice: all stays as it is
    saves[own].push_back({entry.path(), date, BE32(dentry + 0x28)});
  }
  const auto newer = [](const Copy& a, const Copy& b) {
    constexpr std::chrono::seconds CLOSE{10};
    if (a.date > b.date ? a.date - b.date > CLOSE : b.date - a.date > CLOSE)
      return a.date > b.date;
    return a.stamp > b.stamp;
  };
  for (const auto& [own, copies] : saves)
  {
    const fs::path name = s_folder / own;
    if (copies.size() == 1 && copies[0].path == name)
      continue;
    const Copy* best = &copies[0];
    for (const Copy& copy : copies)
      if (newer(copy, *best))
        best = &copy;
    // A file with the save's own name goes aside even when it wasn't counted above (cut short): nothing is written over
    std::vector<fs::path> aside;
    if (best->path != name && fs::exists(name, ec))
      aside.push_back(name);
    for (const Copy& copy : copies)
      if (&copy != best && copy.path != name)
        aside.push_back(copy.path);
    bool moved = true;
    for (const fs::path& path : aside)
    {
      const fs::path kept = AsideName(name, ".older");
      fs::rename(path, kept, ec);
      moved = moved && !ec;
      Log("[card] two files of one save: %s is the older one, kept as %s%s%s\n", path.filename().string().c_str(),
          kept.filename().string().c_str(), ec ? ", failed: " : "", ec ? ec.message().c_str() : "");
    }
    if (best->path == name || !moved)
      continue;
    fs::rename(best->path, name, ec);  // if this fails it is loaded under its longer name, and the next start tries again
    Log("[card] %s is the newer one, now %s%s%s\n", best->path.filename().string().c_str(), own.c_str(),
        ec ? ", failed: " : "", ec ? ec.message().c_str() : "");
  }
}

// Lays out the folder's saves for this game, as GCMemcardDirectory's constructor with
// "current game only" on; saves of other games stay untouched in the folder.
void LoadFolder(const std::string& game_code)
{
  u8* dir = Block(1);
  u8* bat = Block(3);
  std::memset(dir, 0xFF, BLOCK_SIZE);
  Put16(dir + 0x1FFA, 0);  // update counter
  std::memset(bat, 0, BLOCK_SIZE);
  u16 free_blocks = static_cast<u16>(CARD_BLOCKS - SYSTEM_BLOCKS);
  u16 last = SYSTEM_BLOCKS - 1;

  MergeDoubles(game_code);
  std::vector<fs::path> names;
  std::error_code ec;
  for (const auto& entry : fs::directory_iterator(s_folder, ec))
    if (entry.is_regular_file() && entry.path().extension() == ".gci")
      names.push_back(entry.path());
  std::sort(names.begin(), names.end());  // Dolphin's DoFileSearch order

  u32 index = 0;
  for (const fs::path& path : names)
  {
    std::vector<u8> bytes;
    if (!ReadFile(path, bytes) || bytes.size() < DENTRY_SIZE)
      continue;
    const u8* dentry = bytes.data();
    if (std::memcmp(dentry, game_code.data(), 4) != 0)
      continue;
    const u16 count = BE16(dentry + 0x38);
    if (count == 0 || bytes.size() != DENTRY_SIZE + size_t(count) * BLOCK_SIZE)
    {
      Log("[card] %s: size doesn't match its %u blocks, not loaded\n", path.filename().string().c_str(),
          count);
      continue;
    }
    const std::string id = Identity(dentry);
    if (s_files.count(id))
    {
      Log("[card] %s: same save as %s, not loaded\n", path.filename().string().c_str(),
          s_files[id].path.filename().string().c_str());
      continue;
    }
    if (index >= DIRLEN || count > free_blocks)
    {
      Log("[card] %s: no room on the card, not loaded\n", path.filename().string().c_str());
      continue;
    }
    // BlockAlloc::AssignBlocksContiguous
    const u16 first = static_cast<u16>(last + 1);
    for (u16 b = first; b < first + count; ++b)
      Put16(bat + 0xA + (b - SYSTEM_BLOCKS) * 2, b + 1 == first + count ? 0xFFFF : b + 1);
    last = static_cast<u16>(first + count - 1);
    free_blocks = static_cast<u16>(free_blocks - count);
    u8* slot = dir + index * DENTRY_SIZE;
    std::memcpy(slot, dentry, DENTRY_SIZE);
    Put16(slot + 0x36, first);
    // the file as the card holds it now, so an unchanged save isn't written back
    Put16(bytes.data() + 0x36, first);
    std::memcpy(Block(first), bytes.data() + DENTRY_SIZE, size_t(count) * BLOCK_SIZE);
    s_files[id] = {path, std::move(bytes)};
    ++index;
    Log("[card] loaded %s (%u blocks at %u)\n", path.filename().string().c_str(), count, first);
  }
  Put16(bat + 6, free_blocks);
  Put16(bat + 8, last);
  FixDirChecksums(dir);
  FixBatChecksums(bat);
  std::memcpy(Block(2), dir, BLOCK_SIZE);
  std::memcpy(Block(4), bat, BLOCK_SIZE);
}

// Another file name for a save that must not go over the file with its own name: one more 0. MergeDoubles puts that right at
// the next start, by the files' dates. Empty: none is free.
fs::path SecondName(const fs::path& own)
{
  std::error_code ec;
  fs::path path = own;
  for (int j = 0; j < 10; ++j)
  {
    path = path.parent_path() / (path.stem().string() + "0.gci");
    if (!fs::exists(fs::symlink_status(path, ec)))
      return path;
  }
  return {};
}

// early: the last write is less than a second old, so the game may be in the middle of a save. Then nothing half made goes to
// the disk, and no file goes away.
Result Flush(bool early)
{
  if (!s_present)
    return Result::Good;
  Result result = Result::Good;
  s_no_older = false;
  // The live copies are the ones with the higher update counter (GCMemcardDirectory::SyncSaves).
  const u8* dir = static_cast<s16>(BE16(Block(1) + 0x1FFA)) > static_cast<s16>(BE16(Block(2) + 0x1FFA))
                      ? Block(1)
                      : Block(2);
  const u8* bat = static_cast<s16>(BE16(Block(4) + 4)) > static_cast<s16>(BE16(Block(3) + 4))
                      ? Block(4)
                      : Block(3);
  std::map<std::string, bool> seen;
  for (u32 i = 0; i < DIRLEN; ++i)
  {
    const u8* dentry = dir + i * DENTRY_SIZE;
    if (BE32(dentry) == 0xFFFFFFFF)
      continue;
    const u16 count = BE16(dentry + 0x38);
    std::vector<u8> bytes(dentry, dentry + DENTRY_SIZE);
    bytes.reserve(DENTRY_SIZE + size_t(count) * BLOCK_SIZE);
    u16 block = BE16(dentry + 0x36);
    bool ok = true;
    for (u16 n = 0; n < count; ++n)
    {
      if (block < SYSTEM_BLOCKS || block >= CARD_BLOCKS)
      {
        ok = false;
        break;
      }
      bytes.insert(bytes.end(), Block(block), Block(block) + BLOCK_SIZE);
      block = BE16(bat + 0xA + (block - SYSTEM_BLOCKS) * 2);
    }
    const std::string id = Identity(dentry);
    seen[id] = true;
    if (!ok || block != 0xFFFF)
    {
      // a save mid-update (directory and block map out of step): keep the old file
      if (!early)
        Log("[card] save %u: block chain doesn't match its %u blocks, not written\n", i, count);
      if (result == Result::Good)
        result = Result::Middle;
      continue;
    }
    auto it = s_files.find(id);
    if (it != s_files.end() && it->second.bytes == bytes)
      continue;
    if (early && !SaveWhole(bytes))
    {
      if (result == Result::Good)
        result = Result::Middle;
      continue;
    }
    const fs::path own = it != s_files.end() ? it->second.path : s_folder / GciName(dentry);
    fs::path path = own;
    // A state from before this file's time was loaded: the file is another one than this run knows, or not known at all.
    // The new save goes over it, as on a card, and the old one is kept beside it.
    std::error_code ec;
    const bool there_is_one = fs::status(own, ec).type() != fs::file_type::not_found;  // (can't tell: yes)
    bool second = false;  // the old file couldn't be kept: the new save goes beside it
    if (there_is_one)
    {
      std::vector<u8> there;
      const bool read = ReadFile(own, there);
      if (!read || it == s_files.end() || !SameSave(there, it->second.bytes))
        second = !read || there.size() < DENTRY_SIZE || Identity(there.data()) != id || !KeepAside(own, id, there);
    }
    if (second)
      path = SecondName(own);
    const auto start = std::chrono::steady_clock::now();
    if (!path.empty() && WriteFileAtomic(path, bytes))
    {
      ++s_written;
      Log("[card] wrote %s (%u blocks), %.1f ms\n", path.filename().string().c_str(), count,
          std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count());
      if (second)
        Log("[card] the old %s stays, the new save is in a file of its own\n", own.filename().string().c_str());
      s_second |= second;
      if (const std::string name = GciName(dentry); HasExtraZeros(path, name))
      {
        // MergeDoubles goes by the dates, and by the game's own clock when they are close: that one went back with the state
        const fs::file_time_type old = fs::last_write_time(s_folder / name, ec);
        std::error_code date_ec;
        const fs::file_time_type now = fs::last_write_time(path, date_ec);
        if (!ec && !date_ec && now < old + std::chrono::seconds(12))
          fs::last_write_time(path, old + std::chrono::seconds(12), date_ec);
      }
      s_files[id] = {path, std::move(bytes)};
    }
    else
    {
      ++s_failed;
      s_no_older |= !there_is_one;
      result = Result::Failed;
      Log("[card] couldn't write %s (failure %u)\n",
          (s_failed == 1 ? own : own.filename()).string().c_str(), s_failed);
    }
  }
  for (auto it = s_files.begin(); it != s_files.end();)
  {
    if (seen.count(it->first))
    {
      ++it;
      continue;
    }
    if (early)  // the game deletes a save just before it makes it anew
    {
      if (result == Result::Good)
        result = Result::Middle;
      ++it;
      continue;
    }
    std::error_code ec;
    const fs::path deleted = AsideName(it->second.path, ".deleted");
    fs::rename(it->second.path, deleted, ec);
    Log("[card] save deleted: %s -> .deleted%s%s\n", it->second.path.filename().string().c_str(),
        ec ? ", failed: " : "", ec ? ec.message().c_str() : "");
    it = s_files.erase(it);
  }
  if (result == Result::Good)
    s_dirty = false;
  return result;
}

bool Early()
{
  return s_dirty && Now() - s_last_write < FLUSH_DELAY;
}

Result FlushAndTell()
{
  const Result result = Flush(Early());
  if (result == Result::Good)
  {
    if (s_unsaved)
      MenuMessage("Your save is on the disk now.", 4000);
    s_unsaved = false;
    return result;
  }
  s_retry_at = std::chrono::steady_clock::now() + RETRY;
  if (result == Result::Middle)
    return result;
  s_unsaved = true;
  if (s_told)
    return result;
  s_told = true;
  MenuMessage("Your save is NOT on the disk. Is the disk full?", 10000);
  MenuMessage("Free some space. The game tries again by itself.", 10000);
  return result;
}

void FlushEvent(u64)
{
  s_block_end = false;
  FlushAndTell();
}

void NoteWrite(u32 address, u32 length)
{
  if (Now() - s_last_write > FLUSH_DELAY)
    s_told = false;  // a new save of the player's: worth a new message, but one only, not one for each of its blocks
  s_dirty = true;
  s_last_write = Now();
  // GCMemcardDirectory flushes after a write that ends a block
  if ((address + length) % BLOCK_SIZE == 0)
  {
    s_block_end = true;
    Schedule(EV_CARD_FLUSH, FLUSH_DELAY, FlushEvent);
  }
}

void CardRead(u32 address, u32 length, u8* out)
{
  for (u32 i = 0; i < length; ++i)
    out[i] = s_card[(address + i) % CARD_BYTES];
}

void CardWrite(u32 address, u32 length, const u8* in)
{
  for (u32 i = 0; i < length; ++i)
    s_card[(address + i) % CARD_BYTES] = in[i];
  NoteWrite(address, length);
}

void CmdDone(u64)
{
  // The game waits for this interrupt after each page, and says "Saving completed." only after the last one: a save that is
  // whole now goes to the disk first, however long that takes. No guest time passes meanwhile, so the card library's limit
  // (100 ms a page, then an I/O error) isn't touched.
  if (s_block_end)
  {
    s_block_end = false;
    if (FlushAndTell() != Result::Middle)  // else not whole yet: the event looks again
      Deschedule(EV_CARD_FLUSH);
  }
  s_status |= MC_STATUS_READY;
  s_status &= ~MC_STATUS_BUSY;
  s_interrupt_set = true;
  ExiUpdateInterrupts();
}

void CmdDoneLater(u64 cycles)
{
  Schedule(EV_CARD_CMD, cycles, CmdDone);
}

void TransferDone(u64)
{
  ExiTransferComplete(0);
}
}  // namespace

bool CardInsert(const std::string& user_dir, const std::string& game_id, u8* sram)
{
  s_present = false;
  s_files.clear();
  s_kept.clear();
  if (user_dir.empty() || game_id.size() < 4)
    return false;
  const char region = game_id[3];
  const char* region_dir = region == 'J' ? "JAP" : DiscRunsAsNtsc() ? "USA" : "EUR";
  s_folder = fs::path(user_dir) / "GC" / region_dir / "Card A";
  std::error_code ec;
  fs::create_directories(s_folder, ec);
  if (!fs::is_directory(s_folder))
  {
    Log("[card] %s is not a folder; no memory card\n", s_folder.string().c_str());
    s_no_folder = true;
    return false;
  }
  s_card.assign(CARD_BYTES, 0xFF);
  // EXI.cpp: the header formatted from the SRAM's slot A flash ID at the emulated clock's time
  // (the wall clock, or SKIES_RTC for repeatable runs)
  const u64 format_time = RtcSeconds();
  FormatHeader(sram + 0x18, region == 'J', format_time);
  LoadFolder(game_id.substr(0, 4));
  SetSramFlashId(sram, Block(0));

  s_command = NintendoID;
  s_status = MC_STATUS_BUSY | MC_STATUS_UNLOCKED | MC_STATUS_READY;
  s_position = 0;
  s_interrupt_switch = 0;
  s_interrupt_set = false;
  s_block_end = false;
  std::memset(s_program, 0, sizeof(s_program));
  SchedRegister(EV_CARD_CMD, CmdDone);
  SchedRegister(EV_CARD_XFER, TransferDone);
  SchedRegister(EV_CARD_FLUSH, FlushEvent);
  s_present = true;
  Log("[card] slot A: %s, %zu save(s)\n", s_folder.string().c_str(), s_files.size());
  return true;
}

// The card as a save state holds it (as Dolphin's GCMemcardDirectory::DoState): its image and the
// saves known on disk, so a loaded state's card is the one its game saw. Nothing is written back
// until the game writes again; files are named relative to this run's card folder.
void CardDoState(StateIO& p)
{
  bool present = s_present;
  p.Do(present);
  if (p.Reading() && present != s_present)
  {
    p.Fail(present ? "the state has a memory card and this run has none (start with --user)" :
                     "the state has no memory card and this run has one");
    return;
  }
  if (!present)
    return;
  // Keep the vector's original on-disk length prefix, but never resize
  // the live card under the native load's rollback journal.
  u64 card_size = s_card.size();
  p.Do(card_size);
  if (card_size != CARD_BYTES || s_card.size() != CARD_BYTES)
  {
    p.Fail("the state's memory card has another size");
    return;
  }
  p.DoMemory(s_card.data(), s_card.size());
  p.Do(s_command);
  p.Do(s_status);
  p.Do(s_position);
  p.Do(s_address);
  p.Do(s_interrupt_switch);
  p.Do(s_interrupt_set);
  p.DoArray(s_program, sizeof(s_program));
  p.Do(s_last_access);
  u64 count = s_files.size();
  p.Do(count);
  if (!p.Reading())
  {
    for (auto& [id, file] : s_files)
    {
      std::string key = id, name = file.path.filename().string();
      p.Do(key);
      p.Do(name);
      p.Do(file.bytes);
    }
    return;
  }
  s_files.clear();
  for (u64 i = 0; i < count && p.Ok(); ++i)
  {
    std::string key, name;
    SaveFile file;
    p.Do(key);
    p.Do(name);
    p.Do(file.bytes);
    // A file of the card's folder only: the name is the state's, and Flush writes to (or renames) this path
    const fs::path leaf = fs::path(name).filename();
    if (leaf.empty() || leaf != fs::path(name) || leaf == "." || leaf == "..")
    {
      p.Fail("the state's memory card names a file outside the card's folder");
      break;
    }
    file.path = s_folder / leaf;
    // A state of v0.95.1 or older may know the save by its name with one more 0 (MergeDoubles): the next save would hide there
    if (file.bytes.size() >= DENTRY_SIZE)
      if (const std::string own = GciName(file.bytes.data()); HasExtraZeros(leaf, own))
        file.path = s_folder / own;
    s_files[key] = std::move(file);
  }
}

int CardNewestSaveFile()
{
  const std::string code(reinterpret_cast<const char*>(DiscHeader()), 4);
  std::error_code ec;
  fs::path newest;
  fs::file_time_type newest_time;
  for (const fs::directory_entry& entry : fs::directory_iterator(s_folder, ec))
  {
    const std::string name = entry.path().filename().string();
    if (entry.path().extension() != ".gci" || name.find(code) == std::string::npos)
      continue;
    std::error_code time_ec;
    const fs::file_time_type written = entry.last_write_time(time_ec);
    if (!time_ec && (newest.empty() || written > newest_time))
    {
      newest = entry.path();
      newest_time = written;
    }
  }
  // The launcher's CardSaveFile: the stem's last 3 digits plus one
  const std::string stem = newest.stem().string();
  const std::size_t dot = stem.rfind('.');
  if (newest.empty() || dot == std::string::npos || stem.size() - dot != 4)
    return 0;
  int number = 0;
  for (char c : stem.substr(dot + 1))
  {
    if (c < '0' || c > '9')
      return 0;
    number = number * 10 + (c - '0');
  }
  return number <= 98 ? number + 1 : 0;
}

double CardSecondsSinceLastAccess()
{
  return static_cast<double>(Now() - s_last_access) / CPU_HZ;
}

// Each frame, game thread
void CardFrameEnd()
{
  if (s_no_folder)
  {
    s_no_folder = false;
    MenuMessage("No memory card: the save folder can't be used.", 10000);
  }
  if (s_second)
  {
    s_second = false;
    MenuMessage("Your old save couldn't be copied. The new save is in a file of its own.", 8000);
  }
  if (!s_unsaved || !s_present || g_state_request || IsScheduled(EV_CARD_FLUSH) ||
      CardSecondsSinceLastAccess() < 2.0 || std::chrono::steady_clock::now() < s_retry_at)
    return;
  ++s_retried;
  FlushAndTell();
}

// A state is about to be loaded, its card over this one: what the game saved in the last second goes to the disk first
void CardBeforeStateLoad()
{
  if (s_dirty || s_unsaved)
    s_unsaved = Flush(Early()) == Result::Failed;
}

// A state was loaded: the card is another one now, and stays off the disk until the game writes to it. Also when it was
// made in the second after a save: that flush would put the old save over a newer one
void CardStateLoaded()
{
  Deschedule(EV_CARD_FLUSH);
  if (s_unsaved)
    Log("[card] a state was loaded over a save that never reached the disk\n");
  s_unsaved = s_dirty = s_told = s_block_end = false;
}

void CardShutdown()
{
  // Not for a loaded state's card the game hasn't written to: it may be older than the file
  const bool waiting = s_dirty || s_unsaved || IsScheduled(EV_CARD_FLUSH);
  Deschedule(EV_CARD_FLUSH);
  if (waiting)
  {
    const Result result = Flush(Early());
    if (result == Result::Middle)
      Log("[card] closed in the middle of a save: the file from before stays\n");
    s_unsaved = result == Result::Failed || (result == Result::Middle && s_unsaved);
  }
  if (s_present)
    Log("[card] saves written %u, failed %u, tried again %u, still missing %d; quick reads %llu\n", s_written, s_failed,
        s_retried, s_unsaved ? 1 : 0, static_cast<unsigned long long>(s_quick_reads));
}

bool CardUnsaved()
{
  return s_unsaved;
}

// The last chance, after the player made room (main.cpp)
bool CardTryAgain()
{
  ++s_retried;
  s_unsaved = Flush(Early()) == Result::Failed;
  Log("[card] last try: %s\n", s_unsaved ? "failed" : "written");
  return !s_unsaved;
}

bool CardOlderSaveKept()
{
  return !s_no_older;
}

bool CardPresent()
{
  return s_present;
}

bool CardInterruptSet()
{
  return s_present && s_interrupt_switch && s_interrupt_set;
}

// EXI_DeviceMemoryCard.cpp SetCS
void CardSetCs(bool selected)
{
  if (!s_present)
    return;
  s_last_access = Now();
  if (selected)
  {
    s_position = 0;
    return;
  }
  switch (s_command)
  {
  case SectorErase:
    if (s_position > 2)
    {
      const u32 block = (s_address & (CARD_BYTES - 1)) / BLOCK_SIZE;
      std::memset(Block(block), 0xFF, BLOCK_SIZE);
      s_status |= MC_STATUS_BUSY;
      s_status &= ~MC_STATUS_READY;
      CmdDoneLater(5000);
    }
    break;
  case ChipErase:
    // GCMemcardDirectory::ClearAll does nothing (a format rewrites the system blocks anyway)
    if (s_position > 2)
      s_status &= ~MC_STATUS_BUSY;
    break;
  case PageProgram:
    if (s_position >= 5)
    {
      int count = static_cast<int>(s_position) - 5;
      int i = 0;
      s_status &= ~MC_STATUS_BUSY;
      while (count--)
      {
        CardWrite(s_address, 1, &s_program[i++]);
        i &= 127;
        s_address = (s_address & ~0x1FFu) | ((s_address + 1) & 0x1FF);
      }
      CmdDoneLater(5000);
    }
    break;
  default:
    break;
  }
}

// EXI_DeviceMemoryCard.cpp TransferByte
void CardTransferByte(u8& byte)
{
  if (s_position == 0)
  {
    s_command = byte;
    byte = 0xFF;
    if (s_command == ClearStatus)
    {
      s_status &= ~(MC_STATUS_PROGRAMEERROR | MC_STATUS_ERASEERROR);
      s_status |= MC_STATUS_READY;
      s_interrupt_set = false;
      s_position = 0;
    }
  }
  else
  {
    switch (s_command)
    {
    case NintendoID:
      if (s_position == 1)
        byte = 0x80;
      else
        byte = static_cast<u8>(u32(SIZE_MBITS) >> (24 - (((s_position - 2) & 3) * 8)));
      break;
    case ReadArray:
      switch (s_position)
      {
      case 1:
        s_address = u32(byte) << 17;
        byte = 0xFF;
        break;
      case 2:
        s_address |= u32(byte) << 9;
        break;
      case 3:
        s_address |= u32(byte & 3) << 7;
        break;
      case 4:
        s_address |= byte & 0x7F;
        break;
      }
      if (s_position > 1)
      {
        CardRead(s_address & (CARD_BYTES - 1), 1, &byte);
        if (s_position >= 9)
          s_address = (s_address & ~0x1FFu) | ((s_address + 1) & 0x1FF);
      }
      break;
    case ReadStatus:
      byte = s_status;
      break;
    case ReadID:
      if (s_position == 1)
        byte = static_cast<u8>(CARD_ID >> 8);
      else
        byte = static_cast<u8>((s_position & 1) ? CARD_ID : (CARD_ID >> 8));
      break;
    case SectorErase:
      if (s_position == 1)
        s_address = u32(byte) << 17;
      else if (s_position == 2)
        s_address |= u32(byte) << 9;
      byte = 0xFF;
      break;
    case SetInterrupt:
      if (s_position == 1)
        s_interrupt_switch = byte;
      byte = 0xFF;
      break;
    case ChipErase:
      byte = 0xFF;
      break;
    case PageProgram:
      switch (s_position)
      {
      case 1:
        s_address = u32(byte) << 17;
        break;
      case 2:
        s_address |= u32(byte) << 9;
        break;
      case 3:
        s_address |= u32(byte & 3) << 7;
        break;
      case 4:
        s_address |= byte & 0x7F;
        break;
      }
      if (s_position >= 5)
        s_program[(s_position - 5) & 0x7F] = byte;
      byte = 0xFF;
      break;
    default:
      Log("[card] unknown command %02x\n", s_command);
      byte = 0xFF;
      break;
    }
  }
  ++s_position;
}

// The save menu reads the card's directory and then every save, 40 KB each, and the picture stands meanwhile: a tenth of a second and
// 80 ms a save. There the card answers four times as fast (SKIES_CARD_READS=0: at the card's own speed everywhere). Only there, in a
// field that runs (mode 6, state 8): starting, Continue and the title's list keep their time, and so does every write.
constexpr u32 FIELD_STATE = 0x28, FIELD_RUNS = 8;  // as in hw_di.cpp
static bool QuickRead()
{
  static const bool enabled = [] {
    const char* value = std::getenv("SKIES_CARD_READS");
    return !value || std::string_view(value) != "0";
  }();
  if (!enabled || Read32(Tuning().mode) != 6 || Read32(Tuning().map + FIELD_STATE) != FIELD_RUNS)
    return false;
  ++s_quick_reads;
  return true;
}

// DMA reads and writes move the whole length at s_address (set up by the immediate command
// bytes); the transfer-complete interrupt comes later at the card's read / write speed.
void CardDmaRead(u8* ram, u32 length)
{
  CardRead(s_address, length, ram);
  Schedule(EV_CARD_XFER, u64(length) * READ_CYCLES_PER_BYTE / (QuickRead() ? 4 : 1), TransferDone);
}

void CardDmaWrite(const u8* ram, u32 length)
{
  CardWrite(s_address, length, ram);
  Schedule(EV_CARD_XFER, u64(length) * WRITE_CYCLES_PER_BYTE, TransferDone);
}
}  // namespace host
