# JWRC2 Milestone Status and Outstanding Work

## Current status

- Milestone 1 — **Complete** (CLI shell and validation gate passed).
- Milestone 2 — **In progress** (core pipeline and current test gate passed; resource-format gaps remain).
- Milestone 3 — **Not started**.
- Milestone 4 — **Not started**.

## Milestone 1 — Solution Scaffolding & Thin CLI Shell

### Completed

- Added the public `jwrc2::run(std::span<const std::string_view> args)` entry point and a testable command-line parser in `jwrc2lib`.
- Added parsing for `/fo`, `/i`, `/d`, `/r`, `/v`, `--target ne|pe32|pe64`, and `--bind <target.exe>`.
- Required `--target` when parsing arguments, as selected by the user. When `/fo` is omitted, the parser derives the output filename by replacing the input extension with `.res`.
- Replaced the executable placeholder with a `main.cpp` that forwards process arguments to `jwrc2lib`.
- Added native unit tests for accepted options, parsed settings/default output naming, and missing input/target validation.
- Configured C++20, `/W4`, `/WX`, and conformance mode for the three projects. Existing output and intermediate directory settings were preserved.

### Gate results

- `jwrc2lib` — build succeeded.
- `jwrc2` — build succeeded.
- `jwrc2test` — build succeeded.
- `vstest.console.exe` — 3 tests passed, 0 failed (Debug x64).

### Outstanding boundary

The current `run()` implementation validates command-line arguments and returns a status; it does not yet preprocess or compile `.rc` files, write `.res` files, or bind resources. Those behaviors belong to Milestones 2 and 3. `/r`, `/v`, and `--bind` are currently parsed into options but do not trigger resource-processing behavior.

## Milestone 2 — Preprocessor, Lexer, Parser & `.res` Emitters

**Status: In progress.**

### Completed

- Added preprocessing, lexing, parsing, the shared resource model, and the `run()` pipeline that reads `.rc`, resolves resources, serializes `.res`, and reports diagnostics.
- Added support for raw/file resources, menus, dialogs including DIALOGEX, string tables, accelerators, PE VERSIONINFO, resource attributes, language settings, EQU constants, and numeric/string custom resource types.
- Added PE ICON/CURSOR container expansion: validated ICO/CUR directories produce image resources and matching group resources, with generated image IDs avoiding collisions. Cursor hotspots are carried into CURSOR payloads.
- Added NE ICON/CURSOR conversion using Open Watcom WRC `-zm -bt=windows` reference behavior: emit one direct image resource per directory entry, omit PE group resources, and prepend cursor hotspot WORDs to CURSOR image data.
- Added NE and PE `.res` serialization. Win16 raw, MENU, ICON, and CURSOR record layouts have byte-level regression coverage; raw and MENU outputs match WRC reference records.
- Built the solution successfully and ran the JWrc2Test project: 24 passed, 0 failed (Debug x64).

### Outstanding

- Expand byte-for-byte external WRC reference comparisons to ICON/CURSOR and the rest of the supported Win16 resource set; current ICON/CURSOR tests assert against WRC-observed layout using synthetic inputs.
- NE VERSIONINFO is unsupported and must produce a diagnostic.
- Expand byte-for-byte reference coverage beyond Win16 raw and MENU records, and verify serialization for the full supported resource set and PE targets.
- Re-run the full three-project build and complete test suite after the remaining implementation work.

## Milestone 3 — NE & PE Resource Binders

**Status: Not started.**

Outstanding work includes the 16-bit NE resource-table binder; PE32 and PE32+ `.rsrc` directory construction and section/header updates; bounds/error handling; and synthetic in-memory executable tests.

## Milestone 4 — GUI Executable Build Integration

**Status: Not started; target unresolved.**

The plan currently retains `#YourGuiProject` as the requested placeholder. Identify the actual GUI project before adding build dependencies or resource compilation/binding rules for Win16, Win32, and x64.
