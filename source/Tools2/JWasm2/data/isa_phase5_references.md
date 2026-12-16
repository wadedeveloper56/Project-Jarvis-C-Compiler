# Phase 5 ISA reference notes

## Requirement inventory artifact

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
