# Assembler phase checklist and remaining work

Use this file as the maintained status index for Assembler. Check an item only when evidence for that item is recorded. Parser recognition, table presence, or another assembler accepting input does not alone prove implementation correctness, complete tests, or manual audit.

## Status legend

- `[x]` Evidence is recorded for this item; this does not complete the entire phase.
- `[~]` Baseline exists, but acceptance coverage or validation remains incomplete.
- `[ ]` Work remains or evidence has not been recorded.
- A phase is complete only when all in-scope checklist items, tests, and acceptance criteria are satisfied.

## Phase 1 — scaffolding, diagnostics, and build pipeline

**Status: Complete.** On the current Visual Studio 2026 environment, `Assembler`, `AssemblerLib`, and `AssemblerTest` each build successfully; all 137 `AssemblerTest` tests pass. The console application entry point is `main.cpp`; `Assembler.rc` is an intentional required application resource and is included in the Phase 1 project scope.

- [x] Separate Assembler application, library, and test projects are present.
- [x] Verify C++20, `/W4`, `/permissive-` settings in the three project files; project-scoped builds for `Assembler`, `AssemblerLib`, and `AssemblerTest` succeed.
- [x] Verify option parsing tests cover `-16/-32/-64`, `-o`, `-map`, `-I`, `-D`, `-f`, `-W0..-W4`, `-WX`, `-wd`, and `--help`; invalid option/missing value diagnostics use A1xxx codes.
- [x] Verify diagnostics tests cover warning suppression, warnings-as-errors, warning-level filtering, source locations, macro expansion context, and formatted diagnostic output.
- [x] Build `Assembler`, `AssemblerLib`, and `AssemblerTest`; run the complete `AssemblerTest` suite: 137 passed, 0 failed.
- [x] Include `Assembler.rc` as a required application resource alongside the `main.cpp` entry point.
- [x] Record Phase 1 acceptance as complete after project configuration, diagnostics/CLI coverage, project-scoped builds, and tests passed.

## Phase 2 — ISA table generator and seed

**Status: Complete.** Generator/table acceptance and its targeted `Debug|x64` `/W4` validation passed. This phase validates the schema and generator, not completeness of the ISA inventory or Phase 5 manual audit.

- [x] Maintain `data/x86_isa.def`, `tools/tablegen.py`, generated ISA data, and table-generation tests.
- [x] Validate sorted tables, binary lookup, metadata integrity, and deterministic regeneration (`tablegen.py --check` passed; `IsaTableTests` includes sorting, lookup, and metadata checks).
- [x] Verify that the constexpr schema represents execution modes, CPU generation/features, operand patterns/sizes, opcode maps/bytes, ModR/M, mandatory prefixes, REX.W, and VEX attributes.
- [x] Run all 66 Assembler Python tests; build only `AssemblerLib` and `AssemblerTest`; run all 137 native tests (137 passed, 0 failed).
- [x] Resolve the original warning sources and force a `Debug|x64` rebuild of `AssemblerLib` and `AssemblerTest`; it completed with zero warning headers and zero errors under the projects' Level4 (`/W4`), C++20, `/permissive-` settings.

## Phase 3 — lexer, preprocessor, parser, and AST

**Status: Complete for the Phase 3 front-end acceptance scope.** AssemblerLib and AssemblerTest build successfully; all 169 native tests pass, and all 66 Assembler Python tooling tests pass. Lexer, preprocessor, and parser/AST coverage addresses the Phase 3 prompt clauses, with end-to-end assembly semantics verified for the bounded Phase 6 core. AST recognition is not a claim of layout semantics for every MASM construct: Phase 6 intentionally defers PROC/PROTO/INVOKE semantics and STRUCT/UNION/RECORD/TYPEDEF layout.

- [x] Validate lexer canonical identifiers, Intel memory-expression tokens (`PTR`, segment override, `OFFSET`, indexed addressing), MASM decimal/radix tokens and invalid radix digits, CRLF/file/line/column tracking, unterminated string diagnostics, and invalid-character locations.
- [x] Validate `INCLUDE` resolution relative to the source file with included-file locations; `EQU`, `=`, and `TEXTEQU` whole-identifier substitution including transitive EQU aliases in emitted source; nested macro expansion, parameter substitution, local-label uniqueness, macro-stack preservation, and expansion-depth diagnostics.
- [x] Validate `REPEAT`, MASM comma-form and equals-form `FOR`/`FORC` headers, empty lists and malformed-header diagnostics; ignore semicolon comments outside quoted strings in preprocessor directives and emitted lines; validate `IF`/`IFE`/`IFDEF`/`IFNDEF`/`IFB`/`IFNB`/`IFIDNI`/`ELSEIF`, symbolic and word-form relational operators (`EQ`/`NE`/`LT`/`LE`/`GT`/`GE`), radix-suffixed conditional integers including uppercase/lowercase decimal `D` and `0x`/`0X` hexadecimal prefixes, chained `EQU` aliases in conditions, nested conditional chains, macro-aware `IFDEF`/`IFNDEF`, `IFB`/`IFNB` on omitted, explicit-empty, and non-empty macro arguments, and malformed conditional diagnostics.
- [x] Validate `MACRO` required (`:REQ`) and default (`:=`) formal parameters, omitted/default and explicit arguments, missing required/excess argument diagnostics, commas within quoted strings and nested angle/parenthesis arguments, doubled quote pairs, and balanced nested `ENDM` capture for macros and iteration blocks.
- [x] Validate AST classification/nesting for requested CPU directives, sections/segments/groups, data widths and DUP, alignment, PROC attributes/LOCAL, PROTO/INVOKE arguments including angle-bracket groups and doubled quotes, STRUCT/UNION, RECORD/TYPEDEF, and `.IF`/`.ELSEIF`/`.ELSE`, `.WHILE`, `.REPEAT` control-flow nodes; report each still-open nested block at EOF using its opener location; ignore full-line and trailing semicolon comments without treating semicolons inside quoted strings as comments; mismatched closer types and explicitly mismatched `ENDS`/`ENDP` names recover with source-located diagnostics. Reject `.ELSEIF` outside `.IF`, duplicate `.ELSE`, and `.ELSEIF` after `.ELSE`.
- [x] Validate stable `UnsupportedConstruct` diagnostics and atomic no-section results for Phase 6-deferred PROC, PROTO, INVOKE, STRUCT, RECORD, and TYPEDEF assembler layout.
- [x] Complete end-to-end semantics for the bounded Phase 6 core (labels/constants, data, alignment/reservations, named sections/groups, public/external symbols); retain the documented Phase 6 deferrals rather than treating AST classification as layout support.
- [x] Audit the Phase 3 prompt clauses against lexer, preprocessor, parser/AST tests, including malformed nesting, string/radix edge cases, and ordered `.ELSEIF` chains; add direct AST assertions for section/model directives, procedure attributes, and PUBLIC/EXTERN/EXTRN declarations.
- [x] Build AssemblerLib and AssemblerTest and run the complete native suite (169 passed, 0 failed); run all Assembler Python tooling tests (66 passed).

## Phase 4 — instruction encoder

**Status: Complete for the core encoder of the currently supported ISA-table forms.** The Phase 4 prompt's encoder requirements are covered by exact-byte success and rejection tests across 16/32/64-bit modes. This does not claim complete ISA form coverage or independent manual verification; those are Phase 5 acceptance and remain open.

- [x] Maintain exact-byte positive and rejection tests for supported 16/32/64-bit encodings, addressing, operand/address-size overrides, LOCK/REP and segment prefixes, REX, and VEX2/VEX3.
- [x] Verify operand/mode/CPU-feature diagnostics, including invalid addressing, unsupported register/mode combinations, high-byte registers with REX, and disabled CPU features.
- [x] Verify core encoder form selection against existing generated ISA-table metadata and supported-form exact-byte tests; independent ISA-wide manual reconciliation remains Phase 5 work.
- [x] Build AssemblerTest and run the complete native suite (169 passed, 0 failed); run all Assembler Python tooling tests (66 passed).

## Phase 5 — Intel/AMD ISA requirements

**Status: Incomplete; independent audit and reconciliation are blocking.**

Artifacts: `data/isa_requirement_inventory.json` (source-derived); `data/isa_manual_requirements.json` (manual candidates); `data/isa_manual_audits.json` (independent audit ledger); `data/isa_phase5_references.md` (manual notes and batches).

Current recorded state: 2,698 manual candidates; fifty-four exact forms have field- and mode-specific primary-manual audits; 2,644 remain `not audited`. The latest batch adds the four Intel STOS m8/m16/m32/m64 table rows. The 124 unparsed operand signatures remain, and earliest generation is unresolved for the remaining candidates. The source-derived inventory has 2,308 entries, with enumeration and implementation/test reconciliation still incomplete. Counts are diagnostic, not completion criteria.

- [x] Retain source-independent candidates even without a source definition; preserve distinct extracted encoding/mode variants.
- [x] Record per-entry mode, generation, feature, aliases, and locator with explicit unresolved states instead of inferring facts.
- [x] Keep `audit_status` separate from implementation status and test evidence.
- [x] Revalidate the candidate catalog and audit ledger with `python tools/build_manual_simd_candidates.py --check`; it accepts fifty-four exact-form audits and retains 2,644 unaudited candidates with `complete_manual_inventory: false`. The separate PAVGUSB partial review remains unaudited because earliest generation and exact 16/32/64 mode legality are unresolved.
- [x] Preserve Intel core section locators, the SDM mode-column heading, and exact NOP alias metadata in extracted candidates; test the extractor output. Add exact-byte coverage for one-byte NOP and explicit unsupported-form tests for the model-restricted multi-byte NOP forms across target modes.
- [~] Require field-specific primary-manual citations for citation, operand/encoding, mode legality, generation, feature, and alias dispositions before promoting a row to `audited`.
- [ ] Enumerate and reconcile all in-scope Intel SDM/AMD APM forms, including forms absent from `x86_isa.def`; resolve extraction gaps and unparsed signatures.
- [~] Independently review citations and encoding/availability fields against primary manuals, retaining locator and field-level evidence (three NOP forms, seven flag-control forms, AAD, AAM, FLD1, FLDZ, FSQRT, MOVDQA load, both MOVUPS directions, both MOVAPS directions, ANDPS, XORPS, ORPS, MAXPS, MINPS, ADDPS, MULPS, ADDPD, PSHUFB XMM, nine SSSE3 XMM forms, six SSE2 packed-integer XMM forms, and four STOS width rows audited; remaining candidates pending).
- [ ] Resolve aliases and mode legality per exact form; never infer from mnemonic counts, source defaults, or assembler behavior.
- [ ] Reconcile each audited requirement with implementation; add named exact-form/mode tests or a specific unsupported rationale.
- [ ] Set `complete_manual_inventory` true only after full enumeration, independent audit, and explicit implementation/test disposition.

Primary manuals are available under `source/Tools/Assembler/references/`; their presence was verified using the absolute workspace path. Continue auditing exact forms against those manuals, keeping extracted candidates and reference assemblers as non-authoritative corroboration only.

Latest scoped validation: the full solution batch build succeeded; all 190 AssemblerTest tests and 66 Assembler Python tooling tests passed, and the manual-candidate and generated-table checks passed. The manual extractor module's 50 tests also pass. Exact-byte tests cover PAUSE (`F3 90`), WBINVD (`0F 09`), INVD (`0F 08`), HLT (`F4`), LAHF (`9F`), SAHF (`9E`), CLI, CLC, CLD, CMC, STI, STC, STD, AAD (`D5 0A`), AAM (`D4 0A`), FLD1 (`D9 E8`), FLDZ (`D9 EE`), FSQRT (`D9 FA`), MOVDQA load (`66 0F 6F /r`), MOVUPS load/store (`NP 0F 10 /r`, `NP 0F 11 /r`), MOVAPS load/store (`NP 0F 28 /r`, `NP 0F 29 /r`), ANDPS (`NP 0F 54 /r`), XORPS (`NP 0F 57 /r`), ORPS (`NP 0F 56 /r`), MAXPS (`NP 0F 5F /r`), MINPS (`NP 0F 5D /r`), ADDPS (`NP 0F 58 /r`), MULPS (`NP 0F 59 /r`), and ADDPD (`66 0F 58 /r`) using register and memory operands across supported target modes. AAD/AAM are tested in 16-/32-bit targets and rejected in 64-bit mode. LAHF/SAHF tests check emitted bytes; the 64-bit CPUID feature requirement is recorded in the audit and is not modeled as an encoder configuration. For privileged instructions, tests check emitted bytes only; runtime privilege faults are outside encoder behavior. Phase 5 remains incomplete; the global inventory, audit, and implementation/test reconciliation gates are still open.

MASM and `C:\projects\OSDev\temp\originals\JWasm_v221_win32\jwasm.exe` may corroborate compatibility/output, but are not primary-manual evidence and cannot independently qualify an entry as audited.

Continuation validation: `python tools/build_manual_simd_candidates.py --check` passed at 54 audited / 2,644 unaudited; source inventory check and all 10 inventory tests passed; all 70 Assembler Python tooling tests passed. AssemblerTest build succeeded and all 194 native tests passed, including `JWasm2Test/StosWidthTests.cpp::EncoderEmitsStosWidthFormsByExecutionMode`. The four STOS width forms have exact byte-vector coverage for applicable operand widths and target modes, including m32 in 64-bit mode and qword rejection outside 64-bit mode. Phase 5 remains incomplete: 124 operand signatures remain unparsed, and full scope enumeration, remaining manual audits, and global implementation/test reconciliation are open.

## Phase 6 — bounded assembler semantics and layout

**Status: In progress; bounded acceptance scope.** Scope: labels/constants, data, alignment/reservations, named sections/groups, public/external symbols. `PROC`/`PROTO`/`INVOKE` semantics and `STRUCT`/`UNION`/`RECORD`/`TYPEDEF` layout are deferred.

- [~] Verify labels/constants, forward references, duplicate/undefined symbols, checked expressions, and supported symbol-plus-addend forms.
- [~] Verify `DB`/`DW`/`DD`/`DQ`, supported nested `DUP`, and 16-bit object `FARPTR`, including bytes and range/overflow errors.
- [~] Verify `ALIGN`, `EVEN`, section alignment, reservations, and layout after branch relaxation.
- [~] Verify named sections/segments, groups, classes/attributes, public/external symbols, and applicable fixups.
- [ ] Ensure supported forms have focused positive/negative tests, stable diagnostics, and no partial/truncated output on failure.
- [ ] Give unsupported forms a precise rationale and diagnostic test; keep deferred constructs outside this phase.
- [ ] Preserve current output/intermediate directory settings and project isolation.

## Phase 7 — object, binary, and map conformance

**Status: In progress.** Writers and tests cover bounded behavior; full format conformance is not claimed.

- [~] Validate supported OMF records, lengths/checksums, segments/groups, symbols, fixups, and start-address records.
- [~] Validate I386/AMD64 COFF headers, sections, BSS, symbols/string tables, relocations, and supported unwind metadata.
- [~] Validate flat-binary layout, local references, branch relaxation, and error handling.
- [~] Validate documented section-relative map fields, deterministic order, symbols, and entry reporting; do not claim linker-map/load-address semantics.
- [ ] Expand malformed/unrepresentable-input tests and verify failure without partial output.
- [ ] Use independent object readers and optional assemblers as corroboration; document intentional differences.

## Phase 8 — differential and regression verification

**Status: In progress.** Optional differential tests exist; passing fixtures do not establish full MASM compatibility.

- [x] Maintain optional representative OMF16, I386 COFF, AMD64 COFF, and unwind differential tests.
- [~] Expand fixtures for documented supported syntax/encoding/output and negative cases.
- [ ] Compare normalized bytes, sections, symbols, relocations, and unwind data when both assemblers accept equivalent input.
- [ ] Record intentional differences and unsupported inputs; do not weaken assertions to hide mismatches.
- [ ] Keep core tests mandatory and report a clear skip when optional reference tools are unavailable.
- [ ] Add each confirmed differential defect as a focused regression test.

## Deferred compatibility

Not Phase 6 blockers unless scope changes: ordinary `PROC`/`ENDP` layout and attributes beyond the supported AMD64 frame subset; `PROTO`/`INVOKE`; `STRUCT`/`UNION`/`RECORD`/`TYPEDEF` layout; unsupported high-level directives; instruction extensions outside audited Phase 5 scope. Scope expansion requires explicit design, implementation, diagnostics, format behavior, and tests.

## Maintenance and validation

- Update the relevant checklist when evidence changes; link audit batches and tests rather than treating ticks as evidence by themselves.
- From the Assembler root run `python tools/build_manual_simd_candidates.py --check` and `python tools/build_isa_inventory.py --check`.
- Run `python -m unittest discover -s tools -p "test_*.py"`; run the applicable `AssemblerTest` suite for C++ changes.
- Keep changes inside `source/Tools2/Assembler/`; preserve project output/intermediate settings and follow C++20/warning-level requirements.
