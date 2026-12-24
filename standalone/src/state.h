// Save states: the reader / writer every part's DoState goes through (as Dolphin's PointerWrap),
// and the requests the menu and the command line make (state.cpp).
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "core/types.h"

#include <array>
#include <cstring>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <vector>

namespace host
{
class StateIO
{
public:
  // Writing appends to *buffer; reading takes it from the start.
  StateIO(std::vector<u8>* buffer, bool reading, size_t write_limit = static_cast<size_t>(-1))
      : m_buffer(buffer), m_reading(reading), m_write_limit(write_limit)
  {
  }

  bool Reading() const { return m_reading; }
  // false: the backup a load keeps in memory, which leaves out what only the GPU holds
  bool with_gpu = true;
  // A read that ran past the end or met the wrong section: everything after it reads as zeros.
  bool Ok() const { return m_ok; }
  const std::string& Error() const { return m_error; }

  // Native input is private and consumed once. Exchange large, fixed-location
  // regions with their serialized bytes, keeping old contents there until the
  // entire load succeeds. Ordinary saves and Dolphin rollback still copy them.
  enum class MemoryMode { Copy, Omit, Exchange };
  MemoryMode memory_mode = MemoryMode::Copy;

  void DoMemory(u8* live, size_t size)
  {
    if (memory_mode == MemoryMode::Copy)
    {
      DoBytes(live, size);
      return;
    }
    if (memory_mode == MemoryMode::Omit || !m_ok)
      return;
    if (!m_reading || size > m_buffer->size() - m_pos || m_regions == m_undo.size())
    {
      Fail("invalid save memory region");
      return;
    }
    u8* incoming = m_buffer->data() + m_pos;
    m_pos += size;
    m_undo[m_regions++] = {live, incoming, size};
    // Do not dirty either side for identical pages (especially the card).
    u8 scratch[4096];
    while (size)
    {
      const size_t n = size < sizeof(scratch) ? size : sizeof(scratch);
      if (std::memcmp(live, incoming, n) != 0)
      {
        std::memcpy(scratch, live, n);
        std::memcpy(live, incoming, n);
        std::memcpy(incoming, scratch, n);
      }
      live += n;
      incoming += n;
      size -= n;
    }
  }

  void UndoMemory()
  {
    while (m_regions)
    {
      const Region& region = m_undo[--m_regions];
      std::memcpy(region.live, region.previous, region.size);
    }
  }

  void DoBytes(void* data, size_t size)
  {
    if (!m_reading)
    {
      if (size > m_write_limit - m_buffer->size())
        throw std::length_error("it is too big for the memory; a lower Resolution makes it smaller");
      // Avoid implicit doubling past the payload limit.
      if (m_buffer->size() + size > m_buffer->capacity() && m_buffer->capacity() > m_write_limit / 2)
        m_buffer->reserve(m_write_limit);
      const u8* p = static_cast<const u8*>(data);
      m_buffer->insert(m_buffer->end(), p, p + size);
      return;
    }
    if (!m_ok || m_pos + size > m_buffer->size())
    {
      Fail("the state ends early");
      std::memset(data, 0, size);
      return;
    }
    std::memcpy(data, m_buffer->data() + m_pos, size);
    m_pos += size;
  }

  template <typename T>
  void Do(T& value)
  {
    static_assert(std::is_trivially_copyable_v<T>);
    DoBytes(&value, sizeof(T));
  }

  template <typename T>
  void DoArray(T* values, size_t count)
  {
    static_assert(std::is_trivially_copyable_v<T>);
    DoBytes(values, sizeof(T) * count);
  }

  template <typename T>
  void Do(std::vector<T>& values)
  {
    static_assert(std::is_trivially_copyable_v<T>);
    u64 count = values.size();
    Do(count);
    if (m_reading)
    {
      // count > bytes left / sizeof(T): count * sizeof(T) would wrap for a huge count
      if (!m_ok || count > (m_buffer->size() - m_pos) / sizeof(T))
      {
        Fail("a list longer than the state");
        values.clear();
        return;
      }
      values.resize(static_cast<size_t>(count));
    }
    if (count)
      DoBytes(values.data(), sizeof(T) * values.size());
  }

  void Do(std::string& text)
  {
    std::vector<char> chars(text.begin(), text.end());
    Do(chars);
    if (m_reading)
      text.assign(chars.begin(), chars.end());
  }

  // A section's name: a state read with other code than it was written with stops at the first
  // section that doesn't line up.
  void Marker(const char* name)
  {
    std::string text = name;
    Do(text);
    if (m_reading && m_ok && text != name)
      Fail(std::string("section ") + name + " not found (the state has " + text + ")");
  }

  // A part that can't take the state it read (the first reason is kept)
  void Fail(const std::string& why)
  {
    if (m_ok)
      m_error = why;
    m_ok = false;
  }

private:
  struct Region
  {
    u8* live;
    const u8* previous;
    size_t size;
  };
  std::array<Region, 3> m_undo{};  // RAM, ARAM and the optional memory card
  size_t m_regions = 0;
  std::vector<u8>* m_buffer;
  bool m_reading;
  size_t m_write_limit;
  size_t m_pos = 0;
  bool m_ok = true;
  std::string m_error;
};
}  // namespace host
