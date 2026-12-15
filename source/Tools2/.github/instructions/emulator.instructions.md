---
applyTo: "emulator/**"
---
# Project Specification: emulator (Greenfield C++20)

## Solution Coexistence & Single-Root Isolation Rules
- **Multi-project solution awareness:** This Visual Studio 2026 solution contains other pre-existing project directories outside `emulator/`. **Do not read, modify, delete, or reference any files, headers, libraries, or build targets outside the `emulator/` directory.**
- **Strict `emulator/` directory scope:** Confine all file creation, edits, searches, and builds strictly inside `emulator/`:
  1. `emulator/dosemulator/` (Console Executable): Contains **only** `main.cpp` with `int main(int argc, char* argv[])`, forwarding immediately to `emulatorlib::Driver::run(...)`. Zero assembler, parser, encoder, or file-emitting logic belongs here.
  2. `emulator/emulatorlib/` (Static Library): Contains 100% of the C++20 emulator implementation.
  3. `emulator/emulatortest/` (Unit & Integration Test Project): Links **only** against `emulatorlib` (plus the test framework), includes headers from `emulator/emulatorlib/include/`, and tests all assembler functionality.
  - **Greenfield implementation:** Write all `emulatorlib*` code completely from scratch in modern C++20 (`/std:c++20`, `/W4`, `/permissive-`). Do not copy or adapt code from sibling project folders outside `emulator/`.
- **Targeted builds:** When verifying builds via terminal or MSBuild, build only `emulator`, `emulatorlib`, and `emulatortest` rather than rebuilding unrelated solution projects.


## Coding & Memory Standards
- **Language Standard:** C++20 (`/std:c++20` with `/W4 /WX` warning levels).
- **Fixed-Width Types:** Strictly use `<cstdint>` types (`uint8_t`, `uint16_t`, `uint32_t`, `uint64_t`) for all file offsets, RVAs, segment selectors, and binary fields. Never use `long` or platform-dependent `int` sizes for binary structures.
- **Zero External Dependencies:** Rely solely on the C++20 Standard Library (`<vector>`, `<span>`, `<filesystem>`, `<variant>`, `<unordered_map>`, `<bit>`). Do not introduce third-party libraries.

## Verification & Testing Workflow
- Build and run `emulatortest` after every phase
- Never leave stubbed `TODO` placeholders in relocation math, archive indexing, diagnostic emission, or checksum routines.

