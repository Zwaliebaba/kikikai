#include "Graphics.h"
#include "PathText.h"

#include <algorithm>
#include <format>
#include <fstream>
#include <limits>
#include <stdexcept>

namespace RomGraphics
{
namespace
{

[[nodiscard]] std::uint64_t CheckedAdd(std::uint64_t _left, std::uint64_t _right)
{
  if (_right > std::numeric_limits<std::uint64_t>::max() - _left)
  {
    throw std::runtime_error("Layout arithmetic exceeds the 64-bit range.");
  }
  return _left + _right;
}

[[nodiscard]] std::uint64_t CheckedMultiply(std::uint64_t _left, std::uint64_t _right)
{
  if (_left != 0 && _right > std::numeric_limits<std::uint64_t>::max() / _left)
  {
    throw std::runtime_error("Layout arithmetic exceeds the 64-bit range.");
  }
  return _left * _right;
}

void ValidateLayout(const Layout& _layout)
{
  if (_layout.tileWidthPixels == 0 || _layout.tileHeightPixels == 0 || _layout.tileCount == 0 || _layout.elementStrideBits == 0 ||
      _layout.atlasColumns == 0)
  {
    throw std::runtime_error("Tile dimensions, tile_count, element_stride_bits and atlas_columns must all be positive.");
  }
  if (_layout.planeOffsetsBits.empty() || _layout.planeOffsetsBits.size() > 16)
  {
    throw std::runtime_error("plane_offsets must contain between 1 and 16 offsets.");
  }
  if (_layout.xOffsetsBits.size() != _layout.tileWidthPixels || _layout.yOffsetsBits.size() != _layout.tileHeightPixels)
  {
    throw std::runtime_error("x_offsets and y_offsets must contain exactly tile_width and tile_height entries respectively.");
  }
}

void ValidateInputs(const Layout& _layout, std::size_t _romByteCount, std::size_t _paletteSize)
{
  const auto lastElement = CheckedMultiply(_layout.tileCount - 1, _layout.elementStrideBits);
  auto lastBit = CheckedAdd(_layout.baseOffsetBits, lastElement);
  lastBit = CheckedAdd(lastBit, *std::ranges::max_element(_layout.planeOffsetsBits));
  lastBit = CheckedAdd(lastBit, *std::ranges::max_element(_layout.xOffsetsBits));
  lastBit = CheckedAdd(lastBit, *std::ranges::max_element(_layout.yOffsetsBits));

  const auto requiredBytes = lastBit / 8 + 1;
  if (requiredBytes > _romByteCount)
  {
    throw std::runtime_error(
      std::format("Layout requires at least {} ROM bytes, but only {} were supplied.", requiredBytes, _romByteCount));
  }

  const auto colorCount = std::uint64_t{1} << _layout.planeOffsetsBits.size();
  const auto requiredColors = CheckedAdd(_layout.paletteOffset, colorCount);
  if (requiredColors > _paletteSize)
  {
    throw std::runtime_error(std::format("Layout requires {} palette colors including the palette_offset, but only {} were supplied.",
                                         requiredColors, _paletteSize));
  }
}

[[nodiscard]] Atlas CreateAtlas(const Layout& _layout)
{
  const auto columns = static_cast<std::uint64_t>(_layout.atlasColumns);
  const auto rows = _layout.tileCount / columns + (_layout.tileCount % columns != 0 ? 1u : 0u);
  const auto widthPixels = CheckedMultiply(_layout.tileWidthPixels, columns);
  const auto heightPixels = CheckedMultiply(_layout.tileHeightPixels, rows);
  if (widthPixels > MAX_TEXTURE_DIMENSION_PIXELS || heightPixels > MAX_TEXTURE_DIMENSION_PIXELS)
  {
    throw std::runtime_error(std::format("Atlas would be {} x {} pixels; both dimensions must be at most {}. Adjust atlas_columns.",
                                         widthPixels, heightPixels, MAX_TEXTURE_DIMENSION_PIXELS));
  }

  const auto byteCount = CheckedMultiply(CheckedMultiply(widthPixels, heightPixels), BYTES_PER_PIXEL);
  Atlas atlas;
  atlas.widthPixels = static_cast<std::uint32_t>(widthPixels);
  atlas.heightPixels = static_cast<std::uint32_t>(heightPixels);
  if (byteCount > atlas.pixels.max_size())
  {
    throw std::runtime_error("Atlas pixel buffer is too large.");
  }
  // Empty cells in the final row start out fully transparent.
  atlas.pixels.resize(static_cast<std::size_t>(byteCount), 0);
  return atlas;
}

[[nodiscard]] std::uint32_t ReadBit(std::span<const std::uint8_t> _bytes, std::uint64_t _bitAddress, BitOrder _bitOrder)
{
  const auto byteIndex = static_cast<std::size_t>(_bitAddress / 8);
  const auto bitInByte = static_cast<std::uint32_t>(_bitAddress % 8);
  const auto shift = _bitOrder == BitOrder::MostSignificantFirst ? 7u - bitInByte : bitInByte;
  return (static_cast<std::uint32_t>(_bytes[byteIndex]) >> shift) & 1u;
}

} // namespace

std::vector<std::uint8_t> ReadRomFiles(std::span<const std::filesystem::path> _paths)
{
  if (_paths.empty())
  {
    throw std::runtime_error("At least one graphics ROM file is required.");
  }

  std::vector<std::uint8_t> bytes;
  for (const auto& path : _paths)
  {
    std::ifstream input(path, std::ios::binary | std::ios::ate);
    if (!input)
    {
      throw std::runtime_error(std::format("Cannot open ROM file: {}", PathText(path)));
    }
    const auto length = static_cast<std::streamoff>(input.tellg());
    if (length <= 0)
    {
      throw std::runtime_error(std::format("ROM file is empty or its size could not be determined: {}", PathText(path)));
    }

    const auto lengthBytes = static_cast<std::uint64_t>(length);
    if (lengthBytes > bytes.max_size() - bytes.size() ||
        lengthBytes > static_cast<std::uint64_t>(std::numeric_limits<std::streamsize>::max()))
    {
      throw std::runtime_error(std::format("Combined ROM data is too large to read: {}", PathText(path)));
    }
    const auto previousSize = bytes.size();
    bytes.resize(previousSize + static_cast<std::size_t>(lengthBytes));
    input.seekg(0, std::ios::beg);
    input.read(reinterpret_cast<char*>(bytes.data() + previousSize), static_cast<std::streamsize>(lengthBytes));
    if (!input || input.gcount() != static_cast<std::streamsize>(lengthBytes))
    {
      throw std::runtime_error(std::format("Cannot read complete ROM file: {}", PathText(path)));
    }
  }
  return bytes;
}

Atlas DecodeAtlas(const Layout& _layout, std::span<const std::uint8_t> _romBytes, std::span<const Rgba> _palette)
{
  ValidateLayout(_layout);
  ValidateInputs(_layout, _romBytes.size(), _palette.size());
  auto atlas = CreateAtlas(_layout);

  for (std::uint64_t tileIndex = 0; tileIndex < _layout.tileCount; ++tileIndex)
  {
    // ValidateInputs has already checked the maximum possible address, so all
    // component additions below are within the supplied byte array.
    const auto elementBaseBits = _layout.baseOffsetBits + tileIndex * _layout.elementStrideBits;
    const auto tileXPixels = (tileIndex % _layout.atlasColumns) * _layout.tileWidthPixels;
    const auto tileYPixels = (tileIndex / _layout.atlasColumns) * _layout.tileHeightPixels;

    for (std::uint32_t y = 0; y < _layout.tileHeightPixels; ++y)
    {
      for (std::uint32_t x = 0; x < _layout.tileWidthPixels; ++x)
      {
        const auto pixelBaseBits = elementBaseBits + _layout.xOffsetsBits[x] + _layout.yOffsetsBits[y];
        std::uint32_t colorIndex = 0;
        for (std::size_t plane = 0; plane < _layout.planeOffsetsBits.size(); ++plane)
        {
          auto bit = ReadBit(_romBytes, pixelBaseBits + _layout.planeOffsetsBits[plane], _layout.bitOrder);
          if (_layout.invertBits)
          {
            bit ^= 1u;
          }
          colorIndex |= bit << plane;
        }

        const auto& color = _palette[static_cast<std::size_t>(_layout.paletteOffset + colorIndex)];
        const auto offset = static_cast<std::size_t>(((tileYPixels + y) * atlas.widthPixels + tileXPixels + x) * BYTES_PER_PIXEL);
        atlas.pixels[offset + 0] = color.red;
        atlas.pixels[offset + 1] = color.green;
        atlas.pixels[offset + 2] = color.blue;
        atlas.pixels[offset + 3] = color.alpha;
      }
    }
  }
  return atlas;
}

} // namespace RomGraphics
