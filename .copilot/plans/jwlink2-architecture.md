# jwlink2 Architecture Plan (Clean-Room, C++20)

Build from scratch under `source/Tools2/JWlink2/` according to `source/Tools2/.github/instructions/jwlink2.instructions.md`. Ignore all existing and legacy linker code outside the three project directories. Use the C++20 standard library only for linker components and build with `/std:c++20 /W4 /WX`. Existing files in these project directories must not be overwritten without reviewing conflicts.

`jwlink2test` is an independent Microsoft native C++ unit test project. The framework normally produces a test DLL discovered by Visual Studio Test rather than a standalone test-runner executable. It references only `jwlink2lib`; the Visual Studio test framework is a test-time dependency, not a linker dependency.

## Exact project tree

Project metadata is allowed alongside `main.cpp`; `jwlink2` contains no other source files.

```text
source/Tools2/JWlink2/
├── jwlink2/
│   ├── jwlink2.vcxproj
│   └── main.cpp
├── jwlink2lib/
│   ├── jwlink2lib.vcxproj
│   ├── include/jwlink2/
│   │   ├── diag/
│   │   │   ├── DiagCode.h
│   │   │   ├── Diagnostic.h
│   │   │   └── DiagnosticEngine.h
│   │   ├── io/
│   │   │   ├── ByteStream.h
│   │   │   ├── Checksum.h
│   │   │   └── FormatHeaders.h
│   │   ├── ir/
│   │   │   ├── LinkerContext.h
│   │   │   ├── InputModule.h
│   │   │   ├── Section.h
│   │   │   ├── Symbol.h
│   │   │   └── Relocation.h
│   │   ├── parse/
│   │   │   ├── CoffObject.h
│   │   │   ├── CoffArchive.h
│   │   │   ├── OmfObject.h
│   │   │   ├── OmfLibrary.h
│   │   │   └── DefFile.h
│   │   ├── resolve/
│   │   │   ├── SymbolResolver.h
│   │   │   └── EntryPoint.h
│   │   ├── layout/
│   │   │   ├── FlatLayout.h
│   │   │   ├── SegmentedLayout.h
│   │   │   └── PagedLayout.h
│   │   ├── emit/
│   │   │   ├── FlatEmitter.h
│   │   │   ├── MzEmitter.h
│   │   │   ├── NeEmitter.h
│   │   │   ├── PeEmitter.h
│   │   │   └── ImportLibraries.h
│   │   └── driver/
│   │       ├── Driver.h
│   │       └── Options.h
│   └── src/
│       ├── diag/DiagnosticEngine.cpp
│       ├── io/ByteStream.cpp
│       ├── io/Checksum.cpp
│       ├── ir/LinkerContext.cpp
│       ├── parse/
│       │   ├── CoffObject.cpp
│       │   ├── CoffArchive.cpp
│       │   ├── OmfObject.cpp
│       │   ├── OmfLibrary.cpp
│       │   └── DefFile.cpp
│       ├── resolve/
│       │   ├── SymbolResolver.cpp
│       │   └── EntryPoint.cpp
│       ├── layout/
│       │   ├── FlatLayout.cpp
│       │   ├── SegmentedLayout.cpp
│       │   └── PagedLayout.cpp
│       ├── emit/
│       │   ├── FlatEmitter.cpp
│       │   ├── MzEmitter.cpp
│       │   ├── NeEmitter.cpp
│       │   ├── PeEmitter.cpp
│       │   └── ImportLibraries.cpp
│       └── driver/
│           ├── Driver.cpp
│           └── Options.cpp
└── jwlink2test/
	├── jwlink2test.vcxproj
	├── testkit/
	│   ├── DiagnosticAssertions.h
	│   ├── ObjectBuilders.h
	│   └── ObjectBuilders.cpp
	├── unit/
	│   ├── DiagnosticTests.cpp
	│   ├── BinaryUtilityTests.cpp
	│   ├── CoffParserTests.cpp
	│   ├── OmfParserTests.cpp
	│   ├── ResolutionTests.cpp
	│   ├── FlatTests.cpp
	│   ├── SegmentedTests.cpp
	│   └── PeTests.cpp
	└── integration/
		├── DriverTests.cpp
		├── DosNeTests.cpp
		└── PeDumpbinTests.cpp
```

## Core C++20 data model

The following declarations define the intended interface, not implementation code. Stable IDs identify modules, sections, symbols and archive members; parsers preserve the information needed by later layout and relocation passes.

```cpp
enum class TargetMachine { I86, X86, X64 };
enum class OutputKind { Executable, Dll, Driver, FlatBinary };
enum class SubsystemMode { Gui, Console, Native, Dos };
enum class BinaryFormat { Flat16, Flat32, Flat64, DosMz, Ne, Pe32, Pe32Plus };
enum class Severity { Warning, Error, Fatal };

struct Diagnostic {
	Severity severity;
	DiagCode code;
	std::string message;
	std::optional<std::string> source_file, module_name, symbol_name;
};

struct Relocation {
	std::uint64_t offset;
	std::uint32_t input_type;
	SymbolId target;
	std::int64_t addend;
	// Format-specific COFF or OMF frame/target details, including threads.
	std::variant<CoffRelocationData, OmfFixupData> details;
};

struct Section {
	std::string name, group;
	std::vector<std::byte> data;
	std::uint64_t virtual_size;
	std::uint32_t alignment, characteristics;
	std::vector<Relocation> relocations;
};

struct Symbol {
	std::string name;
	SymbolBinding binding; // local, global, weak, undefined, absolute, import
	std::optional<SectionId> section;
	std::uint64_t value;
};

struct InputModule {
	std::filesystem::path source_path;
	std::string module_name;
	TargetMachine machine;
	std::vector<Section> sections;
	std::vector<Symbol> symbols;
};

struct LinkerContext {
	LinkOptions options;
	std::vector<InputModule> modules;
	std::vector<Archive> archives;
	DiagnosticEngine diagnostics;
};
```

`DiagnosticEngine` captures records and counts errors and warnings. `/NOWARN` suppresses matching warnings only, before `/WX` promotion; promoted warnings count as errors. Formatting follows `jwlink2 : <severity> JWLdddd: <message> [in <module/file>]`. Linker passes never write directly to the console. The thin CLI supplies the host-facing diagnostic sink while forwarding arguments to `jwlink2::Driver`.

## Diagnostic code catalog

`DiagCode` uses the listed values; unused numbers in each range remain reserved.

| Code | Meaning |
|---|---|
| JWL1001 | unknown CLI switch |
| JWL1002 | missing option argument |
| JWL1003 | no input files specified |
| JWL1004 | cannot open input file |
| JWL1005 | cannot write output file |
| JWL1006 | invalid .def file syntax |
| JWL1007 | conflicting target/subsystem options |
| JWL2001 | unrecognized object/archive header |
| JWL2002 | truncated or malformed record or section |
| JWL2003 | invalid OMF record checksum |
| JWL2004 | unsupported COFF machine |
| JWL2005 | corrupt archive member header |
| JWL2006 | unsupported relocation type |
| JWL3001 | unresolved external symbol |
| JWL3002 | multiply defined symbol |
| JWL3003 | unresolved entry point |
| JWL3004 | exported symbol not found |
| JWL3005 | duplicate export ordinal |
| JWL3006 | dynamic import disallowed in flat or DOS MZ output |
| JWL3007 | input machine mismatch |
| JWL4001 | 16-bit segment exceeds 65536 bytes |
| JWL4002 | DGROUP exceeds 65536 bytes |
| JWL4003 | relocation target out of range |
| JWL4004 | invalid base or section alignment |
| JWL4005 | .com exceeds 0xFF00 bytes |
| JWL5001 | NE segment count exceeds 254 |
| JWL5002 | NE entry ordinal out of range |
| JWL5003 | PE header size overflow |
| JWL5004 | missing driver entry point |
| JWL5005 | import library generation failure |

## Five implementation phases

1. **Diagnostics, IR and binary utilities.** Define the catalog, structured engine and IR; implement checked LE/BE streams, packed on-disk headers with size assertions, and PE checksum. Test suppression, promotion, context, bounds, byte order and checksum vectors.
2. **COFF and OMF parsers.** Parse X86/X64 COFF objects, archive indices and short imports; parse OMF THEADR, LNAMES, SEGDEF, GRPDEF, PUBDEF, EXTDEF, LEDATA, LIDATA, FIXUPP and MODEND records, plus LIBHEAD, page-aligned libraries, COMENT 0xA0 IMPDEF and LIBDIC dictionary. Preserve fixup semantics, validate checksums and bounds, and reject unsupported or malformed input with structured `JWL2xxx` records.
3. **Resolution, CLI and flat binaries.** Implement on-demand archive extraction, `.def` parsing, default entry inference across GUI (`WinMain`/`wWinMain`), console (`main`/`wmain`), DLL (`DllMain`) and drivers (`GsDriverEntry`/`DriverEntry`/`_DriverEntry@8`), dead-code elimination, `/WX`, `/NOWARN:`, `/SUBSYSTEM:`, `/DRIVER` and other CLI controls, and the thin `main.cpp`. Resolve static relocations for FLAT16/32/64; reject dynamic imports and test positive and negative diagnostics.
4. **Segmented layout, MZ and NE.** Implement DGROUP folding and `JWL4001`/`JWL4002`; emit DOS MZ and NE GUI (`WINDOWAPI 0x0300`)/console (`WINDOWCOMPAT 0x0200`) EXE, DLL and driver images, including fixed/preload driver segments and `DriverProc`/`WEP` exports. Generate and independently inspect OMF IMPDEF libraries.
5. **Paged layout, PE and COFF imports.** Implement file/section alignment, PE32/PE32+ EXE/DLL/SYS, `.idata`/`.edata`/`.reloc`, GUI/console/native subsystem values 2/3/1, INIT discardability, preserved base relocations, WDM flag and mandatory driver checksum. Generate COFF short-import libraries and validate with `dumpbin`.

Each phase builds and runs its native unit and integration tests before the next phase. Unsupported relocation forms must fail explicitly rather than emit guessed output. `dumpbin` availability is an integration-test environment requirement.
