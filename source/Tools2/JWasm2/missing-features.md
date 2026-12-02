# JWasm2 Phase 5 Missing Features

This is a current-state gap inventory against the Phase 5 scope in `agent mode prompts.md`. It is not a complete ISA checklist or a claim that the existing catalog is invalid. The seed currently has 722 instruction forms across 319 mnemonics; coverage is selective. Catalog presence means a row exists, not that every operand variant, CPU mode, alias, or encoding has been exhaustively verified.

## Highest-priority gaps

### Base x86: 8086 through Pentium Pro

- The catalog is not a complete instruction inventory for any of the requested processor generations. Many forms and variants remain absent; the existing rows cover common ALU, data movement, control flow, and selected system operations only.
- Common absent instruction families include the full string and string-I/O variants and size/address forms, broader conditional and loop control-flow cases, far calls/jumps/returns, additional stack and flag operations, x87, and generation-specific system instructions.
- Several existing mnemonics have incomplete operand-size, direction, immediate, memory, or mode variants. A mnemonic lookup hit must not be interpreted as complete instruction support.
- CPU-feature metadata includes generation flags, but full instruction-by-instruction availability and privilege/CPU-directive gating have not been comprehensively audited against 8086, 80186, 80286, 80386, 80486, Pentium, and Pentium Pro behavior.

### x87

- Current x87 coverage is a small subset: FLD/FST/FSTP, selected arithmetic, FXCH, and a few unary/constants, plus FISTTP. The x87 instruction set remains substantially incomplete.
- Missing groups include integer load/store and arithmetic, compare/test and status-word operations, stack-control operations (for example FINCSTP/FDECSTP/FFREE), environment/control-word and save/restore forms, transcendental instructions, and many constants and pop variants.
- Existing arithmetic rows and byte tests cover selected ST(0)/ST(i) and memory encodings only. Other implicit-stack, reverse-direction, pop, fixed-ModR/M, and operand-order forms need explicit modeling and exact-byte tests.

### x86-64 / ML64

- The x64 subset is partial rather than full ML64. Present rows cover selected 64-bit GPR variants, MOVSXD/CDQE/CQO, selected CMOVcc, CMPXCHG16B, SWAPGS, SYSCALL/SYSRET and related forms, but do not constitute a complete x64 catalog.
- Audit/add missing 64-bit variants, legal operand restrictions, x64-only system instructions, and mode-specific legacy behavior. Validate aliases and feature/privilege constraints as well as opcode bytes.

### SIMD, MMX, 3DNow!, SSE through SSE4.2, and AVX

- Current MMX/3DNow! and SSE-family coverage is selective. Numerous packed integer and floating-point instructions, scalar variants, conversion/move forms, shuffle/compare operations, and opcode/operand variants are absent.
- AVX has 24 VEX rows across a small selection of mnemonics. The requested VEX.128/VEX.256 floating-point and integer coverage is not complete; in particular, most AVX instruction families and width/operand variants are absent.
- VEX support exists, but encoder edge cases and form constraints are not comprehensively verified across maps, prefixes, W/L combinations, extended registers, memory operands, and non-destructive `vvvv` operand placement.
- 3DNow! has selected `0F 0F` forms and an imm8 suffix mechanism; the full K3D mnemonic and operand catalog is not present or exhaustively tested.
- Verify exact feature-generation labels and mandatory prefixes for every SIMD form; the presence of SSE/SSE2/SSE3/SSSE3/SSE4.x feature tags does not imply full family coverage.

### Intel VMX

- The table includes the requested core names (VMXON/OFF, VMCALL, VMLAUNCH, VMRESUME, VMPTRLD/ST, VMCLEAR, VMREAD/WRITE, INVEPT, INVVPID), but this is not a complete VMX/virtualization instruction catalog.
- VMX byte tests are representative only. Expand form coverage, validate all required operand/memory constraints and privilege requirements, and check exact bytes for each supported form.

## Encoder and verification gaps affecting Phase 5

- `OperandKind` and encoder matching cover common GPR, memory, SIMD, control/debug, and x87 stack operands, but do not model every x86 operand class or every encoding-specific constraint. New instruction families may require metadata beyond the current generic RegRm, opcode-extension, opcode-register, fixed-ModR/M, and VEX paths.
- The current `RegRm` emitter makes assumptions about which operand belongs in the ModR/M reg and r/m fields. Special operand order, implicit operands, fixed fields, opcode-embedded registers, and multi-byte opcode forms need family-specific tests and, where required, explicit metadata/emitter support.
- Exact-byte tests cover representative instruction groups, not each catalog row. Add table-driven or generated coverage to verify form selection, bytes, aliases, CPU availability, and invalid operand rejection across all rows.
- Differential verification against `ml.exe`/`ml64.exe` and `dumpbin /all` remains incomplete for Phase 5: existing tests do not establish exhaustive equivalence for instruction encodings or aliases.

## Suggested completion order

1. Inventory required encodings by CPU generation and extension, including operand forms and aliases; turn the inventory into measurable coverage checks.
2. Close base x86 and x64 form gaps, including CPU/mode legality and boundary encoding tests.
3. Expand x87 and MMX/3DNow!/SSE-family coverage, verifying each encoding against authoritative references or differential assembly.
4. Expand AVX form coverage and test VEX edge cases and extended-register/memory combinations.
5. Complete VMX forms and operand/privilege validation.
6. Run comprehensive byte-level and differential verification; report any unsupported cases explicitly rather than treating mnemonic presence as completion.

## Scope note

Phase 5 is specifically the ISA-catalog and encoding-coverage phase. Broader assembler requirements such as complete MASM directive support, multi-pass branch relaxation, OMF/COFF emission, map files, and end-to-end output comparison belong to other phases, though they can affect full-project completeness.
