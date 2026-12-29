"""Exercise the executable with independently generated, tiny graphics fixtures."""

from __future__ import annotations

import argparse
import struct
import subprocess
import tempfile
from pathlib import Path


EXAMPLES = Path(__file__).resolve().parents[1] / "Examples"
TRANSPARENT = (0, 0, 0, 0)
ORANGE = (240, 32, 16, 255)
GREEN = (32, 208, 64, 128)
BLUE = (64, 112, 224, 255)
COLORS = (TRANSPARENT, ORANGE, GREEN, BLUE)


def require(condition: bool, message: str) -> None:
  if not condition:
    raise AssertionError(message)


def invoke(executable: Path, arguments: list[str], *, success: bool = True) -> subprocess.CompletedProcess[str]:
  result = subprocess.run([str(executable), *arguments], capture_output=True, text=True, errors="replace", check=False)
  require(
    (result.returncode == 0) == success,
    f"Unexpected exit code {result.returncode}\nstdout:\n{result.stdout}\nstderr:\n{result.stderr}",
  )
  return result


def graphics_arguments(layout: Path, output: Path, *roms: Path) -> list[str]:
  arguments = ["--layout", str(layout), "--output", str(output)]
  for rom in roms:
    arguments.extend(("--rom", str(rom)))
  return arguments


def arguments_for(layout: Path, palette: Path, output: Path, *roms: Path) -> list[str]:
  return [*graphics_arguments(layout, output, *roms), "--palette", str(palette)]


def binary_arguments_for(
  layout: Path, palette_format: Path, output: Path, roms: tuple[Path, ...], palette_roms: tuple[Path, ...]
) -> list[str]:
  arguments = [*graphics_arguments(layout, output, *roms), "--palette-format", str(palette_format)]
  for palette_rom in palette_roms:
    arguments.extend(("--palette-rom", str(palette_rom)))
  return arguments


def validate_dds(output: Path, width: int, height: int, colors: list[tuple[int, int, int, int]]) -> None:
  data = output.read_bytes()
  require(len(data) == 148 + width * height * 4, "Unexpected DDS header or pixel payload length.")
  header = struct.unpack_from("<37I", data)
  require(header[:8] == (0x20534444, 124, 0x100F, height, width, width * 4, 0, 1), "Incorrect main DDS header.")
  require(all(word == 0 for word in header[8:19]), "Reserved header words should be zero.")
  require(header[19:27] == (32, 4, 0x30315844, 0, 0, 0, 0, 0), "Incorrect DX10 pixel-format marker.")
  require(header[27:32] == (0x1000, 0, 0, 0, 0), "Incorrect surface capabilities.")
  require(header[32:37] == (28, 3, 0, 1, 1), "Incorrect RGBA8 DX10 header or alpha mode.")
  expected_pixels = bytes(channel for color in colors for channel in color)
  require(data[148:] == expected_pixels, "Decoded pixels, atlas placement or alpha values differ from the fixture.")


def test_separated_planes(executable: Path, directory: Path) -> None:
  layout = EXAMPLES / "Layout.txt"
  palette = EXAMPLES / "Palette.txt"
  rom0 = EXAMPLES / "Plane0.bin"
  rom1 = EXAMPLES / "Plane1.bin"
  output = directory / "atlas é.dds"
  invoke(executable, arguments_for(layout, palette, output, rom0, rom1))

  # Three 3 x 2 tiles in a 2-column atlas, with one transparent unused cell.
  expected_indices = [0, 1, 2, 3, 0, 1, 3, 2, 1, 2, 1, 0, 1, 3, 0, 0, 0, 0, 0, 2, 3, 0, 0, 0]
  validate_dds(output, 6, 4, [COLORS[index] for index in expected_indices])

  # A default invocation may never clobber an existing output.
  original = output.read_bytes()
  result = invoke(executable, arguments_for(layout, palette, output, rom0, rom1), success=False)
  require("already exists" in result.stderr, "Existing output should receive an explanatory error.")
  require(output.read_bytes() == original, "An output collision modified the existing file.")

  output.write_bytes(b"old output")
  invoke(executable, [*arguments_for(layout, palette, output, rom0, rom1), "--overwrite"])
  require(output.read_bytes() == original, "Explicit overwrite did not reproduce the DDS.")


def test_packed_bits(executable: Path, directory: Path) -> None:
  layout = directory / "packed layout.txt"
  layout.write_text(
    "tile_width=2\n"
    "tile_height=1\n"
    "tile_count=2\n"
    "element_stride_bits=4\n"
    "plane_offsets=1,0\n"
    "x_offsets=0,2\n"
    "y_offsets=0\n"
    "atlas_columns=2\n"
    "palette_offset=1\n",
    encoding="utf-8-sig",
  )
  rom = directory / "packed.bin"
  rom.write_bytes(b"\x1b")
  output = directory / "packed.dds"
  invoke(executable, arguments_for(layout, EXAMPLES / "Palette.txt", output, rom))
  validate_dds(output, 4, 1, list(COLORS))


def test_inverted_lsb(executable: Path, directory: Path) -> None:
  layout = directory / "inverted layout.txt"
  layout.write_text(
    "tile_width=2\n"
    "tile_height=2\n"
    "tile_count=2\n"
    "element_stride_bits=5\n"
    "base_offset_bits=1\n"
    "plane_offsets=0\n"
    "x_offsets=1,0\n"
    "y_offsets=0,2\n"
    "atlas_columns=1\n"
    "bit_order=lsb_first\n"
    "invert_bits=true\n",
    encoding="utf-8",
  )
  rom = directory / "inverted.bin"
  rom.write_bytes(b"\x92\x01")
  palette = directory / "inverted palette.txt"
  palette.write_text("0xAA0000FF\n00BB00CC\n", encoding="utf-8")
  output = directory / "inverted.dds"
  invoke(executable, arguments_for(layout, palette, output, rom))
  colors = [(170, 0, 0, 255), (0, 187, 0, 204)]
  validate_dds(output, 2, 4, [colors[index] for index in (1, 0, 0, 1, 0, 1, 1, 0)])


def test_binary_rgb444_proms(executable: Path, directory: Path) -> None:
  output = directory / "rgb444-prom.dds"
  roms = (EXAMPLES / "Plane0.bin", EXAMPLES / "Plane1.bin")
  palette_roms = tuple(EXAMPLES / name for name in ("PaletteRed.bin", "PaletteGreen.bin", "PaletteBlue.bin"))
  invoke(executable, binary_arguments_for(EXAMPLES / "Layout.txt", EXAMPLES / "PaletteFormat.txt", output, roms, palette_roms))
  colors = [(17, 0, 34, 0), (255, 34, 17, 255), (34, 204, 68, 255), (68, 119, 238, 255)]
  indices = [0, 1, 2, 3, 0, 1, 3, 2, 1, 2, 1, 0, 1, 3, 0, -1, -1, -1, 0, 2, 3, -1, -1, -1]
  validate_dds(output, 6, 4, [colors[index] if index >= 0 else TRANSPARENT for index in indices])


def four_color_graphics(directory: Path) -> tuple[Path, Path]:
  layout = directory / "four-color-layout.txt"
  layout.write_text(
    "tile_width=4\n"
    "tile_height=1\n"
    "tile_count=1\n"
    "element_stride_bits=8\n"
    "plane_offsets=1,0\n"
    "x_offsets=0,2,4,6\n"
    "y_offsets=0\n"
    "atlas_columns=1\n",
    encoding="utf-8",
  )
  rom = directory / "four-color.bin"
  rom.write_bytes(b"\x1b")
  return layout, rom


def test_binary_packed_rgb444(executable: Path, directory: Path) -> None:
  layout, rom = four_color_graphics(directory)
  palette_format = directory / "packed-rgb444.txt"
  palette_format.write_text(
    "color_count=4\n"
    "entry_stride_bits=12\n"
    "red_offsets=3,2,1,0\n"
    "green_offsets=7,6,5,4\n"
    "blue_offsets=11,10,9,8\n",
    encoding="utf-8",
  )
  palette_rom = directory / "packed-rgb444.bin"
  palette_rom.write_bytes(b"\x12\x34\x56\x78\x9a\xbc")
  output = directory / "packed-rgb444.dds"
  invoke(executable, binary_arguments_for(layout, palette_format, output, (rom,), (palette_rom,)))
  validate_dds(output, 4, 1, [(17, 34, 51, 255), (68, 85, 102, 255), (119, 136, 153, 255), (170, 187, 204, 255)])


def test_binary_rgba_lookup(executable: Path, directory: Path) -> None:
  layout, rom = four_color_graphics(directory)
  palette_format = directory / "custom-rgba.txt"
  palette_format.write_text(
    "color_count=4\n"
    "entry_stride_bits=8\n"
    "base_offset_bits=8\n"
    "red_offsets=1,0\n"
    "green_offsets=3,2\n"
    "blue_offsets=5,4\n"
    "alpha_offsets=7,6\n"
    "red_values=0,16,128,255\n"
    "bit_order=msb_first\n"
    "invert_bits=true\n",
    encoding="utf-8",
  )
  palette_rom = directory / "custom-rgba.bin"
  palette_rom.write_bytes(b"\xaa\xe4\x93\x4e\x39")
  output = directory / "custom-rgba.dds"
  invoke(executable, binary_arguments_for(layout, palette_format, output, (rom,), (palette_rom,)))
  validate_dds(output, 4, 1, [(0, 85, 170, 255), (16, 170, 255, 0), (128, 255, 0, 85), (255, 0, 85, 170)])


def test_rejected_binary_palettes(executable: Path, directory: Path) -> None:
  layout = EXAMPLES / "Layout.txt"
  palette_format = EXAMPLES / "PaletteFormat.txt"
  format_text = palette_format.read_text(encoding="utf-8")
  roms = (EXAMPLES / "Plane0.bin", EXAMPLES / "Plane1.bin")
  palette_roms = tuple(EXAMPLES / name for name in ("PaletteRed.bin", "PaletteGreen.bin", "PaletteBlue.bin"))
  bad_format = directory / "bad-palette-format.txt"
  output = directory / "invalid-palette.dds"

  for bad_text, expected in (
    (format_text + "unknown_field=1\n", "Unknown palette format setting"),
    (format_text + "color_count=1\n", "Duplicate palette format setting"),
    (format_text.replace("color_count = 5", "color_count = 0"), "must be positive"),
    (format_text.replace("color_count = 5", "color_count = 0xffffffffffffffff"), "exceeds the 64-bit range"),
    (format_text.replace("blue_offsets = 84, 85, 86, 87\n", ""), "Required palette format setting"),
    (format_text.replace("red_offsets = 4, 5, 6, 7", "red_offsets = 0,1,2,3,4,5,6,7,8"), "red_offsets must contain"),
    (format_text + "red_values=0,1\n", "red_values requires"),
    (format_text + "red_values=256\n", "values must be between 0 and 255"),
    (format_text + "alpha_values=0\n", "alpha_values requires"),
    (format_text.replace("transparent_indices = 1", "transparent_indices = 5"), "outside color_count"),
    (format_text.replace("color_count = 5", "color_count = 4"), "palette colors"),
  ):
    bad_format.write_text(bad_text, encoding="utf-8")
    result = invoke(executable, binary_arguments_for(layout, bad_format, output, roms, palette_roms), success=False)
    require(expected in result.stderr, f"Expected error containing {expected!r}, got {result.stderr!r}.")
    require(not output.exists(), "An invalid palette format created an output file.")

  result = invoke(executable, binary_arguments_for(layout, palette_format, output, roms, palette_roms[:2]), success=False)
  require("Palette format requires at least" in result.stderr, "Truncated palette ROMs should be diagnosed.")

  binary_args = binary_arguments_for(layout, palette_format, output, roms, palette_roms)
  result = invoke(executable, [*binary_args, "--palette", str(EXAMPLES / "Palette.txt")], success=False)
  require("Choose exactly one palette input mode" in result.stderr, "Mixed palette modes should be diagnosed.")
  result = invoke(executable, binary_arguments_for(layout, palette_format, output, roms, ()), success=False)
  require("both --palette-format and at least one --palette-rom" in result.stderr, "Missing palette ROMs should be diagnosed.")
  result = invoke(executable, [*graphics_arguments(layout, output, *roms), "--palette-rom", str(palette_roms[0])], success=False)
  require("both --palette-format and at least one --palette-rom" in result.stderr, "Missing palette format should be diagnosed.")

  alias = directory / "palette-input.dds"
  alias.write_bytes(palette_roms[0].read_bytes())
  original = alias.read_bytes()
  alias_args = binary_arguments_for(layout, palette_format, alias, roms, (alias, *palette_roms[1:]))
  result = invoke(executable, [*alias_args, "--overwrite"], success=False)
  require("replace an input file" in result.stderr, "Palette ROM/output aliasing should be diagnosed.")
  require(alias.read_bytes() == original, "An aliased palette ROM was modified.")
  require(not output.exists(), "Rejected palette input produced an output file.")
  require(not list(directory.glob(".romdds-*.tmp")), "Temporary output files were left behind.")


def test_rejected_inputs(executable: Path, directory: Path) -> None:
  original_layout = EXAMPLES / "Layout.txt"
  layout_text = original_layout.read_text(encoding="utf-8")
  palette = EXAMPLES / "Palette.txt"
  rom0 = EXAMPLES / "Plane0.bin"
  rom1 = EXAMPLES / "Plane1.bin"
  bad_layout = directory / "bad-layout.txt"
  output = directory / "invalid.dds"

  for bad_text, expected in (
    (layout_text + "unknown_field=1\n", "Unknown layout setting"),
    (layout_text + "tile_width=2\n", "Duplicate layout setting"),
    (layout_text.replace("x_offsets = 0, 1, 2", "x_offsets = 0, 1,"), "Expected a non-negative integer"),
    (layout_text.replace("tile_count = 3", "tile_count = 0"), "must all be positive"),
    (layout_text.replace("tile_count = 3", "tile_count = 0xffffffffffffffff"), "exceeds the 64-bit range"),
    (layout_text.replace("atlas_columns = 2", "atlas_columns = 16384"), "both dimensions must be at most"),
    (layout_text.replace("bit_order = msb_first", "bit_order = unexpected"), "bit_order must be"),
  ):
    bad_layout.write_text(bad_text, encoding="utf-8")
    result = invoke(executable, arguments_for(bad_layout, palette, output, rom0, rom1), success=False)
    require(expected in result.stderr, f"Expected error containing {expected!r}, got {result.stderr!r}.")
    require(not output.exists(), "An invalid layout created an output file.")

  result = invoke(executable, arguments_for(original_layout, palette, output, rom0), success=False)
  require("requires at least" in result.stderr, "Truncated ROM data should be diagnosed.")

  small_palette = directory / "small-palette.txt"
  small_palette.write_text("000000\n", encoding="utf-8")
  result = invoke(executable, arguments_for(original_layout, small_palette, output, rom0, rom1), success=False)
  require("palette colors" in result.stderr, "An insufficient palette should be diagnosed.")
  small_palette.write_text("1234ZZ\n", encoding="utf-8")
  result = invoke(executable, arguments_for(original_layout, small_palette, output, rom0, rom1), success=False)
  require("Invalid hexadecimal palette color" in result.stderr, "Malformed palette color should be diagnosed.")

  # Even explicitly requested replacement may not overwrite an input file.
  alias = directory / "rom-input.dds"
  alias.write_bytes(rom0.read_bytes())
  original_alias = alias.read_bytes()
  result = invoke(executable, [*arguments_for(original_layout, palette, alias, alias, rom1), "--overwrite"], success=False)
  require("replace an input file" in result.stderr, "Input/output aliasing should be diagnosed.")
  require(alias.read_bytes() == original_alias, "An aliased ROM input was modified.")
  require(not output.exists(), "Rejected input produced an output file.")
  require(not list(directory.glob(".romdds-*.tmp")), "Temporary output files were left behind.")


def main() -> None:
  parser = argparse.ArgumentParser(description=__doc__)
  parser.add_argument("executable", type=Path, help="Built GraphicsRomToDds.exe")
  executable = parser.parse_args().executable.resolve(strict=True)
  invoke(executable, ["--help"])
  with tempfile.TemporaryDirectory(prefix="romdds-smoke-") as temporary_directory:
    directory = Path(temporary_directory)
    test_separated_planes(executable, directory)
    test_packed_bits(executable, directory)
    test_inverted_lsb(executable, directory)
    test_binary_rgb444_proms(executable, directory)
    test_binary_packed_rgb444(executable, directory)
    test_binary_rgba_lookup(executable, directory)
    test_rejected_binary_palettes(executable, directory)
    test_rejected_inputs(executable, directory)
  print("Passed: DDS headers and exact RGBA pixels, bitplanes, text and binary palettes, RGB444, custom channels, validation and safe output replacement.")


if __name__ == "__main__":
  main()
