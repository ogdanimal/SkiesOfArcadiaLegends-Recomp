// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>

namespace host
{
// Only desktop startup uses this. Never save an inferred backend to Dolphin.ini.
// A start leaves a record until its 300th picture. The next one leaves out what died: a start with a crash's mark beside
// the record (crash.cpp), or one that ended without a word while no picture came (a driver that hangs with a black window,
// or takes the program along). One that was ended with pictures on the screen and without a crash was ended by the player,
// the system or an empty battery, and counts for nothing.
class RendererRecovery
{
public:
  static constexpr unsigned Bit(unsigned id) { return id >= 1 && id <= 4 ? 1u << id : 0; }
  static constexpr unsigned Windows = (1u << 1) | (1u << 2) | (1u << 3);
  static constexpr unsigned Linux = (1u << 2) | (1u << 4);
  static unsigned Id(std::string_view name)
  {
    return name == "Direct3D 12" ? 1 : name == "Vulkan" ? 2 : name == "Direct3D 11" ? 3 :
           name == "OpenGL ES" ? 4 : 0;
  }

  bool Begin(const std::filesystem::path& user, unsigned preference, unsigned supported)
  {
    *this = {};
    if (user.empty())
      return true;
    m_supported = supported;
    m_preference = preference;
    m_path = user / "Cache" / "renderer-start-pending";
    m_mark = user / "Cache" / "renderer-start-crashed";
    std::error_code ec;
    std::filesystem::create_directories(m_path.parent_path(), ec);
    // (one that can't be removed would count at every start)
    const bool crashed = std::filesystem::remove(m_mark, ec) && !ec;

    // A blank v0.94 marker does not tell us what was selected at the previous launch.
    // Ignore unknown or partial records, and v2's, which don't say how the start ended.
    // A changed preference always starts a new sequence.
    std::ifstream in(m_path);
    std::string tag;
    unsigned previous, attempted, last, up;
    if (in >> tag && tag == "v3")
    {
      std::string end;
      if (in >> previous >> attempted >> last >> up >> end && end == "done" && !(in >> tag) &&
          previous == preference && !(attempted & ~supported) && (attempted & Bit(last)))
        m_tried = crashed || !up ? attempted : attempted & ~Bit(last);
    }
    else
    {
      const auto legacy = Id(tag == "OpenGL" || tag == "Direct3D" ? ReadLegacy(tag, in) : tag);
      if (legacy && !(in >> tag) && (preference == 0 || preference == legacy))
        m_tried = Bit(legacy) & supported;
    }
    return m_tried != supported;
  }

  // Called before creating the window for each candidate, even for internal fallbacks.
  bool Try(std::string_view api)
  {
    if (m_path.empty())
      return true;
    const unsigned id = Id(api);
    if (!id)
      return true; // Aurora's null backend reports unsupported graphics.
    if (!(m_supported & Bit(id)) || (m_tried & Bit(id)))
      return false;
    m_tried |= Bit(id);
    Write(id, false);
    return true;
  }

  // Pictures come out of this one (`up`): only a crash counts from here on. Or they have to come first again
  void Confirm(std::string_view api, bool up = true)
  {
    unsigned id = Id(api);
    if (!m_path.empty() && (m_supported & Bit(id)))
    {
      m_tried |= Bit(id);
      Write(id, up);
    }
  }

  // Where a crash leaves its mark while the record stands ("": nowhere)
  std::string Mark() const { return m_path.empty() ? std::string() : m_mark.string(); }

  void Clear()
  {
    if (!m_path.empty())
    {
      std::error_code ec;
      std::filesystem::remove(m_path, ec);
      m_path.clear();
    }
  }

private:
  static std::string ReadLegacy(const std::string& first, std::ifstream& in)
  {
    std::string second;
    in >> second;
    return first + " " + second;
  }

  void Write(unsigned id, bool up) const
  {
    std::ofstream out(m_path, std::ios::trunc);
    out << "v3 " << m_preference << ' ' << m_tried << ' ' << id << ' ' << up << " done\n";
  }

  std::filesystem::path m_path, m_mark;
  unsigned m_tried = 0;
  unsigned m_supported = 0;
  unsigned m_preference = 0;
};
}  // namespace host
