---
applyTo: "dump/**"
---
# Project Specification: Dump (Greenfield C++20)

## Solution Coexistence & Single-Root Isolation Rules
- **Multi-project solution awareness:** This Visual Studio 2026 solution contains other pre-existing project directories outside `dump/`. **Do not read, modify, delete, or reference any files, headers, libraries, or build targets outside the `dump/` directory.**
- **Strict `dump/` directory scope:** Confine all file creation, edits, searches, and builds strictly inside `dump/`:
  1. `dump/dump/` (Console Executable): Contains **only** `main.cpp` with `int main(int argc, char* argv[])`, forwarding immediately to `dumplib::Driver::run(...)`. Zero assembler, parser, encoder, or file-emitting logic belongs here.
  2. `dump/dumplib/` (Static Library): Contains 100% of the C++20 dump implementation.
  3. `dump/dumptest/` (Unit & Integration Test Project): Links **only** against `dumplib` (plus the test framework), includes headers from `dump/dumplib/include/`, and tests all assembler functionality.
  - **Greenfield implementation:** Write all `dumplib*` code completely from scratch in modern C++20 (`/std:c++20`, `/W4`, `/permissive-`). Do not copy or adapt code from sibling project folders outside `dump/`.
- **Targeted builds:** When verifying builds via terminal or MSBuild, build only `dump`, `dumplib`, and `dumptest` rather than rebuilding unrelated solution projects.


## Coding & Memory Standards
- **Language Standard:** C++20 (`/std:c++20` with `/W4 /WX` warning levels).
- **Fixed-Width Types:** Strictly use `<cstdint>` types (`uint8_t`, `uint16_t`, `uint32_t`, `uint64_t`) for all file offsets, RVAs, segment selectors, and binary fields. Never use `long` or platform-dependent `int` sizes for binary structures.
- **Zero External Dependencies:** Rely solely on the C++20 Standard Library (`<vector>`, `<span>`, `<filesystem>`, `<variant>`, `<unordered_map>`, `<bit>`). Do not introduce third-party libraries.

## Verification & Testing Workflow
- Build and run `dumptest` after every phase
- Never leave stubbed `TODO` placeholders in relocation math, archive indexing, diagnostic emission, or checksum routines.

