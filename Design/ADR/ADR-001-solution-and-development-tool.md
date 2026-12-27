# ADR-001 – Solution and development tool structure

## Context

The repository is starting its Visual Studio 2026 MSBuild solution with a generic binary graphics conversion utility. The existing MAME driver and arcade files serve as research references.

## Decision

The root solution is `Kikikai.slnx`, with `Debug|x64` and `Release|x64`. The first project is the independent console application `Tools/GraphicsRomToDds/GraphicsRomToDds/GraphicsRomToDds.vcxproj`. Its C++ source is flat in the project directory, and its documentation, synthetic examples and smoke tests live alongside that directory under `Tools/GraphicsRomToDds/`.

The tool uses the Unicode Windows console entry point `wmain`, whose name is required by the MSVC CRT. The identifier check recognizes this ABI entry point.

The solution operates as the project registry for format, project-file and lint checks. The converter builds to `x64/<Configuration>/GraphicsRomToDds.exe`. Future production game projects will have their own project files in the same solution. The utility has no dependency on game code, the MAME driver or any specific game data.

## Consequences

The first tool can be opened, built and debugged in Visual Studio immediately. The native game may grow incrementally through solution project references; development-tool behavior is exercised through separate synthetic subprocess tests. The research driver and existing ROM files are outside the solution's source registry.
