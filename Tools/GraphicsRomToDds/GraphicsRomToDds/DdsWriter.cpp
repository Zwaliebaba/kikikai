#include "WindowsHeaders.h"
#include <dxgiformat.h>

#include "DdsWriter.h"
#include "PathText.h"

#include <algorithm>
#include <array>
#include <format>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>

namespace RomGraphics
{
namespace
{

inline constexpr std::uint32_t DDS_MAGIC = 0x20534444u;
inline constexpr std::uint32_t DDS_HEADER_SIZE_BYTES = 124;
inline constexpr std::uint32_t DDS_CAPS_FLAG = 0x1u;
inline constexpr std::uint32_t DDS_HEIGHT_FLAG = 0x2u;
inline constexpr std::uint32_t DDS_WIDTH_FLAG = 0x4u;
inline constexpr std::uint32_t DDS_PITCH_FLAG = 0x8u;
inline constexpr std::uint32_t DDS_PIXEL_FORMAT_FLAG = 0x1000u;
inline constexpr std::uint32_t DDS_PIXEL_FORMAT_SIZE_BYTES = 32;
inline constexpr std::uint32_t DDS_FOURCC_FLAG = 0x4u;
inline constexpr std::uint32_t DDS_DX10_FOURCC = 0x30315844u;
inline constexpr std::uint32_t DDS_TEXTURE_CAPS = 0x1000u;
inline constexpr std::uint32_t DDS_TEXTURE2D_DIMENSION = 3;
inline constexpr std::uint32_t DDS_STRAIGHT_ALPHA_MODE = 1;
inline constexpr std::size_t DDS_DX10_HEADER_SIZE_BYTES = 148;

[[nodiscard]] std::array<std::uint8_t, DDS_DX10_HEADER_SIZE_BYTES> MakeDdsHeader(const Atlas& _atlas)
{
  // DDS stores its magic, the legacy header, and the DX10 extension in little-endian order.
  // The format is a single 2D RGBA8 surface with no additional mip levels.
  const std::array<std::uint32_t, DDS_DX10_HEADER_SIZE_BYTES / 4> words{DDS_MAGIC,
                                                                        DDS_HEADER_SIZE_BYTES,
                                                                        DDS_CAPS_FLAG | DDS_HEIGHT_FLAG | DDS_WIDTH_FLAG | DDS_PITCH_FLAG |
                                                                          DDS_PIXEL_FORMAT_FLAG,
                                                                        _atlas.heightPixels,
                                                                        _atlas.widthPixels,
                                                                        _atlas.widthPixels * BYTES_PER_PIXEL,
                                                                        0, // depth
                                                                        1, // mip count
                                                                        0,
                                                                        0,
                                                                        0,
                                                                        0,
                                                                        0,
                                                                        0,
                                                                        0,
                                                                        0,
                                                                        0,
                                                                        0,
                                                                        0, // reserved words
                                                                        DDS_PIXEL_FORMAT_SIZE_BYTES,
                                                                        DDS_FOURCC_FLAG,
                                                                        DDS_DX10_FOURCC,
                                                                        0,
                                                                        0,
                                                                        0,
                                                                        0,
                                                                        0, // legacy bit count and channel masks
                                                                        DDS_TEXTURE_CAPS,
                                                                        0,
                                                                        0,
                                                                        0,
                                                                        0, // additional caps and reserved word
                                                                        static_cast<std::uint32_t>(DXGI_FORMAT_R8G8B8A8_UNORM),
                                                                        DDS_TEXTURE2D_DIMENSION,
                                                                        0, // misc flags
                                                                        1, // array size
                                                                        DDS_STRAIGHT_ALPHA_MODE};

  std::array<std::uint8_t, DDS_DX10_HEADER_SIZE_BYTES> header{};
  for (std::size_t index = 0; index < words.size(); ++index)
  {
    for (std::size_t byteIndex = 0; byteIndex < 4; ++byteIndex)
    {
      header[index * 4 + byteIndex] = static_cast<std::uint8_t>(words[index] >> (byteIndex * 8));
    }
  }
  return header;
}

[[nodiscard]] std::runtime_error FileError(std::string_view _operation, const std::filesystem::path& _path, DWORD _error)
{
  return std::runtime_error(std::format("{} '{}': {} (Win32 error {}).", _operation, PathText(_path),
                                        std::system_category().message(static_cast<int>(_error)), _error));
}

// Write in the destination directory and publish only after the whole file has
// been written successfully. CREATE_NEW and MoveFileExW handle name collisions
// without relying on a check-then-create sequence.
class TemporaryOutput
{
public:
  explicit TemporaryOutput(const std::filesystem::path& _destination)
  {
    auto directory = _destination.parent_path();
    if (directory.empty())
    {
      directory = L".";
    }

    for (std::uint32_t attempt = 0; attempt < 1000; ++attempt)
    {
      const auto name = L".romdds-" + std::to_wstring(GetCurrentProcessId()) + L"-" + std::to_wstring(attempt) + L".tmp";
      m_path = directory / name;
      m_handle = CreateFileW(m_path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
      if (m_handle != INVALID_HANDLE_VALUE)
      {
        return;
      }

      const auto error = GetLastError();
      if (error != ERROR_FILE_EXISTS && error != ERROR_ALREADY_EXISTS)
      {
        throw FileError("Cannot create a temporary output file for", _destination, error);
      }
    }
    throw std::runtime_error(std::format("Cannot find an available temporary output name for '{}'.", PathText(_destination)));
  }

  TemporaryOutput(const TemporaryOutput&) = delete;
  TemporaryOutput& operator=(const TemporaryOutput&) = delete;

  ~TemporaryOutput()
  {
    if (m_handle != INVALID_HANDLE_VALUE)
    {
      CloseHandle(m_handle);
    }
    if (!m_path.empty())
    {
      DeleteFileW(m_path.c_str());
    }
  }

  void Write(std::span<const std::uint8_t> _bytes)
  {
    constexpr std::size_t MAX_CHUNK_BYTES = std::size_t{64} * 1024u * 1024u;
    while (!_bytes.empty())
    {
      const auto requestedBytes = static_cast<DWORD>(std::min(_bytes.size(), MAX_CHUNK_BYTES));
      DWORD writtenBytes = 0;
      if (!WriteFile(m_handle, _bytes.data(), requestedBytes, &writtenBytes, nullptr))
      {
        throw FileError("Cannot write temporary DDS", m_path, GetLastError());
      }
      if (writtenBytes == 0)
      {
        throw std::runtime_error(std::format("No data was written to '{}'.", PathText(m_path)));
      }
      _bytes = _bytes.subspan(writtenBytes);
    }
  }

  void Publish(const std::filesystem::path& _destination, bool _overwrite)
  {
    if (!FlushFileBuffers(m_handle))
    {
      throw FileError("Cannot flush temporary DDS", m_path, GetLastError());
    }
    if (!CloseHandle(m_handle))
    {
      const auto error = GetLastError();
      m_handle = INVALID_HANDLE_VALUE;
      throw FileError("Cannot close temporary DDS", m_path, error);
    }
    m_handle = INVALID_HANDLE_VALUE;

    DWORD flags = MOVEFILE_WRITE_THROUGH;
    if (_overwrite)
    {
      flags |= MOVEFILE_REPLACE_EXISTING;
    }
    if (!MoveFileExW(m_path.c_str(), _destination.c_str(), flags))
    {
      throw FileError("Cannot publish DDS", _destination, GetLastError());
    }
    m_path.clear();
  }

private:
  HANDLE m_handle = INVALID_HANDLE_VALUE;
  std::filesystem::path m_path;
};

} // namespace

void WriteDds(const std::filesystem::path& _outputPath, const Atlas& _atlas, bool _overwrite)
{
  if (_atlas.widthPixels == 0 || _atlas.heightPixels == 0 || _atlas.widthPixels > MAX_TEXTURE_DIMENSION_PIXELS ||
      _atlas.heightPixels > MAX_TEXTURE_DIMENSION_PIXELS)
  {
    throw std::runtime_error("Invalid DDS dimensions.");
  }
  const auto expectedBytes = static_cast<std::uint64_t>(_atlas.widthPixels) * _atlas.heightPixels * BYTES_PER_PIXEL;
  if (_atlas.pixels.size() != expectedBytes)
  {
    throw std::runtime_error("Atlas pixel buffer size does not match the DDS dimensions.");
  }

  const auto header = MakeDdsHeader(_atlas);
  TemporaryOutput output(_outputPath);
  output.Write(header);
  output.Write(_atlas.pixels);
  output.Publish(_outputPath, _overwrite);
}

} // namespace RomGraphics
