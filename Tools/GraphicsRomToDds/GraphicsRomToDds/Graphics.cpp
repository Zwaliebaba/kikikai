#include "Graphics.h"
#include "PathText.h"

#include <algorithm>
#include <array>
#include <format>
#include <fstream>
#include <limits>
#include <stdexcept>
#include <string_view>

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

[[nodiscard]] std::uint32_t ReadBits(std::span<const std::uint8_t> _bytes, std::uint64_t _baseOffsetBits,
                                     std::span<const std::uint64_t> _offsetsBits, BitOrder _bitOrder, bool _invertBits)
{
  std::uint32_t value = 0;
  for (std::size_t index = 0; index < _offsetsBits.size(); ++index)
  {
    auto bit = ReadBit(_bytes, _baseOffsetBits + _offsetsBits[index], _bitOrder);
    if (_invertBits)
    {
      bit ^= 1u;
    }
    value |= bit << index;
  }
  return value;
}

void ValidatePaletteChannel(const PaletteChannel& _channel, std::string_view _name, bool _required)
{
  const auto bitCount = _channel.offsetsBits.size();
  if (bitCount > 8 || (_required && bitCount == 0))
  {
    throw std::runtime_error(std::format("{}_offsets must contain {} offsets.", _name, _required ? "1 to 8" : "at most 8"));
  }
  if (!_channel.intensityValues.empty() && (bitCount == 0 || _channel.intensityValues.size() != (std::size_t{1} << bitCount)))
  {
    throw std::runtime_error(
      std::format("{}_values requires channel offsets and exactly one value for each possible channel index.", _name));
  }
}

void ValidatePaletteInputs(const PaletteFormat& _format, std::size_t _romByteCount)
{
  if (_format.colorCount == 0 || _format.entryStrideBits == 0)
  {
    throw std::runtime_error("Palette color_count and entry_stride_bits must be positive.");
  }

  ValidatePaletteChannel(_format.red, "red", true);
  ValidatePaletteChannel(_format.green, "green", true);
  ValidatePaletteChannel(_format.blue, "blue", true);
  ValidatePaletteChannel(_format.alpha, "alpha", false);

  std::uint64_t maxOffsetBits = 0;
  for (const auto* channel : std::array{&_format.red, &_format.green, &_format.blue, &_format.alpha})
  {
    if (!channel->offsetsBits.empty())
    {
      maxOffsetBits = std::max(maxOffsetBits, *std::ranges::max_element(channel->offsetsBits));
    }
  }
  const auto lastEntry = CheckedMultiply(_format.colorCount - 1, _format.entryStrideBits);
  const auto lastBit = CheckedAdd(CheckedAdd(_format.baseOffsetBits, lastEntry), maxOffsetBits);
  const auto requiredBytes = lastBit / 8 + 1;
  if (requiredBytes > _romByteCount)
  {
    throw std::runtime_error(
      std::format("Palette format requires at least {} ROM bytes, but only {} were supplied.", requiredBytes, _romByteCount));
  }
  for (const auto index : _format.transparentIndices)
  {
    if (index >= _format.colorCount)
    {
      throw std::runtime_error(std::format("Transparent palette index {} is outside color_count {}.", index, _format.colorCount));
    }
  }
}

[[nodiscard]] std::uint8_t DecodeChannel(const PaletteChannel& _channel, const PaletteFormat& _format, std::span<const std::uint8_t> _bytes,
                                         std::uint64_t _entryBaseBits)
{
  // An absent alpha channel represents an opaque color.
  if (_channel.offsetsBits.empty())
  {
    return 255;
  }
  const auto index = ReadBits(_bytes, _entryBaseBits, _channel.offsetsBits, _format.bitOrder, _format.invertBits);
  if (!_channel.intensityValues.empty())
  {
    return _channel.intensityValues[index];
  }

  // Expand to 8-bit intensity, rounding to the nearest value.
  const auto maxIndex = (std::uint32_t{1} << _channel.offsetsBits.size()) - 1u;
  return static_cast<std::uint8_t>((index * 255u + maxIndex / 2u) / maxIndex);
}

} // namespace

std::vector<std::uint8_t> ReadRomFiles(std::span<const std::filesystem::path> _paths)
{
  if (_paths.empty())
  {
    throw std::runtime_error("At least one ROM file is required.");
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

std::vector<Rgba> DecodePalette(const PaletteFormat& _format, std::span<const std::uint8_t> _romBytes)
{
  ValidatePaletteInputs(_format, _romBytes.size());

  std::vector<Rgba> palette;
  if (_format.colorCount > palette.max_size())
  {
    throw std::runtime_error("Palette color_count is too large.");
  }
  palette.reserve(static_cast<std::size_t>(_format.colorCount));
  for (std::uint64_t colorIndex = 0; colorIndex < _format.colorCount; ++colorIndex)
  {
    const auto entryBaseBits = _format.baseOffsetBits + colorIndex * _format.entryStrideBits;
    palette.push_back(
      {DecodeChannel(_format.red, _format, _romBytes, entryBaseBits), DecodeChannel(_format.green, _format, _romBytes, entryBaseBits),
       DecodeChannel(_format.blue, _format, _romBytes, entryBaseBits), DecodeChannel(_format.alpha, _format, _romBytes, entryBaseBits)});
  }
  for (const auto index : _format.transparentIndices)
  {
    palette[static_cast<std::size_t>(index)].alpha = 0;
  }
  return palette;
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
        const auto colorIndex = ReadBits(_romBytes, pixelBaseBits, _layout.planeOffsetsBits, _layout.bitOrder, _layout.invertBits);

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
