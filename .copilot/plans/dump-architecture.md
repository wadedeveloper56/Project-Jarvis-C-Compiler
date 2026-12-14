# Dump Tooling: Five-Milestone Implementation Plan

The requested repository-specific project files were not readable through the available workspace tools, so this plan treats the three named projects and their requested roles as the target and includes reconciling the proposed tree with existing files before editing. The supplied `.github/copilot-instructions.md` contains no dump-specific rules. Preserve existing solution/project output and intermediate directory settings if present. Apply C++20, `/std:c++20`, `/W4`, and `/permissive-` to all three projects; keep runtime functionality in `dumplib`, make `dump` a console front end with only `main.cpp`, and use the Microsoft Native Unit Test Framework for `dumptest`. No third-party runtime or test dependencies; tests use `CppUnitTest.h` as requested.

Use stable labeled text for parser reports. Parsing failures and truncation return an error result and write a diagnostic to the caller-supplied `std::ostream&`; avoid uncaught parse exceptions. All library rendering functions, including diagnostics and hex dumps, write only to the stream supplied by the caller.

## Target file tree

```text
dump/
  dump.vcxproj
  main.cpp

dumplib/
  dumplib.vcxproj
  include/
	dumplib/
	  dumplib.hpp
  src/
	file_loader.cpp
	hex_dump.cpp
	format_router.cpp
	coff_pe.cpp
	coff_archive.cpp
	omf.cpp

dumptest/
  dumptest.vcxproj
  HexDumpTests.cpp
  FormatRouterTests.cpp
  CoffPeParserTests.cpp
  CoffArchiveTests.cpp
  OmfParserTests.cpp
```

Add or update the three project entries and build configurations in the existing solution file; keep that solution file outside the three project trees. `dump.vcxproj` compiles only `main.cpp` and links `dumplib`. `dumplib.vcxproj` compiles the library sources and exports its public include directory. `dumptest.vcxproj` compiles the test files and links `dumplib`.

## Core C++20 API and data structures

Define the public API in `dumplib/include/dumplib/dumplib.hpp`, using `std::span<const std::byte>` for non-owning input and `std::ostream&` for all output.

- `enum class FileFormat { Unknown, Pe, CoffObject, CoffArchive, Omf };`
- `enum class ParseStatus { Success, Unsupported, Malformed };`
- `struct ParseResult { ParseStatus status; FileFormat format; std::string diagnostic; };`
- `struct LoadedFile { std::vector<std::byte> bytes; };` Pair file loading with a result/diagnostic API that handles open, size, and read failures safely.
- `struct FormatDetection { FileFormat format; std::optional<std::uint16_t> machine; std::size_t headerOffset; };`
- `struct CoffFileHeader` with machine, section count, symbol-table offset/count, optional-header size, and characteristics; `struct CoffSectionHeader` with name, virtual/raw sizes and offsets, relocation/line-number metadata, and characteristics.
- `struct CoffSymbol` with name, value, section number, type, storage class, and auxiliary-record count; `struct DataDirectory` with RVA and size; `struct PeImage` with DOS/PE offsets, COFF header, PE32/PE32+ kind, image base, data directories, sections, and overlay bounds.
- `struct ArchiveMember` with resolved name, header/data offsets, data size, and special-member classification; represent member object contents as spans into the original archive buffer.
- `struct OmfRecord` with type, record offset, payload span, and checksum status; `struct OmfSegment` with name index, length, alignment, combination, and use-size metadata; retain parsed records and data payload ranges as spans into the input.

Expose `LoadFile`, `HexDump(std::span<const std::byte>, std::size_t, std::ostream&)`, format detection, and format-specific parse/render entry points. Keep parser internals private to `dumplib` where feasible. Every offset/length calculation must be bounds-checked before reading or forming a subspan; avoid unaligned structure casts and use explicit little-endian readers. `HexDump` emits canonical 16-byte rows with the caller-provided base offset, hexadecimal offsets/bytes, and printable-ASCII gutter, including correct partial final rows and empty input.

## Milestones

### 1. Solution Scaffolding & Core Utilities

- Inspect the existing solution and three project files first; reconcile the target tree above with their actual locations and preserve established output/intermediate directory settings.
- Configure all projects for C++20, `/W4`, and `/permissive-`; configure `dumplib` as a static library, `dump` as a console executable linking it, and `dumptest` as the Microsoft Native Unit Test project linking it.
- Implement safe binary file loading in `dumplib`, returning owned bytes and clear errors for invalid paths, failed reads, and unreasonable/unrepresentable sizes.
- Implement canonical 16-byte `HexDump` with caller-selected base offset and stream-only output.
- Implement `dump/main.cpp` as a thin command-line entry point that loads a file and delegates detection/parsing/output to `dumplib`; keep all other dump behavior out of the executable.
- Add HexDump tests for empty input, one byte, exact 16-byte rows, partial final rows, printable/nonprintable bytes, and nonzero base offsets. Build all three projects and run the test project.

### 2. Format Router

- Implement bounded signature/header inspection for MZ/PE candidates, `!<arch>\n` archives, supported COFF machine types, and OMF `0x80` THEADR / `0xF0` library-header markers.
- Return a `FormatDetection` result without assuming a signature alone proves the full file is valid; distinguish unsupported/ambiguous/truncated input safely and write diagnostics through the supplied stream.
- Add router unit tests for each supported signature, representative COFF machine values, short buffers, invalid lookalikes, and ambiguous inputs; verify detection does not read beyond the supplied span.

### 3. COFF & PE32/PE32+ Parser

- Implement explicit little-endian parsing for DOS, PE signature, COFF, PE32/PE32+ optional headers, section headers, COFF objects, symbols, and string tables, with validation of all counts, offsets, and table extents.
- Parse Import/Export directories where present, reporting names and relevant entries in stable labeled text; treat missing, malformed, or unsupported directory contents as bounded parse outcomes.
- Hex-dump each section's raw data and any file overlay using `HexDump`; preserve file-relative offsets in output.
- Add synthetic byte-buffer tests for valid PE32, PE32+, and COFF object cases, section/symbol/string table data, imports/exports, overlays, truncation, invalid offsets, and overflow-prone counts. Assert both parse outcomes and stable key output labels.

### 4. COFF Archive (.lib) Parser

- Parse the archive signature and fixed 60-byte member headers, validating trailer, decimal member size, bounds, and even-byte alignment.
- Recognize and report first/second linker members and the `//` longnames table; resolve `/`-style long-name references with bounds-safe lookup.
- Route embedded object-member spans to the COFF parser without copying member payloads; report member offsets and nested diagnostics through the same caller stream.
- Add synthetic archive tests for ordinary and long names, both linker-member forms, embedded COFF objects, padding/alignment, malformed headers, truncated members, and invalid long-name references.

### 5. OMF 16/32-bit Parser

- Implement a bounds-checked variable-length record loop, including record length/checksum handling and parsing/reporting for THEADR, LNAMES, SEGDEF, PUBDEF, EXTDEF, LEDATA, LIDATA, FIXUPP, and MODEND.
- Track enough segment/name/index state to interpret supported 16/32-bit records; clearly label unsupported variants rather than silently mis-decoding them.
- Hex-dump LEDATA payloads and unknown record payloads with file-relative offsets; emit all reports and parse diagnostics through the supplied stream.
- Add synthetic tests for representative 16-bit and 32-bit records, record iteration/checksums, data payload dumps, unknown records, malformed lengths, truncation, and unsupported record forms; run the full `dumptest` suite and verify project output/intermediate settings remain unchanged.
