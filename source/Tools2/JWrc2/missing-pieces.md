# JWRC2 Milestone Status and Outstanding Work

## Current status

- Milestone 1 — **Complete** (CLI shell and validation gate passed).
- Milestone 2 — **Complete** (documented parser, preprocessor, 16-bit/32-bit `.res` emitter scope and validation gate passed; optional external-reference follow-up is tracked below).
- Milestone 3 — **Complete** (NE, PE32, and PE32+ binders, CLI binding, and synthetic-image gate passed).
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

**Status: Complete.**

### Completed

- Added preprocessing, lexing, parsing, the shared resource model, and the `run()` pipeline that reads `.rc`, resolves resources, serializes `.res`, and reports diagnostics.
- Added support for raw/file resources, menus, dialogs including DIALOGEX, string tables, accelerators, PE VERSIONINFO, resource attributes, language settings, EQU constants, and numeric/string custom resource types.
- Added PE ICON/CURSOR container expansion: validated ICO/CUR directories produce image resources and matching group resources, with generated image IDs avoiding collisions. Cursor hotspots are carried into CURSOR payloads.
- Added NE ICON/CURSOR conversion using Open Watcom WRC `-zm -bt=windows` reference behavior: emit one direct image resource per directory entry and a matching RT_GROUP_ICON/RT_GROUP_CURSOR resource; prepend cursor hotspot WORDs to CURSOR image data and serialize group metadata using WRC-observed NE conventions. PE ICON/CURSOR behavior remains separately serialized.
- Added NE and PE `.res` serialization. Win16 raw, MENU, ICON, CURSOR, ACCELERATORS, and DIALOG cases covering a PUSHBUTTON, FONT, and menu/class identifiers have byte-level regression coverage against WRC references where accepted.
- Matched the WRC Win16 DIALOG layout: byte control count, byte null menu/class markers, narrow caption, 16-bit control geometry/ID, DWORD style after geometry, one-byte predefined class ordinal, terminated text, and one-byte creation-data length. FONT adds DS_SETFONT and serializes point size plus a narrow terminated face name. PE dialog serialization remains separate.
- Matched WRC's Win16 STRINGTABLE format with a sparse multi-block byte-level test: each of the 16 slots uses a one-byte length followed by unterminated bytes, including one-byte zero lengths for absent/empty entries. Block names use `(id >> 4) + 1`; NE entries over 255 bytes now report an error.
- Matched WRC's Win16 accelerator details: entries use 5-byte records without a reserved byte, and default accelerator resource memory flags are `0x0030` unless explicit resource attributes override them.
- Matched WRC's Win16 memory-attribute behavior for explicit attributes, including named custom resources: MOVEABLE PRELOAD emits `0x0070`, FIXED IMPURE DISCARDABLE emits `0x1000`, MOVEABLE DISCARDABLE emits `0x1030`, and MOVEABLE PRELOAD on MENU emits `0x0070`.
- Added byte-for-byte WRC coverage for string resource type/name identifiers and explicit memory attributes in NE output.
- Added byte-for-byte WRC coverage for a DIB-backed Win16 ICON and CURSOR, including the NE group records and CURSOR hotspot/group metadata.
- Added byte-exact WRC reference coverage for a 24-bit DIB-backed Win16 ICON.
- Added byte-exact WRC reference coverage for a 16-bit BI_RGB DIB-backed Win16 ICON.
- Added byte-exact WRC reference coverage for an 8-bit palette-backed Win16 ICON, including palette and group-resource bytes.
- Added byte-exact WRC reference coverage for a 4-bit, 16-color palette-backed Win16 ICON, including the palette and bit-mask payload.
- Added byte-exact WRC reference coverage for a 1-bit monochrome DIB-backed Win16 ICON, including its two-color palette and aligned scanline data.
- Added byte-exact WRC reference coverage for a 1-bit monochrome DIB-backed Win16 CURSOR, including hotspot prefix and group metadata.
- Added byte-exact WRC reference coverage for an 8-bit palette-backed Win16 CURSOR, including palette, hotspot prefix, and group metadata.
- Added byte-exact WRC reference coverage for a 4-bit, 16-color palette-backed Win16 CURSOR, including palette, bit-mask payload, hotspot prefix, and group metadata.
- Added byte-exact WRC reference coverage for a 24-bit DIB-backed Win16 CURSOR, including hotspot and group metadata.
- Added byte-exact WRC reference coverage for a 16-bit BI_RGB DIB-backed Win16 CURSOR, including hotspot prefix and group metadata.
- Added byte-exact WRC reference coverage for two-image NE ICON and CURSOR resources, including generated image IDs, group-resource references, cursor hotspots, and CUR group metadata. CUR parity uses a normalized outer resource ID to match WRC's output.
- Added byte-exact WRC coverage for a basic DIALOGEX resource; WRC accepts this form and emits the classic Win16 dialog layout.
- Corrected dialog control creation-data byte counts for PE output and added target-specific limits that reject creation data too large for the NE byte count or PE WORD count.
- Added a regression test confirming NE VERSIONINFO fails with an explicit unsupported diagnostic.
- Passed the Milestone 2 gate: the full solution builds successfully and all 46 JWrc2Test tests pass (Debug x64), covering macro expansion, resource parsing, and byte-accurate NE and PE `.res` output.

### Non-blocking follow-up reference coverage

- Additional byte-for-byte WRC comparisons for bitmap encodings and other supported resource combinations may improve confidence but are not blockers for the defined milestone gate.
- Byte-for-byte WRC comparisons for DIALOGEX HELPID/font metadata and control creation data remain limited: WRC rejected the attempted HELPID and generic CONTROL forms, and the tested `NOT(...)` creation-data syntax is unverified against WRC. Parser and PE serialization coverage exists for DIALOGEX help, font, and creation-data fields.

## Milestone 3 — NE & PE Resource Binders

**Status: Complete.**

### Completed

- Added a bounds-checked in-memory binder API in `JWrc2Lib` for NE, PE32, and PE32+ executable images.
- Added the NE resource-table binder: parses NE `.res` records, groups TYPEINFO and NAMEINFO records, emits ordinal and length-prefixed names, aligns resource payloads by `rscAlignShift`, and updates the NE resource-table offset.
- Added PE32 and PE32+ binding: validates DOS/NT/optional headers, parses PE `.res` records, builds type/name/language resource directories with UTF-16 names and data entries, appends an aligned `.rsrc` section, and updates section count, `SizeOfImage`, and the resource data-directory RVA/size.
- Rejects malformed resource streams, truncated or inconsistent executable structures, existing PE resource directories, invalid alignment, unsupported ranges, and output-path collisions without returning partial bound images.
- Integrated `--bind`: the specified executable is read as input, `/fo` receives the bound executable, and the compiled `.res` intermediate is always written beside the `.rc` input.
- Added synthetic in-memory tests for NE ordinal and named resources, PE32/PE32+ section and directory layout, payload RVA/data, malformed input, existing resource-directory rejection, and CLI outputs.

### Gate results

- Full solution build succeeded (Debug x64).
- All 51 JWrc2Test tests passed (Debug x64).

## Milestone 4 — GUI Executable Build Integration

**Status: Not started; target unresolved.**

The plan currently retains `#YourGuiProject` as the requested placeholder. Identify the actual GUI project before adding build dependencies or resource compilation/binding rules for Win16, Win32, and x64.

## Improvement backlog

These are follow-up opportunities beyond the completed Milestone 1–3 gates; they do not change the recorded milestone status.

### Compatibility and command-line behavior

- Implement and test broader RC preprocessor compatibility, including `#if`/`#elif` expressions and other commonly used directives. These directives are not currently implemented; unsupported directives produce diagnostics.
- Decide whether `/r` and `/v` should gain behavior or be rejected/documented as compatibility-only switches; they currently have no effect.
- Expand parser and dialog-control coverage based on representative real-world `.rc` files, with clear diagnostics for unsupported syntax.

### Serialization and interoperability

- Extend byte-for-byte WRC reference comparisons to additional supported resource combinations, bitmap encodings, and DIALOGEX metadata/control-creation-data forms. Existing WRC comparisons for HELPID and generic CONTROL creation-data syntax are incomplete or inconclusive.
- Add broader regression coverage for resource records that are implemented but do not yet have reference-output comparisons, while preserving the separately tested NE and PE serialization rules.

### Binding and integration

- Extend binder validation with representative real-world NE, PE32, and PE32+ executables in addition to the current synthetic-image tests.
- Consider optional replacement or merging of existing PE resource directories; the current binder intentionally rejects images that already contain one.
- Complete Milestone 4 after identifying the GUI project, then add and validate the appropriate resource build/binding integration for its supported target architectures.
