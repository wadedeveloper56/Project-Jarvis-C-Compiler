# JWasm2 Missing Features: Phases 1–6

This inventory summarizes identified gaps against Phases 1–6 in [`agent mode prompts.md`](agent%20mode%20prompts.md). It is based on the implementation and tests reviewed in this workspace; it is not a claim that every omission has been discovered. A feature being present in a table or recognized by the parser does not imply full syntax, semantic, mode, encoding, or compatibility support.

## Current evidence snapshot

- The ISA seed currently has **773 rows across 327 mnemonics**. The independent `data/isa_coverage.json` manifest specifies **87 curated forms** and checks **12 condition-code alias/form equivalences**; strict coverage passes. This manifest is explicitly non-exhaustive.
- The latest recorded JWasm2 validation is **35 C++ tests passed** and **5 coverage-checker Python tests passed**. Strict coverage reports **87/87 curated forms** and **12 alias checks**; these are representative checks, not exhaustive phase acceptance suites.
- The workspace build convention is C++20 with `/W4` and `/permissive-`; keep JWasm2 isolated and preserve the configured output/intermediate directories.

## Phase 1 — Project, diagnostics, options, and executable pipeline

### Present

- Separate JWasm2 executable, library, and Microsoft C++ Unit Test projects exist.
- Structured diagnostics support numbered codes, locations, macro-expansion frames, warning levels, `-WX`, and warning suppression.
- The options parser recognizes target bitness, output/map paths, include directories, defines, warning controls, and help; CLI option behavior is unit tested.

### Missing or incomplete

- `Driver::run` now reads multiple input files in argument order, preprocesses them through one shared preprocessor state, parses and assembles the combined source, and writes flat bytes to `-o`. The command-line path forwards `-I`, `-D`, and target bitness; integration tests cover ordered inputs, include lookup, shared definitions, and the output bytes.
- `-o <file>` is required. `-map` is explicitly rejected as unsupported for flat output; map-file and object-format generation remain out of scope. Input, preprocessing, assembly, and output failures are reported through diagnostics.
- The end-to-end path is validated by the JWasm2 test suite, but full phase-level acceptance across all three projects and target modes should still be run. Audit diagnostic coverage and source locations as the pipeline grows.

## Phase 2 — ISA table generator and lookup

### Present

- `tools/tablegen.py` parses `data/x86_isa.def` and generates a sorted constexpr table; the C++ library performs mnemonic/form lookup.
- The C++ tests check table ordering, lookup, and metadata integrity. `tools/coverage_check.py` checks the independently curated form manifest and aliases; its Python tests include missing-row, alias-mismatch, and composite-feature checks.

### Missing or incomplete

- The current generator and manifest validate schema and selected inventory requirements, not correctness of every opcode, CPU feature, prefix, operand restriction, or generated encoding.
- The 80-form manifest is a useful baseline, not a complete generation-by-generation ISA inventory. It must grow independently alongside authoritative references and tested rows.
- Differential or reference-backed verification of every supported table row is not in place. Duplicate encodings, aliases, overlapping forms, and ambiguous operand matches need systematic review.
- The checker validates required feature tokens as a subset after the recent composite-feature fix, but its results still describe manifest compliance only; they cannot prove the manifest is complete.

## Phase 3 — Lexer, preprocessor, MASM parser, and AST

### Present

- The lexer recognizes identifiers, numeric and string tokens, common punctuation, comments, and source positions. It reports unterminated strings and unexpected characters.
- The preprocessor contains implementations for includes, constants/text substitutions, macros with parameters and `LOCAL` labels, `REPEAT`/`FOR`/`FORC`, and several conditional directives.
- The parser classifies a subset of MASM directives into AST nodes, including segments, procedures, prototypes, invokes, structures/unions/records/typedefs, data, alignment, declarations, high-level conditionals/loops, and instructions. Tests cover selected macros, nested structures, invokes, and directives.

### Missing or incomplete

- The parser is line-oriented classification rather than a complete MASM v8 grammar. Recognizing a directive into an AST node does not guarantee its syntax, nesting rules, attributes, or semantics are validated.
- High-level `.IF`/`.ELSEIF`/`.ELSE`, `.WHILE`, and `.REPEAT` constructs are represented structurally but are not generally lowered into executable control flow by the flat assembler.
- Structures/unions/records/typedefs and procedure/prototype/local/invoke nodes are not laid out or fully semantically resolved by the assembler. Many segment, group, assume, option, visibility, external, and CPU directives are parsed or represented but not acted on.
- The preprocessor now diagnoses unmatched `ELSE`/`ENDIF`, duplicate `ELSE`, and conditional blocks missing `ENDIF`, with source locations; tests also cover nested conditional branch selection. Its conditional expression evaluation remains limited and does not provide general MASM expression semantics. Macro substitution, argument defaults/variadics, nested iteration behavior, text substitution boundaries, and include-cycle handling need systematic tests and completion.
- Lexer support is token-level and does not by itself guarantee complete MASM numeric, escaped-string, continuation, comment, or operator semantics. Radix tokenization and end-to-end source-location/macro-stack propagation should be tested across includes and nested expansions.
- Parser/preprocessor acceptance is representative, not comprehensive across all directives and invalid-input cases listed in Phase 3.

## Phase 4 — Core 16/32/64-bit and VEX encoder

### Present

- A table-driven encoder emits selected legacy, x87, MMX/3DNow!, SSE-family, AVX, VMX, and x86-64 forms.
- Representative tests cover 16-bit addressing, 32/64-bit ModR/M and SIB, segment/address overrides, RIP-relative addressing, REX/high-byte interactions, VEX prefixes, feature-disable behavior, and selected exact opcode bytes.
- Extended word GPR names `R8W`–`R15W` are parsed, and the encoder rejects extended GPR operands outside 64-bit mode. VEX scalar source matching distinguishes XMM register sources from scalar-width memory sources.

### Missing or incomplete

- The encoder is only as complete as its table and its generic ModR/M/opcode-extension/fixed-field/VEX emitters. It does not represent every x86 operand class, implicit operand, special operand direction, prefix interaction, or encoding constraint. Variable-count rotate/shift forms now model the count operand as fixed `CL` rather than a generic 8-bit register; matching rejects other byte registers.
- Systematic legality checks remain incomplete across target bitness, CPU-generation selection, privilege metadata, register classes, memory widths, and instruction-specific restrictions. `PRIV` and VMX are configurable feature gates, not runtime CPL or VMX-state validation.
- Boundary tests cover selected immediates and short relative branches, not every displacement, immediate, address, prefix, or relocation edge. General overflow/truncation behavior needs a complete policy and test suite.
- VEX coverage and tests do not exhaust opcode maps, W/L/pp combinations, extended source/destination/index/base fields, memory combinations, and `vvvv` semantics. Selected exact-byte tests do not prove all VEX definitions.
- Prefix selection, ModR/M role assignment, aliases, error diagnostics, and appended-byte behavior need table-driven negative and positive tests across all definitions. The independent manifest now checks representative `CL`-count forms; this metadata/check is not exhaustive constraint validation.

## Phase 5 — Complete requested ISA definitions

### Present

- The seed contains 773 rows across 327 mnemonics, covering selected base x86, x86-64, x87, MMX/3DNow!, SSE through SSE4.x, AVX, and VMX forms.
- Recent scoped additions include rel16 condition-code aliases, x87 `FILD` memory forms, selected MMX/SSE arithmetic, several AVX forms, and explicit 32-/64-bit VMX variants. Coverage and representative encoding tests were added for these batches.

### Missing or incomplete

- The requested complete 8086 through Pentium Pro catalog is not present. String/string-I/O variants, far transfers, many stack/flag/system operations, and generation-specific forms remain absent or incomplete; current feature labels have not been comprehensively audited against each processor generation.
- x86-64 support is partial: many width/direction/memory variants, instruction-specific restrictions, and mode-dependent legacy forms remain to be enumerated and checked against ML64 behavior.
- x87 remains far from complete, including many integer load/store/arithmetic, compare/status, stack-control, environment/control-word, save/restore, transcendental, constant, and pop forms.
- MMX/3DNow! and SSE-family inventories remain selective, with broad packed/scalar arithmetic, moves/conversions, shuffles, compares, and operand variants still missing. AVX likewise has only selected VEX.128/VEX.256 floating-point and integer forms.
- VMX names and selected width variants exist, but form coverage, operand/memory constraints, privilege requirements, and encodings have not been exhaustively audited.
- The table count and curated manifest are not completion metrics. Add independent requirements by architecture generation, family, width, alias, and mode, and verify rows against authoritative references or differential assembly.

## Phase 6 — Multi-pass layout and branch relaxation

### Present

- `Assembler` accepts a `ParseResult` and emits one flat byte vector plus label offsets.
- It lays out labels, selected integer/string data initializers, `ALIGN`/`EVEN`, and instruction bytes. It iteratively promotes direct symbol `JMP` and supported conditional branches from short to near encodings.
- Tests cover forward JMP promotion, forward JZ promotion, a short backward jump, alignment padding, and an undefined branch label.

### Missing or incomplete

- Assembly is a flat, single-image API, not a section/segment-aware assembler. There are no independent section buffers, section-relative symbol values, groups, segment classes, or section alignment/layout rules.
- Pass 1 does not compute structure/union/record layouts or provide general constant-expression evaluation. `DUP`, typed/uninitialized data, relocatable data initializers, and full MASM data semantics are unsupported; data emission is limited to selected integer and quoted-string initializers.
- Symbol handling is local to labels in the flat input. Public/external binding, unresolved external references, fixup records, relocation entries, and relocation-range checking are absent from `AssemblyResult`.
- Relaxation is limited to supported direct-symbol `JMP`/`Jcc`. `CALL`, indirect transfers, `LOOP` families, `JCXZ`/`JECXZ`/`JRCXZ`, explicit numeric branch displacements, and other relaxable forms are not part of the loop.
- Boundary and convergence testing is incomplete for exact rel8/near limits, mixed forward/backward branches, multiple interacting promotions, alignment changes, duplicate labels, near-branch overflow, and phase/layout diagnostics.
- The driver now calls `Assembler` and writes the result as a flat binary file when `-o` is provided. This does not add section/segment-aware output, map-file generation, object formats, or relocation support.

## Suggested fix order

1. **Completed: wire a minimal end-to-end driver path.** The driver reads and concatenates inputs in argument order, applies include/define/bitness settings, preprocesses, parses, assembles, reports diagnostics, and writes flat bytes to the required `-o`. Integration tests verify output and failure cases. `-map` is rejected as unsupported; map/object output remains for later phases.
2. **Partially completed: harden front-end contracts.** Malformed conditional delimiters are diagnosed at their source locations, and nested `IF`/`ELSE` behavior has regression coverage. The broader grammar/expression contract, additional assembler-relevant directives, nested macro/include interactions, and unsupported-directive semantics remain open; do not silently treat parsed-but-unimplemented directives as assembled semantics.
3. **Partially completed: strengthen the encoder model and verification harness.** Shift/rotate variable-count rows now express the required `CL` register identity, and tests verify exact bytes plus rejection of other byte registers. The independent coverage manifest/checker validates this constraint for representative rows. Explicit roles and other special constraints, broad positive/negative legality matrices, alias/byte-boundary expansion, and authoritative-reference or differential checks remain outstanding.
4. **Build Phase 6 semantic foundations.** Add a reusable expression/symbol model, then structure/record layout, declaration binding, and section-aware layout data structures before expanding the assembler around flat offsets.
5. **Complete relaxation and fixups.** Cover all supported branch families and size limits with convergent multi-pass tests; then represent internal/external fixups and relocation metadata rather than baking unresolved addresses into bytes.
6. **Expand the ISA in dependency-ordered batches.** After encoder constraints and validation are stable, fill base-generation/x64 gaps, x87, MMX/3DNow!/SSE, AVX, and VMX. For each batch add independent form requirements, exact bytes, legality tests, and reference/differential checks; report unsupported forms explicitly.
7. **Run phase-level acceptance and regression suites.** Verify isolated JWasm2 builds, all unit tests, generator/coverage tools, and end-to-end fixtures in all three target modes. Preserve configured output/intermediate directories and avoid edits to sibling projects.

## Scope boundaries

This document stops at Phase 6. OMF/COFF writers, map-file generation, and full `ml.exe`/`ml64.exe`/`dumpbin` differential object comparison are Phase 7–8 work in `agent mode prompts.md`; Phase 6 should define the fixup/relocation interfaces those later phases will consume, but should not claim to implement the writers.