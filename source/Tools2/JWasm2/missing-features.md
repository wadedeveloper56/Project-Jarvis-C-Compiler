# JWasm2 Phase 5 and Phase 6 Missing Features

This is a current-state gap inventory against the Phase 5 scope in `agent mode prompts.md`. It is not a complete ISA checklist or a claim that the existing catalog is invalid. The seed currently has 749 instruction forms across 319 mnemonics; coverage is selective. Catalog presence means a row exists, not that every operand variant, CPU mode, alias, or encoding has been exhaustively verified.

## Highest-priority gaps

### Base x86: 8086 through Pentium Pro

- The catalog is not a complete instruction inventory for any of the requested processor generations. Many forms and variants remain absent; the existing rows cover common ALU, data movement, control flow, and selected system operations only.
- Common absent instruction families include the full string and string-I/O variants and size/address forms, broader conditional and loop control-flow cases, far calls/jumps/returns, additional stack and flag operations, x87, and generation-specific system instructions.
- Several existing mnemonics have incomplete operand-size, direction, immediate, memory, or mode variants. A mnemonic lookup hit must not be interpreted as complete instruction support.
- CPU-feature metadata includes generation flags, but full instruction-by-instruction availability and privilege/CPU-directive gating have not been comprehensively audited against 8086, 80186, 80286, 80386, 80486, Pentium, and Pentium Pro behavior.
- This batch adds the previously absent 286 near rel16 aliases JNG/JNGE/JNL/JNLE. Generation gating is tested with a disabled 686 CMOV form. This does not complete the base-generation catalog or its full legality audit.

### x87

- Current x87 coverage is a small subset: FLD/FST/FSTP, selected arithmetic, FXCH, and a few unary/constants, plus FISTTP. The x87 instruction set remains substantially incomplete.
- Missing groups include integer load/store and arithmetic, compare/test and status-word operations, stack-control operations (for example FINCSTP/FDECSTP/FFREE), environment/control-word and save/restore forms, transcendental instructions, and many constants and pop variants.
- Existing arithmetic rows and byte tests cover selected ST(0)/ST(i) and memory encodings only. Other implicit-stack, reverse-direction, pop, fixed-ModR/M, and operand-order forms need explicit modeling and exact-byte tests.
- This batch adds FILD m16/m32/m64, verifies FILD m16/m32 bytes, and fixes generic operand-size-prefix inference so fixed-width x87 memory operands do not receive an incorrect 66 prefix. FILD m64 and the broader integer load/store/arithmetic, compare, control-word, environment, transcendental, and pop families remain to be completed and audited.

### x86-64 / ML64

- The x64 subset is partial rather than full ML64. Present rows cover selected 64-bit GPR variants, MOVSXD/CDQE/CQO, selected CMOVcc, CMPXCHG16B, SWAPGS, SYSCALL/SYSRET and related forms, but do not constitute a complete x64 catalog.
- Audit/add missing 64-bit variants, legal operand restrictions, x64-only system instructions, and mode-specific legacy behavior. Validate aliases and feature/privilege constraints as well as opcode bytes.
- The encoder now parses R8W-R15W and rejects extended GPR operands outside 64-bit mode; exact MOV R8W,R9W bytes are covered. This closes a register-name/legality gap, not all x64 width and mode constraints.

### SIMD, MMX, 3DNow!, SSE through SSE4.2, and AVX

- Current MMX/3DNow! and SSE-family coverage is selective. Numerous packed integer and floating-point instructions, scalar variants, conversion/move forms, shuffle/compare operations, and opcode/operand variants are absent.
- AVX coverage is still limited to a small selection of VEX mnemonics. This batch adds VADDSS, VADDSD, and VSUBPD VEX.128/VEX.256 forms; the requested floating-point and integer catalog and many width/operand variants remain absent.
- VEX tests now exercise F3/F2/66 `pp` values, L=0/1, extended XMM destination encoding, extended memory-base encoding, 128-bit memory operands, and 32-bit AVX encoding. Maps beyond 0F, W variations, broader non-destructive `vvvv` placement, and complete form constraints still need comprehensive verification.
- Scalar VEX register-source matching now accepts XMM operands while scalar memory sources retain their declared width constraint; exact tests cover VADDSS/VADDSD register sources and reject an incorrect memory width.
- 3DNow! has selected `0F 0F` forms and an imm8 suffix mechanism; the full K3D mnemonic and operand catalog is not present or exhaustively tested.
- Verify exact feature-generation labels and mandatory prefixes for every SIMD form; the presence of SSE/SSE2/SSE3/SSSE3/SSE4.x feature tags does not imply full family coverage.
- This batch adds MMX PADDW and PSUBB, SSE2 XMM PADDW, and scalar SSE SUBSS/SUBSD, with byte-level tests, disabled-feature rejection, and invalid-width rejection. MMX/SSE packed word/byte variants and the broader SSE conversion, move, shuffle, compare, and arithmetic inventory remain incomplete.

### Intel VMX

- The table includes the requested core names (VMXON/OFF, VMCALL, VMLAUNCH, VMRESUME, VMPTRLD/ST, VMCLEAR, VMREAD/WRITE, INVEPT, INVVPID), but this is not a complete VMX/virtualization instruction catalog.
- This batch adds separate 32-bit and 64-bit metadata forms for VMXON, VMPTRLD, VMPTRST, VMCLEAR, VMREAD, VMWRITE, INVEPT, and INVVPID. The 64-bit forms require X64; VMREAD/VMWRITE and invalidation forms use REX.W where required. Exact tests cover VMREAD/VMWRITE byte encodings in both widths, 32-bit VMXON/VMREAD, and rejection of qword VMXON in 32-bit mode.
- VMX feature-disable rejection is tested, but `PRIV` remains an enabled-feature gate only: this encoder does not inspect execution CPL, VMX operation state, or privileged runtime legality. VMX forms and operand/memory constraints remain incompletely audited; additional supported forms require exact-byte tests and authoritative verification.

## Encoder and verification gaps affecting Phase 5

- `OperandKind` and encoder matching cover common GPR, memory, SIMD, control/debug, and x87 stack operands, but do not model every x86 operand class or every encoding-specific constraint. New instruction families may require metadata beyond the current generic RegRm, opcode-extension, opcode-register, fixed-ModR/M, and VEX paths.
- The current `RegRm` emitter makes assumptions about which operand belongs in the ModR/M reg and r/m fields. Special operand order, implicit operands, fixed fields, opcode-embedded registers, and multi-byte opcode forms need family-specific tests and, where required, explicit metadata/emitter support.
- Exact-byte tests cover representative instruction groups, not each catalog row. Add table-driven or generated coverage to verify form selection, bytes, aliases, CPU availability, and invalid operand rejection across all rows.
- Differential verification against `ml.exe`/`ml64.exe` and `dumpbin /all` remains incomplete for Phase 5: existing tests do not establish exhaustive equivalence for instruction encodings or aliases.

## Suggested completion order

1. Establish and expand the independently maintained ISA coverage inventory. A first measurable baseline now exists in `data/isa_coverage.json`, checked by `tools/coverage_check.py`. It currently specifies 54 required forms across seven family groups and checks 12 alias-form equivalences; all 54 requirements pass against the current seed. This is a representative baseline only, not a complete generation-by-generation ISA inventory. Continue expanding it to enumerate all required forms, operand variants, and aliases before considering this step fully complete.
2. Partially close base x86 and x64 form gaps: this batch adds four Jcc rel16 aliases, fixes extended word-GPR parsing and non-x64 rejection, tests disabled-generation behavior and rel8 boundaries, and expands the curated inventory. Validation passes (58/58 required forms, 12 alias checks, 28 JWasm2 tests); broad form closure, comprehensive CPU/mode legality, and all encoding boundaries remain outstanding.
3. Partially expand x87 and MMX/3DNow!/SSE-family coverage. This batch adds three FILD forms, MMX PADDW/PSUBB, SSE2 PADDW, and SSE/SSE2 SUBSS/SUBSD. The inventory now reports 65/65 required forms covered (12 alias checks); this remains a curated, non-exhaustive baseline, and broad family expansion and authoritative/differential verification are outstanding.
4. Partially expand AVX coverage: VADDSS/VADDSD and VSUBPD VEX.128/VEX.256 forms were added, and tests cover scalar prefixes, vector length, extended registers/bases, memory, and 32-bit mode. Validation passes (69/69 required forms, 12 alias checks, 31 JWasm2 tests). This is not exhaustive AVX coverage; remaining forms, maps, W variants, and VEX constraints require further audit and differential verification.
5. Partially expand VMX forms: this batch adds explicit 32-/64-bit variants for VMX pointer operations, VMREAD/VMWRITE, INVEPT, and INVVPID, and tests byte encodings, mode-width rejection, and disabled VMX. The coverage manifest includes these variants, and strict coverage passes (80/80 forms, 12 alias checks); all 32 JWasm2 tests and 4 coverage-checker tests pass. Full VMX catalog coverage and runtime privilege/VMX-state validation remain outstanding.
6. Run comprehensive byte-level and differential verification; report any unsupported cases explicitly rather than treating mnemonic presence as completion.

### Coverage inventory usage

- Run `python tools/coverage_check.py` from the JWasm2 project directory to report required/covered forms and alias equivalence issues.
- Run `python tools/coverage_check.py --strict` to fail when the current seed misses any manifest requirement.
- Run `python tools/test_coverage_check.py` to test detection of missing forms and mismatched aliases.
- The checker reports manifest compliance only. A zero-gap result does not mean full ISA coverage until the manifest itself is exhaustive.

## Scope note

Phase 5 is specifically the ISA-catalog and encoding-coverage phase. Broader assembler requirements such as complete MASM directive support, multi-pass branch relaxation, OMF/COFF emission, map files, and end-to-end output comparison belong to other phases, though they can affect full-project completeness.

## Phase 6: Multi-pass assembly and branch relaxation

Phase 6 is partially implemented as a flat `Assembler` API over `ParseResult`. It currently supports flat labels, integer/string initializers for basic data directives, `ALIGN`/`EVEN` padding, direct symbol `JMP`/supported `Jcc` relaxation, and final flat byte output. Tests cover forward JMP promotion to rel16/rel32, forward JZ promotion to rel32, a short backward JMP, alignment padding, and an undefined branch label. This is not a complete Phase 6 assembler pipeline.

### Missing or incomplete

- The command-line driver does not read and parse input files into `Assembler`, invoke assembly, or write the resulting bytes to an output file. The API is testable directly but is not an end-to-end assembler path.
- Layout is flat and single-image only. Segment/section selection, per-section offsets, groups, section alignment, and independent section buffers are not implemented.
- Structure and union member layout, record bit-field layout, `DUP`, typed/uninitialized data, and general constant-expression evaluation are not implemented by the flat assembler. Data initialization is limited to integer and quoted-string values for its recognized basic directives.
- Symbol handling is limited to labels resolved within the flat input. External/public symbol semantics, relocatable references, fixup records, relocation entries, and unresolved external symbols are not represented in `AssemblyResult`.
- Branch relaxation is limited to direct symbol `JMP` and supported conditional `Jcc` forms. Indirect branches, `CALL`, `LOOP`/`LOOPE`/`LOOPNE`, `JCXZ`/`JECXZ`/`JRCXZ`, explicit numeric displacements, and other relaxable transfers are not handled by the relaxer.
- Near-branch catalog coverage is incomplete by mode and condition alias. The four missing JNG/JNGE/JNL/JNLE rel16 catalog rows have been added. Direct short-JMP displacement boundary tests now cover the inclusive -128/+127 relative range and rejection immediately outside it; rel16/rel32 coverage and branch-relaxation interactions remain to be audited for every supported transfer.
- The relaxation loop does not provide complete phase/layout diagnostics or comprehensive convergence tests for multiple interacting branches and alignment changes. Add cases for exact rel8 limits, out-of-range near branches, forward/backward mixed branches, and alignment-induced size changes.
- The requested pass-1 symbol/constant and struct/record evaluation, section assignment, pass-2 fixup/relocation generation, and object-writer integration remain outstanding.

### Recommended follow-up

1. Define section, symbol-binding, expression, and relocation/fixup data structures before expanding the flat assembler into object assembly.
2. Wire source reading, preprocessing, parsing, assembly, and output writing through `Driver::run`.
3. Implement section-aware layout and struct/union/record plus constant-expression evaluation.
4. Expand and validate branch relaxation for all supported relative transfers, displacement limits, and interactions with alignment.
5. Add internal/external fixup and relocation generation, then integrate the relevant OMF/COFF output phases.
