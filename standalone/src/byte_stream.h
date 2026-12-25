// SPDX-License-Identifier: GPL-3.0-or-later

// A growing run of bytes for the GPU command streams (the bytes waiting, those recorded for 60 fps, those staged for the
// video thread). They grow by one command at a time, mostly 5 to 32 bytes, tens of thousands of times a frame:
// std::vector's insert is a library call each time (2 to 3 % of the game's thread on a phone), this is a test and
// two moves. Never writes or reads past the bytes given; new space isn't cleared.

#pragma once

#include <cstddef>
#include <cstdlib>
#include <cstring>
#include <new>
#include <utility>

#include "host.h"

class ByteStream
{
public:
  ByteStream() = default;
  ByteStream(const ByteStream& other) { Append(other.m_data, other.m_size); }
  ByteStream(ByteStream&& other) noexcept { swap(other); }
  ByteStream& operator=(ByteStream other) noexcept
  {
    swap(other);
    return *this;
  }
  ~ByteStream() { std::free(m_data); }

  u8* data() { return m_data; }
  const u8* data() const { return m_data; }
  size_t size() const { return m_size; }
  size_t capacity() const { return m_capacity; }
  bool empty() const { return m_size == 0; }
  const u8* begin() const { return m_data; }
  const u8* end() const { return m_data + m_size; }
  void clear() { m_size = 0; }
  void swap(ByteStream& other) noexcept
  {
    std::swap(m_data, other.m_data);
    std::swap(m_size, other.m_size);
    std::swap(m_capacity, other.m_capacity);
  }

  // `bytes` must not lie in this stream
  void Append(const u8* bytes, size_t count)
  {
    if (m_capacity - m_size < count) [[unlikely]]
      Grow(count);
    u8* const out = m_data + m_size;
    m_size += count;
    if (count - 4 <= 4)  // 4 to 8
    {
      Copy<4>(out, bytes, count);
      return;
    }
    if (count - 8 <= 8)
    {
      Copy<8>(out, bytes, count);
      return;
    }
    if (count - 16 <= 16)
    {
      Copy<16>(out, bytes, count);
      return;
    }
    if (count != 0)
      std::memcpy(out, bytes, count);
  }

  // The first `count` bytes away
  void DropFront(size_t count)
  {
    m_size -= count;
    if (m_size != 0)
      std::memmove(m_data, m_data + count, m_size);
  }

private:
  // The first and the last N bytes, which meet or overlap
  template <size_t N>
  static void Copy(u8* out, const u8* bytes, size_t count)
  {
    u8 first[N], last[N];
    std::memcpy(first, bytes, N);
    std::memcpy(last, bytes + count - N, N);
    std::memcpy(out, first, N);
    std::memcpy(out + count - N, last, N);
  }

  void Grow(size_t count)
  {
    size_t capacity = m_capacity < 4096 ? 4096 : m_capacity * 2;
    if (capacity < m_size + count)
      capacity = m_size + count;
    void* const data = std::realloc(m_data, capacity);
    if (!data)
      throw std::bad_alloc();
    m_data = static_cast<u8*>(data);
    m_capacity = capacity;
  }

  u8* m_data = nullptr;
  size_t m_size = 0, m_capacity = 0;
};
