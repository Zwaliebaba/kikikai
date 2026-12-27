# ADR-002 – Stable ISO C++23 compiler mode

## Context

The project targets C++23 and Visual Studio 2026. MSVC 14.52 introduced supported ISO C++23 mode. The local v145 toolset and MSBuild compiler schema expose `stdcpp23`.

## Decision

Use the stable `/std:c++23` switch (`LanguageStandard=stdcpp23`) in every configuration. Require v145 with MSVC 14.52 or later and retain the established conformance, warning, floating-point, instruction-set and x64 settings. The clang-tidy driver uses the equivalent Clang `-std=c++23` language mode. Update `AGENTS.md` to reflect the C++23 target.

## Consequences

The compiler standard is explicitly pinned to the requested ISO language revision across Debug and Release. Future language revisions require a deliberate project-wide decision. The installed Visual Studio toolchain supports this setting. [Microsoft MSVC Build Tools release notes](https://learn.microsoft.com/en-us/cpp/overview/what-s-new-for-msvc?view=msvc-180)
