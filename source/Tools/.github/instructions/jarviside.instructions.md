---
applyTo: "jarviside/**"
---
# Project Specification: jarviside (Greenfield C++20)

## Solution Coexistence & Single-Root Isolation Rules
- **Multi-project solution awareness:** This Visual Studio 2026 solution contains other pre-existing project directories outside `jarviside/`. **Do not read, modify, delete, or reference any files, headers, libraries, or build targets outside the `jarviside/` directory.**
- **Strict `jarviside/` directory scope:** Confine all file creation, edits, searches, and builds strictly inside `jarviside/`:
  1. `jarviside/` (Console Executable): Contains **only** `main.cpp` with `int main(int argc, char* argv[])`, forwarding immediately to `jarvisidelib::Driver::run(...)`. Zero assembler, parser, encoder, or file-emitting logic belongs here.
- **Targeted builds:** When verifying builds via terminal or MSBuild, build only `jarviside`

## Coding & Memory Standards
- **Language Standard:** C++20 (`/std:c++20` with `/W4 /WX` warning levels).
- **Fixed-Width Types:** Strictly use `<cstdint>` types (`uint8_t`, `uint16_t`, `uint32_t`, `uint64_t`) for all file offsets, RVAs, segment selectors, and binary fields. Never use `long` or platform-dependent `int` sizes for binary structures.
- **Zero External Dependencies:** Rely solely on the C++20 Standard Library (`<vector>`, `<span>`, `<filesystem>`, `<variant>`, `<unordered_map>`, `<bit>`). Do not introduce third-party libraries.

## Verification & Testing Workflow
- Never leave stubbed `TODO` placeholders in relocation math, archive indexing, diagnostic emission, or checksum routines.

- Solution Context: `JarvisIDE` is a standalone executable project (`JarvisIDE.vcxproj`) located inside `JarvisIDE/` within a larger Visual Studio 2026 solution.
- Scope Guardrail: Do NOT modify sibling `.vcxproj` projects or the root solution file unless explicitly instructed. Keep all new source files, headers, and assets strictly inside `JarvisIDE/`.
- Build System: Visual Studio 2026 MSBuild (`JarvisIDE.vcxproj`). Target `JarvisIDE.vcxproj` directly during verification builds so sibling projects are not needlessly rebuilt.
- Target Platforms: Must compile cleanly for both `Win32` (x86) and `x64` across `Debug` and `Release`.
- Output & Intermediate Paths: Inherit solution-level `$(OutDir)` and `$(IntDir)` (typically `$(SolutionDir)bin\$(Platform)\$(Configuration)\`) so `JarvisIDE.exe` lands alongside shared solution binaries/DLLs.
- Dependencies: Use `vcpkg` manifest mode (`JarvisIDE/vcpkg.json`, or the solution-root `vcpkg.json` if one already exists) with `VcpkgEnableManifest=true`.
- C++ Standard & Safety: `/std:c++20`, `/W4`, `/permissive-`, pointer-safe Win32 (`SetWindowLongPtrW`, `uintptr_t`), and 50MB file-size guards for x86 memory safety.
