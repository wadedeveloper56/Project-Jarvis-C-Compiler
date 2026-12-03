# JWasm2 Remaining Work Through Phase 6

This document records known gaps against Phases 1–6 in [`agent mode prompts.md`](agent%20mode%20prompts.md), along with completed fixes and a dependency-ordered plan for remaining work. It is an implementation inventory, not a claim that every omission has been found. A parsed directive or ISA-table row is not proof of complete MASM syntax, semantics, legality, encoding, or compatibility.

## Status and evidence

- The ISA definition contains **813 rows across 335 mnemonics**. The independent `data/isa_coverage.json` manifest covers **168 curated forms** and **27 condition-code alias/form equivalences**. These checks are regression guards, not an exhaustive ISA specification.
- The latest targeted JWasm2Test build passes **51 C++ tests** (MSVC C4244 warnings remain in test compilation). Phase 2 validation passes **9 Python coverage-checker tests**, `tools/tablegen.py --check`, and strict coverage at **168/168** curated forms and **27** alias forms with zero issues. These checks do not establish full phase acceptance or audit every legacy definition.
- JWasm2 work must remain isolated under this project, use C++20 with `/W4` and `/permissive-`, and preserve the configured output/intermediate directories. Do not edit sibling projects.

## Completed fixes to preserve

1. **End-to-end flat-binary driver:** the CLI reads multiple inputs in argument order, shares preprocessing state, forwards include/define/bitness options, parses and assembles, and writes bytes to the required `-o`. Failures are diagnosed. `-map` is explicitly rejected for flat output.
2. **Conditional delimiter diagnostics:** unmatched `ELSE`/`ENDIF`, duplicate `ELSE`, and missing `ENDIF` report diagnostics with source locations; nested conditional selection has regression coverage.
3. **Fixed `CL` operand modeling:** variable-count shifts and rotates require `CL`, rather than any 8-bit register. Exact-byte and rejection tests cover these forms, and the curated checker includes representative forms.
4. **Checked assembler expressions:** a bounded integer evaluator handles selected arithmetic, unary and bitwise operators, shifts, parentheses, and final flat-image label values. Integer data initializers and `ALIGN` use it; invalid arithmetic is tested.
5. **Forward-branch layout correction:** unresolved forward branches contribute a provisional size to each layout pass. Direct JMP rel8 boundary tests verify +127/-128 remain short and +128/-129 promote, with exact bytes.
6. **Matched parser block terminators:** `PROC`, `STRUCT`/`UNION`, `SEGMENT`, `.IF`, `.WHILE`, and `.REPEAT` blocks now reject mismatched closing directives at the closer's source location while retaining the open block for recovery.
7. **Nested `DUP` and uninitialized data:** flat-image data sizing and emission support constant-count nested `DUP` lists and zero-fill `?` initializers. Counts and image-size arithmetic are checked; exact-byte and invalid-count tests cover the supported forms.
8. **ISA checker validation:** manifest structure, operand forms, mnemonic and feature fields, and alias-group metadata are validated. The checker scans all ISA rows for conflicting encodings of identical mnemonic/operand forms, including forms absent from the curated manifest; alias validation compares every candidate.
9. **REX-only low-byte register mode checks:** `SPL`, `BPL`, `SIL`, and `DIL` are rejected outside 64-bit mode; 64-bit encodings are covered by exact-byte tests.
10. **Expanded independent ISA baseline:** the curated manifest includes 168 forms spanning tested x86 generations, operand widths/directions, x64, SSE2, and VMX forms, plus 27 condition-code alias equivalences.
12. **Phase 5 qword string operations:** added `CMPSQ`, `LODSQ`, `MOVSQ`, `SCASQ`, and `STOSQ` as X64-only REX.W forms. Exact-byte tests check `48 A7`, `48 AD`, `48 A5`, `48 AF`, and `48 AB`; each form is rejected in 32-bit mode and independently required by the coverage manifest.
11. **Initial Phase 6 symbol model:** a reusable, case-insensitive symbol table distinguishes labels and constants, resolves checked integer expressions, and records label offsets in the current `FLAT` section. Source-order `EQU`/`=` constants can feed data, `DUP`, and `ALIGN` expressions; the legacy label map remains available.
13. **Audited legacy encoding batches:** added PUSHA/PUSHAD/POPA/POPAD with explicit generation, 16/32-bit mode, implicit operand size, and exact-byte tests. Added 32 accumulator-immediate forms for ADD/OR/ADC/SBB/AND/SUB/XOR/CMP, using accumulator-only operand matching and explicit generation/mode requirements; all eight opcode families have exact-byte tests across widths and target modes.
14. **Audited string and string-I/O forms:** all 26 existing MOVS/STOS/LODS/SCAS/CMPS and INS/OUTS rows now carry explicit mode and generation metadata. Fixed operand-size metadata for word/dword forms produces correct 66h prefixes; manifest requirements cover mode/generation, with exact-byte tests for representative forms across 16/32/64-bit modes.
14. **Audited string and string-I/O metadata:** annotated 26 existing MOVS/STOS/LODS/SCAS/CMPS and INS/OUTS forms with explicit generation and mode availability. Added fixed operand-size metadata for word/dword forms so size-override prefixes are generated correctly; Intel Vol. 2A-confirmed modes and widths are required independently in the coverage manifest. Regression tests cover representative encodings in 16/32/64-bit modes.

## Phase 1 — Projects, diagnostics, options, and driver

### Implemented

- Separate executable, library, and Microsoft C++ Unit Test projects exist. Structured diagnostics include numbered codes, source locations, macro-expansion frames, warning levels, `-WX`, and warning suppression.
- The option parser supports target bitness, output/map arguments, include directories, defines, warning controls, and help. The driver supports ordered input files and flat binary output.

### Remaining

- Audit diagnostic coverage and severity/source-location propagation across malformed input, nested macro expansion, includes, encoding, and output failures. Some declared diagnostic categories are not yet exercised by production paths.
- `-map` and object output are not implemented; `-map` is intentionally rejected by the current flat-output driver. These are not Phase 1 acceptance requirements for the current flat-binary path.
- Add broader end-to-end command-line acceptance for `-16`, `-32`, and `-64`, option combinations, and failures as functionality is completed.

## Phase 2 — ISA table generator and lookup

### Implemented

- `tools/tablegen.py` parses `data/x86_isa.def` and generates a sorted constexpr table. The library provides mnemonic/form lookup. C++ tests cover ordering, lookup, and selected metadata invariants.
- `tools/coverage_check.py` validates manifest schemas and required feature subsets, scans all definitions for conflicting encodings of identical forms, and checks aliases across all candidates. The manifest covers 106 curated forms and 27 alias forms; Python tests exercise malformed metadata, uncurated collisions, ambiguity, and composite-feature behavior.

### Remaining

- Expand coverage further across the requested ISA. The 147-form manifest remains intentionally non-exhaustive. Explicit mode/generation metadata exists for newly audited forms, but most existing rows have not been independently audited and remain Unspecified where metadata is absent.
- Validate every definition against authoritative encoding references: opcode/map, operand roles and sizes, CPU feature, prefixes, ModR/M or opcode-extension fields, REX/VEX metadata, and mode restrictions.
- Continue adding explicit mode metadata and checks for overlapping feature/mode forms. Current global conflict checking is limited to identical mnemonic/operand signatures and does not establish complete mode legality. The generator and checker validate representation and selected consistency conditions, not complete encoding correctness.

## Phase 3 — Lexer, preprocessor, parser, and AST

### Implemented

- The lexer handles case-insensitive identifiers, selected MASM radix literals, strings, common punctuation/comments, memory-expression tokens, and source positions; unterminated strings and unexpected characters are diagnosed.
- The preprocessor has selected support for includes, equates/text substitutions, macros and `LOCAL`, `REPEAT`/`FOR`/`FORC`, and conditional assembly. Malformed conditional block delimiters are now diagnosed.
- The line-oriented parser classifies selected segments, procedures, prototypes, invokes, structures/unions/records/typedefs, numeric `EQU`/`=` constants, data, alignment, declarations, high-level control constructs, and instructions. Block terminators are matched against their opening construct and mismatches have source-located diagnostics and recovery tests.

### Remaining

- Replace or extend line classification with sufficiently complete MASM v8 syntax validation for the requested directives, nesting, attributes, operand lists, and invalid-input cases. Do not treat AST recognition as semantic support.
- Complete and test lexer rules for numeric and escaped-string forms, line continuation, comments, operators, and accurate locations through includes and nested macro expansion.
- Complete conditional expression semantics and test macro argument defaults/variadics, substitution boundaries, nested expansion/iteration, `LOCAL` uniqueness, include cycles, and error recovery.
- Implement or explicitly reject unsupported directive semantics. High-level `.IF`/`.ELSEIF`/`.ELSE`, `.WHILE`, and `.REPEAT` are not generally lowered into executable control flow.
- Procedure/prototype/LOCAL/INVOKE, STRUCT/UNION/RECORD/TYPEDEF, SEGMENT/GROUP/ASSUME/OPTION, visibility/external declarations, and CPU directives require semantic handling beyond parsing. Their layout and binding dependencies are listed under Phase 6.

## Phase 4 — 16/32/64-bit and VEX encoder

### Implemented

- A table-driven encoder emits selected legacy, x87, MMX/3DNow!, SSE-family, AVX, VMX, and x86-64 forms. Representative tests cover 16-bit addressing; 32/64-bit ModR/M and SIB; segment/address overrides; RIP-relative addressing; REX and high-byte interaction; VEX; and disabled CPU features.
- Extended word GPRs and REX-only low-byte registers are recognized and rejected outside 64-bit mode. Selected VEX scalar register and memory operand matching is handled. Variable-count shift/rotate forms enforce `CL`.

### Remaining

- Complete legality checks for target bitness, CPU generation, register classes, memory widths, immediate/displacement range, operand direction, implicit/fixed operands, privilege metadata, and instruction-specific restrictions. Current `PRIV`/VMX feature flags do not validate processor privilege level or VMX runtime state.
- Exercise all supported encoding paths with exact-byte positive and negative tests: prefixes, opcode maps, ModR/M roles/extensions, SIB, 16-bit addressing, REX, high-byte conflicts, fixed fields, immediate/displacement boundaries, and error diagnostics.
- Complete VEX metadata and encoding verification for 2-/3-byte prefix selection, maps, `W/L/pp`, `vvvv`, extended register fields, and register/memory combinations.
- Define and test consistent overflow, truncation, and unsupported-form policies; ensure failed encoding does not leave partial bytes in caller output.

## Phase 5 — Requested ISA inventory

### Implemented

- The table has selected base x86, x86-64, x87, MMX/3DNow!, SSE through SSE4.x, AVX, and VMX rows. Recent additions include selected rel16 condition-code aliases, x87 `FILD` memory forms, MMX/SSE arithmetic, AVX forms, and 32-/64-bit VMX variants. The legacy-specific batch adds PUSHA/PUSHAD/POPA/POPAD and 32 accumulator-immediate ALU forms, plus explicit metadata for the existing 26 string/string-I/O rows. This does not imply all forms or instruction behaviors in those groups are implemented.

### Remaining

- Complete the requested 8086, 80186, 80286, 80386, 80486, Pentium, and Pentium Pro instruction sets, including data transfer, remaining ALU forms, bit manipulation, control flow, and system/privileged instructions. Audit the full documented string/string-I/O form sets, aliases, prefix interactions, and implicit behaviors; the 26 current rows and representative tests are not exhaustive. Audit generation labels and mode availability for every documented encoding form.
- Complete the requested ML64/x86-64 forms, including width and memory variants, 64-bit GPR forms, `MOVSXD`, `CDQE`, `CQO`, `CMOVcc`, `CMPXCHG16B`, `SWAPGS`, and `SYSCALL`/`SYSRET` where applicable.
- Fill x87 integer and floating load/store/arithmetic, compare/status, stack-control, environment/control-word, save/restore, transcendental, constant, and pop forms.
- Expand MMX/3DNow!, SSE/SSE2/SSE3/SSSE3/SSE4.1/SSE4.2, and AVX inventories, including operand widths/directions, conversions, moves, arithmetic, shuffles, comparisons, and VEX.128/VEX.256 variants.
- Complete VMX forms including `VMXON`, `VMXOFF`, `VMCALL`, `VMLAUNCH`, `VMRESUME`, `VMPTRLD`, `VMPTRST`, `VMCLEAR`, `VMREAD`, `VMWRITE`, `INVEPT`, and `INVVPID`, with correct operands, widths, feature/privilege metadata, and encodings.
- For every batch, update independent coverage requirements and exact-byte/legal-form tests, then verify definitions against authoritative references. Row counts are not completion criteria.

## Phase 6 — Multi-pass layout and branch relaxation

### Implemented

- The assembler emits one flat byte vector and label-offset map. It lays out labels, source-order constants, selected integer/string data, nested constant-count `DUP`, zero-filled `?` initializers, `ALIGN`/`EVEN`, and supported instructions. `AssemblyResult` exposes typed symbol records with source locations and `FLAT` section-relative label offsets while preserving the original label-offset map.
- Direct symbol `JMP` and supported `Jcc` branches are iteratively selected as short or near. Forward JMP rel8 boundaries are tested at +127/+128; backward JMP at -128/-129. The forward unresolved-branch provisional-size accounting bug is fixed.
- Integer data, `DUP` counts, and alignment use the checked expression evaluator and typed symbol table. Tests cover source-order `EQU`/`=` constants, label differences, symbol kinds/locations/offsets, duplicate and unresolved constants, expression precedence, alignment, invalid arithmetic, undefined branch targets, and selected forward/backward relaxation.

### Remaining

- Extend the initial source-order symbol/expression model to forward constants, declarations, typed symbols, and layout-dependent values. Compute STRUCT/UNION/RECORD layouts, including nesting and alignment, and complete typed/uninitialized data semantics beyond the current flat-image `DUP` and zero-fill subset.
- Generalize layout to segments/sections, groups, section-relative offsets, classes, and alignment rules. The current assembler is a single flat image; sectioned constructs are rejected or unsupported.
- Add internal and external symbol binding plus explicit fixup/relocation records in the assembly result. Support relocatable data/instruction expressions and range validation while keeping object-file writers outside this phase.
- Expand branch sizing/relaxation beyond currently supported direct-symbol JMP/Jcc as required: cover all accepted `Jcc` aliases and target modes, diagnose unsupported numeric/indirect cases clearly, and decide behavior for `CALL`, `LOOP`, `JCXZ`/`JECXZ`/`JRCXZ` without silently treating them as relaxable.
- Add convergence and layout tests for interacting forward/backward branches, multiple promotions, alignment changes, duplicate labels, near displacement boundaries/overflow, unresolved symbols, phase errors, and deterministic final offsets/bytes.
- Make pass boundaries and error handling explicit: no stale symbols between passes, no partial output after errors, and source-located diagnostics for layout and unresolved-reference failures.

## Remaining work in logical order

1. completed **Continue hardening front-end contracts and diagnostics.** Matched block terminators now diagnose and recover; remaining work includes unsupported-directive behavior, macro/include/location propagation, and broader diagnostic coverage.
2. completed **Continue Phase 2 verification foundations.** Manifest validation, global same-form conflict checks, a 168-form curated baseline, 27 alias checks, and explicit mode/generation metadata for audited rows are implemented. Continue broadening independent requirements and audit the remaining definitions against authoritative references.
3. **Continue shared Phase 6 semantic foundations.** A reusable case-insensitive symbol/expression model now handles labels and source-order `EQU`/`=` constants; symbol records carry offsets relative to the current `FLAT` section. Next add forward constant/declaration handling, STRUCT/UNION/RECORD layouts, and real multi-section locations without breaking checked-expression and flat-layout tests.
4. **Continue encoder legality and encoding verification.** REX-only low-byte registers are mode-checked; model remaining operand roles/constraints, prefixes, mode rules, and VEX details, with broad positive/negative and boundary tests.
5. **Expand Phase 5 ISA groups.** Added and tested five x64 qword string operations, four stack-all operations, and 32 accumulator-immediate ALU forms; audited metadata for 26 string/string-I/O rows. Continue with bounded generation/family batches backed by independent requirements, legality tests, exact bytes, and authoritative reference checks; this does not complete the Phase 5 ISA inventory.
6. **Complete Phase 6 fixups and relaxation.** Add relocation/fixup data structures, supported branch-family rules, convergence/range diagnostics, and multi-branch/layout regression tests.
7. **Continue Phase 1–6 acceptance validation.** The targeted JWasm2Test project build and 51 C++ tests pass; Phase 2 checks pass 9 Python tests, table freshness, and strict coverage of 168 forms/27 aliases. Add end-to-end fixtures for `-16`, `-32`, and `-64` and broaden acceptance tests; preserve output/intermediate directories and avoid sibling projects.

## Out of scope through Phase 6

OMF/COFF object writers, map-file generation, and full differential object comparison against `ml.exe`/`ml64.exe` and `dumpbin` belong to Phases 7–8 in [`agent mode prompts.md`](agent%20mode%20prompts.md). Phase 6 should define the fixup and relocation interfaces those later phases can consume; it should not claim to implement those writers.
