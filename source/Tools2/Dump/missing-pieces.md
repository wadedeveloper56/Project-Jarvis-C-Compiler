# Dump Project Status

Status is tracked per milestone. Update each entry as implementation, tests, and validation are completed.

## Project Constraints

- `dump/` is a console executable containing only `main.cpp` and linking `dumplib`.
- `dumplib/` is a static library containing parsing and hex-dump functionality; all output is written to a caller-supplied `std::ostream&`.
- `dumptest/` is a Microsoft Native Unit Test project using `CppUnitTest.h` and linking `dumplib`.
- Use C++20 with `/std:c++20`, `/W4`, and `/permissive-`; use zero third-party dependencies.
- Preserve existing output and intermediate directory settings.
- Parser reports use stable labeled text. Malformed/truncated input returns an error result with a stream diagnostic.

## Milestones

| # | Milestone | Status |
|---|---|---|
| 1 | Solution Scaffolding & Core Utilities | Completed |
| 2 | Format Router | Completed |
| 3 | COFF & PE32/PE32+ Parser | Completed |
| 4 | COFF Archive (.lib) Parser | Completed |
| 5 | OMF 16/32-bit Parser | Completed |

## Milestone Details

### 1. Solution Scaffolding & Core Utilities

- [x] Inspect and reconcile the existing solution/project files and target file tree; the solution already contained all three Dump projects.
- [x] Configure the three projects while preserving existing solution references and output/intermediate settings.
- [x] Implement safe binary file loading in `dumplib`.
- [x] Implement canonical 16-byte `HexDump` with caller-selected base offset and stream-only output.
- [x] Implement thin `Dump/main.cpp` front end forwarding to `dumplib::Driver::run`.
- [x] Add seven HexDump unit tests; build the Dump executable and test project, then run tests.

### 2. Format Router

- [x] Detect MZ/PE candidates, `!<arch>\n`, supported COFF machine types, and OMF `0x80` THEADR / `0xF0` library-header markers using bounded reads.
- [x] Return structured results for unknown formats and report malformed/truncated-input diagnostics through the caller-supplied streams.
- [x] Add router tests, including short buffers and invalid lookalikes.

### 3. COFF & PE32/PE32+ Parser

- [x] Parse DOS, PE signature, COFF, PE32/PE32+ optional, and section headers.
- [x] Parse COFF symbols and string tables with bounds validation.
- [x] Parse Import/Export directories where present.
- [x] Hex-dump section raw data and PE overlays with file-relative offsets.
- [x] Add synthetic byte-buffer tests for valid PE32/PE32+, COFF sections, overlays, and malformed raw-data bounds.

### 4. COFF Archive (.lib) Parser

- [x] Parse 60-byte member headers, validating trailer, size, bounds, and alignment.
- [x] Parse/report first and second linker members and the `//` longnames table.
- [x] Route embedded object spans to the COFF parser without copying member payloads.
- [x] Add synthetic tests for names, linker members, embedded objects, padding, and malformed inputs.

### 5. OMF 16/32-bit Parser

- [x] Implement bounded record iteration and record-length/checksum handling.
- [x] Parse/report THEADR, LNAMES, SEGDEF, PUBDEF, EXTDEF, LEDATA, LIDATA, FIXUPP, and MODEND.
- [x] Hex-dump LEDATA and unknown-record payloads with file-relative offsets.
- [x] Add synthetic 16/32-bit tests for supported records, checksums, truncation, and unsupported forms.
- [x] Run the Dump test suite and verify project output/intermediate settings remain unchanged.

## Outstanding Items

- All five planned Dump milestones are implemented and validated.

## Milestone 1 Verification

- Debug x64 builds succeeded for `DumpTest` (including its `DumpLib` dependency) and `Dump`.
- All seven `DumpTest` HexDump tests passed.
- CLI smoke test produced a hex dump for a valid file and a diagnostic with exit code 1 for a missing input.
- Existing project output/intermediate directory settings were preserved; no solution-file change was needed because all three projects were already included.

## Milestone 2 Verification

- Debug x64 builds succeeded for `DumpTest` (including its `DumpLib` dependency) and `Dump`.
- All 15 `DumpTest` tests passed, including eight new router tests.
- CLI smoke test detected MZ signature with exit code 0 and truncated OMF diagnostic with exit code 1.
- Existing project output/intermediate directory settings were preserved; no solution-file change was needed because all three projects were already included.

## Milestone 3 Verification

- Debug x64 builds succeeded for `DumpTest` (including its `DumpLib` dependency) and `Dump`.
- All 19 `DumpTest` tests passed, including four new parser tests for COFF raw data, PE32/PE32+, overlays, and malformed section bounds.
- Existing project output/intermediate directory settings were preserved.

## Milestone 5 Verification

- Debug x64 builds succeeded for `DumpTest` (including its `DumpLib` dependency) and `Dump`.
- All 28 `DumpTest` tests passed, including five new OMF tests for 16-/32-bit records, LEDATA/LIDATA file offsets, checksums, truncation, malformed names, and unknown-record payloads.
- Existing project output/intermediate directory settings were preserved.

## Milestone 4 Verification

- Debug x64 builds succeeded for `DumpTest` (including its `DumpLib` dependency) and `Dump`.
- All 23 `DumpTest` tests passed, including four new archive tests for both linker members, long-name resolution, embedded COFF objects, padding, and malformed member records.
- Existing project output/intermediate directory settings were preserved.
