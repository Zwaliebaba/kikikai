#pragma once

#include <filesystem>
#include <string>

namespace RomGraphics
{

[[nodiscard]] inline std::string PathText(const std::filesystem::path& _path)
{
  const auto utf8 = _path.u8string();
  return std::string(reinterpret_cast<const char*>(utf8.data()), utf8.size());
}

} // namespace RomGraphics
