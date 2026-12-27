#pragma once

#include <cstdint>
#include <filesystem>
#include <vector>

namespace RomGraphics
{

enum class BitOrder
{
  MostSignificantFirst,
  LeastSignificantFirst
};

struct Layout
{
  std::uint32_t tileWidthPixels = 0;
  std::uint32_t tileHeightPixels = 0;
  std::uint64_t tileCount = 0;
  std::uint64_t elementStrideBits = 0;
  std::uint64_t baseOffsetBits = 0;
  std::vector<std::uint64_t> planeOffsetsBits;
  std::vector<std::uint64_t> xOffsetsBits;
  std::vector<std::uint64_t> yOffsetsBits;
  std::uint32_t atlasColumns = 0;
  std::uint64_t paletteOffset = 0;
  BitOrder bitOrder = BitOrder::MostSignificantFirst;
  bool invertBits = false;
};

struct Rgba
{
  std::uint8_t red;
  std::uint8_t green;
  std::uint8_t blue;
  std::uint8_t alpha;
};

[[nodiscard]] Layout ReadLayout(const std::filesystem::path& _path);
[[nodiscard]] std::vector<Rgba> ReadPalette(const std::filesystem::path& _path);

} // namespace RomGraphics
