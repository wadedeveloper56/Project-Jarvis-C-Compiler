Follow `.github/instructions/jwrc2.instructions.md` to design and implement the 3-project C++20 `jwrc2` resource compiler subsystem (`jwrc2lib`, `jwrc2`, `jwrc2test`).

Produce a phased implementation plan organized into the 4 milestones below, and wait for my approval before creating files.

### Milestone Plan to Detail & Execute

#### Milestone 1: Solution Scaffolding & Thin CLI Shell
- `jwrc2lib` (static lib), `jwrc2` (console exe with `main.cpp` only), and `jwrc2test` (`CppUnitTest.h` native unit test project) all already exist.
- Implement the public entry point `jwrc2::run(std::span<const std::string_view> args)` and `rc.exe`-compatible CLI flag parser (`/fo`, `/i`, `/d`, `/r`, `/v`, `--target ne|pe32|pe64`, `--bind <target.exe>`).
- **Gate**: All 3 projects compile with zero warnings and a smoke unit test in `jwrc2test` passes via `vstest.console.exe`.

#### Milestone 2: Preprocessor, Lexer, Parser & `.res` Emitters
- Implement the preprocessor (`#include` with `/i` search paths, `#define` macros/expressions, `#ifdef`/`#ifndef`/`#else`/`#endif`, `//` and `/* */` comments) with built-in Win16/Win32 resource constants (`WS_*`, `DS_*`, `IDOK`, `IDCANCEL`, `RT_*`).
- Implement the recursive-descent `.rc` parser and AST supporting `ICON`, `BITMAP`, `CURSOR`, `FONT`, `RCDATA`, custom resource types, `MENU`/`POPUP`/`MENUITEM`, `DIALOG`/`DIALOGEX`, `STRINGTABLE` (16-string bundle packing), `ACCELERATORS`, and `VERSIONINFO` (`VS_VERSION_INFO`).
- Implement binary writers for both **16-bit `.res`** and **32-bit `.res`** (including 32-byte `RESOURCEHEADER` alignment).
- **Gate**: Add unit tests in `jwrc2test` verifying macro expansion, `.rc` AST parsing, and byte-accurate 16-bit/32-bit `.res` output; run `vstest.console.exe` until green.

#### Milestone 3: 16-bit NE & 32/64-bit PE Binary Resource Binders
- **16-bit NE Binder**: Parse MZ stub -> NE header (`IMAGE_OS2_HEADER`), build the NE Resource Table (`rscAlignShift`, `rscTypes` with `RT_* | 0x8000` IDs, `rscNameInfo` blocks, length-prefixed non-null-terminated resource names), align payloads to `1 << rscAlignShift`, and update NE header offsets.
- **32-bit PE32 & 64-bit PE32+ Binder**: Parse DOS/NT headers (`IMAGE_NT_HEADERS32` / `IMAGE_NT_HEADERS64`), build the 3-level `IMAGE_RESOURCE_DIRECTORY` tree (Type -> Name/ID -> Language) with UTF-16LE names, append/replace the `.rsrc` section, fix up RVAs, and update `IMAGE_DIRECTORY_ENTRY_RESOURCE`.
- **Gate**: Add unit tests in `jwrc2test` that construct synthetic minimal NE, PE32, and PE32+ executables in memory, bind compiled resources into them, and validate every header offset, RVA, and directory entry.

#### Milestone 4: GUI Executable Build Integration
- Wire `jwrc2` into the solution build dependencies so `#YourGuiProject` builds `jwrc2.exe` first.
- Add pre-link / post-build rules in `#YourGuiProject` to compile `.rc` scripts and bind resources for `Win16`, `Win32`, and `x64` build configurations.
- **Gate**: Verify `#YourGuiProject` builds cleanly and runs all `jwrc2test` suites without regressions.

Present the concrete file tree, project configurations, and Milestone 1–4 breakdown now for my review.
