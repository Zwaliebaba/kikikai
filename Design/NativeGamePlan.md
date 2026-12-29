# Kikikai native C++23 game plan

## 1. Objective and original-game preservation

Develop a standalone Windows x64, arcade-style 2D action game in C++23, built with Visual Studio 2026 and MSBuild. The game will use a native Direct3D 12 renderer, Windows input and audio APIs, and C++ gameplay logic.

The reference board is Taito's 1986 *KiKi KaiKai*. Preserve the original gameplay, artwork and audio by retaining the supplied arcade ROM set and its existing MAME execution environment. The native game architecture uses independently designed gameplay and the owner's own artwork or appropriately licensed content in that general arcade genre.

Keep the existing root `Kikikai.cpp` and `Arcade/` directory available as research references, outside the new solution's build inputs and the executable's runtime dependencies.

### Preservation procedure

- Record the version of MAME that successfully runs the supplied set, its configuration and input bindings. Preserve the existing ROM files and their file identities.
- Use the driver and the ROM inventory to document the original board's technical characteristics. Verify that the existing MAME setup still boots and plays the original game with its controls, display and sound intact.
- Use the native renderer's support for a portrait pixel-art canvas, DDS texture atlases and fixed-tick simulation to develop the independent native game. Its build and deployment are self-contained.

## 2. Repository and reference analysis

The repository is a greenfield project. It contains `AGENTS.md`, formatting and lint configuration, GitHub Actions, the MAME driver, and eleven reference ROM files under `Arcade/`. `Kikikai.slnx` now contains `GraphicsRomToDds`, a standalone generic development tool. The native game projects are still planned.

The MAME driver is a hardware description and emulation integration layer. The original executable game instructions reside in the program ROMs. The driver supplies useful information about the board's display, input, audio and scheduling characteristics. The observations below concern the original `kikikai` machine configuration. The file also implements other games and board variants.

| Area | Finding from `Kikikai.cpp` | Native implementation approach |
| --- | --- | --- |
| Processing | Two Z80 CPUs at 6 MHz and an M6801U4 microcontroller at 3 MHz. See `base_state::base` and `kikikai_state::add_mcu`, lines 1037–1096. | A fixed-step C++ simulation, typed game state and events; asynchronous device work handled by the Windows platform layer. |
| Memory and I/O | Banked program ROM, shared RAM between devices and input callbacks. See lines 656–689. | Explicit C++ data structures, asset resources, input snapshots and game events. |
| Graphics | 8 × 8, 4-bit graphics elements, a 256-entry RGB444 palette and hardware sprite drawing. See lines 351–413 and 962–975. | A modern sprite and tile renderer, DDS texture atlases, draw ordering and point sampling for crisp pixel art. |
| Display | The configured visible raster is 256 × 224 pixels, rotated 90 degrees for the original game. The raw timing corresponds to approximately 59.19 Hz. See lines 1051–1057 and 1382. | A configurable portrait logical render target, fixed simulation timing and aspect-preserving window scaling. |
| Input | Eight-way directional inputs, two action buttons and cabinet-related controls. See lines 836–944. | Keyboard and gamepad action bindings, with game settings exposed through the native interface. |
| Audio | A separate sound CPU and a YM2203 at 3 MHz, mixed to mono. See lines 1043–1045 and 1059–1068. | XAudio2 playback of original music and sound effects, driven by game events. |

The eleven reference files comprise two main program ROMs, one sound program ROM, one microcontroller ROM, four graphics ROMs and three color PROMs, according to `ROM_START(kikikai)` at lines 1159–1182. This information establishes the original hardware organization. The native content pipeline will consume standard game assets prepared for the new game, including DDS textures.

## 3. Build environment and repository conventions

The development environment was verified on 27 December 2026. Visual Studio Community 2026 version 18.13.2, MSBuild 18.13.2, the `v145` platform toolset, MSVC 14.52, and Windows SDKs 10.0.26100.0 and 10.0.28000.0 are installed. Both FXC and DXC are available with the latter SDK. The native C++ test framework and `vstest.console.exe` are installed as well.

| Setting | Proposal |
| --- | --- |
| Solution | `Kikikai.slnx` at the repository root |
| Project files | Native `.vcxproj` and `.vcxproj.filters` files |
| Platform | `x64` |
| Configurations | `Debug` and `Release` |
| Platform toolset | `v145` |
| Language | ISO C++23 (`/std:c++23`, MSBuild value `stdcpp23`) |
| Conformance and warnings | `/permissive-`, `/W4`, `/WX` |
| Floating point and CPU | `/fp:precise`, `/arch:AVX2` |
| Graphics | Direct3D 12, DXGI, Windows SDK HLSL compiler |
| Runtime texture format | DDS with DX10 header, uncompressed RGBA8, single mip level |
| Dependencies | Windows SDK and MSVC standard library |
| Output | `x64/Debug/` and `x64/Release/` |
| Unit tests | Visual Studio native C++ test projects, run with `vstest.console.exe` |

MSVC 14.52 introduced the stable `/std:c++23` switch, and the installed MSBuild toolset exposes `stdcpp23`. The repository adopts that language mode for both configurations, as recorded in ADR-002 and `AGENTS.md`. [Microsoft's MSVC Build Tools release notes](https://learn.microsoft.com/en-us/cpp/overview/what-s-new-for-msvc?view=msvc-180)

Follow the existing naming rules, flat project directories, functional Visual Studio filters, Debug/Release alignment, RAII and two-space Allman formatting. Use the existing GitHub Actions workflow, which discovers a single root solution and `*Tests.vcxproj` projects automatically. MSBuild is the native C++ project build system. [Microsoft MSBuild reference for C++ projects](https://learn.microsoft.com/en-us/cpp/build/reference/msbuild-reference-cpp?view=msvc-180)

## 4. Proposed solution structure

```text
kikikai/
  Kikikai.slnx
  AGENTS.md
  Kikikai.cpp              Existing reference driver
  Arcade/                  Existing reference ROMs
  Engine/                  Engine.vcxproj (static library)
                           Engine.vcxproj.filters
                           Window.h / Window.cpp
                           Renderer.h / Renderer.cpp
                           SpriteBatch.h / SpriteBatch.cpp
                           DdsTexture.h / DdsTexture.cpp
                           Input.h / Input.cpp
                           Audio.h / Audio.cpp
                           Shader/
                           CompiledShader/ (generated)
  Game/                    Game.vcxproj (static library)
                           Game.vcxproj.filters
                           GameState.h / GameState.cpp
                           World.h / World.cpp
                           Player.h / Player.cpp
                           Collision.h / Collision.cpp
  Kikikai/                 Kikikai.vcxproj (Windows application)
                           Kikikai.vcxproj.filters
                           Main.cpp
                           Application.h / Application.cpp
  GameTests/               GameTests.vcxproj
  EngineTests/             EngineTests.vcxproj
  Assets/                  Native game content
    Source/Textures/       Editable original artwork
    Runtime/Textures/      Baked DDS files and atlas metadata
    Runtime/Levels/        Independently authored level data
    Runtime/Audio/         Original or licensed audio
    Licenses/              Content licenses
  Tools/                   GraphicsRomToDds/ (implemented)
                           BakeTextures.ps1 (proposed)
  Design/                  NativeGamePlan.md
                           GameDesign.md
                           ADR/
  Build/                   CheckFormat.py
                           CheckProjectFiles.py
                           RunClangTidy.py
```

The file names illustrate responsibilities. Add each class when its first use requires it. Each test project also has its own `.vcxproj.filters`. The flat source layout follows `AGENTS.md`.

The three production projects have these roles.

```text
Kikikai.exe -> Engine.lib -> Windows SDK
            -> Game.lib   -> C++ standard library

EngineTests -> Engine.lib
GameTests   -> Game.lib
```

`Engine` owns the Windows platform services, rendering, resource loading, input and audio. It has no knowledge of the game's rules. `Game` is a headless C++ library with independently testable gameplay state and update logic. `Kikikai` is the Windows executable that translates engine input into game actions, advances the simulation, presents the game state and dispatches audio events.

This is a small-project design suitable for a single developer. Additional libraries can be introduced when a specific need emerges.

## 5. Native runtime architecture

### Game timing and state

- Use a monotonic clock and an accumulator in the application. Start with a proposed 60 Hz simulation tick, independent of presentation refresh rate.
- Sample player actions and run simulation ticks in a stable order. Advance movement, collisions, entity behavior, scoring and state transitions within the simulation.
- Use integer units or fixed-point arithmetic for gameplay counters and positions, stable entity identifiers, stable entity iteration and a seeded random number generator with a pinned algorithm. Establish the deterministic simulation requirements in an ADR, including how a stalled frame and pause/resume are handled.
- Expose a read-only view of the current game state to the application. Represent sound and visual effects as events emitted during simulation updates.
- Record input, tick and seed for repeatable test cases. The tests can run without creating a Win32 window or a D3D12 device.

### Direct3D 12 renderer

Begin with a Win32 window, D3D12 device, command queue, swap chain, render targets, descriptors, command lists and fences. Manage COM and GPU resource lifetime with RAII and correct synchronization. [Microsoft's basic Direct3D 12 component guide](https://learn.microsoft.com/en-us/windows/win32/direct3d12/creating-a-basic-direct3d-12-component)

Add a low-resolution offscreen render target, an orthographic sprite batch with DDS texture atlases, transparent drawing and explicit layers for background, game actors, effects and HUD. Render to a portrait canvas, then point-sample and scale it to the client area using integer scaling where space permits. Confirm the new game's logical canvas dimensions in a design decision. Test resizing, DPI changes, minimization, fullscreen transitions and shutdown.

Place HLSL in `Engine/Shader/`. Compile shaders using `FXCompile` items into byte arrays in `Engine/CompiledShader/`, using the shader naming and variable conventions in `AGENTS.md`. Include the generated headers at the pipeline implementation sites. The bytecode will be embedded in the resulting executable.

Use the D3D12 debug layer during rendering development and verify GPU synchronization and resource transitions on a real launch.

### Input and audio

Use Win32 keyboard events and XInput controller polling. Define a device-independent action snapshot with held and pressed state, clear stale input on focus loss and handle controller disconnect/reconnect. Keep device mapping in `Engine` and game action interpretation in `Game` or the application adapter.

Use XAudio2 for music and short sound effects. Start with PCM WAV files, bounded voice management, separate music/effects volume and clear resource lifetime. Drive the audio system from game events so that enabling or disabling audio has no effect on simulation results.

## 6. DDS texture and asset pipeline

### Content preparation

Keep editable PNG source textures for original artwork and approved independent art assets. Convert them offline into runtime DDS files. Store sprite atlas metadata with named sprite regions, pixel dimensions, alignment points and animation frame durations. Use independently authored level data for tiles, collision geometry, spawn definitions and objectives. Approve licensed third-party content and retain its license according to `AGENTS.md`.

```text
Original artwork / editable PNGs
              |
        BakeTextures.ps1
              |
      DDS texture atlases and metadata
              |
      MSBuild copies game-ready content
              |
      Native D3D12 texture loader
              |
       Sprite and tile renderer
```

Use the following initial texture contract.

| Property | Proposed value |
| --- | --- |
| Container | DDS with DX10 extended header |
| Pixel format | `DXGI_FORMAT_R8G8B8A8_UNORM` |
| Texture type | 2D, one array slice |
| Compression | Uncompressed RGBA8 for lossless pixel-art color and alpha |
| Mip levels | One |
| Alpha | Straight alpha, with the corresponding blend state |
| Filtering | Point sampling for pixel art |

Choose a consistent color-space policy when recording the renderer and asset-format decisions. Keep atlas dimensions and transparency intact during baking. DDS supports the specified DXGI format and extended header. [Microsoft DDS format programming guide](https://learn.microsoft.com/en-us/windows/win32/direct3ddds/dx-graphics-dds-pguide)

### Offline conversion tool

Create a small `Tools/BakeTextures.ps1` development tool that invokes a pinned version of Microsoft's DirectXTex `texconv` utility. It should enumerate the authored source images, create the destination directories, apply the agreed format settings, produce DDS files in a staging directory and validate their associated metadata before replacing the runtime assets. Record source and output digests and the encoder version in a manifest so stale baked assets are detectable. Update the manifest only upon successful completion of the bake.

For example, the following command would bake an independently authored prototype atlas using the proposed texture format.

```powershell
texconv.exe -ft dds -f R8G8B8A8_UNORM -m 1 -dx10 `
  -o Assets\Runtime\Textures Assets\Source\Textures\PrototypeAtlas.png
```

The options select DDS, uncompressed RGBA8, one mip level and the extended DDS header. [Microsoft DirectXTex texconv documentation](https://github.com/microsoft/DirectXTex/wiki/Texconv)

For independently supplied raw indexed graphics binaries, the standalone `Tools/GraphicsRomToDds/` utility now provides configurable bitplane decoding, text RGBA palettes or configured binary palettes including RGB444, and the same DDS texture format. Its examples and verification use synthetic graphics data.

The converter is development tooling and fits the repository's exception for tools that never ship or link into the executable. Treat approved, offline-baked DDS files as versioned game data and include the corresponding editable sources and bake settings. A normal solution build can validate manifest consistency and copy the ready-made runtime assets, so building or running the game requires only the existing MSVC and Windows SDK toolchain. Record this choice in the asset-format ADR.

### Native DDS loader

Implement a small, focused DDS reader in `Engine` for the agreed texture contract. Validate the file signature, header and pixel-format sizes, DX10 metadata, supported dimensions and format, and the expected payload length with overflow-safe arithmetic. Report a clear error with the asset path for malformed or unsupported textures.

Create the D3D12 texture in a default heap, use `GetCopyableFootprints` to obtain the upload resource layout, copy the pixel rows to an upload buffer and submit `CopyTextureRegion`. Transition the texture to shader-resource use, create its SRV and retain temporary upload resources until the GPU fence signals completion. Keep all of this in the engine layer so the game consumes asset handles and sprite metadata. [Microsoft D3D12 texture upload guide](https://learn.microsoft.com/en-us/windows/win32/direct3d12/upload-and-readback-of-texture-data)

Use small independently authored test images with known RGBA values, atlas regions and transparency to verify correct pixel order and alpha handling. Test truncated files, unsupported texture options, invalid dimensions, corrupt metadata and missing runtime assets.

### Runtime deployment

Register the game-ready DDS files, atlas metadata, level data and WAV audio as MSBuild content. Copy runtime files beside the executable under `x64/<Configuration>/Assets/`. Resolve their paths from the executable directory. Keep source artwork and the conversion utility available for content development. The Release package contains the executable and approved runtime content with any required license files.

## 7. Implementation milestones

| Milestone | Work | Completion criterion |
| --- | --- | --- |
| **M0 – Design and decisions** | Document the original game's existing preservation environment and the relevant MAME driver findings. Write `Design/GameDesign.md` describing the independently designed native game concept, movement and actions, rules, world and progression, visual target and initial scope. Record architecture and language-mode decisions. | Reference inventory documented, native design and scope approved, build rules settled, and an identified playable first milestone. |
| **M1 – Project foundation** | Create the root `.slnx`, production and test projects, project references, configurations and shared build settings. Add the three required build checkers and register the projects in `.clang-tidy`'s `HeaderFilterRegex`. Include a `SuiteSmoke` in each new test project. Base format and project checks on solution-owned native sources so the existing reference driver is excluded. | F5 launches a basic Win32 window. Debug and Release solution builds work, both test suites run, and the existing CI workflow exercises the active checks. |
| **M2 – 2D renderer and DDS** | Implement D3D12 initialization, the focused DDS loader, resource uploading, embedded shaders, logical target, sprite batching and scaling. Bake independently authored placeholder textures using the proposed DDS contract. | A DDS test sprite and layered background render correctly with verified colors and alpha, including after resizing, with a clean D3D12 debug log. |
| **M3 – Playable core** | Implement fixed-tick simulation, device action mapping, player movement and collision, a simple original enemy encounter, game events and a restartable play session. | A headless replay reproduces the same game result from the same seed and input sequence. Keyboard and gamepad can complete the prototype. |
| **M4 – First complete stage** | Implement the offline asset-baking workflow and manifest, animation and level-data loading. Add an independently designed stage, original character art and audio, game progression, scoring and a basic HUD and menu. | A complete playable session can be started, won or lost, and restarted. Required textures load from validated DDS files and the remaining resources load from standard game files. |
| **M5 – Content and polish** | Implement additional original stages, encounters and difficulty settings as agreed in the game design. Add pause, input configuration, display and audio settings, and local score persistence if they are in scope. | Approved content and game flow complete. Controls, UI, and saving/loading behave as designed. |
| **M6 – Verification and release** | Run automated tests and static gates, build both configurations, profile the runtime, verify device and window lifecycle, and package the standalone executable with its assets and licenses. | A fresh Windows x64 machine meeting the D3D12 and AVX2 requirements can launch and play the packaged Release build with the intended graphics, audio and input behavior. |

M4 is the first meaningful playable deliverable. At that point, assess scope and content-production effort before committing to additional stages. Dates and cost estimates depend on the approved game design and content requirements.

## 8. Verification strategy

Use the Visual Studio 2026 Developer PowerShell from the repository root. Once projects exist, the standard commands will be the following.

```powershell
msbuild Kikikai.slnx /p:Configuration=Debug /p:Platform=x64 /m /v:minimal /nologo
msbuild Kikikai.slnx /p:Configuration=Release /p:Platform=x64 /m /v:minimal /nologo

vstest.console.exe x64\Debug\GameTests.dll x64\Debug\EngineTests.dll /Platform:x64
vstest.console.exe x64\Release\GameTests.dll x64\Release\EngineTests.dll /Platform:x64

python Build\CheckFormat.py
python Build\CheckProjectFiles.py
python Build\RunClangTidy.py
```

The checkers should enforce project registration, flat layout, functional filters, the header filter registry, Debug/Release alignment, and source formatting and lint rules. The CI workflow builds Debug|x64, runs the graphics conversion smoke tests and native unit-test suites when present, runs clang-tidy on Windows, and checks formatting on Linux. The root solution and checkers are implemented. Keep the gates active and verify Release locally before delivery.

| Test area | Examples |
| --- | --- |
| Simulation | Movement, action timing, collision boundaries, spawning and removal, score or win/loss transitions, deterministic replay. |
| DDS and data | Known RGBA and alpha fixtures, DDS headers and payload validation, atlas regions, bake-manifest consistency, invalid or absent level data, missing resources. |
| Persistence | Settings and score round trips, interrupted writes. |
| Input and timing | Simultaneous buttons, focus loss, controller disconnection, different display refresh rates, pause and restart. |
| Rendering | Aspect ratio and point scaling, layer ordering, fullscreen/windowed and DPI transitions, resource lifetime and debug-layer messages. |
| Audio | Overlapping original sound effects, volume changes, mute, pause and repeated scene transitions. |
| Delivery | Debug and Release builds, working unit tests and static checks, repeatable launch from the packaged DDS and other runtime assets. |
| Original-game preservation | Successful boot and play of the existing arcade ROM set in its documented MAME environment. |

Use 60 simulation ticks per second as the initial performance target. Measure the actual frame and update times, and establish the supported minimum GPU and OS when testing the first playable build.

## 9. Decisions to record before implementation

`AGENTS.md` requires engineering decisions to be recorded in `Design/ADR/` alongside the changes they implement. I suggest starting with these topics, assigning `ADR-001` onward in the order actually implemented.

1. Visual Studio 2026 solution topology, build settings and stable C++23 language mode.
2. Simulation tick, game state boundaries, units and deterministic replay requirements.
3. D3D12 rendering pipeline, logical canvas dimensions, scaling and shader build.
4. Input action model and supported control devices.
5. DDS texture contract, offline conversion tool, atlas and level formats, asset manifests, deployment and persistence.
6. Audio event handling and resource lifetime.

The owner should settle the initial game design, desired presentation and target platform in M0. The proposed defaults are a Windows desktop game, a single local player, keyboard and controller, a portrait pixel-art view, a fixed 60 Hz simulation, and a single independently designed playable stage as the first content target.

The next implementation step is M1, after the design and language-mode decisions are settled. The result will be a working Visual Studio solution and native application foundation on which the renderer and gameplay can be developed incrementally.

## 10. Basis of this plan

Repository reference files inspected were `AGENTS.md`, `.github/workflows/build.yml`, `.clang-tidy`, `.gitignore`, `Kikikai.cpp` and the file inventory of `Arcade/`. Visual Studio and SDK installation details and the compiler language switches were verified locally. DDS format, conversion flags and the D3D12 texture-upload API were checked against Microsoft's documentation. This document proposes future implementation work. The root solution and generic graphics-to-DDS converter are implemented. The future PNG baking script, game runtime DDS loader, game-specific source and native assets remain planned.
