# JWasm2 Phase 5–6 Completion Roadmap

## Purpose and boundaries

This roadmap defines what remains to complete Phase 5 (ISA definitions) and Phase 6 (layout and symbol semantics) in JWasm2. It is a work specification, not a completion claim. A passing representative test, generated row count, or curated coverage total does not prove that a whole architecture family or phase is complete.

All JWasm2 code, data, tests, generated output, and project changes must remain inside `source/Tools2/JWasm2`; do not modify sibling projects or output/intermediate directory settings. Use C++20 with `/std:c++20`, `/W4`, `/permissive-`, Microsoft C++ Unit Test Framework tests, and local Intel/AMD manuals for Phase 5 audits.

**Manual corpus update:** `C:\projects\OSDev\Project-Jarvis-C-Compiler\manuals\325384-sdm-vol-3abcd.pdf` is now present and is treated as Intel SDM Volume 3 (system programming). Use it to audit VMX/system-level architecture and privilege/state behavior; cite the exact volume/section/page in reference notes after consulting the manual. This removes the prior local Volume 3 availability blocker, but does not itself verify any VMX behavior.

Phase 6 is limited to the bounded assembler-semantic core below. This roadmap does not authorize object-file writers or expansion into the deferred MASM language features. If scope changes, define a separate milestone first.

## Verified baseline snapshot

Last verified snapshot recorded for this workspace:

- `data/x86_isa.def`: 887 rows, 348 mnemonics.
- `data/isa_coverage.json`: 291 required curated forms and 63 alias/form checks. This is not a full ISA inventory.
- Validation: full workspace build succeeded; 82/82 JWasm2 C++ tests and 10/10 Python checker tests passed; `tablegen.py --check`, checker self-test, and strict coverage passed. Strict coverage reported 291/291 forms, 63 aliases, zero issues.
- Repeated assembly check: two CLI assemblies of the same source produced byte-identical flat binaries (10 bytes each).
- Existing Phase 5 coverage includes selected legacy, x64, x87, MMX/3DNow!, SSE-family, AVX, VMX, and string instruction forms. String tests include representative mode/address-size overrides and repeat/segment legality cases; they do not establish exhaustive string or ISA legality.
- Existing Phase 6 functionality includes selected expression/data/DUP/alignment handling, labels and constants, named section/group metadata, public/private/external symbol declarations, declaration-order flat concatenation, and iterative short-to-near promotion for supported direct-symbol JMP/Jcc forms. This is partial implementation, not Phase 6 completion.

Refresh this snapshot only after running the named checks. Treat numbers as diagnostics, never acceptance thresholds.

## Phase 5 — Complete the documented ISA definition set

### Target

Create a traceable inventory of the agreed ISA scope and represent every in-scope encoding form and alias in the declarative ISA source. Required scope is 8086 through Pentium Pro baseline, x86-64, MMX, 3DNow!, SSE through SSE4.2, AVX VEX.128/VEX.256, and the agreed VMX instruction subset. Confirm the exact instruction/extension inventory from the project architecture plan and authoritative manuals before marking forms required. Do not silently include unrequested instructions or claim undocumented completeness.

### Work sequence

1. **Establish the inventory.** Add a durable, reviewable requirement record with one entry per distinct mnemonic, operand signature, encoding variant, mode, earliest generation/feature, alias relationship, and source citation. Mark each entry `not audited`, `audited`, `implemented`, `tested`, or `intentionally unsupported` with a reason. Resolve aliases and mode-dependent variants explicitly. No row/mnemonic count is a substitute.
2. **Audit current definitions before adding more.** Compare every current row in `data/x86_isa.def` to Intel/AMD primary sources. Correct inaccurate opcode maps, opcode bytes, ModR/M extensions, fixed registers, mandatory prefixes, operand widths, modes, generation gates, feature combinations, REX/VEX fields, and aliases. Separate CPU availability from execution privilege/state requirements.
3. **Complete family batches.** Work in small, reviewable manual-backed batches across:
   - 8086–Pentium Pro legacy integer, control-flow, system/privileged, and generation-specific forms;
   - x64-only forms and REX-sensitive widths/registers;
   - x87 register-stack and memory forms, operand direction/aliases, and width variants;
   - MMX and all documented 3DNow! scope;
   - SSE, SSE2, SSE3, SSSE3, SSE4.1, and SSE4.2 forms, including mandatory-prefix and register/memory alternatives;
   - AVX VEX.128 and VEX.256 forms, including `L`, `W`, `pp`, `vvvv`, map, and feature constraints;
   - the explicitly agreed VMX set, with encoding facts sourced from Intel references and privilege/runtime semantics marked separately.
   For each batch, update source definitions, the independent requirement inventory/manifest, exact-byte tests, negative tests, and reference notes together.
4. **Complete string/address-size/repeat legality.** Build a matrix for MOVS, STOS, LODS, SCAS, CMPS, INS, and OUTS covering 16/32/64 modes; default and overridden element/address sizes; legal 67h/66h combinations; source and fixed-ES destination segment rules; qword availability; repeat-prefix aliases and restrictions; and invalid operand roles/sizes. Record supported behavior, rejection diagnostics, and manual citations for each matrix cell.
5. **Harden the data contract.** Ensure generator and independent checker reject malformed fields, contradictory metadata, overlapping same-form encodings, unsupported encoding combinations, and incomplete inventory requirements. The manifest must check exact required signatures and applicable metadata, not merely mnemonic presence. Generated tables must be deterministic and checked for staleness; generated files are never hand-edited.
6. **Test every audited rule.** Provide exact-byte positive vectors and rejection cases for each distinct encoding path. Include mode/generation/feature gates, prefix legality, operand roles and sizes, aliases, REX/VEX restrictions, immediate/displacement boundaries, and memory/register forms. Tie every tested requirement to its inventory key and reference.

### Phase 5 acceptance gate

Phase 5 is complete only when the agreed inventory is explicit and every entry is audited and either implemented/tested or intentionally unsupported with a documented reason; all required metadata matches cited manuals; aliases and mode/feature variants are independently checked; generator and checker reject conflicting/incomplete data; exact-byte and negative tests cover every encoding rule; the build, complete test suite, generator freshness, checker self-test, and strict coverage all pass. Coverage totals report progress but do not define completeness.

## Phase 6 — Complete the bounded semantic and layout core

### Included scope

Support labels/constants, data, alignment/reservations, named sections/groups, public/external symbols, and the instruction layout/fixups necessary for the agreed flat-image assembler core. Preserve section identity and relative offsets. Produce final symbols, section sizes/bytes, diagnostics, and fixup metadata needed for a later separately authorized object-emission phase. No OMF/COFF writer is part of this milestone.

### Required work

1. **Define typed semantic values and declarations.** Distinguish absolute constants, section-relative labels, external symbols/addends, and invalid/unresolved expressions. Define case-insensitive symbol identity, declaration/definition rules, source provenance, visibility, duplicate/conflict behavior, and deterministic diagnostics. Specify constant evaluation order and checked integer width/overflow semantics.
2. **Make accepted syntax explicit.** For each parser-recognized construct, choose `supported`, `rejected with diagnostic`, or `metadata-only` and test that behavior. Implement layout semantics for labels/constants, initialized data and supported DUP, alignment, reservations, named sections/groups, PUBLIC/PRIVATE, and EXTERN/EXTRN. Never silently omit a construct that can affect emitted bytes, offsets, or references.
3. **Specify section and reservation behavior.** Maintain stable section identity, ordering, logical size, alignment and group membership. Define declaration-order flat concatenation and how reserved/uninitialized bytes are represented in flat output; do not silently equate logical reservation with initialized zero data. Define which same-section references are supported. Reject cross-section/address assumptions unless a defined flat target model makes them valid.
4. **Represent layout as fragments and fixups.** Every byte and reservation belongs to one source-located fragment. Store candidate size/encoding, section, dependencies and fixup templates. Fixups identify field offset/width, target, addend, PC-relative base, range and resolution state. Expose final fixup records to callers; do not discard unresolved external references or collapse them into integer zero.
5. **Make relaxation stable and bounded.** Recompute offsets, alignment, symbols, candidates and fixups whenever instruction sizes change. Define legal candidate forms and range rules separately for JMP/Jcc versus CALL, LOOP, JCXZ-family, indirect branches and numeric targets. Support only documented candidates; explicitly reject unsupported cases. Set a pass/convergence limit and report non-convergence with source context. Repeated inputs/options must yield identical bytes, symbols, sections and fixups.
6. **Make failures atomic.** Parse/semantic/layout/fixup failures return diagnostics and no success-shaped partial bytes, sections, symbols or stale prior-pass layout. Cover unresolved symbols, invalid section/group relationships, integer/range overflow, invalid data width, out-of-range branches, and unsupported constructs.
7. **Add matrix-driven integration tests.** Verify forward/backward labels, constants and expression precedence, duplicate/conflicting declarations, data widths/ranges, nested DUP boundaries, reservations and following offsets, alignment/fill policy, multi-section ordering/group membership, same/cross-section references, public/external records, fixup fields/addends, exact short/near boundaries, cascaded promotions, alignment interactions, pass-limit errors, atomic failure, source locations, and deterministic repeated assembly.

### Explicit deferrals

- `PROC`, `ENDP`, `PROTO`, `INVOKE`, `LOCAL`, calling-convention expansion, stack-frame layout, and unwind/frame semantics.
- `STRUCT`, `UNION`, `RECORD`, `TYPEDEF`, aggregate member/type layout, bit-field packing, and aggregate initializer semantics.
- OMF/COFF/object-file emission and relocation serialization; these consume future Phase 6 fixup/section output and require a separate scope decision.
- Loader placement, runtime addresses, and group-based address assignment beyond the defined section/group metadata and flat concatenation behavior.

The parser may recognize deferred syntax, but the assembler must reject unsupported use when it affects semantics; parser recognition is not acceptance.

### Phase 6 acceptance gate

Phase 6 is complete when every included construct has specified success/rejection behavior; typed symbols/expressions, sections, fragments, candidates, and fixups preserve identity and source locations; layout converges deterministically under a documented bound; accepted branch and data references resolve correctly or produce explicit fixups; all offsets/bytes/symbols/fixups match boundary and interaction tests; failures are atomic; deferred constructs are explicitly diagnosed; and full JWasm2 build/tests pass, including repeatability checks.

## Execution and reporting rules

- Keep implementation batches small and ordered by dependencies: inventory/contracts first, then semantics/data model, then layout/fixups, then family-specific expansion and integration.
- Every implementation batch updates its authoritative data, independent requirements, tests, and reference notes in the same change set.
- Run focused tests first; before reporting completion run the full JWasm2 workspace build, full C++ and Python test suites, generator freshness, checker self-test, strict coverage, and repeated-assembly comparison.
- Roadmap status must distinguish proven tests from manual audit state. Record blockers such as missing reference volumes rather than inferring behavior.
- No Phase 5 or Phase 6 completion claim is valid until its corresponding acceptance gate is met.
