# Decompiler C to C++20 Migration Progress

## Checklist

- [x] Step 1: Audit Decompiler project settings, source inventory, ownership/provenance, and existing tests.
- [x] Step 2: Establish the current build and representative output baseline without changing source behavior.
- [x] Step 3: Define C++20 compiler settings and C ABI compatibility rules for the Decompiler project.
- [x] Step 4: Convert shared, non-generated implementation code as a buildable pilot and resolve C++ compatibility errors.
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
- Tests: No Decompiler test project appears in the solution and Visual Studio Test Explorer returned no tests for `Project=Decompiler`. Step 2 established a temporary public Capstone API smoke baseline because `Decompiler.c` has no implemented decompilation behavior.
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

## Step 3 Compiler and ABI Rules

- Keep `<LanguageStandard>stdcpp20</LanguageStandard>` for C++ sources in all Debug/Release and Win32/x64 configurations. This setting already exists and requires no project edit.
- During staged conversion, migrate one validated implementation unit at a time to `.cpp` and list it accordingly in the project; do not globally compile all remaining `.c` files as C++. Unconverted `.c` files stay on the existing C17 setting until the final C-only-source removal step.
- Retain the current preprocessor definitions, runtime-library choices, warning settings, and output/intermediate directories. Do not change `ConformanceMode` as part of this step; assess stricter conformance separately if the C++ pilot identifies a need.
- Preserve the Capstone C ABI for public API functions. The public `include/capstone/*.h` headers contain C linkage guards, and `cs.c` includes `capstone/capstone.h`; keep migrated public function definitions tied to those declarations and verify exported names/API behavior during conversion.
- Internal-only implementation declarations may use normal C++ linkage when all participating translation units have been migrated consistently. Do not wrap the entire source tree or internal helpers in `extern "C"` by default.
- The existing `LanguageStandard_C` property can be removed only after no C source units remain (step 7). No `.vcxproj` edit was needed for step 3 because C++20 is already configured for all four project configurations.

## Step 4 C++20 Pilot

- Migrated the shared, non-generated instruction descriptor implementation from `MCInstrDesc.c` to `MCInstrDesc.cpp` and updated the project and Visual Studio filter entries.
- Added `extern "C"` guards around the declarations in `MCInstrDesc.h` so the converted definitions retain the symbol names required by the remaining C translation units.
- The first Win32 rebuild exposed C1853 because the pilot inherited the C-created precompiled header. Disabled precompiled-header use for `MCInstrDesc.cpp` only; no shared PCH or output/intermediate path changes were made.
- Debug Win32 and x64 full project rebuilds both succeeded with 0 errors. Warning counts remained 579 for Win32 and 695 for x64, matching the baseline counts.
- `dumpbin /symbols` showed C-style external names (for example `_MCOperandInfo_isPredicate` and `_MCInstrDesc_get` on Win32), confirming mixed C/C++ callers still resolve the pilot functions.
- Re-ran the temporary public API smoke test successfully. Output remained `0x1000: mov rax, rbx`, `0x1003: nop`, and `0x1004: ret`; temporary source/object/executable artifacts were removed.

## Step 5 Architecture Batches (In Progress)

- Migrated seven X86 sources to C++20: `X86DisassemblerDecoder.cpp`, `X86Disassembler.cpp`, `X86InstPrinterCommon.cpp`, `X86Module.cpp`, `X86ATTInstPrinter.cpp`, and `X86IntelInstPrinter.cpp`; `X86Mapping.c` remains C after its C++ conversion exposed extensive integer-to-enum errors.
- Added the required C-linkage guards for declarations shared with remaining C units and disabled the C-created PCH for each migrated C++ source. Added explicit casts for decoder callback/pointer conversions, X86 operand enums, and X86 module allocation/mode values.
- Debug Win32 and x64 full rebuilds pass after the X86 batch (579/695 existing warnings). The Win32 public API smoke test retains baseline output: `mov rax, rbx`, `nop`, and `ret` at addresses `0x1000`, `0x1003`, and `0x1004`.
- Converted all architecture module initialization sources to C++20 except those already counted as migrated; this includes MOS65XX, M680X, WASM, EVM, BPF, HPPA, SH, M68K, SystemZ, XCore, AArch64, Alpha, ARC, ARM, Mips, PowerPC, RISCV, Sparc, TMS320C64x, TriCore, Xtensa, and LoongArch. Added explicit allocator casts and enum-preserving assignments where required by C++.
- Debug Win32 and x64 full project rebuilds pass for the converted module batch (579/695 warnings). The architecture inventory now has 72 remaining `.c` files, including non-module implementation units; therefore step 5 remains unchecked and in progress.
