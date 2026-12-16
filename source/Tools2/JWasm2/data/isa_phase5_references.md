# Phase 5 ISA reference notes

## Requirement inventory artifact

## Manual-derived base-core candidate slice

The review-only Intel SDM base-core slice currently records 483 candidates across 68 mnemonics, including the condition-code rows under Jcc and the LOOP/LOOPcc table. Jcc rows preserve each printed mnemonic and rel8/rel16/rel32 variants; JCXZ, JECXZ, and JRCXZ remain distinct rows with their SDM mode-availability values. LOOP, LOOPE, and LOOPNE are captured as rel8 forms. No condition-code aliases are inferred by the extractor. Control-transfer candidates also include CALL/JMP relative, indirect near, and far forms plus RET near/far and immediate forms. The extraction retains SDM `N.S.` and `Inv.` availability tokens, though full column interpretation remains for manual audit. All remain unreviewed candidates; mode legality, generation, and agreed-scope inclusion still require manual verification. The count is diagnostic only and does not imply exhaustive base-x86 coverage.

`data/isa_requirement_inventory.json` is the durable, generated working register for Phase 5 requirements. Each source-derived record identifies one operand signature, encoding variant, and execution mode, and carries generation/features, source location, alias links (when declared in `data/isa_coverage.json`), status/reason, manual-audit citation state, and named test evidence. IDs are stable hashes of the requirement identity. `mode_basis` distinguishes explicit modes from the generator's legacy source-row defaults; defaults are provisional until checked against the manuals.

Regenerate with `python tools/build_isa_inventory.py`; check freshness with `python tools/build_isa_inventory.py --check`; run its tests as part of `python -m unittest discover -s tools -p "test_*.py"` from the JWasm2 root. Do not edit the generated JSON by hand.

**Coverage limitation:** this is a source-derived baseline, not the complete manual-derived ISA requirement list. Requirements absent from `data/x86_isa.def` have no record yet, most records still require entry-level primary-manual citations, and the curated alias manifest is not an exhaustive alias audit. The artifact deliberately has `complete_manual_inventory: false`; neither its row count nor mnemonic count is a Phase 5 completion measure. Add missing manual-derived forms as first-class entries before changing that flag. A citation being recorded is not an audit; `audit_status` is separate from implementation/test `status`.

`status` describes implementation/test state (`implemented`, `tested`, or a deliberately unsupported requirement), while `audit_status` records whether the primary-manual metadata has been independently reviewed (`not audited`/`audited`). The top-level `not audited` and `audited` status values remain available for manual-derived requirements not yet reconciled with implementation. A `tested` record must name exact-form/mode evidence; family-level tests must not be generalized to untested variants.

## Batch P5-K3D-RECIP-01 — 3DNow! reciprocal and square-root refinement

| Form | Operand signature | Feature | 0F 0F suffix |
|---|---|---|---:|
| `pfrcp` | `mm:64,rm:64` | `K3D` | `96` |
| `pfrcpit1` | `mm:64,rm:64` | `K3D` | `A6` |
| `pfrcpit2` | `mm:64,rm:64` | `K3D` | `B6` |
| `pfrsqrt` | `mm:64,rm:64` | `K3D` | `97` |
| `pfrsqit1` | `mm:64,rm:64` | `K3D` | `A7` |
| `pfrsqit2` | `mm:64,rm:64` | `K3D` | `B7` |

**Reference:** AMD, *AMD64 Architecture Programmer's Manual, Volume 5: 64-Bit Media and x87 Floating-Point Instructions*, publication 26569, Rev. 3.13 (May 2013). The instruction-reference entries are PFRCP pp. 115–117, PFRCPIT1 pp. 118–120, PFRCPIT2 pp. 121–123, PFRSQIT1 pp. 124–126, and PFRSQRT pp. 127–129 (printed page numbers). These entries document the MMX register/memory operands and trailing opcode selectors; use AMD APM Vol. 4, publication 26568, for the extension-level opcode encoding description. This batch deliberately records these forms as `K3D`; it does not infer a CPU-generation gate from the extension name.

**Independent evidence:** `data/x86_isa.def` contains one definition per form; `data/isa_coverage.json` independently requires each operand/feature signature. `JWasm2Test/Phase3Tests.cpp`, `EncoderCoversThreeDNowReciprocalAndSquareRootVectors`, checks exact register (`0F 0F C1 suffix`) and memory (`0F 0F 00 suffix`) bytes for every form. The same test suite checks rejection with K3D disabled.

**Audit boundary:** This batch covers only these six reciprocal and square-root approximation/refinement forms. Other 3DNow! operations, mode/CPU legality, and any alias behavior remain separate audit items; the batch is not evidence that the full extension is complete.

## Manual availability — Intel SDM Volume 3

`C:\projects\OSDev\Project-Jarvis-C-Compiler\manuals\325384-sdm-vol-3abcd.pdf` is available locally as Intel *64 and IA-32 Architectures Software Developer's Manual, Volume 3 (3A/3B/3C/3D)*. Use this system-programming volume to audit VMX/system instruction privilege, VMX operation and state-dependent behavior. Exact claims still require recording the applicable volume section and page after consulting the PDF; its presence alone is not evidence that an instruction form or runtime semantic has been audited.

## Batch P5-STRING-ADDR-REP-01 — string address-size and repeat matrices

The explicit string forms exercised are `MOVS`, `STOS`, `LODS`, `SCAS`, `CMPS`, `INS`, and `OUTS`. In 32-bit mode, 16-bit index registers require the `67h` address-size override; in 64-bit mode, 32-bit index registers require `67h`; in 16-bit mode, 32-bit index registers require both `66h` for dword element size and `67h` for address size. The exact-byte vectors cover all seven families for each of those override classes. Segment success cases cover the permitted source overrides and explicit ES destinations; negative cases check non-ES fixed destinations and the ES-fixed second CMPS source. CMPS and SCAS repeat aliases are checked as `F3` for REP/REPE/REPZ and `F2` for REPNE/REPNZ. Existing negative vectors cover mismatched element sizes/address sizes, missing explicit element-size qualifiers, and inapplicable repeat aliases.

**Reference:** Intel, *Intel 64 and IA-32 Architectures Software Developer's Manual, Volume 2B*, instruction entries CMPS (printed p. 3-171), INS (3-451), LODS (3-539), MOVS (4-107), OUTS (4-176), SCAS (4-592), and STOS (4-648); REP prefix entry (4-549). Prefix and mode-specific behavior must be interpreted with the instruction-operation/description sections in those entries. Local Volume 3 is not required for this string-encoding batch.

**Independent evidence:** exact encoding and rejection vectors are in `JWasm2Test/Phase3Tests.cpp`, tests `EncoderCoversStringAddressOverridesAndRepeatAliases`, `EncoderCoversExplicitMovsMemoryOperands`, `EncoderCoversExplicitStosMemoryOperand`, `EncoderCoversExplicitLodsAndScasMemoryOperands`, and `EncoderCoversExplicitCmpsInsAndOutsMemoryOperands`. This batch audits the listed operand, address-override, and repeat-alias combinations only; it is not evidence of exhaustive string-instruction or full ISA coverage.

## Batch P5-K3D-CORE-02 — remaining declared 3DNow! forms

The 15 additional declared forms are `pfadd`, `pfsub`, `pfsubr`, `pfmul`, `pfmin`, `pfmax`, `pfcmpge`, `pfcmpgt`, `pfcmpeq`, `pf2id`, `pf2iw`, `pfnacc`, `pfacc`, `pswapd`, and `pavgusb`. AMD APM Vol. 5, publication 26569 Rev. 3.13 (May 2013), instruction-reference pages: PAVGUSB 70–71; PF2ID 88–89; PF2IW 90–91; PFCMPEQ 96–97; PFCMPGE 98–99; PFCMPGT 100–101; PFMAX 103–104; PFMIN 105–106; PFMUL 107–108; PFACC 92–93; PFADD 94–95; PFNACC 109–111; PFSUB 130–131; PFSUBR 132–133; PSWAPD 200–202 (printed pages). The reference identifies the 64-bit MMX register/memory operands. The source definitions carry each trailing selector in `data/x86_isa.def`.

**Independent evidence:** `data/isa_coverage.json`, family `mmx-3dnow`, requires the forms; `JWasm2Test/Phase3Tests.cpp`, `EncoderCoversThreeDNowInstructionVectors`, checks register and memory exact-byte forms for every declared K3D selector. Together with `P5-K3D-RECIP-01`, this covers all K3D rows currently declared in the seed, not all 3DNow! instructions documented by AMD. In particular, broader extension-completeness and CPU-generation/feature-gating claims remain outside this batch.

## Manual-derived catalog schema

`data/isa_manual_requirements.json` is the authoritative input catalog for the agreed Phase 5 scope. Unlike `isa_coverage.json`, it must include documented requirements even when no corresponding `x86_isa.def` row exists. The generated `isa_requirement_inventory.json` reconciles this catalog with implementation and named test evidence; do not edit the generated inventory directly.

Each catalog requirement represents one instruction-table row: mnemonic, operand signature, encoding variant, mode support, feature requirement, and citation. Encode each operand/addressing alternative and each distinct opcode/prefix/ModR/M/VEX form as a separate requirement. Keep the table's exact syntax and encoding text so a normalization error cannot erase the primary evidence. The inventory builder may add normalized fields only when they are derivable and verified. Required fields are:

- `category`: one of the explicitly scoped ISA categories.
- `mnemonic`, `operand_signature`, and `encoding_variant`: mnemonic and exact operand/encoding notation from the manual's instruction table. Do not combine distinct rows into one record.
- `mode_support` and `mode_column`: preserve the table's exact support notation and the heading that defines its mode columns; do not silently map it to 16/32/64-bit modes.
- `required_feature`, `earliest_generation`, and `generation_status`: record the manual's feature flag; use a null generation and an explicit pending status rather than guessing when first-generation availability is not established.
- `aliases`: documented equivalent mnemonic spellings for this exact form; use an empty array when none is established.
- `manual_citation`: catalogued manual ID, volume, instruction entry, and printed page locator. Citations are locators, not audit status.
- `audit_status` and `audit_note`: `not audited` until the locator and every recorded form/availability field have been checked against the cited primary manual.

The catalog header records the bounded scope, manual edition/file metadata, and `complete_manual_inventory: false`. `tools/build_manual_simd_candidates.py` generates Intel SDM SSE-through-SSE4.2, AVX VEX, VMX, base-core, and AMD64-mode candidates, plus AMD APM Volume 5 MMX/3DNow!/related SIMD and x87 rows. The AMD media pass found 73 rows (20 3DNow!, 45 MMX, 6 SSE2, and 2 SSE); the x87 pass found 138 rows across 80 mnemonics. The Intel VMX pass found 17 table rows across 13 mnemonics. The base-core candidate slice currently contains 294 rows across ADD, ADC, CMP, SUB, MOV, AND, OR, XOR, TEST, NEG, NOT, RCL, RCR, ROL, ROR, SAL, SAR, SHL, SHR, SHLD, and SHRD. The shift/rotate slice preserves 1/CL/imm8 count encodings and REX.W variants; SAL/SHL and SAR/SHR are recorded as alias pairs, while RCL/RCR and ROL/ROR remain distinct operations. These rows remain unaudited candidates; extraction can miss wrapped/continued rows and is not exhaustive family coverage. Each base-core row remains marked `scope_status: candidate; verify 8086-through-Pentium-Pro inclusion`. The AMD64 pass selects SDM encoding rows with explicit REX.W or an explicit 64-bit/Compat-Legacy mode contrast, excluding rows with recognized separate extension feature flags; its candidates retain the raw encoding and row context but still require manual verification. Intel general instruction tables do not consistently establish earliest generation, so base-core and AMD64 rows are not yet confirmed members of the agreed scope. All extracted forms remain unreviewed candidates, not a complete Phase 5 enumeration. Bookmark/table extraction is a review aid, not proof that every row or family entry was found. Generic Intel `reg`/`mem` forms can retain unspecified widths (`null`). Mode legality and earliest generation remain unresolved where not explicitly represented in the extracted tables. `audit_status` stays `not audited` until independent review. Implementation and exact-form testing remain separate derived states in the generated inventory. Keep manual descriptions concise and factual; do not copy explanatory prose from the manuals.

### In-scope local references

- Intel SDM combined edition `325462-093`: Volume 1 for feature/mode context, Volumes 2A–2D for instruction forms and encoding, and Volume 3A–3D for system/VMX applicability. Use the combined edition as the canonical Intel citation source rather than mixing pagination from the older standalone Volume 2A–2C PDFs.
- AMD APM Volume 1 (`24592`, Rev. 3.25), Volume 2 (`24593`, Rev. 3.46), and Volume 3 (`24594`, Rev. 3.39) for AMD64 architecture, instruction definitions, and mode/feature context.
- AMD APM Volume 4 (`26568`, Rev. 3.11) and Volume 5 (`26569`, Rev. 3.13) for the applicable 128-/256-bit media, 3DNow!, MMX, and x87 instruction entries not fully represented by the newer general-purpose volume.

All cited PDFs are staged under `references/`. Record their exact local filename and printed volume/page locator in each requirement. Intel/AMD duplicate definitions should be linked as corroborating citations or aliases, not counted as separate requirements unless their encodings or applicability differ.
