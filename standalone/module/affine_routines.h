// SPDX-License-Identifier: GPL-3.0-or-later
// The matrix routines of affine.cpp. It includes this once for each way to do a fused multiply-add, inside a namespace that
// has load_row, store_row, step and fused, and with VECTOR_CODE, the instructions the compiler may use. So no #pragma once.

// No observable writes until all checks and input loads are complete.
VECTOR_CODE
int concatenate(CPUState& c, Chain* chain, Word link)
{
  const Word a = c.gpr[3], b = c.gpr[4], out = c.gpr[5], sp = c.gpr[1] - 64;
  const auto overlaps_stack = [sp](Word p) { return p < sp + 64 && p + 48 > sp; };
  if (!ready(c, chain, link, MOST_CYCLES) || (SPLIT && chain[BACK] >= chain::MOST_BACK) ||
      !valid(a) || !valid(b) || !valid(out) || !valid(sp) || sp > 0x817fffc0 ||
      overlaps_stack(a) || overlaps_stack(b) || overlaps_stack(out))
    return 0;
  const auto ptr = [&c](Word p) { return c.ram + (p - 0x80000000); };
  Chain constant;
  std::memcpy(&constant, ptr(CONSTANT), 8);
  if (constant != 0x0000803f00000000ull)
    return 0;

  Row left[3], right[3], result[3];
  bool bad = false;
  for (unsigned i = 0; i != 3; ++i)
  {
    left[i] = load_row(ptr(a) + 16*i);
    right[i] = load_row(ptr(b) + 16*i);
    bad |= out_of_range(left[i]);
    bad |= out_of_range(right[i]);
  }
  if (bad)
    return 0;

  for (unsigned i = 0; i != 3; ++i)
  {
    // The order of the paired-single instructions. Only the second pair gets the last term, for its signed zeros too:
    // the first step must stay a plain multiply, and the first pair without that term
    Row row = times<0>(right[0], left[i]);
    row = step<1>(right[1], left[i], row, bad);
    row = step<2>(right[2], left[i], row, bad);
    result[i] = low_high(row, step<3>(last_column(), left[i], row, bad));
  }
  if (bad)
    return 0;

  // Preserve backchain, saved primary values, live secondary lanes and volatile registers.
  const Word backchain = __builtin_bswap32(c.gpr[1]);
  std::memcpy(ptr(sp), &backchain, 4);
  save_double(ptr(sp + 8), c.fpr[14]);
  save_double(ptr(sp + 16), c.fpr[15]);
  save_double(ptr(sp + 40), c.fpr[31]);
  for (unsigned i = 0; i != 3; ++i)
    store_row(ptr(out) + 16*i, result[i]);
  save_row(c, 0, high_high(result[2], left[0]));
  save_row(c, 2, low_high(result[2], left[1]));
  save_row(c, 4, left[2]);
  for (unsigned i = 0; i != 3; ++i)
    save_row(c, 6 + 2*i, right[i]);
  save_row(c, 12, result[0]);
  c.ps1[14] = result[1][1];
  c.ps1[15] = result[1][3];
  c.ps1[31] = 1;
  classify(c, result[2][2]);
  c.gpr[6] = CONSTANT;
  leave(c, chain, link, COUNT);
  if (SPLIT)
    ++chain[BACK];
  return 1;
}

// PSMTXMultVec: 21 instructions in one part of the generated code on every disc. An input is 0 or 2^-50 through 2^40,
// so a product isn't a denormal; the fused steps are 0 or 2^-100 and up, so a sum isn't one either.
VECTOR_CODE
int transform(CPUState& c, Chain* chain, Word link)
{
  const Word m = c.gpr[3], in = c.gpr[4], out = c.gpr[5];
  if (!ready(c, chain, link, chain::MOST_CYCLES) || !valid(m) || !valid(in) || !valid(out) || (out < m + 48 && out + 12 > m) ||
      !passes(c.ps1[6]) || !passes(c.ps1[12]))
    return 0;
  const auto ptr = [&c](Word p) { return c.ram + (p - 0x80000000); };
  const Row v = point(load_row(ptr(in)));
  Row row[3], first[3], second[3];
  bool bad = out_of_range<0x26800000>(v);
  for (unsigned i = 0; i != 3; ++i)
  {
    row[i] = load_row(ptr(m) + 16*i);
    bad |= out_of_range<0x26800000>(row[i]);
    first[i] = product(row[i], v);
    second[i] = low_low(fused(high_high(row[i], row[i]), high_high(v, v), first[i], bad));  // two lanes, twice
    bad |= out_of_range<0x0d800000, 0x7e800000>(second[i]);
  }
  if (bad)
    return 0;

  float sum[3];
  for (unsigned i = 0; i != 3; ++i)
  {
    sum[i] = second[i][0] + second[i][1];
    const Word bits = __builtin_bswap32(std::bit_cast<Word>(sum[i]));
    std::memcpy(ptr(out) + 4*i, &bits, 4);
  }
  const auto save_low = [&c](unsigned i, Row pair) { c.fpr[i] = pair[0]; c.ps1[i] = pair[1]; };
  save_row(c, 0, v);
  save_row(c, 2, row[2]);
  save_low(4, first[2]);
  save_low(5, second[2]);
  c.fpr[6] = sum[2];
  save_row(c, 8, row[1]);
  save_low(10, first[1]);
  save_low(11, second[1]);
  c.fpr[12] = sum[1];
  classify(c, sum[2]);
  leave(c, chain, link, 21);
  return 1;
}

// PSMTXCopy: 13 instructions. Every word is 0 or an ordinary number: the paired store changes the others
VECTOR_CODE
int copy(CPUState& c, Chain* chain, Word link)
{
  const Word from = c.gpr[3], to = c.gpr[4];
  if (!ready(c, chain, link, chain::MOST_CYCLES) || !valid(from) || !valid(to) || (to < from + 48 && from < to + 48))
    return 0;
  const auto ptr = [&c](Word p) { return c.ram + (p - 0x80000000); };
  Row row[3];
  bool bad = false;
  for (unsigned i = 0; i != 3; ++i)
  {
    row[i] = load_row(ptr(from) + 16*i);
    bad |= out_of_range<0x00800000, 0x7f7fffff>(row[i]);
  }
  if (bad)
    return 0;
  std::memcpy(ptr(to), ptr(from), 48);
  for (unsigned i = 0; i != 3; ++i)
    save_row(c, 2*i, row[i]);
  leave(c, chain, link, 13);
  return 1;
}

int run(CPUState& c, Chain* chain, Word entry, Word link)
{
  return entry == ENTRY ? concatenate(c, chain, link) : entry == SKIES_VECTOR_ENTRY ? transform(c, chain, link) : copy(c, chain, link);
}
