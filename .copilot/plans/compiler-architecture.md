# Build compiler as a Standalone C++20 C99-to-MASM Compiler

## Baseline and architecture
The existing workspace location is `source/Tools2/compiler/` (logical project root `compiler/`). Its three Visual Studio project directories are currently named `compiler`, `compilerLib`, and `compilerTest`; they contain only a Hello World CLI, an empty library function, and an empty test. No compiler implementation exists. Reorganize/rename those project directories to the requested lowercase `compiler/`, `compilerlib/`, and `compilertest/` under the existing root, updating the solution and project references. Do not inspect or reuse files outside the compiler project root; do not introduce dependencies on sibling projects or third-party libraries.

Use three Visual Studio projects: `compiler` is a thin executable wrapper that parses CLI arguments into library-defined `CompilerOptions` and invokes the library entry point; `compilerlib` is a static library containing all compiler behavior in `namespace compiler`; `compilertest` is the Microsoft C++ Unit Test project, linking to `compilerlib` only (in addition to the Visual Studio test infrastructure). Configure all three projects for C++20, `/W4`, and warnings-as-errors. Keep `compilerlib` independent of Windows headers, PCH scaffolding, sibling projects, and external compiler libraries. Use only the C++20 standard library in the compiler library.

## Proposed complete file tree

```text
compiler/
├── compiler.sln
├── compiler/
│   ├── compiler.vcxproj
│   └── main.cpp
├── compilerlib/
│   ├── compilerlib.vcxproj
│   ├── include/compiler/
│   │   ├── Compiler.h
│   │   ├── CompilerOptions.h
│   │   ├── Target.h
│   │   └── diag/
│   │       ├── Diagnostic.h
│   │       ├── DiagnosticEngine.h
│   │       ├── DiagId.h
│   │       ├── SourceLocation.h
│   │       └── SourceManager.h
│   └── src/
│       ├── Compiler.cpp
│       ├── pp/
│       │   ├── Preprocessor.h
│       │   ├── Preprocessor.cpp
│       │   ├── Macro.h
│       │   └── Macro.cpp
│       ├── lex/
│       │   ├── Token.h
│       │   ├── TokenKind.h
│       │   ├── Lexer.h
│       │   └── Lexer.cpp
│       ├── ast/
│       │   ├── Type.h
│       │   ├── Expr.h
│       │   ├── Decl.h
│       │   └── Stmt.h
│       ├── parse/
│       │   ├── Parser.h
│       │   └── Parser.cpp
│       ├── sema/
│       │   ├── TargetInfo.h
│       │   ├── TargetInfo.cpp
│       │   ├── TypeLayout.h
│       │   ├── TypeLayout.cpp
│       │   ├── SymbolTable.h
│       │   ├── SymbolTable.cpp
│       │   ├── SemanticAnalyzer.h
│       │   ├── SemanticAnalyzer.cpp
│       │   ├── ConstantEvaluator.h
│       │   └── ConstantEvaluator.cpp
│       ├── ir/
│       │   ├── Tac.h
│       │   ├── Tac.cpp
│       │   ├── Lowering.h
│       │   └── Lowering.cpp
│       ├── codegen/
│       │   ├── IMasmEmitter.h
│       │   ├── Masm16Emitter.h
│       │   ├── Masm16Emitter.cpp
│       │   ├── Masm32Emitter.h
│       │   ├── Masm32Emitter.cpp
│       │   ├── Masm64Emitter.h
│       │   ├── Masm64Emitter.cpp
│       │   └── MasmEmitterFactory.cpp
│       └── diag/
│           ├── SourceManager.cpp
│           ├── DiagnosticEngine.cpp
│           └── DiagnosticCatalog.cpp
└── compilertest/
	├── compilertest.vcxproj
	├── DiagnosticTests.cpp
	├── SourceManagerTests.cpp
	├── LexerTests.cpp
	├── PreprocessorTests.cpp
	├── ParserTests.cpp
	├── SemanticTests.cpp
	├── TypeLayoutTests.cpp
	├── TacTests.cpp
	├── Masm16Tests.cpp
	├── Masm32Tests.cpp
	├── Masm64Tests.cpp
	├── CompilerIntegrationTests.cpp
	└── TestSupport.h
```

This is the intended source tree, with all AST node headers under `ast/`; the `Expr.h`, `Decl.h`, and `Stmt.h` entries are sibling files in that directory. Use no generated source or external-library directories. Visual Studio project files explicitly list their sources and headers and preserve clear project-reference boundaries.

## Core C++20 contracts
- `enum class TargetArch { Masm16, Masm32, Masm64 };`, `enum class Severity { Note, Warning, Error, Fatal };`, `enum class DiagId : uint16_t`, plus token/type/ABI enums scoped with `enum class`.
- `struct SourceLocation { SourceFileId file; uint32_t offset; uint32_t line; uint32_t column; };` and `struct SourceRange { SourceLocation begin; SourceLocation end; };`. `SourceManager` owns stable source buffers and filesystem paths, assigns file IDs, and provides line text and location lookup for diagnostics.
- `struct Diagnostic { DiagId id; Severity severity; SourceLocation location; std::string message; };`. `DiagnosticEngine` owns configuration and accumulated diagnostics; exposes `report`, warning-policy configuration, error counts/limit status, rendering, and pass-level panic/recovery queries. Warnings have stable warning groups to support `-Wall`, `-Wextra`, `-Werror`, and `-Wno-<id>`; promotion occurs after suppression. Render `path:line:column`, source line, and a correctly aligned caret. Enforce max errors without exiting the process; parser/preprocessor recovery synchronizes at appropriate boundaries so independent errors can continue to be reported.
- `struct CompilerOptions { TargetArch target; std::vector<std::filesystem::path> inputs; std::filesystem::path output; std::vector<std::filesystem::path> includePaths; std::vector<std::string> defines; WarningOptions warnings; };`. The CLI handles argument decoding only, including `-m16/-m32/-m64`, `-o`, `-I`, `-D`, warning switches, and invalid-option diagnostics, then calls the library API. `Compiler` coordinates source loading through MASM output and returns a status code/result; library code does not write directly to stderr or terminate the process.
- `struct TargetInfo` captures target integer widths, pointer width/model, scalar sizes/alignments, stack alignment, calling convention, argument registers, shadow space, and object/assembler mode. `TypeLayout` derives size/alignment from target information instead of host C++ sizes. The 16-bit default uses near 16-bit pointers and permits an explicit far-pointer representation (32-bit segment:offset); 32-bit uses flat 32-bit pointers; 64-bit uses Windows LLP64 widths and 64-bit pointers.
- Represent types and AST expressions/statements/declarations with typed structures and `std::variant` where appropriate; use `std::string_view`, `std::span`, `std::format`, `std::filesystem`, RAII/value semantics, and arena or smart-pointer ownership. Lower validated C99 AST to target-independent TAC with explicit widths before instruction selection.

## Diagnostic catalog
Make IDs stable and grouped by owning subsystem, with a central descriptor mapping each ID to its default severity, warning group (if applicable), and message template. Initial catalog:

| Range | Catalog entries | Purpose |
|---|---|---|
| `W1000` | `W1001` `UnknownEscapeSequence`, `W1002` `TrigraphIgnored`, `W1003` `UnusedParameter`, `W1004` `UnusedVariable`, `W1005` `ImplicitIntConversion` | Lexing/language warnings and semantic warnings |
| `E2000` | `E2001` `InvalidCharacter`, `E2002` `UnterminatedComment`, `E2003` `UnterminatedString`, `E2004` `InvalidNumericLiteral` | Lexer errors |
| `E2100` | `E2101` `IncludeNotFound`, `E2102` `MacroRedefined`, `E2103` `InvalidDirective`, `E2104` `ConditionalMismatch`, `E2105` `MacroExpansionDepthExceeded` | Preprocessor errors (macro redefinition may be warning-configurable) |
| `E2200` | `E2201` `ExpectedToken`, `E2202` `UnexpectedToken`, `E2203` `InvalidDeclaration`, `E2204` `InvalidExpression`, `E2205` `RecoveryLimitReached` | Parser errors |
| `E2300` | `E2301` `UndeclaredIdentifier`, `E2302` `DuplicateDefinition`, `E2303` `IncompatibleTypes`, `E2304` `InvalidConversion`, `E2305` `InvalidLvalue`, `E2306` `InvalidInitializer`, `E2307` `InvalidStorageClass`, `E2308` `InvalidConstantExpression`, `E2309` `InvalidVla`, `E2310` `ConflictingDeclaration` | Semantic errors |
| `E2400` | `E2401` `UnsupportedTargetOperation`, `E2402` `InvalidTargetLayout`, `E2403` `UnsupportedCallingConvention` | Target/layout errors |
| `E2500` | `E2501` `CodegenInvariantViolation`, `E2502` `UnsupportedCodegenConstruct`, `E2503` `OutputWriteFailed` | Lowering/codegen/output errors |
| `E2600` | `E2601` `InputFileNotFound`, `E2602` `InvalidCommandLine`, `E2603` `TooManyErrors` | Driver and fatal-limit diagnostics |

Use `enum class DiagId` rather than parsing the displayed spelling as an ID. Provide stable printable spellings through the descriptor table. Notes are emitted for related source locations when useful; fatal severity stops the affected compilation/pass but not the entire test process. Diagnostic tests assert ID, effective severity, file/line/column, warning suppression/promotion, caret placement, and multi-error recovery.

## Milestones
1. **C++20 project scaffolding and diagnostics** — Reorganize the existing skeleton into the requested three subprojects; set C++20, `/W4`, and `/WX`; make the library a static library and connect executable/test projects only to it. Remove the Hello World and empty-function stubs, set up public library API and CLI option parsing/driver stub, implement `SourceManager`, `DiagnosticEngine`, initial catalog, rendering, warning policies, error cap, and panic-mode interfaces. Add diagnostic/source manager tests. Gate: all projects build; tests cover source locations, all severity levels, suppression then promotion, caret rendering, max-error behavior, and multiple reports.
2. **C99 lexer and preprocessor** — Implement token kinds, source-ranged zero-copy lexer, C99 literals/comments/operators/keywords, and preprocessor include/macro/conditional processing, object/function macros, include path handling, and predefined C99/target macros (`__STDC_VERSION__=199901L`, plus architecture/platform macros appropriate to each target). Add valid/invalid lexer and preprocessing unit tests, including macro expansion and target macro matrix. Gate: diagnostics are routed through the shared engine and recovery continues after malformed input.
3. **C99 AST and recursive-descent parser** — Define AST for C99 declarations, expressions, statements, translation units, and source ranges; implement precedence-aware expressions, declarators, declarations, initializers, functions, and statements. Cover C99 syntax including designated initializers, compound literals, VLAs, `inline`, and `restrict`; implement synchronization at declaration/statement boundaries. Add parser tests for accepted constructs and exact diagnostics/recovery on malformed inputs. Gate: syntax-only parsing builds a useful AST for the instructed C99 feature set.
4. **Semantic analysis, symbol table, C99 type system, and target layout** — Implement scopes/linkage, declaration compatibility, C99 types and qualifiers, integer promotions/usual arithmetic conversions, constant evaluation, initializer validation, VLA semantics, and diagnostics. Implement `TargetInfo` and `TypeLayout` for 16/32/64-bit scalar sizes, alignments, pointer models, stack rules, and ABI parameters. Add semantic/type-layout tests for each target, including size/alignment, promotions, invalid conversions, symbol errors, and target-dependent predefined types. Gate: valid translation units lower to typed TAC with explicit widths; invalid units report recoverable semantic errors.
5. **MASM code-generation backends** — Lower typed TAC and implement a target factory/interface plus independent emitters. `Masm16Emitter`: `.8086`/selected processor, `.MODEL SMALL` segmented sections, 16-bit registers and near-pointer model, with any supported far-pointer operations explicit. `Masm32Emitter`: `.686P`, `.MODEL FLAT, C`, 32-bit registers, external/public declarations and cdecl stack cleanup. `Masm64Emitter`: ml64 syntax without `.MODEL`, Windows x64 integer argument registers `RCX/RDX/R8/R9`, floating argument registers `XMM0-XMM3`, 32-byte shadow space, 16-byte stack alignment, and correct `.PUSHREG`/`.ALLOCSTACK`/`.ENDPROLOG` SEH unwind directives. Include function prologues/epilogues, calls, arithmetic, control flow, globals, and source-line comments for the supported C99 lowering. Add exact-output tests per emitter and error tests for unsupported/invariant cases. Gate: target output follows each MASM dialect and ABI contract.
6. **End-to-end integration across all targets** — Exercise CLI option parsing, file loading, preprocessing through code generation, output writing, warning flags, and failure exit codes for all three `-m` modes. Add positive fixtures covering functions, globals, control flow, calls, initializers, and target-specific layout; negative fixtures assert exact diagnostic ID/severity/location and multiple-error behavior. Compare stable MASM output/golden fragments across targets; assemble representative outputs with `ml.exe`/`ml64.exe` where those tools are available, while keeping deterministic text tests unconditional. Gate: standalone projects have no sibling or third-party compiler dependencies, all unit/integration suites pass, and each target produces expected MASM output.

At every milestone, build and run `compilertest`; do not leave TODOs or empty success paths in implemented compiler stages.
