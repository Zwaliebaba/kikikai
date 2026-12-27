#include "Configuration.h"
#include "PathText.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <format>
#include <fstream>
#include <limits>
#include <map>
#include <stdexcept>
#include <string>
#include <string_view>

namespace RomGraphics
{
namespace
{

struct TextLine
{
  std::size_t number;
  std::string text;
};

using Settings = std::map<std::string, TextLine, std::less<>>;

[[nodiscard]] std::string_view Trim(std::string_view _text)
{
  const auto first = _text.find_first_not_of(" \t\r\n");
  if (first == std::string_view::npos)
  {
    return {};
  }
  const auto last = _text.find_last_not_of(" \t\r\n");
  return _text.substr(first, last - first + 1);
}

[[nodiscard]] std::runtime_error LineError(const std::filesystem::path& _path, std::size_t _lineNumber, std::string_view _message)
{
  return std::runtime_error(std::format("{}:{}: {}", PathText(_path), _lineNumber, _message));
}

[[nodiscard]] std::vector<TextLine> ReadTextLines(const std::filesystem::path& _path)
{
  std::ifstream input(_path, std::ios::binary);
  if (!input)
  {
    throw std::runtime_error(std::format("Cannot open text file: {}", PathText(_path)));
  }

  std::vector<TextLine> lines;
  std::string line;
  std::size_t lineNumber = 0;
  while (std::getline(input, line))
  {
    ++lineNumber;
    if (lineNumber == 1 && line.starts_with("\xEF\xBB\xBF"))
    {
      line.erase(0, 3);
    }
    const auto text = Trim(std::string_view(line).substr(0, line.find('#')));
    if (!text.empty())
    {
      lines.push_back({lineNumber, std::string(text)});
    }
  }
  if (input.bad())
  {
    throw std::runtime_error(std::format("Cannot read text file: {}", PathText(_path)));
  }
  return lines;
}

[[nodiscard]] Settings ReadSettings(const std::filesystem::path& _path)
{
  constexpr std::array VALID_KEYS{
    std::string_view("tile_width"),          std::string_view("tile_height"),      std::string_view("tile_count"),
    std::string_view("element_stride_bits"), std::string_view("base_offset_bits"), std::string_view("plane_offsets"),
    std::string_view("x_offsets"),           std::string_view("y_offsets"),        std::string_view("atlas_columns"),
    std::string_view("palette_offset"),      std::string_view("bit_order"),        std::string_view("invert_bits")};

  Settings settings;
  for (const auto& line : ReadTextLines(_path))
  {
    const std::string_view text(line.text);
    const auto separator = text.find('=');
    if (separator == std::string_view::npos)
    {
      throw LineError(_path, line.number, "Expected a key = value setting.");
    }

    const auto key = Trim(text.substr(0, separator));
    const auto value = Trim(text.substr(separator + 1));
    if (std::ranges::find(VALID_KEYS, key) == VALID_KEYS.end())
    {
      throw LineError(_path, line.number, std::format("Unknown layout setting '{}'.", key));
    }
    if (value.empty())
    {
      throw LineError(_path, line.number, std::format("Missing value for '{}'.", key));
    }
    const auto [position, inserted] = settings.emplace(std::string(key), TextLine{line.number, std::string(value)});
    if (!inserted)
    {
      throw LineError(_path, line.number,
                      std::format("Duplicate layout setting '{}' (first set on line {}).", key, position->second.number));
    }
  }
  return settings;
}

[[nodiscard]] const TextLine& RequireSetting(const Settings& _settings, const std::filesystem::path& _path, std::string_view _key)
{
  const auto found = _settings.find(_key);
  if (found == _settings.end())
  {
    throw std::runtime_error(std::format("{}: Required layout setting '{}' is missing.", PathText(_path), _key));
  }
  return found->second;
}

[[nodiscard]] std::uint64_t ParseUnsigned(std::string_view _text, const std::filesystem::path& _path, std::size_t _lineNumber,
                                          std::string_view _key)
{
  const auto originalText = _text;
  int base = 10;
  if (_text.starts_with("0x") || _text.starts_with("0X"))
  {
    _text.remove_prefix(2);
    base = 16;
  }
  if (_text.empty())
  {
    throw LineError(_path, _lineNumber, std::format("Expected a non-negative integer for '{}'.", _key));
  }

  std::uint64_t value = 0;
  const auto result = std::from_chars(_text.data(), _text.data() + _text.size(), value, base);
  if (result.ec != std::errc{} || result.ptr != _text.data() + _text.size())
  {
    throw LineError(_path, _lineNumber, std::format("Invalid integer '{}' for '{}'.", originalText, _key));
  }
  return value;
}

[[nodiscard]] std::uint32_t ParseUint32(const TextLine& _line, const std::filesystem::path& _path, std::string_view _key)
{
  const auto value = ParseUnsigned(_line.text, _path, _line.number, _key);
  if (value > std::numeric_limits<std::uint32_t>::max())
  {
    throw LineError(_path, _line.number, std::format("'{}' exceeds the 32-bit integer range.", _key));
  }
  return static_cast<std::uint32_t>(value);
}

[[nodiscard]] std::uint64_t ReadOptionalNumber(const Settings& _settings, const std::filesystem::path& _path, std::string_view _key,
                                               std::uint64_t _defaultValue)
{
  const auto found = _settings.find(_key);
  if (found == _settings.end())
  {
    return _defaultValue;
  }
  return ParseUnsigned(found->second.text, _path, found->second.number, _key);
}

[[nodiscard]] std::vector<std::uint64_t> ParseOffsets(const TextLine& _line, const std::filesystem::path& _path, std::string_view _key)
{
  std::vector<std::uint64_t> offsets;
  std::string_view remaining(_line.text);
  for (;;)
  {
    const auto comma = remaining.find(',');
    const auto item = Trim(remaining.substr(0, comma));
    offsets.push_back(ParseUnsigned(item, _path, _line.number, _key));
    if (comma == std::string_view::npos)
    {
      break;
    }
    remaining.remove_prefix(comma + 1);
  }
  return offsets;
}

[[nodiscard]] BitOrder ReadBitOrder(const Settings& _settings, const std::filesystem::path& _path)
{
  const auto found = _settings.find("bit_order");
  if (found == _settings.end() || found->second.text == "msb_first")
  {
    return BitOrder::MostSignificantFirst;
  }
  if (found->second.text == "lsb_first")
  {
    return BitOrder::LeastSignificantFirst;
  }
  throw LineError(_path, found->second.number, "bit_order must be msb_first or lsb_first.");
}

[[nodiscard]] bool ReadInvertBits(const Settings& _settings, const std::filesystem::path& _path)
{
  const auto found = _settings.find("invert_bits");
  if (found == _settings.end() || found->second.text == "false")
  {
    return false;
  }
  if (found->second.text == "true")
  {
    return true;
  }
  throw LineError(_path, found->second.number, "invert_bits must be true or false.");
}

} // namespace

Layout ReadLayout(const std::filesystem::path& _path)
{
  const auto settings = ReadSettings(_path);
  const auto require = [&](std::string_view _key) -> const TextLine& { return RequireSetting(settings, _path, _key); };

  Layout layout;
  layout.tileWidthPixels = ParseUint32(require("tile_width"), _path, "tile_width");
  layout.tileHeightPixels = ParseUint32(require("tile_height"), _path, "tile_height");
  const auto& count = require("tile_count");
  layout.tileCount = ParseUnsigned(count.text, _path, count.number, "tile_count");
  const auto& stride = require("element_stride_bits");
  layout.elementStrideBits = ParseUnsigned(stride.text, _path, stride.number, "element_stride_bits");
  layout.baseOffsetBits = ReadOptionalNumber(settings, _path, "base_offset_bits", 0);
  layout.planeOffsetsBits = ParseOffsets(require("plane_offsets"), _path, "plane_offsets");
  layout.xOffsetsBits = ParseOffsets(require("x_offsets"), _path, "x_offsets");
  layout.yOffsetsBits = ParseOffsets(require("y_offsets"), _path, "y_offsets");
  layout.atlasColumns = ParseUint32(require("atlas_columns"), _path, "atlas_columns");
  layout.paletteOffset = ReadOptionalNumber(settings, _path, "palette_offset", 0);
  layout.bitOrder = ReadBitOrder(settings, _path);
  layout.invertBits = ReadInvertBits(settings, _path);
  return layout;
}

std::vector<Rgba> ReadPalette(const std::filesystem::path& _path)
{
  std::vector<Rgba> palette;
  for (const auto& line : ReadTextLines(_path))
  {
    std::string_view text(line.text);
    if (text.starts_with("0x") || text.starts_with("0X"))
    {
      text.remove_prefix(2);
    }
    if (text.size() != 6 && text.size() != 8)
    {
      throw LineError(_path, line.number, "Expected six or eight hexadecimal digits (RRGGBB or RRGGBBAA).");
    }

    std::uint32_t color = 0;
    const auto result = std::from_chars(text.data(), text.data() + text.size(), color, 16);
    if (result.ec != std::errc{} || result.ptr != text.data() + text.size())
    {
      throw LineError(_path, line.number, "Invalid hexadecimal palette color.");
    }
    if (text.size() == 6)
    {
      color = (color << 8) | 0xFFu;
    }
    palette.push_back({static_cast<std::uint8_t>(color >> 24), static_cast<std::uint8_t>(color >> 16),
                       static_cast<std::uint8_t>(color >> 8), static_cast<std::uint8_t>(color)});
  }
  if (palette.empty())
  {
    throw std::runtime_error(std::format("Palette '{}' contains no colors.", PathText(_path)));
  }
  return palette;
}

} // namespace RomGraphics
