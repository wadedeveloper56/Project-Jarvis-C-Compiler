# JWRC2 Resource Compiler System — Four-Milestone Plan

The requested `jwrc2lib`, `jwrc2`, and `jwrc2test` projects are reported as already existing, but the exact repository layout, project settings, and test conventions have not been verified. The proposed tree below is a provisional target layout, not a claim about the repository's current files; implementation should first inspect and preserve the existing structure and configuration.

The requested `.github/instructions/jwrc2.instructions.md` contents are still needed: the selected response was “Paste its contents,” but no contents were included. Treat receipt and review of that file as a prerequisite to creating or modifying implementation files. The provided `.github/copilot-instructions.md` does not specify JWRC2-specific rules. For Milestone 4, retain the literal `#YourGuiProject` placeholder as requested; actual solution wiring cannot be made executable until the target project is identified. No implementation files are to be created before plan approval.

## Proposed file tree

Adapt names and locations to the verified existing projects rather than relocating projects or changing their output/intermediate directories.

```text
jwrc2/
  jwrc2lib/
	include/jwrc2/jwrc2.h             # public run() and API types
	src/cli/                           # rc.exe-compatible argument parsing
	src/preprocessor/                  # include, macro, conditional processing
	src/lexer/                         # tokenization and source locations
	src/parser/                        # recursive-descent parser and AST
	src/res/                           # 16-bit and 32-bit .res writers
	src/bind/ne/                       # NE resource table binding
	src/bind/pe/                       # PE32/PE32+ resource binding
  jwrc2/
	main.cpp                           # thin process entry point only
  jwrc2test/
	tests/                             # Microsoft C++ Unit Test Framework suites
  [existing solution/project files]    # retain existing location/settings
```

## Milestone 1 — Solution Scaffolding & Thin CLI Shell

Implement the public `jwrc2::run(std::span<const std::string_view> args)` entry point in `jwrc2lib`. Keep `jwrc2/main.cpp` as the sole console executable source and make it delegate process arguments to the library. Implement and unit-test parsing for `/fo`, repeatable `/i`, `/d`, `/r`, `/v`, `--target ne|pe32|pe64`, and `--bind <target.exe>`, including invalid/missing values and documented defaults. Confirm the three existing project configurations and test command before edits; do not casually change output/intermediate paths or project identity.

**Gate:** Build all three projects with zero warnings under the repository's verified compiler settings; run a `jwrc2test` smoke test using `vstest.console.exe`.

## Milestone 2 — Preprocessor, Lexer, Parser & `.res` Emitters

Add source processing stages with explicit diagnostics and source locations. Implement `#include` search using `/i`, `#define` object/function-style macros and supported integer expressions, conditional directives (`#ifdef`, `#ifndef`, `#else`, `#endif`), and both comment forms. Provide the required Win16/Win32 predefined constants (`WS_*`, `DS_*`, `IDOK`, `IDCANCEL`, `RT_*`) without preventing user overrides where the chosen semantics allow them.

Implement a recursive-descent `.rc` parser and AST for the requested resource families: file-backed and raw resources (`ICON`, `BITMAP`, `CURSOR`, `FONT`, `RCDATA`, custom types), `MENU`/`POPUP`/`MENUITEM`, `DIALOG`/`DIALOGEX`, `STRINGTABLE` with 16-string bundle packing, `ACCELERATORS`, and `VERSIONINFO`/`VS_VERSION_INFO`. Add separate 16-bit and 32-bit `.res` serialization paths and validate record sizing, ordinals/names, padding, and 32-byte `RESOURCEHEADER` alignment against byte-level fixtures.

**Gate:** `jwrc2test` covers macro/conditional/include behavior, parser/AST cases, and byte-accurate 16-bit/32-bit `.res` outputs; run `vstest.console.exe` until all suites pass.

## Milestone 3 — 16-bit NE & 32/64-bit PE Binary Resource Binders

Implement binding as separate format-specific components operating on input/output byte buffers, with bounds checks and errors for malformed or unsupported executable structures. The NE binder parses the DOS stub and NE header, creates the resource table with `rscAlignShift`, type/name information blocks, integer resource IDs (`RT_* | 0x8000` as appropriate), length-prefixed non-null-terminated names, aligned payloads, and updated header offsets. The PE binder handles PE32 and PE32+, constructs the Type → Name/ID → Language resource directory tree with UTF-16LE names, appends or replaces `.rsrc`, and updates section metadata, RVAs, and `IMAGE_DIRECTORY_ENTRY_RESOURCE` while preserving unrelated file content and validating integer/offset bounds.

**Gate:** In-memory synthetic minimal NE, PE32, and PE32+ fixtures test successful binding and validate header offsets, section/RVA calculations, directory entries, and resource data locations; malformed-input tests verify safe rejection.

## Steps

1. Obtain and apply `C:\projects\OSDev\Project-Jarvis-C-Compiler\source\Tools2\.github\instructions\jwrc2.instructions.md`; inspect the solution, all three existing JWRC2 project files, current test setup, and project output/intermediate settings before selecting exact file paths.
2. Implement Milestone 1's API and CLI, then build all three projects and pass the smoke test.
3. Implement Milestone 2's preprocessing, parsing/AST, and both `.res` writers with the specified unit-test gates.
4. Implement Milestone 3's NE and PE binders with synthetic binary fixtures and validation tests.
5. Run the full build and test gates after each milestone; do not create or modify files until this plan is approved.
