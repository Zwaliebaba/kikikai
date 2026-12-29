#pragma once

#include "Configuration.h"

#include <cstdint>
#include <filesystem>
#include <span>
#include <vector>

namespace RomGraphics
{

inline constexpr std::uint32_t MAX_TEXTURE_DIMENSION_PIXELS = 16384;
inline constexpr std::uint32_t BYTES_PER_PIXEL = 4;

struct Atlas
{
  std::uint32_t widthPixels = 0;
  std::uint32_t heightPixels = 0;
  std::vector<std::uint8_t> pixels;
};

[[nodiscard]] std::vector<std::uint8_t> ReadRomFiles(std::span<const std::filesystem::path> _paths);

[[nodiscard]] std::vector<Rgba> DecodePalette(const PaletteFormat& _format, std::span<const std::uint8_t> _romBytes);

[[nodiscard]] Atlas DecodeAtlas(const Layout& _layout, std::span<const std::uint8_t> _romBytes, std::span<const Rgba> _palette);

} // namespace RomGraphics
