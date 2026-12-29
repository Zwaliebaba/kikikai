#include "Configuration.h"
#include "DdsWriter.h"
#include "Graphics.h"
#include "PathText.h"

#include <filesystem>
#include <format>
#include <iostream>
#include <new>
#include <stdexcept>
#include <string_view>
#include <utility>
#include <vector>

namespace RomGraphics
{
namespace
{

struct Options
{
  std::filesystem::path layoutPath;
  std::filesystem::path palettePath;
  std::filesystem::path paletteFormatPath;
  std::filesystem::path outputPath;
  std::vector<std::filesystem::path> romPaths;
  std::vector<std::filesystem::path> paletteRomPaths;
  bool overwrite = false;
  bool help = false;
};

void PrintUsage()
{
  std::cout << "GraphicsRomToDds - configurable indexed graphics decoder\n\n"
               "Usage:\n"
               "  GraphicsRomToDds --rom <file> [--rom <file> ...] --layout <file>\n"
               "                   --output <file.dds> [--overwrite]\n"
               "                   --palette <file>\n"
               "                  OR --palette-format <file> --palette-rom <file> [--palette-rom <file> ...]\n\n"
               "  --rom             Raw graphics input. Repeat for ordered concatenation.\n"
               "  --layout          Text file specifying pixel dimensions and bit offsets.\n"
               "  --palette         Text file containing RGB or RGBA hex colors.\n"
               "  --palette-format  Configuration for decoding binary palette colors.\n"
               "  --palette-rom     Binary palette input. Repeat for ordered concatenation.\n"
               "  --output          Destination DDS atlas. Parent directory must exist.\n"
               "  --overwrite       Permit replacement of an existing destination file.\n"
               "  --help, -h        Display this information.\n";
}

[[nodiscard]] std::filesystem::path ReadPath(int _argc, wchar_t** _argv, int& _index, std::string_view _option)
{
  if (_index + 1 >= _argc)
  {
    throw std::runtime_error(std::format("{} requires a file path.", _option));
  }
  const std::wstring_view value(_argv[++_index]);
  if (value.empty() || value.starts_with(L"--") || value == L"-h")
  {
    throw std::runtime_error(std::format("{} requires a file path.", _option));
  }
  return std::filesystem::path(value);
}

void AssignPath(std::filesystem::path& _target, std::filesystem::path _value, std::string_view _option)
{
  if (!_target.empty())
  {
    throw std::runtime_error(std::format("{} may be specified only once.", _option));
  }
  _target = std::move(_value);
}

[[nodiscard]] Options ParseOptions(int _argc, wchar_t** _argv)
{
  Options options;
  for (int index = 1; index < _argc; ++index)
  {
    const std::wstring_view argument(_argv[index]);
    if (argument == L"--rom")
    {
      options.romPaths.push_back(ReadPath(_argc, _argv, index, "--rom"));
    }
    else if (argument == L"--layout")
    {
      AssignPath(options.layoutPath, ReadPath(_argc, _argv, index, "--layout"), "--layout");
    }
    else if (argument == L"--palette")
    {
      AssignPath(options.palettePath, ReadPath(_argc, _argv, index, "--palette"), "--palette");
    }
    else if (argument == L"--palette-format")
    {
      AssignPath(options.paletteFormatPath, ReadPath(_argc, _argv, index, "--palette-format"), "--palette-format");
    }
    else if (argument == L"--palette-rom")
    {
      options.paletteRomPaths.push_back(ReadPath(_argc, _argv, index, "--palette-rom"));
    }
    else if (argument == L"--output")
    {
      AssignPath(options.outputPath, ReadPath(_argc, _argv, index, "--output"), "--output");
    }
    else if (argument == L"--overwrite")
    {
      options.overwrite = true;
    }
    else if (argument == L"--help" || argument == L"-h")
    {
      options.help = true;
    }
    else
    {
      throw std::runtime_error(std::format("Unknown argument '{}'. Use --help for usage.", PathText(std::filesystem::path(argument))));
    }
  }

  if (!options.help)
  {
    if (options.romPaths.empty() || options.layoutPath.empty() || options.outputPath.empty())
    {
      throw std::runtime_error("Specify at least one --rom, --layout and --output. Use --help for usage.");
    }
    if (!options.palettePath.empty() && (!options.paletteFormatPath.empty() || !options.paletteRomPaths.empty()))
    {
      throw std::runtime_error("Choose exactly one palette input mode: --palette or --palette-format with --palette-rom.");
    }
    if (options.palettePath.empty() && (options.paletteFormatPath.empty() || options.paletteRomPaths.empty()))
    {
      throw std::runtime_error("Supply --palette or both --palette-format and at least one --palette-rom.");
    }
  }
  return options;
}

void ValidateDestination(const Options& _options)
{
  if (!std::filesystem::exists(_options.outputPath))
  {
    return;
  }
  if (!_options.overwrite)
  {
    throw std::runtime_error(std::format("Output already exists: {}. Use --overwrite to replace it.", PathText(_options.outputPath)));
  }
  if (!std::filesystem::is_regular_file(_options.outputPath))
  {
    throw std::runtime_error(std::format("Output is not a regular file: {}", PathText(_options.outputPath)));
  }

  const auto verifyDistinct = [&](const std::filesystem::path& _inputPath)
  {
    if (std::filesystem::equivalent(_options.outputPath, _inputPath))
    {
      throw std::runtime_error(std::format("Output would replace an input file: {}", PathText(_inputPath)));
    }
  };
  verifyDistinct(_options.layoutPath);
  if (!_options.palettePath.empty())
  {
    verifyDistinct(_options.palettePath);
  }
  else
  {
    verifyDistinct(_options.paletteFormatPath);
    for (const auto& path : _options.paletteRomPaths)
    {
      verifyDistinct(path);
    }
  }
  for (const auto& path : _options.romPaths)
  {
    verifyDistinct(path);
  }
}

} // namespace

int Run(int _argc, wchar_t** _argv)
{
  if (_argc == 1)
  {
    PrintUsage();
    return 2;
  }
  const auto options = ParseOptions(_argc, _argv);
  if (options.help)
  {
    PrintUsage();
    return 0;
  }

  const auto layout = ReadLayout(options.layoutPath);
  ValidateDestination(options);
  std::vector<Rgba> palette;
  if (!options.palettePath.empty())
  {
    palette = ReadPalette(options.palettePath);
  }
  else
  {
    const auto format = ReadPaletteFormat(options.paletteFormatPath);
    const auto paletteBytes = ReadRomFiles(options.paletteRomPaths);
    palette = DecodePalette(format, paletteBytes);
  }
  const auto romBytes = ReadRomFiles(options.romPaths);
  const auto atlas = DecodeAtlas(layout, romBytes, palette);
  WriteDds(options.outputPath, atlas, options.overwrite);

  std::wcout << L"Wrote " << options.outputPath.wstring() << L"\n"
             << L"  Tiles: " << layout.tileCount << L"\n"
             << L"  Texture: " << atlas.widthPixels << L" x " << atlas.heightPixels << L" (RGBA8 DDS)\n"
             << L"  Palette colors: " << palette.size() << L"\n"
             << L"  Source bytes: " << romBytes.size() << L"\n";
  return 0;
}

} // namespace RomGraphics

int wmain(int _argc, wchar_t** _argv)
{
  try
  {
    return RomGraphics::Run(_argc, _argv);
  }
  catch (const std::bad_alloc&)
  {
    std::cerr << "Error: Not enough memory for the supplied graphics data, palette or atlas.\n";
    return 1;
  }
  catch (const std::exception& error)
  {
    std::cerr << "Error: " << error.what() << '\n';
    return 1;
  }
}
