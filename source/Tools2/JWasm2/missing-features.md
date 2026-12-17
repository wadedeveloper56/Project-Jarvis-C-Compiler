# JWasm2 missing features and completion roadmap

## Phase 5 — Intel/AMD ISA requirements

Phase 5 remains in progress. The durable working register is [`data/isa_requirement_inventory.json`](data/isa_requirement_inventory.json), generated from current source rows by `tools/build_isa_inventory.py`. It expands each source operand signature and encoding variant into execution-mode records, tracks generation/feature requirements, declared aliases, status and rationale, audit citations, and exact-form test evidence. See [`data/isa_phase5_references.md`](data/isa_phase5_references.md) for cited manual batches and the inventory schema/commands.

The current artifact is expressly **not a complete ISA requirements inventory**. It only enumerates forms already in `data/x86_isa.def`; documented forms absent from the source have not yet been added as individual requirements. Most records still need checked primary-manual citations, mode defaults and feature/generation data require independent review, and alias coverage is limited to the curated manifest. Therefore, `complete_manual_inventory` remains false. Entry/mnemonic/source-row counts are diagnostics only and are not acceptance criteria.

A separate `data/isa_manual_requirements.json` is a source-independent catalog of manually derived form candidates. `tools/build_manual_simd_candidates.py` extracts Intel SDM Volume 2 SIMD/AVX, VMX and core rows; AMD APM Volume 3 general-purpose rows; AMD APM Volume 4 MMX/SSE/AVX rows; and AMD APM Volume 5 MMX/3DNow!/x87 rows. It retains operand text, normalized signatures when possible, distinct opcode encodings, mode/scope metadata, and manual locators. The source seed is used only to annotate each candidate as having a matching operand signature, no matching signature, or an unresolved signature; a missing source definition never removes a manual-derived candidate. Identical extraction rows keep corroborating citations.

This catalog remains a review candidate set, not an accepted or complete manual inventory. Mode/generation/feature applicability and exact manual row boundaries still require independent review, and the full agreed base-x86/AMD64 scope has not been reconciled. The current base-core/AMD64 counts and total candidate count are diagnostic only. `complete_manual_inventory` remains false, and extraction does not change Phase 5 completion status.

Recent extraction-gap fixes added manual-only CLTS and Intel CRC32 forms (including the SDM's footnote-marked `r/m81` text, normalized as an 8-bit source operand) and retained AMD APM Volume 3 CRC32 encoding rows with their prefix/map bytes. The detached Intel CRC32 mode cells are now extracted as `RM Valid Valid`; this is extraction metadata, not an independent mode audit. The generated catalog currently contains 2,391 unique candidate records, remains unreviewed, and remains incomplete. This count is diagnostic and does not establish full manual coverage.

Another SDM table-layout gap has been addressed: detached opcode and instruction rows, including `NP`-marked NOP entries and operandless instruction rows, are now joined during Intel core extraction. The regenerated catalog records NOP's one-byte form and multi-byte `r/m16`/`r/m32` variants, operandless RDMSR, and the `r/m16` VERR/VERW forms. These rows remain candidates pending scope and mode audit; the full catalog remains incomplete.

The Intel SIMD/AVX extractor now also joins wrapped operand cells in VEX table rows. The catalog includes VADDPD VEX.128/VEX.256, VADDSD and VADDSS VEX.LIG scalar forms, and VANDPS VEX.128/VEX.256. VPERMD remains excluded from the agreed AVX scope because the Intel table identifies its VEX form as AVX2. These are extraction findings only; candidate records are unaudited and the catalog remains incomplete.

AMD APM Volume 4 extraction now retains mandatory legacy prefixes and W-bit markers preceding opcode bytes and captures AVX `/digit ib` immediate-shift encodings. Operand normalization also handles equal-width `regN/memN` notation and a duplicate slash in the CVTSS2SI memory operand, while preserving the original manual signature. A separate `Mnemonic Encoding` table path now records AVX forms such as VPSLLW that have no description column. The regenerated catalog contains 2,698 candidates; nine AMD Volume 4 unresolved rows remain for separate review. The catalog remains incomplete and unaudited.

Intel core unresolved operand signatures were 194 after BOUND normalization. The total candidate identity count remained 2,698, and all records remained unaudited with the catalog incomplete.

Intel core parsing now recognizes Op/En markers that follow operand text, including `O` for BSWAP and `II` for ENTER, without retaining those markers in the operand signature. BSWAP's `r32`/`r64` forms and ENTER's `imm16, 0`, `imm16, imm8`, and `imm16,1` signatures are retained with their table mode cells. These extraction results remain unaudited; the candidate identity count is unchanged and completeness remains false.

Intel relative displacement signatures `rel8`, `rel16`, and `rel32` now normalize to the existing `rel` operand kind at their explicit widths. This reduces unresolved operand signatures to 249 overall and 93 in the Intel base-core slice; the catalog still has 2,698 unique identities and `complete_manual_inventory` remains false. Parsed forms reported as having no matching source signature, such as CALL `rel16`, are still reconciliation items. Far pointers, segment-register names, and immediate constants remain unresolved where the schema mapping is not established.

Intel shift/rotate rows that specify a literal count of `1` (Op/En `M1`, e.g. `r/m16, 1`) now retain that raw signature and normalize parsed operands to `r/mN, imm8`, matching the existing source operand convention for the count encoding. This reduces unresolved signatures to 218 overall and 62 in Intel core candidates; the catalog remains at 2,698 unique identities and incomplete. Other `r/m82` footnote forms and remaining far-memory/segment signatures still require review or explicit modeling.

Intel standalone segment-register operands (`CS`, `DS`, `ES`, `FS`, `GS`, `SS`) and generic `Sreg` operands now normalize to the existing `sreg:16` kind. All 20 affected Intel core candidate rows parse and match source signatures. The catalog remains at 2,698 unique identities; unresolved signatures decrease to 187 overall and 42 in the Intel core slice. Composite far-pointer forms remain unresolved; the catalog is still unaudited and incomplete.

Intel MOV control/debug-register signatures now parse their explicit CR0–CR7/DR0–DR7 register classes and CR8 using the paired `r32`/`r64` operand width. All six candidate signatures parse, reducing unresolved signatures to 179 overall and 36 in Intel core candidates. None matches a current source signature, so source reconciliation remains outstanding. The catalog remains at 2,698 unique identities, unaudited and incomplete.

Intel LGDT/LIDT paired memory operands `m16&32` and `m16&64` now normalize to combined widths `mem48` and `mem80`. The catalog's four LGDT/LIDT candidates parse, reducing unresolved signatures to 174 overall and 32 in Intel core candidates. These signatures still have no matching source form; source reconciliation remains outstanding. Candidate count remains 2,698 and the inventory is unaudited and incomplete.

Two Intel SDM PDF footnote-boundary artifacts are now normalized for parsing without altering the raw manual signature: ROL `r/m8,2 1` parses as `rm:8, imm:8`, and XOR `r8,1 r/m81` parses as `reg:8, rm:8`. Both forms now match source signatures. The catalog remains at 2,698 unique identities; unresolved signatures decrease to 172 overall and 30 in Intel core candidates. Far-pointer and other operand forms remain open, and the catalog is still unaudited/incomplete.

Intel ENTER's fixed nesting-level signatures `imm16, 0` and `imm16,1` now parse as the encoded `imm16, imm8` operand widths while retaining their raw literal signatures and distinct opcode encodings. Both rows match the existing source operand form. The catalog remains at 2,698 unique identities; unresolved signatures decrease to 170 overall and 28 in Intel core candidates. Far pointers and un-sized memory operands remain open, and the catalog is still unaudited/incomplete.

Intel far-memory pointer signatures `m16:16`, `m16:32`, and `m16:64` now parse as total memory widths 32, 48, and 80 bits (selector plus offset), including when paired with a register operand. This reduces unresolved signatures to 147 overall and 9 in Intel core candidates. Some 48-bit LFS/LGS/LSS forms match source signatures; most forms remain unmatched and require reconciliation. Direct far-immediate `ptr16:*` operands and un-sized LEA/SGDT/SIDT memory forms remain unresolved. Candidate count remains 2,698 and the inventory is unaudited/incomplete.

The remaining nine unresolved Intel core signatures have been reviewed: four are direct far-immediate `ptr16:16`/`ptr16:32` CALL/JMP operands, and five are un-sized memory operands (`m` in LEA/SGDT/SIDT). The current operand schema has no far-pointer kind, and the manuals' un-sized `m` rows do not provide a width in the signature; mapping these to ordinary memory widths would be lossy. They remain retained as unresolved candidates pending explicit schema/manual reconciliation. Catalog freshness confirms the generated 2,698 identities are current; the inventory remains incomplete and unaudited.

A bounded Intel SDM transcription review is recorded for the four direct far CALL/JMP rows in `data/isa_phase5_references.md` (Vol. 2A printed pp. 3-121 and 3-504). Their signatures, opcode rows, Op/En markers, and mode-cell text were checked against the staged manual. This does not close their full mode/generation/scope/alias/implementation audit; generated candidate records remain `not audited`, operand parsing remains unresolved, and `complete_manual_inventory` remains false.

The direct far CALL/JMP transcription checks are now retained in `data/isa_manual_reviews.json` and validated/applied by the candidate builder. This ledger marks only `transcription verified; full audit pending`; it does not promote `audit_status`. The completeness gate remains blocked: all 2,698 manual candidates are still unaudited, 124 operand signatures are unparsed, and generation status is not established for all candidates. The source-derived inventory has 2,308 records, all unaudited; 2,091 still require citations and 217 citations await independent audit, while 2,244 entries have no named exact-form test evidence. The manual-derived enumeration and full source reconciliation are also incomplete. Do not set `complete_manual_inventory` true until every documented Phase 5 criterion is evidenced.

### Required work

[x] Enumerate the agreed Phase 5 instruction/form scope from the applicable Intel SDM and AMD APM instruction tables, including all relevant operand signatures and encoding variants. Record each requirement even when no source definition exists.
[x] Record mode-specific legality, earliest generation, required feature/extension, aliases, and a precise manual locator for each entry. Resolve alias relationships and mode variants explicitly; do not infer them from mnemonic counts or source defaults.
[ ] Independently audit each citation and each encoding/availability field. Mark an entry `audited` only after review; keep the audit state distinct from `implemented` and `tested`.
[ ] Reconcile every audited requirement with implementation. Add named exact-form/mode tests where appropriate; mark intentionally unsupported items only with a specific rationale.
[ ] Set `complete_manual_inventory` true only after a documented reconciliation demonstrates every in-scope manual requirement has a record and explicit disposition.

### Local workflow

From the JWasm2 root:

- Regenerate the source-derived snapshot: `python tools/build_isa_inventory.py`
- Check that the committed snapshot is current: `python tools/build_isa_inventory.py --check`
- Run Python tooling tests: `python -m unittest discover -s tools -p "test_*.py"`

The JSON is generated; do not edit it manually. A checked-in citation locator is not, by itself, proof that the entry was audited. The generator's mode expansion and test evidence are aids to review, not substitutes for consulting the manuals.

## Phase 6 — bounded assembler semantics

Phase 6 is a separate assembler-semantics milestone, not an extension of the Phase 5 inventory. Its bounded acceptance scope is labels/constants, data, alignment/reservations, named sections/groups, and public/external symbols. `PROC`/`PROTO`/`INVOKE` and `STRUCT`/`UNION`/`RECORD`/`TYPEDEF` layout are explicitly deferred.

### Required work

1. Audit each in-scope construct against the bounded acceptance scope and record whether implementation, diagnostics, and tests are complete. Do not treat parser recognition alone as support.
2. Verify labels and integer constants, including forward references, duplicate/undefined symbols, checked expressions, and symbol-plus-addend expressions allowed by the output format.
3. Verify data directives and initializers (`DB`, `DW`, `DD`, `DQ`, supported nested `DUP`, and 16-bit object `FARPTR`), including element widths, range/overflow handling, and emitted bytes.
4. Verify `ALIGN`, `EVEN`, section alignment, and `RESB`/`RESW`/`RESD`/`RESQ` layout, including recomputation when branch relaxation changes offsets.
5. Verify named segments/sections, groups, section classes/attributes, and public/external declarations, including local and external instruction/data fixups in each applicable output format.
6. Add focused positive and negative parser/assembler tests for every supported form, plus end-to-end checks for flat binary, OMF, COFF, and map behavior where applicable. Invalid or unresolved input must produce stable diagnostics and must not leave partial output or truncate existing destination files.
7. Document any intentionally unsupported form with a precise rationale and a test for its diagnostic. Keep output/intermediate directory settings unchanged and keep implementation, tests, and generated outputs inside JWasm2.

## Phase 7 — object, binary, and map conformance

The README describes these formats as bounded implementations. Future work is to establish and maintain conformance for the supported subset, not to imply complete OMF, COFF, linker-map, or MASM compatibility.

### Required work

1. Expand format tests to cover supported OMF record types, record lengths/checksums, segment/group/public/external records, data and instruction fixups, and start-address records, including invalid-size and unsupported-fixup diagnostics.
2. Expand COFF tests for I386 and AMD64 headers, section characteristics and alignment, BSS, symbol/string tables, relocation types/addends, and supported AMD64 unwind metadata. Verify malformed or unrepresentable fixups fail cleanly.
3. Verify flat-binary layout, local-reference resolution, branch relaxation, and error behavior independently of object output.
4. Verify map output's documented section-relative semantics, deterministic ordering, lengths/alignment/classes, public symbols, and optional entry symbol. Do not describe it as a linker map or claim load addresses/RVAs that the assembler cannot know.
5. Use available reference tools and independent object readers to validate supported output semantics. Keep external tools optional and never make them build dependencies.

## Phase 8 — differential and regression verification

Differential tests already exist and are optional when reference assemblers are unavailable. Continue using them to find compatibility defects in the explicitly supported subset; a passing subset is not evidence of full MASM compatibility.

### Required work

1. Maintain small, named fixtures that isolate supported syntax and encoding cases for 16-bit OMF, 32-bit I386 COFF, and 64-bit AMD64 COFF.
2. Compare normalized instruction/data bytes, section layout, symbols, and relocation semantics against compatible reference assemblers for cases both tools accept. Record intentional output differences and unsupported cases rather than weakening assertions.
3. Add every confirmed defect as a focused regression test, including negative tests for unsupported or invalid inputs.
4. Keep test outcomes useful without reference tools installed: core unit/integration tests remain mandatory; differential cases report a clear skip when their optional tool is missing.

## Explicitly deferred compatibility work

These constructs are outside the current bounded Phase 6 acceptance scope and must not block its completion. They are candidates for separately scoped future milestones, each requiring design, implementation, diagnostics, format-specific behavior, and tests before being advertised as supported:

- Procedure semantics beyond the currently supported AMD64 `PROC FRAME` unwind subset, including ordinary `PROC`/`ENDP` layout and procedure attributes such as `USES`/`LOCAL`.
- `PROTO` and `INVOKE`, including calling-convention, argument, and external-call semantics.
- `STRUCT`/`UNION` member layout, `RECORD` bit-field layout, and `TYPEDEF` type semantics.
- High-level control-flow directives and other MASM directives not listed as supported in `README.md`.
- Any instruction forms or encoding extensions not present in the audited Phase 5 inventory; their support must first be explicitly added to scope and the manual-derived inventory.

## Completion and maintenance criteria

- Keep Phase 5's generated inventory and its manual-audit state current; only mark the complete inventory flag after the documented manual reconciliation described above.
- Keep Phase 6 bounded: every in-scope feature has implementation evidence, focused positive/negative tests, and stable diagnostics; deferred constructs remain explicitly unsupported.
- Keep format and differential tests scoped to the documented behavior and run the JWasm2 test suite after changes. Preserve existing JWasm2 output/intermediate directory settings, C++20 and warning-level requirements, and project isolation rules.
- Update this file when a milestone changes status, a new supported limitation is discovered, or a separately approved scope expands. Do not label speculative ideas as confirmed missing implementation.
