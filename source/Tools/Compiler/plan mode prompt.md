Read `.github/instructions/compiler.instructions.md` carefully. 

Create a phased implementation plan to build compiler, a standalone C++20 C99-to-MASM compiler located in compiler/.
Requirements:
1. `Strict Isolation & C++20`: Verify what currently exists in compiler/ and ensure zero dependencies on sibling projects or external libraries. Use standard C++20 (/std:c++20, std::string_view, std::span, std::variant, std::format, std::filesystem, enum class).
2. `Structure (namespace compiler)`:
	a. compiler/compiler: Thin main.cpp CLI wrapper only (CompilerOptions parsing + invoking compilerlib).
	b. compiler/compilerlib: Static library holding 100% of compiler functionality (diag/, pp/, lex/, ast/, parse/, sema/, codegen/).
	c. compiler/compilertest: Unit test suite covering every module and target architecture.
3. `Diagnostic System (diag/)`: Design SourceManager and DiagnosticEngine in compilerlib with strongly-typed DiagId enums, severity levels (Note, Warning, Error, Fatal), line/column caret rendering, -Werror promotion, -Wno-* suppression, and panic-mode error recovery so multiple errors are reported per pass.
4. `Multi-Target MASM Backend (codegen/)`: Design a target-aware type layout and emitter architecture supporting 16-bit MASM (ml.exe .MODEL SMALL/segmented, 16-bit int/pointers), 32-bit MASM (ml.exe .MODEL FLAT, C, 32-bit int/pointers), and 64-bit MASM (ml64.exe Windows x64 ABI with 32-byte shadow space, RCX/RDX/R8/R9, and SEH unwind directives).
 
Break the plan into self-contained milestones:
1. `C++20 project scaffolding` (/std:c++20, /W4), SourceManager, DiagnosticEngine, CLI driver stub, and diagnostic unit tests.
2. `C99 Lexer and Preprocessor` (including target-specific predefined macros for 16/32/64-bit).
3. `C99 AST and Recursive-Descent Parser` with error recovery.
4. `Semantic Analysis, Symbol Table, C99 Type System`, and target-dependent `TypeLayout` (16/32/64-bit sizing & alignment).
5. `MASM Code Generation backends` (Masm16Emitter, Masm32Emitter, Masm64Emitter).
6. `End-to-End integration tests` across all three bitness targets.

List the exact file tree under compiler/, compilerlib/, and compilertest/ and define the core C++20 structs and DiagnosticEngine catalog.
