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

1. **Turn the requested ISA into a traceable inventory.** Use the Phase 5 checklist below to track one row per distinct instruction form/encoding variant from authoritative Intel references. Identify explicit exclusions and compatibility cases. Do not use total row or mnemonic counts as completion criteria.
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

### Phase 5 audit checklist and reference map

This is the audit index, not a claim that the listed groups are complete. Expand a group into individual mnemonic/form/encoding rows as manual review proceeds. Status defaults to **Not audited** until a reference and independent test evidence are recorded. Use Intel SDM Vol. 2A/2B/2C instruction entries as primary evidence; those volumes divide alphabetic mnemonic ranges, so cite the actual entry, edition/file, and printed page after checking it. Use Intel SDM Vol. 1 for architectural mode/default rules and Vol. 3 for system/privilege behavior where relevant. AMD manuals are supplemental cross-checks, not replacements for the requested Intel baseline.

| Audit group | Required form scope to enumerate | Primary reference map | Per-row evidence required |
|---|---|---|---|
| 8086 integer/data/control baseline | Data transfer; arithmetic/logical; shifts/rotates; stack; flags; branches/calls/returns; string and I/O; interrupt/system instructions; aliases and implicit operands | Intel SDM Vol. 2A–2C, individual instruction entries and opcode tables | Earliest generation, execution modes, operand signature/roles, opcode/map, prefixes, ModR/M/immediate/relative rules, aliases, positive and rejection vectors |
| 80186 additions | New immediate, stack, string-I/O, and control/system forms; width and mode variants | Intel SDM Vol. 2A–2C, instruction entries marked 80186/186 | Same form-level record, including whether the form is available in later legacy modes |
| 80286 additions | Protected-mode/system, descriptor/table, task, and generation-specific forms | Intel SDM Vol. 2A–2C instruction entries; Vol. 3 for privilege/operating semantics | Encoding availability distinct from privilege/runtime state; operand, mode, and privilege notes |
| 80386 additions | 32-bit operands/registers, control/debug/test registers, bit operations, conditional operations, system/descriptor forms, address/operand-size variants | Intel SDM Vol. 2A–2C instruction entries marked 386; Vol. 3 for system semantics | 16/32-bit mode and size overrides, register classes, fixed fields, generation/mode negative vectors |
| 80486 additions | 486-introduced instructions and changed/added forms, including width or opcode variants | Intel SDM Vol. 2A–2C relevant entries and opcode tables | Earliest-generation corrections, alias and undefined/reserved form notes, exact bytes |
| Pentium additions | Pentium-introduced integer/system instructions and any forms whose support begins with Pentium | Intel SDM Vol. 2A–2C relevant entries | CPU gate, legal operand/mode variants, privilege/feature semantics, positive/negative vectors |
| Pentium Pro additions | CMOVcc and all other Pentium Pro-introduced forms/aliases, including precise conditions and operand alternatives | Intel SDM Vol. 2A–2C relevant entries and condition-code tables | Every condition alias, operand class/size, generation correction, memory/register bytes and illegal forms |
| x86-64 extensions | Required GPR widths, default sizes, REX behavior, legacy-mode restrictions, implicit-operand changes, system forms (including `MOVSXD`, `CDQE`, `CQO`, `CMOVcc`, `CMPXCHG16B`, `SWAPGS`, `SYSCALL`/`SYSRET` where in scope) | Intel SDM Vol. 2A–2C entries; Vol. 1 mode/size rules; Vol. 3 system behavior | 64-bit-only vs compatibility forms, REX.W and byte-register constraints, exact width/mode vectors, documented exceptions |
| x87 | Load/store, integer and floating arithmetic, compare/status, stack-control, environment/control word, save/restore, transcendental/constants, pop forms and aliases | Intel SDM Vol. 2A–2C x87 entries and opcode tables | Stack operand order/implicit ST(0), memory widths, wait/no-wait aliases, exceptions in encoding/semantics scope |
| MMX and 3DNow! | All required MMX integer/move forms and 3DNow! opcode-suffix forms, aliases and feature gates | Intel SDM Vol. 2A–2C for MMX; AMD manuals for 3DNow! supplemental instruction details | Register/memory variants, mandatory prefixes, trailing opcode where applicable, generation/extension gate, negative vectors |
| SSE through SSE4.2 | SSE/SSE2/SSE3/SSSE3/SSE4.1/SSE4.2 instruction families and all required widths, directions, conversions, immediate forms and aliases | Intel SDM Vol. 2A–2C entries, opcode tables and mandatory-prefix descriptions | Legacy prefix/map/ModR/M/immediate, feature gate, register/memory cases, mode legality, exact-byte and rejection vectors |
| AVX | Required VEX.128/VEX.256 forms; VEX2/VEX3 eligibility; `W/L/pp/map/vvvv`, destructive/non-destructive variants and memory/register alternatives | Intel SDM Vol. 2A–2C AVX entries and VEX encoding tables | Each distinct VEX encoding candidate, reserved `vvvv`, `L/W/pp`, extended registers, feature/mode and byte vectors |
| VMX | VMXON/OFF, VMCALL, VMLAUNCH, VMRESUME, VMPTRLD/ST, VMCLEAR, VMREAD/VMWRITE, INVEPT, INVVPID and all other required forms | Intel SDM Vol. 2A–2C VMX entries; Vol. 3 VMX operation/privilege semantics | Feature and privilege metadata separated, fixed/register/memory operands, widths, mode and exact bytes |
| String and string-I/O cross-family audit | MOVS/STOS/LODS/SCAS/CMPS/INS/OUTS explicit and no-operand forms, suffix aliases, operand-size defaults, address-size variants, segment overrides, repeat combinations | Intel SDM Vol. 2A–2C entries plus REP/REPE/REPNE prefix entry in Vol. 2B; Vol. 1 address-size rules | Matrix row per mnemonic/form × mode × operand/address size × segment × repeat class; positive and negative bytes/diagnostics |

For every concrete checklist row, record: **mnemonic and alias; normalized operand signature and roles; encoding variant; earliest generation/feature; legal modes; opcode map/opcode; mandatory and legacy prefixes; ModR/M/fixed fields; immediate/displacement/fixup properties; reference file, SDM edition, volume, entry, and printed page; manifest key; exact-byte positive tests; negative tests; status and reviewer/date**. Use statuses `Not audited`, `Reference checked`, `Definition corrected/added`, `Coverage added`, `Vectors pass`, and `Complete`. A row is complete only at the final status with all earlier evidence linked. Record unsupported forms explicitly with rationale instead of omitting them.

## Phase 6 — Multi-Pass Layout Engine & Branch Relaxation

### Architecture-plan completion target

The architecture plan calls for instructions, data, alignment, and reservations to be represented as layout fragments with candidate encodings and fixups. Resolve labels, section offsets, alignment, and relative targets iteratively. Select legal short/near encodings until stable under a documented pass limit; recompute symbols and fixups after every size change. Diagnose range errors, invalid cross-section assumptions, unresolved absolute expressions, and convergence failures. Object writers are Phase 7; Phase 6 defines the interfaces and final layout information they can consume, not OMF/COFF emission.

### Verified implementation to preserve

- Ordered layout fragments are assigned to a named `SEGMENT` or an implicit `FLAT` section. Each section retains its own bytes and size; flat-image output concatenates section bytes in first-declaration order (no load addresses are inferred).
- The flat-image pass lays out labels, source-order constants, selected data and nested constant-count `DUP`, zero-filled `?`, ALIGN/EVEN, and supported instructions. Labels retain their owning section and section-relative offset.
- Direct-symbol JMP and supported Jcc forms begin with a short candidate and promote monotonically to a near candidate when needed. Each pass rebuilds section offsets and symbols and recalculates alignment; tests cover rel8 boundaries, a cascading promotion, and alignment-sensitive target offsets.
- Fatal layout/encoding/semantic errors return an empty result rather than partial bytes, sections, groups, or symbols. Tests cover duplicate labels and invalid declarations.
- `GROUP` records named section membership in `AssemblyResult` and each section; names are case-insensitive, members must be declared sections, and sections cannot occur twice in a group or belong to multiple groups. Groups do not assign addresses or combine section offsets.
- `PUBLIC`/`PRIVATE` bind defined local labels/constants; undefined names and conflicting visibility or external declarations are errors. `EXTERN`/`EXTRN` records unresolved external symbols with a bounded `name:type` declaration, `External` kind/binding, declared type, and `defined == false`; these symbols are not inserted into the label-address map.
- Flat output concatenates section bytes in first-declaration order while preserving per-section bytes and group metadata. External-reference relocation/fixup emission, broader MASM type grammar, group address semantics, and object writers remain outstanding.

### Phase 6 accepted-input and layout acceptance matrix

This matrix defines the contract to complete; it does not assert current support. For each row, record `Accepted`, `Rejected with diagnostic`, or `Not yet specified`, then add a test that asserts final bytes/offsets/symbols/fixups or diagnostic code and source location. Inputs not accepted by the current phase must fail explicitly rather than being silently omitted or emitted as successful partial output.

### Phase 6 semantic prerequisite contract

The parser's node kinds identify syntax categories, not proof of semantic support. The AST retains directive operands as strings. The assembler now handles the bounded section/group and visibility/external declaration subset listed above, but many recognized directives remain unsupported; they must receive explicit diagnostics rather than being silently skipped. The typed expression and generalized fixup APIs below remain target contracts, not descriptions of the current public C++ API.

#### Supported Phase 6 semantic input boundary

| Construct family | Phase 6 semantic/layout status | Required behavior |
|---|---|---|
| Labels and local references | Required | Define case-insensitive symbols with source location, owning section, and section-relative offset; support forward and backward references through layout passes |
| Absolute constants (`name EQU expr`, `name = expr`) | Required | Evaluate according to the constant rule below; distinguish absolute values from section-relative addresses; detect cycles, duplicate definitions, and invalid forward dependencies |
| Initialized data and supported `DUP` | Required | Produce sized data fragments and fixups for supported relocatable expressions; explicitly range-check absolute initializers |
| Alignment (`ALIGN`, `EVEN`) | Required | Recompute padding from current section offset after each candidate-size change; define target fill policy |
| Reservations/uninitialized data | Required | Preserve logical size and following offsets; flat-image materialization policy must be explicit, not inferred as initialized zero data |
| Named segments/sections and groups | Implemented subset | Ordered section identity, section-relative layout, group member metadata, case-insensitive member validation, and declaration-order flat concatenation; segment attributes, address assignment, and group relocation semantics remain |
| `PUBLIC`/`PRIVATE` and `EXTERN`/`EXTRN` declarations | Implemented subset | Public/private bind locally defined symbols; externals accept bounded `name:type` forms and remain unresolved metadata; broader syntax, relocation use, and object-file binding remain |
| `.MODEL`, `.DATA`, `.DATA?`, `.CONST`, `.CODE`, `ASSUME`, `OPTION` | Parse/semantic policy required | Implement only the subset explicitly defined as layout-affecting; otherwise accept as validated metadata or issue a precise unsupported-semantic diagnostic—never silently ignore an operand that changes layout |
| `PROC`/`ENDP`, `PROTO`, `INVOKE`, `LOCAL`, frame/unwind directives | Deferred beyond Phase 6 core | Parser recognition may remain, but procedure calling-convention expansion, stack layout, local allocation, and unwind semantics are not prerequisites for Phase 6 layout; diagnose if required to determine emitted size/relocations |
| `STRUCT`, `UNION`, `RECORD`, `TYPEDEF` and aggregate-typed declarations | Deferred beyond Phase 6 core | Parser recognition may remain; aggregate member offsets, type sizes, nesting, bit-field packing, and initializer semantics require a separately scoped type-layout milestone |
| Macros, conditional assembly, and preprocessing | Earlier frontend responsibility | Phase 6 consumes the resulting expanded, location-preserving `ParseResult`; it does not reevaluate macro/control-flow syntax |

#### Expression and reference rules

- Parse expressions into typed nodes before semantic evaluation; retain source spans and distinguish `Absolute(value)`, `SectionRelative(section, offset)`, `External(symbol, addend)`, and invalid/unresolved results. Do not overload an integer or `optional<int64_t>` to represent all four states.
- Absolute constant expressions may use the documented integer literal, unary, arithmetic, shift, and bitwise operators. Specify precedence, associativity, signedness/width, overflow behavior, and division/shift errors; reject unsupported operators rather than interpreting a prefix or partial expression.
- `EQU`/`=` constants are absolute and source-order-defined for the Phase 6 core: references must resolve to previously defined absolute constants. Forward constant references and references to labels are diagnosed. Under this rule cycles cannot be introduced; if a future contract permits forward constants, it must add dependency-graph cycle detection and tests. This conservative rule avoids coupling constant evaluation to unstable layout.
- Label references carry section identity and are not immediately folded to absolute values. Same-section relative expressions can be resolved after layout; cross-section differences and absolute addresses are invalid unless a documented target/address model makes them meaningful. External references remain unresolved fixup targets.
- Numeric branch targets and symbolic branch targets are distinct: a literal target is interpreted under an explicit address/offset rule, while a label target produces a PC-relative candidate/fixup. Do not treat an undefined symbol as a numeric expression or a zero-valued symbol.
- Every use site retains its source location. Duplicate names, kind conflicts, invalid casts/widths, arithmetic overflow, unresolved references, illegal cross-section operations, and out-of-range final values produce deterministic diagnostics; failed semantic/layout results expose no success-shaped partial bytes/symbols/fixups.

#### Symbol and section model

Use a case-insensitive canonical name for lookup while preserving original spelling and definition/reference locations for diagnostics and output. The current result model provides `Label`, `Constant`, and `External` kinds; bindings are `Local`, `Public`, `Private`, and `External`, with section-relative offset or absolute value, declared external type, and definition state. Procedure/type/member kinds remain deferred. Duplicate definitions are errors; repeated compatible external declarations with the same type merge, while type disagreement, local definition conflicts, visibility conflicts, and external/public conflicts diagnose. Group names share the global name space and cannot collide with symbols.

Sections are ordered layout containers with stable name, optional group membership, fragments, and final size. Current group support validates membership and records metadata but does not implement segment classes/attributes, alignment declarations, or group address semantics. Fragment offsets remain section-relative. A group does not collapse section offsets. Flat output concatenates section byte payloads in first-declaration order; these file offsets are not link-time virtual addresses. Cross-section reference/fixup policy remains an explicit validation target.

#### Proposed fragment and fixup API responsibilities

Names below describe responsibilities, not existing C++ declarations. Prefer typed records and stable IDs over raw strings/maps; implementation may choose concrete names while preserving these invariants.

| API concept | Required fields/responsibility | Invariant |
|---|---|---|
| `Expression` / `EvaluatedValue` | Parsed expression tree and typed absolute/section-relative/external result; source span | Evaluation never loses relocation identity or converts failure to zero |
| `Symbol` / `SymbolTable` | Canonical and original name, kind, binding, definition state, source locations, section-relative offset or absolute value, optional declared type | One canonical definition per name; lookup and diagnostics deterministic |
| `Section` / `SectionId` | Stable identity, name/class, ordering, alignment/attributes, group membership, fragment IDs, final size | Offsets are relative to one section until an explicit address assignment stage |
| `LayoutFragment` | Stable ID, kind, section, source location, minimum/current/selected size, ordered encoding candidates, expression dependencies | Every emitted or reserved byte is accounted for by exactly one fragment |
| `EncodingCandidate` | Candidate bytes/size or encoder recipe, legality predicate, range constraints, fixup templates, selection rank | Candidate legality is rechecked against final symbols and mode; selection is deterministic |
| `Fixup` | Section/fragment/field offset, kind, width, target symbol/expression, addend, PC-relative base, signed/range rule, source location | Fixup field bounds lie within fragment; resolved and unresolved states are explicit |
| `LayoutResult` / `AssemblyResult` | Ordered section results, final symbols, selected candidates, bytes per emitted target, unresolved/resolved fixups, diagnostics/status | Success includes only converged final state; failure contains diagnostics but no stale prior-pass layout |
| `LayoutEngine` | Semantic validation, section ordering, iterative offset/symbol/fixup recomputation, candidate promotion, convergence limit | Every size change invalidates/recomputes all dependent offsets, alignments, symbols, and fixups |

Separate responsibilities: parser builds syntax and source provenance; semantic analysis validates declarations, expressions, and symbol kinds; layout computes section-relative offsets and selects candidates; target emission chooses flat-image materialization. Keep final fixup and section records available to Phase 7's shared `ObjectModule`, but Phase 6 must not write OMF/COFF records.

| Input/layout class | Required Phase 6 representation and behavior | Acceptance evidence |
|---|---|---|
| Labels and local references | Label fragment/symbol with stable section-relative location; resolve forward/backward references on final layout | Symbol value/section/location assertions and byte-exact references |
| Constants and integer expressions | Distinguish absolute constants from relocatable/layout-dependent expressions; specify forward-constant policy and checked arithmetic | Precedence, forward-reference, overflow, divide-by-zero, unresolved-expression and duplicate-symbol tests |
| Instructions without fixups | Instruction fragment with candidate encodings and selected final size | Exact bytes and final offset checks across accepted operand/mode forms |
| Direct relative branches | Candidate short/near encodings with range, PC-relative base, mode, and target-section rules | Forward/backward exact boundaries, near range/overflow, selected alias/mode cases |
| CALL, LOOP, JCXZ/JECXZ/JRCXZ, numeric and indirect branches | Explicit per-family support/rejection and no accidental JMP-relaxation assumption | Each accepted case has encoding/fixup and range tests; each unsupported case has diagnostic test |
| Data directives and initialized data | Data fragments with element width, initializer expressions, source order, and any relocation/fixup records | Exact bytes, width/range behavior, forward/local/external reference outcomes |
| Reservations and uninitialized data | Reservation fragment with logical size and explicit flat-image/object-target policy | Size and following-label offsets; output policy and unsupported-target diagnostics |
| `DUP`, nested `DUP`, and typed data | Fragment expansion/size rules with count and element-size checks; document supported initializer forms | Nested count/size boundaries, exact bytes, uninitialized zero-fill policy and rejection cases |
| `ALIGN`/`EVEN` and padding | Alignment fragment whose size is recomputed after every preceding size change; define fill policy by target | Boundary offsets/bytes, interaction with branch promotion, invalid alignment diagnostics |
| Sections/segments and groups | Section identity, class/group relationship, section-relative offsets, alignment, and address assignment policy; flat output concatenates sections in declaration order when load addresses are absent | Multi-section symbols, per-section bytes, flat concatenation order, group/alignment results, legal/illegal cross-section references |
| External/public/declaration symbols | Binding and visibility distinct from local labels/constants; unresolved externals represented for later emitters | Internal/external symbol records, duplicate/conflict cases, unresolved policy and source locations |
| Relocatable data/instruction expressions | Fixup records with target, section, offset, kind, width, addend, PC-relative base, and range constraints | Assert complete fixup contents, addends, range rejection, and no fabricated absolute bytes |
| Cascading relaxation | Promotions cause all later offsets, alignments, symbols, candidates, and fixups to be recomputed | Multi-branch cascade test with final bytes, offsets and stable second run |
| Convergence/pass limit | Document monotonicity or candidate selection strategy, pass limit, and failure behavior | Constructed limit/non-convergence test; deterministic diagnostics; no stale results |
| Error atomicity | Any fatal parse/semantic/layout/fixup error yields no success-shaped partial output/result | Assert empty/invalid output state, preserved diagnostics, no stale symbols/fixups |
| Deterministic reassembly | Same source, target options, and symbols produce identical selected encodings, layout, fixups, diagnostics ordering where defined, and bytes | Assemble twice in fresh state and compare all observable result fields |

For each matrix row, record the accepted syntax subset, AST/node kinds, fragment type, symbol/reference dependencies, section and offset rules, candidate sizes, fixup format, range policy, expected final observable result, diagnostic behavior, and test name. This keeps Phase 6 acceptance tied to actual front-end constructs without assuming every parsed directive already has layout semantics.

### Work remaining

1. **Implement the bounded declaration contract.** Give labels/constants, data, alignment/reservations, named sections/groups, and public/external symbols explicit semantic behavior; issue source-located unsupported-semantic diagnostics for deferred constructs that reach layout.
2. **Implement typed expression and reference evaluation.** Enforce the absolute/section-relative/external distinction, source-order absolute-constant policy, overflow/cycle/unresolved diagnostics, and same-section/cross-section rules described above.
3. **Define explicit layout fragments and candidate encodings.** Represent instruction, data, alignment, reservation, and other supported layout items uniformly. Store candidate sizes, selected encoding, source location, section identity, and fixups rather than relying on a narrow `LayoutItem` with one relative-size field. Specify pass order and a documented maximum iteration policy.
4. **Generalize beyond one flat image.** Model sections/segments, groups, section-relative offsets, classes, and alignment rules. Define which relative references are valid within/across sections and diagnose invalid assumptions. Keep flat-binary assembly as one supported layout/emission target without making it the only layout model.
5. **Add explicit fixup/relocation records.** Record symbol/reference, section, offset, relocation kind/width, addend, PC-relative base, and range/encoding constraints in `AssemblyResult` or its successor. Support relocatable data and instruction expressions required by the accepted syntax. Preserve these records for later object writers, but do not implement OMF/COFF writers in Phase 6.
6. **Specify and implement branch-family selection.** Establish legal candidate sizes and range rules for accepted JMP/Jcc aliases and target modes. Decide and document behavior for CALL, LOOP, JCXZ/JECXZ/JRCXZ, numeric targets, and indirect branches; do not silently apply JMP relaxation rules to unrelated forms. Emit source-located diagnostics for out-of-range or unsupported cases.
7. **Make iterative layout stable and deterministic.** Recalculate all affected offsets, alignment, symbols, candidates, and fixups after promotions. Define termination and failure behavior under the pass limit. Avoid stale symbols between passes and ensure identical inputs/options produce identical final layout, fixups, and bytes.
8. **Make failure output atomic.** On parse/semantic/layout/fixup errors, return diagnostics and no success-shaped partial image or stale symbol/fixup result. Report unresolved symbols, invalid section relationships, overflow, out-of-range branches, and non-convergence at useful source locations.
9. **Add required layout regression tests.** Cover forward/backward references, exact short/near boundaries and overflow, interacting branches and cascaded promotions, alignment changes at boundaries, multiple sections and cross-section diagnostics, fixup contents/addends, unresolved/duplicate symbols, invalid expressions, pass-limit failure, and deterministic repeated assembly. Assert final offsets and bytes as well as diagnostic codes/locations.

### Phase 6 acceptance checklist

Phase 6 is complete only when all of the following are true:

- The fragment, candidate-encoding, symbol, section, and fixup models are explicit, documented, and consumed consistently by layout.
- Layout resolves labels, supported expressions, alignment, relative targets, and declared section/group relationships across all accepted input classes.
- Relaxation accounts for cascaded size changes, terminates deterministically under a documented pass limit, and recomputes final symbols/fixups after convergence.
- Range, unresolved-symbol, cross-section, overflow, and convergence failures are diagnosed with source locations and do not leave partial success output.
- Tests cover the architecture-plan boundary, cascade, alignment, forward/backward, failure, and deterministic-repeat cases.
- The Phase 6 result exposes stable final layout and relocation/fixup information for Phase 7 without implementing object writers prematurely.

## Dependency-ordered completion sequence

1. `Completed` Establish a traceable Phase 5 ISA/form checklist and Phase 6 input/layout acceptance matrix from the architecture plan and authoritative instruction references.
2. `Completed?` Close Phase 6 semantic prerequisites: define supported declarations, expression/reference rules, symbols, section model, and fragment/fixup APIs.
3. `Completed` Implement generalized deterministic layout and branch candidate relaxation; add diagnostics and tests for cascades, boundaries, and failure atomicity.
4. Expand Phase 5 in auditable family batches, updating the source definition, independent manifest, encoding vectors, and reference notes together.
5. Complete string/address-size/repeat/alias matrices and fill remaining legacy, x64, x87, multimedia, and VMX requirements.
6. Run targeted generator/checker/tests and then full JWasm2 build, full test suite, strict coverage, and repeated-assembly checks. Update this roadmap from verified results.

## Validation commands and evidence policy

Use the JWasm2-local generator freshness check, strict coverage checker, Python checker tests, targeted JWasm2Test build, and complete JWasm2 C++ suite after each batch. Record exact totals and failures only after successful runs. These are necessary regression gates, not substitutes for Intel-reference verification or Phase 5/6 acceptance checklists. Preserve C++20, `/W4`, `/permissive-`, configured output/intermediate directories, and project isolation.
