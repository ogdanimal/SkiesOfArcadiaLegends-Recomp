// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>

namespace host
{
// Only desktop startup uses this. Never save an inferred backend to Dolphin.ini.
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
    std::error_code ec;
    std::filesystem::create_directories(m_path.parent_path(), ec);

    // A blank v0.94 marker does not tell us what was selected at the previous launch.
    // Ignore unknown or partial records. A changed preference always starts a new sequence.
    std::ifstream in(m_path);
    std::string tag;
    unsigned previous, attempted, last;
    if (in >> tag && tag == "v2")
    {
      std::string end;
      if (in >> previous >> attempted >> last >> end && end == "done" && !(in >> tag) &&
          previous == preference && !(attempted & ~supported) && (attempted & Bit(last)))
        m_tried = attempted;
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
    Write(id);
    return true;
  }

  void Confirm(std::string_view api)
  {
    unsigned id = Id(api);
    if (!m_path.empty() && (m_supported & Bit(id)))
    {
      m_tried |= Bit(id);
      Write(id);
    }
  }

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

  void Write(unsigned id) const
  {
    std::ofstream out(m_path, std::ios::trunc);
    out << "v2 " << m_preference << ' ' << m_tried << ' ' << id << " done\n";
  }

  std::filesystem::path m_path;
  unsigned m_tried = 0;
  unsigned m_supported = 0;
  unsigned m_preference = 0;
};
}  // namespace host
