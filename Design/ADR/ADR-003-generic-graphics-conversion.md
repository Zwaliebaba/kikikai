# ADR-003 – Generic indexed graphics conversion and DDS format

## Context

The development tool must read user-supplied raw binary graphics, a configurable layout, and an explicit RGBA palette. It must produce game-ready DDS textures without a linked image conversion library.

## Decision

The utility concatenates the configured input files in order, then reads indexed pixels through an explicit bit-address layout. The text layout includes dimensions, tile count, stride, bitplane offsets, x/y offsets, bit order, optional inversion, palette offset, and atlas column count. The color table uses hexadecimal RGB or RGBA entries. Each invocation writes one row-major tile atlas.

The DDS format is an uncompressed 2D DX10-header `DXGI_FORMAT_R8G8B8A8_UNORM` texture with one mip level and straight alpha. Empty atlas cells are transparent. Validate numeric range, input bounds, palette coverage and texture dimensions before decoding. Publish a completed output file from a same-directory temporary file, with explicit replacement required for an existing destination.

The utility uses only the MSVC standard library and Windows SDK. The supplied examples and smoke tests use small synthetic bit patterns and known channel values.

## Consequences

The tool accepts different independently supplied indexed graphics formats by changing the layout and palette data. Its DDS files are suitable for the proposed native renderer's RGBA8 texture-loading contract. Exact-pixel tests can verify bit addressing, atlas placement, alpha and output format without a graphics device. The layout and palette formats are documented in the tool README.
