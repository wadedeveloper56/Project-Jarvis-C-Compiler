# jwcc2 Milestone Status

Track milestone completion and remaining work here. Update this file after each milestone implementation or validation change.

| Milestone | Status | Missing work |
|---|---|---|
| 1. C++20 project scaffolding and diagnostics | Complete | None identified for the milestone acceptance criteria. The three projects build; diagnostic formatting/caret, warning suppression, `-Werror`, multi-error collection, and fatal halting tests pass. |
| 2. C99 lexer and preprocessor | Complete | Lexer, macro expansion, includes, conditional directives, target-specific predefined macros, and source-location mapping are implemented. All three projects build, and all six tests pass in Visual Studio Test Explorer. |
| 3. C99 AST and recursive-descent parser | Complete for the milestone's parser/AST acceptance scope | Full C99 grammar and semantic constraints are not claimed. Remaining parser coverage includes C99 constructs not in the tested bounded acceptance scope; semantic analysis, symbol/linkage validation, and type checking belong to Milestone 4. |
| 4. Semantic analysis, symbol table, C99 type system, and target layout | Not started | Scope/linkage and symbol checks; C99 type rules and promotions; constant evaluation; initializer/VLA validation; 16/32/64-bit `TargetInfo` and `TypeLayout`; semantic and layout tests; typed TAC lowering. |
| 5. MASM code-generation backends | Not started | Target-independent TAC lowering; separate MASM 16/32/64 emitters; target ABI, register, stack, section, and SEH unwind handling; exact-emission and negative tests. |
| 6. End-to-end integration across all targets | Not started | CLI-to-output integration for all three target modes; positive/negative fixtures; diagnostic and output verification; optional assembler validation where `ml.exe`/`ml64.exe` are available. |

Milestone 3 validation: Debug|x64 builds of `jwcc2lib`, `jwcc2`, and `jwcc2test` succeeded with zero warnings and errors. Test run: 19 passed, 0 failed. Parser/AST coverage includes declarations and declaration statements, scoped typedef-name recognition and shadowing, statements, precedence, syntax recovery, struct/union members, bit-fields, enum values, function-pointer and nested abstract/function declarators, C99 array parameter modifiers, `inline`, `restrict`, VLAs, compound literals with postfix member/subscript operations, structured designated initializers, and old-style function definitions with parameter declaration lists.
