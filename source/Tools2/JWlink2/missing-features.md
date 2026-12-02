# JWlink2 Missing Features

Compared against [`jwlink2.instructions.md`](.github/instructions/jwlink2.instructions.md). This report distinguishes confirmed implementation gaps from verification gaps; it does not repeat features that appear implemented.

## Confirmed implementation gaps

1. **Resolved: conflicting target/subsystem switches are diagnosed (`JWL1007`).** `parse_options` now rejects incompatible explicit machine, format, subsystem, DLL, and driver selections, independent of switch order. Unit tests cover the reported `/PE32 /MACHINE:X64` and `/DRIVER /SUBSYSTEM:CONSOLE` conflicts, additional conflicting selections, and compatible combinations. See `JWlink2/JWlink2Lib/src/driver/Options.cpp` and `JWlink2/JWlink2Test/unit/CoffParserTests.cpp`.

2. **Resolved: flat-image base addresses and FLAT16 default origin are applied.** `emit_flat_binary` uses explicit `/BASE` or a default origin of `0x0100` for FLAT16 when calculating section-backed symbols and relocation addresses; raw output offsets remain unchanged. Unit tests verify the explicit base and FLAT16 default through emitted absolute relocations. See `JWlink2/JWlink2Lib/src/emit/FlatEmitter.cpp` and `JWlink2/JWlink2Test/unit/CoffParserTests.cpp`.

3. **Resolved: default entry-point inference covers documented candidates.** PE executable inference includes CRT startup and wide-character candidates (`mainCRTStartup`, `wmainCRTStartup`, `WinMainCRTStartup`, `wWinMainCRTStartup`, `wWinMain`, `wmain`); driver/native inference includes `GsDriverEntry`. Resolution and PE header generation use the same ordered candidate list, and unit tests verify these omitted names. See `JWlink2/JWlink2Lib/src/resolve/EntryPoint.cpp`, `JWlink2/JWlink2Lib/src/resolve/SymbolResolver.cpp`, `JWlink2/JWlink2Lib/src/emit/PeEmitter.cpp`, and `JWlink2/JWlink2Test/unit/CoffParserTests.cpp`.

4. **Resolved: import-library generation supports companion libraries and PE drivers.** DLL outputs with DEF exports and driver outputs generate a sibling `.lib` when `/IMPLIB` is omitted; explicit paths remain supported. PE32/PE32+ driver libraries use COFF short imports, NE DLL libraries use OMF IMPDEF records, and NE drivers without a DEF use their `DriverProc`/`WEP` exports. Integration tests cover automatic PE DLL/driver and NE DLL libraries, plus explicit PE driver `/IMPLIB`. See `JWlink2/JWlink2Lib/src/driver/Driver.cpp` and `JWlink2/JWlink2Test/unit/PeEmitterTests.cpp`.

5. **Resolved: PE image-base and input-section alignment are validated.** PE emission reports `JWL4004` when an image base is not 64-KiB aligned or an input section alignment is zero or not a power of two. Tests cover invalid values and accept aligned bases with power-of-two section alignment for PE32 and PE32+. See `JWlink2/JWlink2Lib/src/emit/PeEmitter.cpp` and `JWlink2/JWlink2Test/unit/PeEmitterTests.cpp`.

6. **Resolved: packed PE32/PE32+ header structures and size assertions are defined.** `FormatHeaders.h` now defines packed PE DOS stub, signature, data directory, PE32 and PE32+ optional headers, and section header structures with compile-time size and key-offset assertions. Tests verify the structure sizes and emitted PE header offsets for both PE widths. See `JWlink2/JWlink2Lib/include/jwlink2/io/FormatHeaders.h`, `JWlink2/JWlink2Test/unit/BinaryUtilityTests.cpp`, and `JWlink2/JWlink2Test/unit/PeEmitterTests.cpp`.

## Verification gaps

These behaviors appear implemented in code, but the current tests do not establish the specific requirement end-to-end:

1. **Resolved: kernel driver imports are verified end to end.** An x64 `.sys` integration test resolves `KeBugCheckEx` from a COFF short-import library naming `ntoskrnl.exe`, links the driver, and verifies both the DLL and symbol in `dumpbin /imports` output. See `JWlink2/JWlink2Test/unit/PeEmitterTests.cpp` and the short-import fixtures in `JWlink2/JWlink2Test/testkit/ObjectBuilders.cpp`.
2. **Resolved: preserved input `.reloc` data is verified.** A PE emitter regression test provides a preexisting relocation block and verifies the relocation directory references a single output `.reloc` section containing the original bytes unchanged. Input `.reloc` sections are excluded from ordinary section layout and merged into the synthesized relocation section, where generated base relocations are appended. See `JWlink2/JWlink2Lib/src/layout/PeLayout.cpp`, `JWlink2/JWlink2Lib/src/emit/PeEmitter.cpp`, and `JWlink2/JWlink2Test/unit/PeEmitterTests.cpp`.
3. **Resolved: `/MACHINE:` conflicts with an input object are verified as `JWL3007`.** A resolver unit test supplies an X86 object for an X64 target and asserts the exact error code, message, module context, and formatted diagnostic. Broader negative end-to-end CLI tests remain absent. See `JWlink2/JWlink2Lib/src/resolve/SymbolResolver.cpp` and `JWlink2/JWlink2Test/unit/CoffParserTests.cpp`.
4. **Documented entry-point variants:** CRT startup, wide-character, and `GsDriverEntry` inference candidates are covered by resolver unit tests; broader end-to-end PE emission coverage for every candidate remains absent.
