
3. Sequential Agent Mode Prompts

Once you approve the plan, start a New Thread in Copilot Chat for each phase below so Copilot builds and verifies all three projects incrementally with MSBuild.

Phase 1: `C++20 project scaffolding` (/std:c++20, /W4), SourceManager, DiagnosticEngine, CLI driver stub, and diagnostic unit tests.
```
Implement Milestone 1 of the approved plan for compiler in C++20.
Execution Rules:
1. Work strictly inside compiler/compiler, compiler/jwcc2lib, and compiler/jwcc2test. Do not read, include, or modify files outside compiler/.
2. Ensure all projects compile cleanly under /std:c++20 and /W4 with zero external dependencies.
3. Place 100% of the logic in jwcc2lib (namespace compiler) and keep compiler/compiler/main.cpp strictly limited to parsing CLI arguments into CompilerOptions and calling jwcc2lib.
4. Implement SourceManager and DiagnosticEngine first using C++20 (std::string_view, std::span, std::format, enum class) so all future modules report warnings and errors through it with exact file, line, column, caret snippet, and DiagId.
5. Write unit tests in jwcc2test covering diagnostic formatting, warning suppression (-Wno-*), -Werror promotion, multi-error collection, and fatal error halting.
6. Build compiler, jwcc2lib, and jwcc2test, run the test executable, and resolve all compiler warnings and test failures before stopping.
```

Phase 2: `C99 Lexer and Preprocessor` (including target-specific predefined macros for 16/32/64-bit).
```
Implement Milestone 2 of the approved plan for compiler in C++20.
Execution Rules:
1. Work strictly inside compiler/compiler, compiler/jwcc2lib, and compiler/jwcc2test. Do not read, include, or modify files outside compiler/.
2. Ensure all projects compile cleanly under /std:c++20 and /W4 with zero external dependencies.
3. Place 100% of the logic in jwcc2lib (namespace compiler) and keep compiler/compiler/main.cpp strictly limited to parsing CLI arguments into CompilerOptions and calling jwcc2lib.
4. Write unit tests in jwcc2test.
5. Build compiler, jwcc2lib, and jwcc2test, run the test executable, and resolve all compiler warnings and test failures before stopping.
```

Phase 3: `C99 AST and Recursive-Descent Parser` with error recovery.
```
Implement Milestone 3 of the approved plan for compiler in C++20.
Execution Rules:
1. Work strictly inside compiler/compiler, compiler/jwcc2lib, and compiler/jwcc2test. Do not read, include, or modify files outside compiler/.
2. Ensure all projects compile cleanly under /std:c++20 and /W4 with zero external dependencies.
3. Place 100% of the logic in jwcc2lib (namespace compiler) and keep compiler/compiler/main.cpp strictly limited to parsing CLI arguments into CompilerOptions and calling jwcc2lib.
4. Write unit tests in jwcc2test.
5. Build compiler, jwcc2lib, and jwcc2test, run the test executable, and resolve all compiler warnings and test failures before stopping.
```

Phase 4: `Semantic Analysis, Symbol Table, C99 Type System`, and target-dependent `TypeLayout` (16/32/64-bit sizing & alignment).
```
Implement Milestone 4 of the approved plan for compiler in C++20.
Execution Rules:
1. Work strictly inside compiler/compiler, compiler/jwcc2lib, and compiler/jwcc2test. Do not read, include, or modify files outside compiler/.
2. Ensure all projects compile cleanly under /std:c++20 and /W4 with zero external dependencies.
3. Place 100% of the logic in jwcc2lib (namespace compiler) and keep compiler/compiler/main.cpp strictly limited to parsing CLI arguments into CompilerOptions and calling jwcc2lib.
4. Write unit tests in jwcc2test.
5. Build compiler, jwcc2lib, and jwcc2test, run the test executable, and resolve all compiler warnings and test failures before stopping.
```

Phase 5: `MASM Code Generation backends` (Masm16Emitter, Masm32Emitter, Masm64Emitter).
```
Implement Milestone 5 of the approved plan for compiler in C++20.
Execution Rules:
1. Work strictly inside compiler/compiler, compiler/jwcc2lib, and compiler/jwcc2test. Do not read, include, or modify files outside compiler/.
2. Ensure all projects compile cleanly under /std:c++20 and /W4 with zero external dependencies.
3. Place 100% of the logic in jwcc2lib (namespace compiler) and keep compiler/compiler/main.cpp strictly limited to parsing CLI arguments into CompilerOptions and calling jwcc2lib.
4. Write unit tests in jwcc2test.
5. Build compiler, jwcc2lib, and jwcc2test, run the test executable, and resolve all compiler warnings and test failures before stopping.
```

Phase 6: `End-to-End integration tests` across all three bitness targets.
```
Implement Milestone 6 of the approved plan for compiler in C++20.
Execution Rules:
1. Work strictly inside compiler/compiler, compiler/jwcc2lib, and compiler/jwcc2test. Do not read, include, or modify files outside compiler/.
2. Ensure all projects compile cleanly under /std:c++20 and /W4 with zero external dependencies.
3. Place 100% of the logic in jwcc2lib (namespace compiler) and keep compiler/compiler/main.cpp strictly limited to parsing CLI arguments into CompilerOptions and calling jwcc2lib.
4. Write unit tests in jwcc2test.
5. Build compiler, jwcc2lib, and jwcc2test, run the test executable, and resolve all compiler warnings and test failures before stopping.
```
