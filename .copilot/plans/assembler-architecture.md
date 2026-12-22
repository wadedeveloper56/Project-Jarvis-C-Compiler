# assembler Architecture and Implementation Plan

## Scope and constraints

This plan is for the greenfield C++20 `assembler` assembler. Treat the `jwasm/` references in `.github/instructions/assembler.instructions.md` as typos; the target is `assembler/`. The user explicitly authorized this plan file at `.copilot/plans/assembler-architecture.md` as an exception to the implementation scope. All implementation, project, build, and test files must remain within `assembler/`. Do not inspect, search, modify, or link against files or projects outside `assembler/`. Build and test only the three assembler projects. Existing assembler contents were not confirmed during planning, so reconcile the intended end state only against files within `assembler/` before implementation.

## Architecture and project boundaries

Enforce exactly three build projects:

1. `assembler/assembler/` — console executable directory containing only `main.cpp`. Its `main()` immediately forwards command-line arguments to `assemblerlib::Driver::run`. No parser, assembler, diagnostics formatting, or file-emitting logic belongs here.
2. `assembler/assemblerlib/` — static library containing the entire implementation: public API, diagnostics, lexer, preprocessor, parser, semantic model, ISA table interface, encoder, layout and relaxation, OMF/COFF/map emitters, and driver. Public headers live under `include/`; implementations and generated ISA include live under `src/`.
3. `assembler/assemblertest/` — standalone native unit and integration test-runner executable. It links only to `assemblerlib` and the C++ standard library. Use a small in-tree test harness to avoid third-party dependencies and extra projects.

Keep the solution/project metadata, ISA table generator, and ISA source data at the `assembler/` root. Define only the three projects above. The executable project compiles only `assembler/main.cpp`; the library is a static library; the test project is an executable with a project reference to the library. Use C++20, `/std:c++20`, `/W4`, `/permissive-`, and deterministic generated artifacts. Build outputs/intermediates and generation must remain scoped within `assembler/`.

## Exact target file tree

```text
assembler/
├── assembler.sln
├── assembler.vcxproj
├── assemblerlib.vcxproj
├── assemblertest.vcxproj
├── tools/
│   └── tablegen.py
├── data/
│   └── x86_isa.def
├── assembler/                         # Contains only main.cpp
│   └── main.cpp
├── assemblerlib/
│   ├── include/
│   │   ├── driver.hpp
│   │   ├── options.hpp
│   │   ├── diagnostics.hpp
│   │   ├── source.hpp
│   │   ├── token.hpp
│   │   ├── lexer.hpp
│   │   ├── preprocessor.hpp
│   │   ├── expression.hpp
│   │   ├── parser.hpp
│   │   ├── ast.hpp
│   │   ├── semantic.hpp
│   │   ├── isa_table.hpp
│   │   ├── registers.hpp
│   │   ├── operand.hpp
│   │   ├── encoder.hpp
│   │   ├── layout.hpp
│   │   ├── object_model.hpp
│   │   ├── omf_emitter.hpp
│   │   ├── coff_emitter.hpp
│   │   ├── map_emitter.hpp
│   │   └── assembler.hpp
│   └── src/
│       ├── driver.cpp
│       ├── options.cpp
│       ├── diagnostics.cpp
│       ├── source.cpp
│       ├── lexer.cpp
│       ├── preprocessor.cpp
│       ├── expression.cpp
│       ├── parser.cpp
│       ├── semantic.cpp
│       ├── registers.cpp
│       ├── encoder.cpp
│       ├── layout.cpp
│       ├── object_model.cpp
│       ├── omf_emitter.cpp
│       ├── coff_emitter.cpp
│       ├── map_emitter.cpp
│       ├── assembler.cpp
│       └── generated_isa.inc        # Generated from data/x86_isa.def; never hand-edited
└── assemblertest/
	├── main.cpp                     # Test runner entry point, not the assembler CLI
	├── test_harness.hpp
	├── test_diagnostics.cpp
	├── test_lexer_preprocessor.cpp
	├── test_parser_semantic.cpp
	├── test_encoder.cpp
	├── test_layout.cpp
	├── test_omf.cpp
	├── test_coff.cpp
	├── test_map.cpp
	├── test_driver_integration.cpp
	└── fixtures/
		├── basic16.asm
		├── basic32.asm
		├── basic64.asm
		├── macros.asm
		├── branches.asm
		├── omf_segments.asm
		├── coff_relocations.asm
		└── frame64.asm
```

The root-level solution and project files keep `assembler/assembler/` limited to `main.cpp`. Do not add a separate generator project: `tablegen.py` is a library build prerequisite. The generator produces `assemblerlib/src/generated_isa.inc` from `data/x86_isa.def`; it must report malformed or conflicting data and must never silently replace the source definitions.

## Core C++20 types and APIs

Use value-oriented types, fixed-width integers, `std::variant`, `std::optional`, `std::span`, and standard containers. Keep implementation details private where possible.

### Diagnostics and source provenance

```cpp
enum class Severity : std::uint8_t { Fatal, Error, Warning, Note };

enum class DiagCode : std::uint16_t {
	// Enumerator values are the corresponding 0xAxxx values listed below.
};

struct MacroFrame {
	std::string macro_name;
	SourceLocation call_site;
	SourceLocation definition_site;
};

struct SourceLocation {
	std::string file;
	std::uint32_t line{1};
	std::uint32_t column{1};
	std::vector<MacroFrame> expansion;
};

struct Diagnostic {
	Severity severity;
	DiagCode code;
	std::string message;
	SourceLocation location;
};
```

`DiagnosticEngine` owns ordered diagnostics, warning level, warning-as-error state, disabled-warning codes, error/fatal counts, reporting, and formatting. Tests assert structured codes, source locations, and counts rather than parsing output. Format diagnostics as `<file>(<line>,<col>): error A2006: undefined symbol : foo`, with severity text `fatal error`, `error`, `warning`, or `note`. Display codes as `A` plus four decimal digits.

### Driver and options

- `Bitness` represents 16, 32, or 64 bits; `CpuLevel` represents the selectable base CPU generation/extension gates.
- `TargetOptions` contains bitness, CPU level, and applicable extension settings.
- `Options` contains input paths, output path/format, optional map path, include paths, warning settings, and target options.
- `DiagnosticSink` is the output callback type used by the CLI boundary.
- `assemblerlib::Driver::run(std::span<const std::string_view>, DiagnosticSink)` owns CLI parsing, assembly orchestration, diagnostics delivery, emission, and exit status. The executable adapter must not take over those responsibilities.

Warning behavior: `-W0` through `-W4` set warning verbosity; `-WX` treats warnings as errors for status/error-count behavior; `-wd<num>` disables the matching warning. Preserve structured diagnostics for testability and deterministic reporting.

### Front end and syntax model

- Source storage owns source text; tokens may hold `std::string_view` spellings only while that storage remains alive.
- `Token { TokenKind kind; std::string_view spelling; SourceLocation location; }` preserves locations through macro expansion.
- The lexer recognizes MASM identifiers, numeric forms/suffixes, strings, comments, punctuation, and line boundaries.
- `Expression` models constants, symbols, location counter, unary operators, and binary operators with precedence. Constant evaluation is separated from relocatable expression evaluation.
- `RegisterInfo` records register class, encoded number, width, high-byte status, and extension requirements.
- `Operand` is a variant of `RegisterOperand`, `ImmediateOperand`, `MemoryOperand`, and `SymbolOperand`. Memory operands carry base/index/scale/displacement, explicit size, and optional segment override.
- `InstructionNode` contains mnemonic, operands, prefixes, selected definition/candidate state, and source location.
- `Statement` represents labels, directives, data, instructions, procedures, and macro-expanded statements. Parsing and semantic validation are separate stages.

### ISA and encoding model

- `InstructionDef` stores mnemonic, operand-form constraints, CPU/extension gate, opcode map and opcode, mandatory prefixes, ModR/M roles, immediate/relative encoding rules, legacy/VEX properties, and size/relocation candidate behavior.
- `IsaTable` provides immutable lookup into generated definitions. Instruction support is data-driven rather than a hard-coded mnemonic switch.
- `EncodedInstruction { std::vector<std::byte> bytes; std::vector<Fixup> fixups; uint32_t minimum_size; uint32_t selected_size; }` returns bytes and relocations without global mutation.
- Encoder validation covers legacy prefixes, REX, VEX2/VEX3, opcode maps, ModR/M, 16-bit addressing, 32/64-bit SIB, RIP-relative addressing, immediates, and fixups.

### Layout and object model

- `Section` contains segment/section attributes, alignment, data bytes, ordered fragments, and relocations.
- `Symbol` records name, binding, definition/reference status, section, offset, and source location.
- `Fixup` captures section offset, relocation kind/width, symbol/addend, and source location.
- `ObjectModule` groups sections, symbols, relocations, target format, and optional x64 unwind records.
- `LayoutState` tracks each fragment's current encoding/size and assigned offset. `LayoutResult` contains stable section layouts, symbol values, and unresolved external relocations.
- Branch relaxation selects legal candidate encodings and repeats layout until stable under a bounded convergence policy. On limit/convergence failure, emit a diagnostic rather than writing a corrupt object.

## Numbered diagnostic catalog

`DiagCode` has underlying type `std::uint16_t`; assign each enumerator the matching hexadecimal value (for example `A2006 = 0x2006`). Display the corresponding four-digit decimal suffix after `A`. Keep reserved ranges stable and append new codes without renumbering existing values.

### A1000–A1999 — Fatal and system errors

- `A1001` — input/include file cannot be opened or read.
- `A1002` — output/map file cannot be created or written.
- `A1003` — malformed or unsupported command-line option.
- `A1004` — required CLI argument or input is missing.
- `A1005` — recursive include or include-depth limit exceeded.
- `A1006` — configured assembler resource/size limit exceeded.
- `A1007` — internal invariant or unrecoverable assembler failure.
- `A1008` — ISA definition/generator input invalid or generated table unavailable.

### A2000–A2999 — Syntax, semantic, and encoding errors

- `A2001` — unexpected token or malformed statement.
- `A2002` — unterminated string, macro, conditional, procedure, or segment block.
- `A2003` — invalid expression or constant-expression requirement violated.
- `A2004` — invalid/unknown directive or directive argument.
- `A2005` — undefined symbol.
- `A2006` — symbol redefined incompatibly.
- `A2007` — duplicate/invalid label or declaration.
- `A2008` — invalid macro argument count or expansion construct.
- `A2009` — invalid `INCLUDE`/conditional-assembly expression.
- `A2010` — invalid operand syntax or operand size.
- `A2011` — no matching instruction operand form.
- `A2012` — instruction not enabled by active CPU/extension directive.
- `A2013` — illegal register or register class for instruction.
- `A2014` — illegal high-byte register combined with REX.
- `A2015` — immediate/displacement value out of representable range.
- `A2016` — short/near branch displacement out of range.
- `A2017` — invalid 16-bit addressing combination.
- `A2018` — invalid 32/64-bit SIB or RIP-relative addressing.
- `A2019` — invalid prefix combination or prefix not permitted.
- `A2020` — invalid VEX form, reserved field, or operand slot.
- `A2021` — invalid bitness/segment/model combination.
- `A2022` — unresolved symbol where a resolved constant is required.
- `A2023` — invalid `PROC`/`ENDP`/`LOCAL`/`INVOKE` usage.
- `A2024` — unsupported MASM construct with no defined compatibility behavior.

### A3000–A3999 — Object and map emitter errors

- `A3001` — OMF segment exceeds 64 KiB or record limits.
- `A3002` — invalid OMF record, index, checksum, or fixup.
- `A3003` — COFF section/symbol/string table is invalid or too large.
- `A3004` — COFF relocation type/width unsupported for target machine.
- `A3005` — relocation references an invalid section or target symbol.
- `A3006` — relocation/addend cannot be represented.
- `A3007` — x64 `PROC FRAME` unwind metadata is invalid or cannot be generated.
- `A3008` — map data is incomplete or inconsistent with final layout.

### A4000–A4999 — Assembler warnings

- `A4001` — value truncated to fit immediate/data width.
- `A4002` — redundant or ignored prefix.
- `A4003` — unreachable instruction after unconditional transfer/return.
- `A4004` — implicit operand-size assumption.
- `A4005` — deprecated 16-bit construct.
- `A4006` — deprecated 3DNow! construct.
- `A4007` — suspicious segment override or address-size override.
- `A4008` — branch relaxed to a different encoding/size.
- `A4009` — macro redefinition replaces an earlier definition.

### A5000–A5999 — Informational notes

- `A5001` — macro expansion trace context.
- `A5002` — branch relaxation changed an instruction encoding.
- `A5003` — optional map omitted a symbol without a final address.
- `A5004` — emitter selected a documented compatibility fallback.

## Eight implementation phases

### Phase 1. Project Scaffolding, Diagnostics & Isolated Build Pipeline

Create the root solution and exactly three projects with explicit source lists and project references. Configure the console project to compile only `assembler/main.cpp`; implement the minimal forwarding entry point. Establish the static library and native test-runner targets, C++20 and warning settings, deterministic output/intermediate directories under `assembler/`, and a build prerequisite hook for table generation. Implement options/driver API skeleton, `DiagnosticEngine`, formatting, warning policy, and initial CLI validation. Ensure includes, project references, generated outputs, and build commands remain inside `assembler/`. Validate targeted builds of only the three projects and test diagnostic codes/formatting/CLI errors.

### Phase 2. Data-Driven ISA Table Generator (tools/ & data/)

Define a documented, versioned line-oriented format for `data/x86_isa.def` with instruction mnemonic, operand signature, CPU/extension availability, opcode map/value, mandatory prefixes, ModR/M roles, immediate/relative encoding, and legacy/VEX properties. Implement deterministic `tools/tablegen.py`: parse and validate fields, reject duplicate/conflicting signatures and invalid enum/encoding values, produce stable `assemblerlib/src/generated_isa.inc`, and support a check mode that compares expected output without rewriting. Start with representative instructions across 16/32/64-bit and VEX to validate the schema. Add generator validation to the existing native test/build pipeline; do not add a project or third-party dependency.

### Phase 3. Front-End (Lexer, Macro Preprocessor & MASM v8 Parser)

Implement source ownership and location tracking, lexer tokenization, comments/strings/numeric forms, expression precedence/evaluation, nested `INCLUDE`, symbol/macro tables, macro parameters/`LOCAL`, `REPEAT`/`FOR`/`FORC`, and conditional assembly. Parse MASM v8+ statements into a location-preserving AST: segments/data, `.MODEL`, `.DATA`/`.DATA?`/`.CONST`/`.CODE`, `SEGMENT`/`ENDS`, `GROUP`, `ASSUME`, `OPTION`, alignment, visibility/external declarations, procedure/prototype/invoke/local/frame forms, structure/union/record/typedef declarations, data directives and `DUP`, and high-level flow constructs. Separate parsing from semantic validation and recover at statement boundaries to report multiple diagnostics. Test valid constructs, macro provenance, malformed nesting, and exact diagnostics.

### Phase 4. Core Instruction Encoder Engine (16-bit, 32-bit, 64-bit & VEX)

Implement register and operand classification, definition matching, and candidate encoding without hard-coded instruction dispatch. Encode legacy prefixes, segment/operand/address overrides, REX, VEX2/VEX3, opcode maps, ModR/M, 16-bit addressing modes, 32/64-bit SIB, RIP-relative addressing, immediates, and fixups. Enforce CPU/bitness constraints, high-byte/REX restrictions, legal prefix order, VEX `vvvv`/`L`/`W`/`pp` rules, and relocation requirements. Add byte-exact unit tests for representative forms, negative forms, boundary values, and addressing families before expanding data coverage.

### Phase 5. Populate Full ISA Definitions (x86_isa.def)

Populate the declarative ISA file for the required 8086 through Pentium Pro baseline, x86-64, MMX, 3DNow!, SSE through SSE4.2, AVX VEX.128/VEX.256 forms, and VMX instructions. Encode operand forms, mode availability, CPU/extension gates, prefix constraints, and relocation/size variants in data rather than special cases. Use generated-table validation, coverage tests, and representative positive/negative vectors per family. Preserve the generator as the single authoritative route to compiled ISA tables; report unsupported or ambiguous compatibility cases instead of silently guessing.

### Phase 6. Multi-Pass Layout Engine & Branch Relaxation

Represent instructions, data, alignment, and reservations as layout fragments with candidate encodings and fixups. Resolve local labels, section offsets, alignment, and relative targets iteratively. Select legal short/near encodings and repeat until stable under a documented pass limit; account for size changes affecting later offsets and recompute symbols/fixups after each pass. Diagnose out-of-range branches, invalid cross-section assumptions, unresolved absolute expressions, and convergence/limit failures. Test displacement boundaries, cascaded size interactions, alignment boundaries, forward/backward references, and deterministic repeated assembly.

### Phase 7. Object Emitters (OMF, COFF) & Optional .map Generator

Build a shared final `ObjectModule` from semantic/layout output and implement independent emitters. For `-16`, emit the required OMF record family (`THEADR`, `LNAMES`, `SEGDEF`, `GRPDEF`, `PUBDEF`, `EXTDEF`, `LEDATA`, `FIXUPP`, `MODEND`) with valid indices/checksums, segment-size validation, and 16-bit fixups. For `-32`/`-64`, emit Microsoft PE/COFF object headers, sections, symbols/string table, relocations, machine types, and x64 `.pdata`/`.xdata` for valid `PROC FRAME`. Implement optional `-map <file>` using final layout, sorted symbols by name/address, section/segment addresses and lengths, classes, and entry point RVA when known. Verify structures and diagnostics with tests; failed emission must not leave a success-shaped partial output.

### Phase 8. Differential Verification Against ml.exe & ml64.exe

Create a test-only differential workflow in the existing test project, using `ml.exe` for compatible 16/32-bit cases and `ml64.exe` for 64-bit cases when installed. Tool availability is optional: tests explicitly skip unavailable reference assemblers and normal builds never depend on them. Assemble matched snippets and compare object semantics—machine/format, sections, symbol/relocation records, and decoded instruction bytes—while allowing documented non-semantic metadata differences. Maintain a curated corpus for syntax, branches, prefixes, relocations, data, and unwind metadata. Add regression cases for discovered mismatches and exact diagnostic assertions for inputs where assembler intentionally differs or rejects unsupported syntax.

## Cross-phase acceptance criteria

- Exactly three build projects exist; every implementation include/reference/output remains within `assembler/`; test links only `assemblerlib` and the standard library.
- `assembler/assembler/` contains only `main.cpp`, which immediately forwards to the library driver.
- All implementation is C++20; ISA tables are generated deterministically from the specified source; diagnostics remain structured and testable.
- Unit and integration tests cover valid and invalid syntax, supported encoding families, layout relaxation, object formats, map output, and CLI behavior. Differential tests run only when the Microsoft assemblers are available.
- Build, test, and generated outputs are targeted to assembler projects only; unrelated solution projects are not inspected, modified, or linked.
