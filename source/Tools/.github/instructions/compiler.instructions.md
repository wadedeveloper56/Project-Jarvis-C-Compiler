---
applyTo: "compiler/**"
---
# compiler Compiler Engineering Standards

## Clean-Room & Solution Architecture Rules
- **Build From Scratch:** You are implementing **compiler** completely from scratch as a greenfield C++20 codebase. **Ignore and do not read, reference, include, or reuse any legacy or existing source files** elsewhere in the workspace outside of `compiler/`, `compilerlib/`, and `compilertest/`.
- **Strict 3-Project Separation:**
  1. **`compiler/compilerlib` (Static Library):** Contains 100% of the compiler engine.
  2. **`compiler/compiler` (Console Executable):** Thin entry-point wrapper only. Contains **only `main(int argc, char* argv[])`**, which forwards command-line arguments into `compilerlib` and returns its exit code. Zero compiler logic is permitted in `compiler`.
  3. **`compiler/compilertest` (Test Executable):** Unit and integration test suite linking solely against `compilerlib`.
- **Compiler Flags:** Configure all three `.vcxproj` files with `<LanguageStandard>stdcpp20</LanguageStandard>`, `<WarningLevel>Level4</WarningLevel>`, and `<TreatWarningAsError>true</TreatWarningAsError>`.

## C++20 Coding Conventions
- Use modern C++20 features (`std::span`, `std::string_view`, `std::variant`, `std::format`, `std::filesystem`, `concepts`, and `constexpr`).
- Avoid raw `new`/`delete`; manage AST and IR node lifetimes with arena allocators (`ArenaAllocator`) or `std::unique_ptr`.
- Prefer value semantics, `enum class`, and explicit error handling (`DiagnosticEngine` + `std::optional` / result types) over exceptions.
- Target ISO **C++20** (`/std:c++20` in MSVC) with warning level `/W4` (and `/WX` where practical).
- Use modern C++20 standard library facilities to keep code clean and safe:
  - `std::string_view` and `std::span` for zero-copy lexing, token slices, and buffer views.
  - `std::variant` + `std::visit` (or compact tagged unions with `std::unique_ptr` / arena allocation) for AST nodes, expressions, and types.
  - `std::format` for formatting MASM instructions, labels, and diagnostic messages.
  - `std::filesystem::path` for include search paths and source file resolution.
  - `enum class` for tokens, target architectures, ABI rules, and diagnostic IDs.
  - `[[nodiscard]]` on parser, type-checker, and diagnostic return values.
- Keep `compilerlib` free of third-party external dependencies; rely solely on the C++20 standard library.
- **Input Standard:** ISO/IEC 9899:1999 (C99).
- **Preprocessor:** Support `#include`, object/function-like `#define`, `#ifdef`/`#ifndef`/`#if`/`#elif`/`#else`/`#endif`, and standard predefined macros (`__STDC_VERSION__=199901L`).
- **IR:** Lower the C99 AST into a target-independent Three-Address Code (TAC) IR with explicit type widths before code generation.

## Language & Target Specifications
- **Frontend (ISO C99):** Support C99 lexing, preprocessing, parsing, and semantic analysis (`_Bool`, `long long`, `inline`, `restrict`, designated initializers, compound literals, VLAs, and C99 integer promotion rules).
- **Target ABI & Data Model Abstraction (`TargetInfo`):** Parameterize all type sizes, alignments, and pointer widths by target mode (`-m16`, `-m32`, `-m64`):
  - **`-m16` (16-bit Real Mode):** `int` = 16-bit, `long` = 32-bit, near pointers = 16-bit (far pointers = 32-bit `seg:off`), stack alignment = 2 bytes.
  - **`-m32` (32-bit x86 Flat):** `int` = 32-bit, `long` = 32-bit, pointers = 32-bit, stack alignment = 4 bytes (`cdecl` default).
  - **`-m64` (64-bit x64 Windows):** `int` = 32-bit, `long` = 32-bit (LLP64), `long long` = 64-bit, pointers = 64-bit, stack alignment = 16 bytes, 32-byte shadow space, `RCX/RDX/R8/R9` register args.
- **Backend (Custom IR to MASM):** Lower validated AST into a target-aware SSA/three-address custom IR before instruction selection. Emit valid MASM syntax compatible with `ml.exe` (`/omf` for 16-bit, flat COFF for 32-bit) and `ml64.exe` (64-bit).

## Verification & Testing Workflow
- Build and run `compilertest` after every phase to confirm all unit and integration tests pass.
- Never leave stubbed `TODO` placeholders in relocation math, archive indexing, or checksum routines.

## Directory Architecture
- `compiler/compiler/`: Thin C++20 CLI entry point (`main.cpp`) only. Parses CLI flags (`-m16`, `-m32`, `-m64`, `-o`, `-I`, `-D`, `-W*`, `-Werror`) into a `CompilerOptions` struct and calls `compilerlib`. Contains zero compiler logic.
- `compiler/compilerlib/`: Static library containing 100% of compiler functionality under `namespace compiler`:
  - `diag/`: `DiagnosticEngine`, `SourceManager` (file buffers + line/column lookup), diagnostic codes, and formatters.
  - `pp/`: C99 Preprocessor (macro expansion, `#include`, `#if`/`#ifdef`, predefined target macros like `__i386__`, `_WIN64`, `__MSDOS__`).
  - `lex/`: Zero-copy C99 Lexer producing tokens with `SourceLocation`.
  - `ast/` & `parse/`: Recursive-descent C99 Parser and AST definitions.
  - `sema/`: Semantic Analyzer, Symbol Table, C99 Type System, constant folder, and target-aware `TypeLayout` (sizes/alignments for 16-bit, 32-bit, and 64-bit targets).
  - `codegen/`: Target interface (`IMasmEmitter` or `TargetBackend`) with distinct 16-bit, 32-bit, and 64-bit MASM code generators.
- `compiler/compilertest/`: All unit, diagnostic, and MASM emission tests.

## Target MASM Output Requirements
- Support three distinct MASM output modes selectable via `TargetArch` (`Masm16`, `Masm32`, `Masm64`):
  1. **16-bit MASM (`-m16`)**: `.8086`/`.186`/`.286`/`.386`, `.MODEL SMALL` (or configurable memory model), `SEGMENT`/`ENDS`, 16-bit registers (`AX`, `BX`, `CX`, `DX`, `SI`, `DI`, `BP`, `SP`), `cdecl`/`pascal` calling conventions, 16-bit `int` (2 bytes) and pointer sizing.
  2. **32-bit MASM (`-m32`)**: `.686P`, `.MODEL FLAT, C`, `EXTERN`/`PUBLIC`, 32-bit registers (`EAX`, `EBX`, `ECX`, `EDX`, `ESI`, `EDI`, `EBP`, `ESP`), standard `cdecl` stack cleanup, 32-bit `int` and pointer sizing.
  3. **64-bit MASM (`-m64`)**: `ml64`-compatible syntax (no `.MODEL` directive), Windows x64 ABI (32-byte shadow space `sub rsp, 20h`, `RCX`/`RDX`/`R8`/`R9` and `XMM0`-`XMM3` arg registers, 16-byte stack alignment, `.ALLOCSTACK`/`.PUSHREG`/`.ENDPROLOG` SEH directives, 32-bit `int`, 64-bit `long long` and pointers).
- Emit clean, readable MASM assembly with source-line comments.

## Warning & Error System
- Centralize all diagnostics in `compiler::DiagnosticEngine` inside `compilerlib` (never call `std::exit()` or write directly to `std::cerr` from lexer, parser, sema, or codegen).
- Every diagnostic must carry: `Severity` (`Note`, `Warning`, `Error`, `Fatal`), strongly-typed `DiagId` (e.g., `W1001`, `E2004`), `SourceLocation` (file, line, column), formatted message (`std::format`), and caret (`^`) source snippet rendering.
- Support `-Wall`, `-Wextra`, `-Werror`, individual `-Wno-<id>` flags, and configurable max-error limits.

## Engineering & Testing Standards
- Every new compiler module or AST construct added to `compilerlib` must include unit tests in `compilertest`.
- Test both positive code generation (verifying exact MASM instruction sequences across 16-bit, 32-bit, and 64-bit targets) and negative diagnostics (verifying exact `DiagId`, severity, and line/column positions).
