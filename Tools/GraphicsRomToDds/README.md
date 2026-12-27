# GraphicsRomToDds

GraphicsRomToDds is a Windows x64 command-line converter for raw, indexed graphics binaries. Provide the bit layout and a color palette for the graphics format, and the tool writes a DDS texture atlas. It is implemented in C++23 with the MSVC standard library and Windows SDK.

The converter is format-driven. Its included examples use synthetic data for three tiny abstract tiles.

## Build

Open the repository-root `Kikikai.slnx` in Visual Studio 2026 with the Desktop development with C++ workload and MSVC 14.52 or later. Select Debug or Release, x64, and build the solution. From a Visual Studio Developer PowerShell, the same builds are available through MSBuild.

```powershell
msbuild Kikikai.slnx /t:GraphicsRomToDds /p:Configuration=Debug /p:Platform=x64 /m /v:minimal /nologo
msbuild Kikikai.slnx /t:GraphicsRomToDds /p:Configuration=Release /p:Platform=x64 /m /v:minimal /nologo
```

The projects use the `v145` toolset, `/std:c++23`, `/permissive-`, `/W4`, `/WX`, `/fp:precise`, `/arch:AVX2` and a statically linked MSVC runtime. An AVX2-capable Windows x64 system is required for the resulting executable.

## Run

From the repository root, convert the synthetic example with the following command.

```powershell
.\x64\Release\GraphicsRomToDds.exe `
  --rom .\Tools\GraphicsRomToDds\Examples\Plane0.bin `
  --rom .\Tools\GraphicsRomToDds\Examples\Plane1.bin `
  --layout .\Tools\GraphicsRomToDds\Examples\Layout.txt `
  --palette .\Tools\GraphicsRomToDds\Examples\Palette.txt `
  --output .\x64\Release\Atlas.dds
```

The output is a 6 × 4 pixel atlas of three 3 × 2 tiles with one empty transparent cell.

`--rom` can be repeated. The files are concatenated in command-line order, byte for byte, and the offsets in the layout refer to that combined data. Choose an existing output directory. To replace a previously written DDS file, supply `--overwrite`. The converter validates its inputs and completes the output in a temporary file before publishing it.

## Layout file

Layout files contain one `key = value` setting per line. Integers can be written in decimal or hexadecimal with a `0x` prefix. Lists use commas. Blank lines and comments introduced by `#` are supported.

| Setting | Meaning |
| --- | --- |
| `tile_width` | Width of an individual tile in pixels. |
| `tile_height` | Height of an individual tile in pixels. |
| `tile_count` | Number of tiles to decode. |
| `element_stride_bits` | Bit-address distance between consecutive tiles. |
| `plane_offsets` | Bit offsets of the color planes, least-significant color bit first. Supports 1–16 planes. |
| `x_offsets` | Bit offsets for each pixel across a tile. Exactly `tile_width` entries. |
| `y_offsets` | Bit offsets for each pixel down a tile. Exactly `tile_height` entries. |
| `atlas_columns` | Number of tile columns in the output texture. |
| `base_offset_bits` | Optional starting bit address, default 0. |
| `palette_offset` | Optional starting color within the palette, default 0. |
| `bit_order` | Optional `msb_first` (default) or `lsb_first` bit numbering inside each byte. |
| `invert_bits` | Optional `true` or `false` (default), flips each decoded bit. |

For example, the following layout stores every 3 × 2 tile in one byte per bitplane, with the two planes in separate three-byte regions. The example uses a palette starting at index 1.

```text
tile_width = 3
tile_height = 2
tile_count = 3
element_stride_bits = 8
base_offset_bits = 0
plane_offsets = 0, 0x18
x_offsets = 0, 1, 2
y_offsets = 0, 3
atlas_columns = 2
palette_offset = 1
bit_order = msb_first
invert_bits = false
```

For a tile, pixel and plane, the bit address is calculated as the sum of the base offset, tile index multiplied by the stride, the plane offset, the x offset and the y offset. All offsets are measured in bits. Plane offsets may refer to bits in different regions of the concatenated input. They can also describe packed graphics and non-byte-aligned tile strides.

The atlas places tiles in row-major order. Its width is `tile_width × atlas_columns` and its height is `tile_height × ceiling(tile_count / atlas_columns)`. The maximum dimension for either axis is 16,384 pixels. Cells beyond `tile_count` are transparent.

## Palette file

Provide a color table with one hexadecimal RGB (`RRGGBB`) or RGBA (`RRGGBBAA`) value per line. An optional `0x` prefix is accepted. Six-digit values use alpha 255. Blank lines and `#` comments are supported.

```text
11223344
00000000
F02010
20D04080
4070E0FF
```

For `n` planes, the color table must contain at least `palette_offset + 2^n` entries. A palette index with alpha 0 produces a transparent pixel.

## DDS output

The output is an uncompressed 2D `DXGI_FORMAT_R8G8B8A8_UNORM` texture with a DX10 header, a single mip level and straight alpha. The native writer uses the DDS header layout described in [Microsoft's DDS format guide](https://learn.microsoft.com/en-us/windows/win32/direct3ddds/dx-graphics-dds-pguide) and [DX10 header reference](https://learn.microsoft.com/en-us/windows/win32/direct3ddds/dds-header-dxt10).

## Verify

Run the included Python 3 smoke tests against a built executable. The tests use artificial binary patterns to verify exact channel values, layout arithmetic, bit orders, packed and separated planes, transparency, the DDS header, and input/output error handling.

```powershell
python Tools\GraphicsRomToDds\Tests\SmokeTests.py x64\Debug\GraphicsRomToDds.exe
python Tools\GraphicsRomToDds\Tests\SmokeTests.py x64\Release\GraphicsRomToDds.exe
```
