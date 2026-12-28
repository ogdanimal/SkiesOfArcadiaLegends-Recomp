// SPDX-License-Identifier: GPL-3.0-or-later
// A save as the game writes it (create, contents, status), page by page, against hw_memcard.cpp with a clock of its own: the
// file must be on the disk at the moment the card says that the LAST page is done, and not before. Then the same with a disk
// that refuses the first try. Exit 0 = good. From the repository's root:
//   c++ -std=c++20 -Istandalone/src -Ilib/ModernGekko/vendor/dolphin/GXRuntime/include tools/card-order-test.cpp -o /tmp/card-order-test
//   /tmp/card-order-test NEW_EMPTY_FOLDER; SKIES_CARD_FAIL=1 /tmp/card-order-test NEW_EMPTY_FOLDER_2
#include "../standalone/src/hw_memcard.cpp"

namespace host
{
u64 clock_now = 0;
struct Slot { u64 when = ~u64{0}; EventFn fn = nullptr; } slots[EV_COUNT];
bool g_state_request = false;
u64 Now() { return clock_now; }
void SchedRegister(EventId, EventFn) {}
void Schedule(EventId id, u64 cycles, EventFn fn) { slots[id] = {clock_now + cycles, fn}; }
void Deschedule(EventId id) { slots[id].when = ~u64{0}; }
bool IsScheduled(EventId id) { return slots[id].when != ~u64{0}; }
void RunUntil(u64 end)
{
  for (;;)
  {
    Slot* next = nullptr;
    for (Slot& s : slots)
      if (s.when <= end && (!next || s.when < next->when))
        next = &s;
    if (!next)
      break;
    clock_now = next->when;
    next->when = ~u64{0};
    next->fn(0);
  }
  clock_now = end;
}
u32 RtcSeconds() { return 847000789; }
bool DiscRunsAsNtsc() { return true; }
const u8* DiscHeader() { return reinterpret_cast<const u8*>("GEAE8P"); }
void MenuMessage(const std::string& text, int) { std::printf("message: %s\n", text.c_str()); }
void Log(const char* format, ...)
{
  va_list args;
  va_start(args, format);
  std::vprintf(format, args);
  va_end(args);
}
void ExiTransferComplete(u32) { CardSetCs(false); }  // the library's answer: the page may be programmed

fs::path wanted;
std::vector<u8> save;
int pages = 0, first_seen = 0;  // the page at whose end the file was there first
void ExiUpdateInterrupts()
{
  std::vector<u8> there;
  if (!first_seen && ReadFile(wanted, there) && there == save)
    first_seen = pages;
}
void SendBytes(std::initializer_list<u8> bytes)
{
  CardSetCs(true);
  for (u8 b : bytes)
    CardTransferByte(b);
}
void Wait() { while (IsScheduled(EV_CARD_CMD) || IsScheduled(EV_CARD_XFER)) RunUntil(std::min(slots[EV_CARD_CMD].when, slots[EV_CARD_XFER].when)); }
void WriteBlock(u32 block, const std::vector<u8>& data)
{
  const u32 at = block * BLOCK_SIZE;
  SendBytes({SectorErase, u8(at >> 17), u8(at >> 9)});
  CardSetCs(false);
  Wait();
  for (u32 i = 0; i < BLOCK_SIZE; i += 128)
  {
    const u32 a = at + i;
    ++pages;
    SendBytes({PageProgram, u8(a >> 17), u8(a >> 9), u8((a >> 7) & 3), u8(a & 0x7F)});
    CardDmaWrite(data.data() + i, 128);
    Wait();
  }
}
std::vector<u8> Copy(u32 block) { return {Block(block), Block(block) + BLOCK_SIZE}; }
}  // namespace host

int main(int argc, char** argv)
{
  using namespace host;
  if (argc != 2 || fs::exists(argv[1]))
    return std::printf("card-order-test NEW_EMPTY_FOLDER\n"), 2;
  u8 sram[64] = {};
  if (!CardInsert(argv[1], "GEAE8P", sram))
    return 2;
  save.assign(DENTRY_SIZE + 3 * BLOCK_SIZE, 0);
  std::memcpy(save.data(), "GEAE8P", 6);
  save[6] = 0xFF;
  std::strcpy(reinterpret_cast<char*>(save.data()) + 8, "SA_LEGENDS.000");
  Put16(save.data() + 0x36, 5);
  Put16(save.data() + 0x38, 3);
  std::memcpy(save.data() + DENTRY_SIZE + 0x1440, "EA_LEGEND v1.01", 16);
  for (int i = 0; i < 4; ++i)  // the words of the payload add up to 0
    for (int w = 0; w < 4; ++w)
      save[DENTRY_SIZE + 0x1440 + 0x31FC + i] ^= save[DENTRY_SIZE + 0x1440 + w * 4 + i];
  wanted = s_folder / GciName(save.data());

  std::vector<u8> bat = Copy(4), dir = Copy(2);
  Put16(bat.data() + 4, BE16(Block(3) + 4) + 1);
  for (int b = 0; b < 3; ++b)
    Put16(bat.data() + 0xA + b * 2, b < 2 ? 6 + b : 0xFFFF);
  WriteBlock(4, bat);
  std::memcpy(dir.data(), save.data(), DENTRY_SIZE);
  std::memset(dir.data() + 0x3C, 0xFF, 4);  // a new file has no comment yet
  Put16(dir.data() + 0x1FFA, BE16(Block(1) + 0x1FFA) + 1);
  WriteBlock(2, dir);
  for (u32 b = 0; b < 3; ++b)
    WriteBlock(5 + b, {save.begin() + DENTRY_SIZE + b * BLOCK_SIZE, save.begin() + DENTRY_SIZE + (b + 1) * BLOCK_SIZE});
  std::memcpy(dir.data(), save.data(), DENTRY_SIZE);  // CARDSetStatus
  Put16(dir.data() + 0x1FFA, BE16(dir.data() + 0x1FFA) + 1);
  WriteBlock(1, dir);

  const bool fail = std::getenv("SKIES_CARD_FAIL") != nullptr;
  std::printf("%d pages, the file is there at the end of page %d (0: not yet)\n", pages, first_seen);
  bool good = fail ? first_seen == 0 && CardUnsaved() : first_seen == pages && !IsScheduled(EV_CARD_FLUSH);
  RunUntil(clock_now + 2 * u64(CPU_HZ));
  if (fail)
  {
    good = good && CardTryAgain();
    std::vector<u8> there;
    good = good && ReadFile(wanted, there) && there == save;
  }
  std::printf(good ? "good\n" : "BAD\n");
  return good ? 0 : 1;
}
