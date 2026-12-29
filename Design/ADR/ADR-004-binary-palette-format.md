# ADR-004 – Configurable binary palettes

## Context

The generic graphics converter already reads hexadecimal RGB/RGBA color tables. Binary palette sources may instead store each channel as a compact bitfield, with channels packed together or stored in independent byte regions.

## Decision

Retain the existing text palette option. Add a binary input mode with a palette-format configuration and one or more ordered binary input files. Its bit addresses are defined by the entry stride, base offset, channel bit offsets, bit order and optional inversion.

Each RGB channel has one to eight bits. An optional alpha channel uses the same representation. Expand the channel value to eight bits by default, using nearest-integer rounding, or use an explicitly configured intensity table. A configured set of transparent palette indices sets their alpha to zero after decoding. The result uses the existing RGBA palette representation and atlas decoder.

Validate the complete binary address range, channel and table sizes, and transparent indices before producing a palette. Preserve the existing output replacement rules for palette files as well as graphics inputs.

## Consequences

The converter accepts common RGB444 channel representations and other packed indexed palettes through data-driven configuration, using the existing C++23 implementation with no additional runtime dependency. The smoke tests exercise both separate and packed synthetic RGB444 data, optional alpha, inversion and intensity lookup tables.
