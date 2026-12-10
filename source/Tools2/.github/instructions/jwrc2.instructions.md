---
applyTo: "jwrc2/**"
---
# Copilot Workspace Instructions — `jwrc2` Resource Compiler Subsystem

## 1. Three-Project Boundary Rules (Strict)
- **`jwrc2/jwrc2lib` (Static Library `.lib`)**: Must contain **100%** of the implementation—CLI parsing, preprocessor, lexer, parser, AST, `.res` emitters, 16-bit NE binder, and 32/64-bit PE `.rsrc` binder.
- **`jwrc2/jwrc2` (Console Executable `jwrc2.exe`)**: Must contain **only** `main.cpp` with `main()` (or `wmain()`), forwarding arguments to `jwrc2lib` and returning its exit code. Never put business logic, file I/O, or parsing inside `jwrc2`.
- **`jwrc2/jwrc2test` (Microsoft Native Unit Test `.dll`)**: Uses `#include "CppUnitTest.h"` (`TEST_CLASS` / `TEST_METHOD`) and links solely against `jwrc2lib`. Target `x64` so VS Test Explorer and `vstest.console.exe` execute cleanly.

## 2. C++20 & Binary Serialization Standards
- Target **C++20** (`/std:c++20`, `/W4`, `/permissive-`). Do not use C++23-only headers such as `<expected>` or `<print>`.
- Use `std::span<const std::byte>`, `std::string_view`, `std::variant`, `std::optional`, `std::filesystem`, and `<bit>` (`std::endian`, `std::bit_ceil`).
- **Host/Target Isolation**: `jwrc2lib` runs as a 64-bit process while emitting 16-bit, 32-bit, and 64-bit binaries. Never use `sizeof(void*)`, `long`, or host `<windows.h>` pointer-sized structs to serialize NE/PE headers. Define explicit fixed-width (`uint8_t`, `uint16_t`, `uint32_t`, `uint64_t`) on-disk structs inside `#pragma pack(push, 1)`.
- Always validate slice offsets and lengths against buffer bounds before reading or patching executable images.
- **Language Standard:** C++20 (`/std:c++20` with `/W4 /WX` warning levels).
- **Fixed-Width Types:** Strictly use `<cstdint>` types (`uint8_t`, `uint16_t`, `uint32_t`, `uint64_t`) for all file offsets, RVAs, segment selectors, and binary fields. Never use `long` or platform-dependent `int` sizes for binary structures.
- **Struct Packing & Alignment:** Wrap all on-disk binary header structs (DOS MZ, NE, COFF, PE32, PE32+, OMF records) in `#pragma pack(push, 1)` and `#pragma pack(pop)`. Validate every header struct size with `static_assert(sizeof(...) == ...)` at compile time.
- **Zero External Dependencies:** Rely solely on the C++20 Standard Library (`<vector>`, `<span>`, `<filesystem>`, `<variant>`, `<unordered_map>`, `<bit>`). Do not introduce third-party libraries.

## 3. Verification Workflow
- After completing each milestone, build `jwrc2lib`, `jwrc2`, and `jwrc2test` via MSBuild/CMake and run `vstest.console.exe` on `jwrc2test.dll` before moving to the next milestone.
