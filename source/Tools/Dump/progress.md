# Decompiler C to C++20 Migration Progress

## Checklist

- [x] Step 1: Audit Decompiler project settings, source inventory, ownership/provenance, and existing tests.
- [x] Step 2: Establish the current build and representative output baseline without changing source behavior.
- [ ] Step 3: Define C++20 compiler settings and C ABI compatibility rules for the Decompiler project.
- [ ] Step 4: Convert shared, non-generated implementation code as a buildable pilot and resolve C++ compatibility errors.
- [ ] Step 5: Convert architecture-specific implementation sources in controlled batches while preserving behavior.
- [ ] Step 6: Add or adapt regression checks for representative architectures and decompiler outputs.
- [ ] Step 7: Remove temporary C-language compilation paths and finalize the C++20 project configuration.
- [ ] Step 8: Run the full Decompiler build and regression suite, then document completed conversion scope and remaining exceptions.

## Step 1 Audit

- Project: `source/Tools/Dump/Decompiler/Decompiler.vcxproj`.
- Project type: Static library, configured for Debug/Release and Win32/x64.
- C++ standard: `stdcpp20` is already set for C++ compilation in all four configurations. The project also sets `LanguageStandard_C` to `stdc17` in all four configurations.
- Compilation units: The project lists 110 `.c` files and no `.cpp` files. The directory inventory has 110 `.c` files total (100 under `arch/`, 10 at the project root), 163 `.h` files, and 200 `.inc` files. There is no per-file `CompileAs` override in the project.
- Project purpose/source provenance: The implementation is predominantly Capstone disassembly engine code. Architecture source files also include LLVM Project licensing/SPDX notices. The source tree includes many architecture-generated/table `.inc` files; generation and update provenance should be confirmed before changing them. The public Capstone header wraps declarations with `extern "C"` when included from C++, an existing ABI compatibility mechanism.
- Decompiler-specific code: `Decompiler.c` currently contains only an empty `fnDecompiler` example function; the implementation inventory is primarily the embedded decoder code.
- Tests: No Decompiler test project appears in the solution and Visual Studio Test Explorer returned no tests for `Project=Decompiler`. Step 2 must identify representative baseline behavior or suitable consumer-level checks before conversion.
- Output/intermediate settings: The project outputs to `bin/libraries/$(Configuration)/$(Platform)/` and uses `bin/intermediate/$(ProjectName)/$(Configuration)/$(Platform)/`. Preserve these paths during migration.
- Licensing: Source headers reference Capstone and LLVM licenses. A `LICENSE.TXT`, `LICENSE`, or `NOTICE` file was not found inside the Decompiler project during this audit; verify the repository-level license/attribution arrangement before modifying vendored sources.

## Audit Boundary

This step inspected the Decompiler project and source tree plus solution-level project/test listings. No implementation files were changed, and no build or runtime baseline was run in this step.

## Step 2 Baseline

- The Visual Studio project build initially reported the Debug x64 project as up to date. Forced project-only MSBuild rebuilds then succeeded for Debug x64 and Debug Win32; both reported 0 errors. The x64 rebuild emitted 695 warnings and the Win32 rebuild emitted 579 warnings, primarily existing narrowing/sign-conversion warnings in Capstone/LLVM-derived sources.
- No project-local executable or Decompiler test project exists, and `Decompiler.c` is only a placeholder. A temporary C++20 smoke program called the public Capstone API from the rebuilt Win32 static library; it was removed after the check.
- Input bytes `48 89 D8 90 C3`, decoded as x86-64 from address `0x1000`, produced:
  - `0x1000: mov rax, rbx`
  - `0x1003: nop`
  - `0x1004: ret`
- The smoke check verified instruction count, addresses, mnemonics, and the `mov` operand string (`rax, rbx`). It exited successfully.
- A first attempt to link the x64 smoke harness used the terminal's x86 compiler/runtime environment and failed with architecture/CRT linker errors. The check was rerun successfully against the Win32 library with the matching compiler; this was a harness environment mismatch, not a Decompiler project build failure.
- No production source or project settings were changed. The baseline establishes library/disassembler behavior, not a higher-level decompiler output baseline; no such behavior is currently implemented by `Decompiler.c`.
