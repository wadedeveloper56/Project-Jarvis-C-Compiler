# JWcc2

JWcc2 is an experimental C compiler that translates a supported subset of C into MASM assembly. It is part of the Tools2 solution and has separate front-end, compiler, and test projects under this directory. The generated assembly must be assembled and linked with the appropriate MASM and linker tools; JWcc2 does not produce an executable directly.

## Current capabilities

- Lexes and preprocesses C source, including macro expansion, includes, conditional directives, command-line definitions, and source-location-aware diagnostics.
- Parses and semantically checks a growing C99 subset, including declarations, expressions, control flow, functions, pointers, arrays, structs/unions, enums, bit-fields, designated initializers, and selected variable-length-array declarations.
- Lowers supported source constructs to typed TAC and emits target-specific MASM for 16-bit, 32-bit, and 64-bit targets.
- Generates covered integer and pointer operations, calls, control flow, globals, local storage, strings and compound literals, aggregate/member accesses, wide scalar operations, and selected floating-point operations.
- Emits decimal floating literals in MASM-compatible form. Hexadecimal floating constants are explicitly unsupported.
- Provides diagnostics with source locations, warning suppression, warnings-as-errors, and an error-count limit.
- Embeds Windows executable file and product version metadata `1.00.00` in `JWcc2.exe`.

Support is intentionally bounded by the implemented parser, semantic analysis, TAC lowering, and emitter. Outstanding improvements are tracked in [missing-pieces.md](missing-pieces.md). A successful parse or semantic check does not imply that every accepted construct can be lowered or emitted.

## Build

Open `source/Tools2/Tools2.slnx` in Visual Studio and build the JWcc2 projects or the full solution. Project output and intermediate directories are configured in the project files. The JWcc2 test project uses the Microsoft C++ Unit Test Framework; the current documented test suite contains 91 tests.

## Usage

Running `JWcc2.exe` with no arguments prints usage help. `-h` and `--help` print the same help.

```text
JWcc2 [options] <input-file>...
```

### Target selection

- `-m16`: emit 16-bit MASM (default target is 64-bit).
- `-m32`: emit 32-bit MASM.
- `-m64`: emit 64-bit MASM.

### Inputs and output

- Supply one or more C source files as positional arguments.
- `-o <file>` writes generated assembly to a file; `-ofile` is the attached form. Without `-o`, assembly is written to standard output.
- `-I <directory>` adds an include search directory; `-Idirectory` is the attached form. The option may be repeated.
- `-D <name>` defines a preprocessor macro; `-D <name>=<value>` defines it with a replacement value. `-Dname` is the attached form. The option may be repeated.

### Warnings

- `-Wall` and `-Wextra` are accepted but currently enable no additional warning classes.
- `-Werror` treats warnings as errors.
- `-Wno-unknown-escape`, `-Wno-macro-redefined`, and `-Wno-unused-variable` suppress the named warning classes.

### Example

```text
JWcc2.exe -m64 -I include -DDEBUG=1 -o sample.asm sample.c
```

The result is MASM source. Assemble and link it separately using tools and settings appropriate for the selected target.

## Current limitations

- JWcc2 is not a complete C99 compiler. Language coverage is a tested subset; unsupported syntax, semantic cases, or lowering paths may be diagnosed.
- Not every semantically accepted construct has complete TAC lowering. More general combinations of nested subaggregates and mixed array designators remain incomplete.
- Hexadecimal floating constants are rejected by the MASM emitter; floating-point behavior and conversions are not exhaustive.
- External procedure names that conflict with MASM instruction keywords (for example, an external function named `add`) are rejected rather than remapped. Some defined reserved procedure names have a safe-label alias path, but this does not establish external interoperability.
- ABI and assembler validation is representative, not exhaustive. Runtime checks are primarily x64 and do not establish full compatibility across all targets or calling-convention cases.
- The compiler emits assembly only; assembling, linking, runtime libraries, and final executable packaging are separate steps.

## Version

The Windows file and product version embedded in `JWcc2.exe` is **1.00.00**. See Windows file properties for the executable resource metadata.
