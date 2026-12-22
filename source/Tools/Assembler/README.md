# Assembler

Assembler is a C++20 MASM-compatible assembler for 16-bit, 32-bit, and 64-bit x86 targets. Its supported behavior is intentionally bounded; this file lists implemented functionality, not every directive or construct recognized by the parser.

## Functional features

### Command line

- Select target mode with `-16`, `-32`, or `-64` (default `-32`).
- Write flat binary output (`-f bin`, default) or relocatable object output (`-f obj`); `-o <file>` is required.
- Emit a section-relative map with `-map <file>`.
- Assemble multiple input files in order.
- Add include search directories using repeatable `-I <dir>` and predefined symbols using repeatable `-D <name>[=value]` (value defaults to `1`).
- Control warnings with `-W0` through `-W4`, promote them using `-WX`, and disable individual warning codes using `-wd<num>`.
- `--help` and invocation without arguments display detailed usage and option descriptions.

### Preprocessor and source handling

- Include files are resolved relative to the including file, the current working directory, and configured include directories.
- Support integer and text equates, parameterized macros, macro-local labels, and nested macro expansion with a bounded expansion depth.
- Support conditional assembly with `IF`/`IFE`, `IFDEF`/`IFNDEF`, `IFB`/`IFNB`, `IFIDNI`, `ELSE`, and `ENDIF`.
- Support bounded `REPEAT`, `FOR`, and `FORC` expansion.
- Preserve source locations and macro expansion context for diagnostics.

### Assembly semantics and layout

- Define labels, integer constants, and public/external symbols; resolve checked integer expressions and data expressions containing symbol-plus-addend forms within supported relocation rules.
- Emit byte, word, dword, and qword data with supported initializers and nested `DUP`; support `FARPTR` in 16-bit object output.
- Support named segments/sections, groups, section classes, supported alignment directives, and `RESB`/`RESW`/`RESD`/`RESQ` reservations.
- Support local and external instruction fixups in object output, and supported local references in flat output.
- Use iterative layout and branch relaxation for supported direct `JMP` and conditional branches; recompute labels and alignment as branches widen.
- Produce no partial assembled state on layout or assembly errors. The driver prepares output before opening destination files, so assembly errors do not truncate existing outputs.

### Instruction encoding

- Use generated, table-driven instruction definitions with operand, execution-mode, CPU-generation, and feature metadata.
- Encode supported 16-bit, 32-bit, and AMD64 instruction forms, including legacy prefixes, operand/address-size overrides, ModR/M and SIB addressing, 16-bit addressing forms, AMD64 REX and RIP-relative forms, and supported VEX encodings.
- The tested instruction families include integer/control-flow instructions, string operations, x87, MMX, 3DNow!, SSE-family, AVX, VMX, and AMD64 forms. This is not a claim of complete ISA coverage; exact forms and mode/feature constraints are defined by the instruction table.
- Enforce supported CPU-generation, feature, and mode constraints and report invalid operand/encoding combinations.

### Output formats and maps

- Flat binary output supports the assembler's flat-image layout and data/branch resolution.
- 16-bit object mode emits bounded OMF records, including sections, groups, publics, externals, supported data and instruction fixups, and an optional `END <label>` start address.
- 32-bit and 64-bit object modes emit I386 and AMD64 COFF with supported sections, symbols, relocations, BSS reservations, and AMD64 `PROC FRAME` unwind metadata for its supported prologue subset.
- Map files report the module, optional entry symbol, section-relative section lengths/alignment/class, and public symbols in deterministic order. Maps are layout reports, not linker maps or load-address information.
- Phase 8 tests optionally compare normalized OMF16, I386 COFF, and AMD64 COFF semantics against compatible reference assemblers; reference tools are not build dependencies.

## Usage

```text
Assembler -32 -o program.bin source.asm
Assembler -64 -f obj -o module.obj -map module.map source.asm
Assembler -I include -D DEBUG=1 -W2 -o program.bin main.asm
```

Run the `AssemblerTest` project for unit and integration coverage. Differential tests require the corresponding optional reference assembler to be available; see `missing-features.md` for current scope boundaries and future work.
