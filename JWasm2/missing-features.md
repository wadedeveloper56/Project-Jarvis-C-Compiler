# JWasm2 Phase 5–6 Completion Roadmap

This document tracks the work required to complete **Phase 5 (Populate Full ISA Definitions)** and **Phase 6 (Multi-Pass Layout Engine & Branch Relaxation)** from [`jwasm2-architecture.md`](../../../.copilot/plans/jwasm2-architecture.md). It distinguishes verified implementation from incomplete or unverified scope. A definition row, curated coverage entry, or passing representative test is not evidence that an entire instruction family or phase is complete.

## Current verified baseline

- `data/x86_isa.def` contains **876 rows across 342 mnemonics**. `data/isa_coverage.json` independently requires **224 curated forms** and checks **27 condition-code alias/form equivalences**. These are regression checks, not an exhaustive ISA specification.
- The latest recorded validation passes **75 JWasm2 C++ tests**, **10 Python coverage-checker tests**, generated-table freshness, and strict coverage (**224/224 forms, 27 aliases, zero issues**). Re-run these checks after changes; totals do not establish phase completion.
- Phase 5 batches already include selected 8086–Pentium Pro, x86-64, x87, MMX/3DNow!, SSE-family, AVX, VMX, stack, ALU, and string forms. All explicit string-family spellings have now been represented for MOVS, STOS, LODS, SCAS, CMPS, INS, and OUTS. Repeat-prefix class checks, selected 67h cases, and family-specific segment behavior have representative tests; full legality matrices remain open.
- Phase 6 currently assembles a **single flat image**. It supports selected labels and source-order constants, checked integer expressions, selected data/DUP/zero-fill, ALIGN/EVEN, and direct-symbol JMP/Jcc short-to-near relaxation. Symbol records expose offsets relative to `FLAT`.
- This baseline does **not** satisfy either phase in full. Keep output/intermediate directory settings unchanged and keep all implementation, project, build, and test changes isolated to JWasm2.

## Phase 5 — Populate Full ISA Definitions

### Architecture-plan completion target

The architecture plan requires declarative coverage of the required **8086 through Pentium Pro baseline**, x86-64, MMX, 3DNow!, SSE through SSE4.2, AVX VEX.128/VEX.256, and VMX. Each documented form must carry correct operand signatures, mode availability, CPU/extension gates, prefix constraints, relocation/size variants, and enough positive and negative test vectors to establish its behavior. Definitions must remain data-driven; ambiguous or unsupported compatibility cases must be diagnosed rather than guessed.

### Work remaining

1. **Turn the requested ISA into a traceable inventory.** Build a family/form checklist from authoritative Intel references for every generation and extension in scope. Track mnemonic aliases, operand roles and sizes, opcode maps, direction variants, implicit/fixed operands, prefixes, mode availability, feature generation, and encoding variants. Identify explicit exclusions and compatibility cases. Do not use total row or mnemonic counts as completion criteria.
2. **Audit and complete legacy generations.** Review every 8086, 80186, 80286, 80386, 80486, Pentium, and Pentium Pro form against authoritative encoding tables. Cover remaining data transfer, ALU, bit manipulation, control-flow, system/privileged, and generation-specific forms. Correct inaccurate existing rows as well as add omissions. Verify earliest generation and execution modes independently.
3. **Complete x86-64 forms.** Inventory each required 64-bit register/memory/immediate variant, default operand size, REX behavior, and mode restriction. The current request list includes `MOVSXD`, `CDQE`, `CQO`, `CMOVcc`, `CMPXCHG16B`, `SWAPGS`, and `SYSCALL`/`SYSRET` where applicable; confirm each form, feature gate, and encoding from the plan’s reference corpus.
4. **Complete x87.** Audit load/store, integer and floating arithmetic, comparisons/status, stack-control, environment/control-word, save/restore, transcendental, constant, and pop forms, including memory widths and operand-order aliases.
5. **Complete multimedia and vector families.** Audit MMX/3DNow!, SSE, SSE2, SSE3, SSSE3, SSE4.1, SSE4.2, and AVX, including moves, arithmetic, conversions, shuffles, comparisons, memory/register alternatives, operand directions, mandatory prefixes, feature gates, and both VEX.128/VEX.256 variants where defined.
6. **Complete VMX.** Verify the required VMX instruction inventory, including VMXON/OFF, VMCALL, VMLAUNCH, VMRESUME, VMPTRLD/ST, VMCLEAR, VMREAD/VMWRITE, INVEPT, and INVVPID, with operand, width, feature, privilege metadata, and exact encoding. Do not conflate CPU availability with runtime privilege/VMX state validation.
7. **Strengthen the authoritative data and coverage contract.** Ensure generator validation rejects malformed or contradictory fields and same-form encoding ambiguity. Expand the independent manifest from curated samples toward a traceable requirement for every audited form and alias. Check CPU generation, execution modes, mandatory prefixes, ModR/M/opcode fields, REX/VEX properties, and size variants—not just presence of a mnemonic/signature.
8. **Complete string-family legality matrices.** Expand representative current tests into a documented matrix by instruction/form, 16/32/64 mode, operand-size default/override, address-size default/67h, source/destination segment override, qword availability, and REP/REPE/REPZ/REPNE/REPNZ legality. Include rejection cases and aliases from Intel’s definitions. Current explicit forms and selected cases are progress only, not a complete audit.
9. **Add encoding vectors and regressions by family.** For every completed family, include exact bytes for each distinct encoding path and negative cases for unavailable generations/modes, invalid operand sizes/roles, illegal prefixes, and unsupported aliases. Include boundary tests for immediates, displacements, and relative encodings where applicable. Tie each vector to its inventory requirement/reference.

### Phase 5 acceptance checklist

Phase 5 is complete only when all of the following are true:

- The requested ISA inventory is explicit and every in-scope encoding form is marked audited or intentionally unsupported with a documented reason.
- Every required form has correct generated metadata and an independent coverage requirement; every Intel-defined alias/equivalence is accounted for.
- Generator and checker validate representation, conflicts, generation/mode overlaps, and completeness against that inventory.
- Exact-byte positive and negative vectors cover every distinct encoding rule/family, including mode, feature, prefix, operand, and size constraints.
- String-family, address-size, repeat-prefix, default-size, and alias matrices have been independently checked against references.
- The full JWasm2 build/test and strict ISA validation pass; no row-count-only claim is used as completion evidence.

## Phase 6 — Multi-Pass Layout Engine & Branch Relaxation

### Architecture-plan completion target

The architecture plan calls for instructions, data, alignment, and reservations to be represented as layout fragments with candidate encodings and fixups. Resolve labels, section offsets, alignment, and relative targets iteratively. Select legal short/near encodings until stable under a documented pass limit; recompute symbols and fixups after every size change. Diagnose range errors, invalid cross-section assumptions, unresolved absolute expressions, and convergence failures. Object writers are Phase 7; Phase 6 defines the interfaces and final layout information they can consume, not OMF/COFF emission.

### Verified implementation to preserve

- A flat-image pass lays out labels, source-order constants, selected data and nested constant-count `DUP`, zero-filled `?`, ALIGN/EVEN, and supported instructions.
- Checked integer expressions are used by selected data, DUP, and alignment paths. The symbol table distinguishes labels/constants and records source locations and `FLAT`-relative label offsets.
- Direct-symbol JMP and supported Jcc forms start with a short candidate and promote to a near candidate when needed. Tests cover direct JMP rel8 boundaries: forward +127/+128 and backward -128/-129.
- The assembler recomputes symbols during iterative passes and reports selected undefined-symbol, expression, overflow, and non-convergence errors. This is a useful baseline, not the complete fragment/fixup design.

### Work remaining

1. **Define explicit layout fragments and candidate encodings.** Represent instruction, data, alignment, reservation, and other supported layout items uniformly. Store candidate sizes, selected encoding, source location, section identity, and fixups rather than relying on a narrow `LayoutItem` with one relative-size field. Specify pass order and a documented maximum iteration policy.
2. **Complete symbols, expressions, and semantic layout inputs.** Define forward-reference behavior for constants and layout-dependent expressions; classify labels/constants/declarations and internal/external binding. Add the semantic inputs needed for segment/section, group, class, visibility, and declaration layout. Compute STRUCT/UNION/RECORD sizes, nesting, and alignment if those constructs are part of the accepted Phase 6 input contract. Keep unsupported constructs explicit until implemented.
3. **Generalize beyond one flat image.** Model sections/segments, groups, section-relative offsets, classes, and alignment rules. Define which relative references are valid within/across sections and diagnose invalid assumptions. Keep flat-binary assembly as one supported layout/emission target without making it the only layout model.
4. **Add explicit fixup/relocation records.** Record symbol/reference, section, offset, relocation kind/width, addend, PC-relative base, and range/encoding constraints in `AssemblyResult` or its successor. Support relocatable data and instruction expressions required by the accepted syntax. Preserve these records for later object writers, but do not implement OMF/COFF writers in Phase 6.
5. **Specify and implement branch-family selection.** Establish legal candidate sizes and range rules for accepted JMP/Jcc aliases and target modes. Decide and document behavior for CALL, LOOP, JCXZ/JECXZ/JRCXZ, numeric targets, and indirect branches; do not silently apply JMP relaxation rules to unrelated forms. Emit source-located diagnostics for out-of-range or unsupported cases.
6. **Make iterative layout stable and deterministic.** Recalculate all affected offsets, alignment, symbols, candidates, and fixups after promotions. Define termination and failure behavior under the pass limit. Avoid stale symbols between passes and ensure identical inputs/options produce identical final layout, fixups, and bytes.
7. **Make failure output atomic.** On parse/semantic/layout/fixup errors, return diagnostics and no success-shaped partial image or stale symbol/fixup result. Report unresolved symbols, invalid section relationships, overflow, out-of-range branches, and non-convergence at useful source locations.
8. **Add required layout regression tests.** Cover forward/backward references, exact short/near boundaries and overflow, interacting branches and cascaded promotions, alignment changes at boundaries, multiple sections and cross-section diagnostics, fixup contents/addends, unresolved/duplicate symbols, invalid expressions, pass-limit failure, and deterministic repeated assembly. Assert final offsets and bytes as well as diagnostic codes/locations.

### Phase 6 acceptance checklist

Phase 6 is complete only when all of the following are true:

- The fragment, candidate-encoding, symbol, section, and fixup models are explicit, documented, and consumed consistently by layout.
- Layout resolves labels, supported expressions, alignment, relative targets, and declared section/group relationships across all accepted input classes.
- Relaxation accounts for cascaded size changes, terminates deterministically under a documented pass limit, and recomputes final symbols/fixups after convergence.
- Range, unresolved-symbol, cross-section, overflow, and convergence failures are diagnosed with source locations and do not leave partial success output.
- Tests cover the architecture-plan boundary, cascade, alignment, forward/backward, failure, and deterministic-repeat cases.
- The Phase 6 result exposes stable final layout and relocation/fixup information for Phase 7 without implementing object writers prematurely.

## Dependency-ordered completion sequence

1. Establish a traceable Phase 5 ISA/form checklist and Phase 6 input/layout acceptance matrix from the architecture plan and authoritative instruction references.
2. Close Phase 6 semantic prerequisites: define supported declarations, expression/reference rules, symbols, section model, and fragment/fixup APIs.
3. Implement generalized deterministic layout and branch candidate relaxation; add diagnostics and tests for cascades, boundaries, and failure atomicity.
4. Expand Phase 5 in auditable family batches, updating the source definition, independent manifest, encoding vectors, and reference notes together.
5. Complete string/address-size/repeat/alias matrices and fill remaining legacy, x64, x87, multimedia, and VMX requirements.
6. Run targeted generator/checker/tests and then full JWasm2 build, full test suite, strict coverage, and repeated-assembly checks. Update this roadmap from verified results.

## Validation commands and evidence policy

Use the JWasm2-local generator freshness check, strict coverage checker, Python checker tests, targeted JWasm2Test build, and complete JWasm2 C++ suite after each batch. Record exact totals and failures only after successful runs. These are necessary regression gates, not substitutes for Intel-reference verification or Phase 5/6 acceptance checklists. Preserve C++20, `/W4`, `/permissive-`, configured output/intermediate directories, and project isolation.
