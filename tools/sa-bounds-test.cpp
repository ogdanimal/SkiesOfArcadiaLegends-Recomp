// SPDX-License-Identifier: GPL-3.0-or-later
// Exercise the actual module's bounds test on synthetic models. No game or save is launched.
// Build on Linux with C++20, -ldl and the module's GXRuntime/include and StaticRecomp include paths.
// Run with the module .so and the matching gamepatch.py output directory.
#include "StaticRecompABI.h"
#include <bit>
#include <cstdio>
#include <cstring>
#include <dlfcn.h>
#include <filesystem>
#include <fstream>
#include <vector>

static constexpr u32 LIST = 0x81000000, MATRIX = 0x81001000, RETURN = 0x80001000;
static std::vector<u8> ram(24 * 1024 * 1024);
static u8* Ptr(u32 address) { return ram.data() + (address - 0x80000000); }
static void Word(u32 address, u32 w)
{
  w = __builtin_bswap32(w);
  std::memcpy(Ptr(address), &w, 4);
}
static void Float(u32 address, float f) { Word(address, std::bit_cast<u32>(f)); }

static void Run(const StaticRecompModuleDesc& module, CPUState& c, u32 entry)
{
  c.ram = ram.data();
  c.ram_size = ram.size();
  c.gpr[1] = 0x807f0000;
  c.lr = RETURN;
  c.pc = entry;
  c.msr = 0xa032;
  c.hid2 = 0xe0000000;
  for (unsigned call = 0; call < 1000 && c.pc != RETURN; ++call)
  {
    c.cycle_budget = 10000;
    c.downcount = 0;
    if (!module.dispatch(&c, c.pc) || c.exception || c.program_exception)
      break;
  }
}

int main(int argc, char** argv)
{
  if (argc != 3)
    return 2;
  auto handle = dlopen(argv[1], RTLD_NOW);
  auto get = handle ? reinterpret_cast<StaticRecompGetModuleFn>(dlsym(handle, STATICRECOMP_GET_MODULE_SYMBOL)) : nullptr;
  if (!get)
  {
    std::fprintf(stderr, "%s\n", dlerror());
    return 2;
  }
  const auto* module = get();
  if (!module || module->abi_version != STATICRECOMP_ABI_VERSION ||
      module->cpu_abi_version != GXRUNTIME_CPU_ABI_VERSION || module->cpu_state_size != sizeof(CPUState))
    return 2;
  u32 entry = 0, farthest = 0, sky = 0, cloud = 0;
  const std::filesystem::path root(argv[2]);
  std::ifstream symbols(root / "patches.txt");
  for (std::string line; std::getline(symbols, line);)
  {
    std::sscanf(line.c_str(), "ws_node_beyond = %x", &entry);
    std::sscanf(line.c_str(), "ws_farthest = %x", &farthest);
    std::sscanf(line.c_str(), "ws_sky_list = %x", &sky);
    std::sscanf(line.c_str(), "ws_cloud_list = %x", &cloud);
  }
  if (!entry || !farthest)
    return 2;
  // The compiler keeps the bounds constants alongside the code in the DOL.
  // Populate the containing text section so the module sees its actual margin and scale.
  std::ifstream dol(root / "sys/main.dol", std::ios::binary);
  u32 header[43];
  if (!dol.read(reinterpret_cast<char*>(header), sizeof(header)))
    return 2;
  bool loaded = false;
  for (unsigned i = 0; i < 7; ++i)
  {
    const u32 address = __builtin_bswap32(header[i + 18]);
    const u32 size = __builtin_bswap32(header[i + 36]);
    if (entry < address || entry - address >= size)
      continue;
    if (address < 0x80000000 || address >= LIST || size > LIST - address)
      return 2;
    dol.seekg(__builtin_bswap32(header[i]));
    if (!dol.read(reinterpret_cast<char*>(Ptr(address)), size))
      return 2;
    loaded = true;
    break;
  }
  if (!loaded)
    return 2;
  const auto id = module->game_id;
  const u32 matrix_slot = !std::strcmp(id, "GEAE8P") ? 0x80347eb4 :
                          !std::strcmp(id, "GEAP8P") ? 0x8034b594 :
                          !std::strcmp(id, "GEAJ8P") ? 0x80347934 : 0;
  if (!matrix_slot)
    return 2;
  Word(matrix_slot, MATRIX);
  for (int i : {0, 5, 10})
    Float(MATRIX + i * 4, 1.0f);
  // No side planes. The back plane alone must reject the distant model.
  unsigned tests = 0;
  for (int count : {2, 34})
  {
    u32 p = LIST;
    Word(p, 0); // padding
    p += 4;
    for (int stride : {6, 7})
    {
      Word(p, ((count * stride + 1) << 16) | (stride == 7 ? 0x2a : 0x29));
      Word(p + 4, count << 16);
      p += 8;
      for (int i = 0; i < count; ++i, p += stride * 4)
        Float(p, i == count - 1 ? (stride == 7 ? 10.0f : 4.0f) : 0.0f);
    }
    Word(p, 0xff);
    Word(p + 4, 0x12345678);
    const std::vector<u8> before(Ptr(LIST - 4), Ptr(p + 8));
    for (int depth : {-20, 10, 32, 10})
    {
      Float(MATRIX + 44, float(depth));
      CPUState c{};
      c.gpr[3] = LIST;
      Run(*module, c, entry);
      if (c.pc != RETURN || c.gpr[1] != 0x807f0000 || c.gpr[3] != (depth == 32 ? 16u : 0u))
      {
        std::fprintf(stderr, "%s count %d depth %d pc %08x result %08x\n", id, count, depth, c.pc, c.gpr[3]);
        return 1;
      }
      if (std::memcmp(before.data(), Ptr(LIST - 4), before.size()))
      {
        std::fprintf(stderr, "%s count %d depth %d changed model data\n", id, count, depth);
        return 1;
      }
      ++tests;
    }
    // The rounding step must still give the same conservative upper bound.
    CPUState distance{};
    distance.gpr[3] = LIST;
    distance.gpr[4] = LIST - 16;
    Word(LIST - 20, 0x12345678);
    Word(LIST - 12, 0x87654321);
    Run(*module, distance, farthest);
    const float rounded = std::bit_cast<float>(std::bit_cast<u32>(100.0f) | 0xffu);
    if (distance.pc != RETURN || distance.fpr[1] != rounded ||
        std::memcmp(before.data(), Ptr(LIST - 4), before.size()) ||
        std::memcmp(Ptr(LIST - 20), "\x12\x34\x56\x78", 4) ||
        std::memcmp(Ptr(LIST - 12), "\x87\x65\x43\x21", 4))
    {
      std::fprintf(stderr, "%s distance or scratch overwrite for count %d\n", id, count);
      return 1;
    }
  }
  std::printf("%s: %u bounds and 2 rounding checks, model unchanged\n", id, tests);
  if (!sky || !cloud)
    return 2;

  // A state from before the fix may already carry a cached distance.
  // Only a matching chunk with a valid end tag should change, and only once.
  struct Case
  {
    u32 count, size, type, end;
    bool repair;
  };
  constexpr Case cases[] = {
      {34, 239, 42, 0xff, false},       {34, 239, 42, 0x4aff26ff, true},
      {2, 15, 42, 0x428000ff, true},    {34, 238, 42, 0x4aff26ff, false},
      {34, 239, 41, 0x4aff26ff, false}, {1, 8, 42, 0x4aff26ff, false},
      {34, 239, 42, 0x4aff2601, false}, {34, 239, 42, 0xffffffff, false},
      {34, 239, 42, 0x7f8000ff, false}, {34, 239, 42, 0x00000000, false},
      {9365, 20, 42, 0x4aff26ff, false}, // 1 + 7 * 9365 wraps to 20 in 16 bits
      {34, 239, 42, 0x800000ff, false},
  };
  unsigned checks = 0;
  for (u32 hook : {cloud, sky})
  {
    for (const auto& t : cases)
    {
      const u32 slot = LIST - 8, end = LIST + 4 * (1 + t.size);
      Word(slot, LIST);
      Word(LIST, (t.size << 16) | t.type);
      Word(LIST + 4, t.count << 16);
      Word(end + 4, 0x12345678);
      Word(end, t.repair ? 0xff : t.end);
      const std::vector<u8> expected(Ptr(slot), Ptr(end + 8));
      Word(end, t.end);
      for (int pass = 0; pass < 2; ++pass)
      {
        CPUState c{};
        c.gpr[3] = hook == sky ? slot : 0xabcdef00;
        c.gpr[4] = hook == cloud ? slot : 0x12345678;
        c.gpr[5] = 0xabcdef12;
        c.fpr[1] = 1.25;
        c.fpr[2] = -3.5;
        Run(*module, c, hook);
        if (c.pc != RETURN || c.gpr[1] != 0x807f0000 || c.gpr[5] != 0xabcdef12 ||
            c.gpr[3] != (hook == sky ? slot : 0xabcdef00) ||
            c.gpr[4] != (hook == cloud ? LIST : 0x12345678) ||
            c.fpr[1] != 1.25 || c.fpr[2] != -3.5 || (hook == sky && c.gpr[24] != LIST) ||
            std::memcmp(expected.data(), Ptr(slot), expected.size()))
        {
          std::fprintf(stderr, "%s hook %08x case %u failed\n", id, hook, checks);
          return 1;
        }
        ++checks;
      }
    }
  }
  std::printf("%s: %u sky and cloud checks passed\n", id, checks);
}
