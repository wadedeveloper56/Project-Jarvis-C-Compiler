# JWlink2 Missing Features

Compared against [`jwlink2.instructions.md`](.github/instructions/jwlink2.instructions.md). This report distinguishes confirmed implementation gaps from verification gaps; it does not repeat features that appear implemented.

## Confirmed implementation gaps

1. **Resolved: conflicting target/subsystem switches are diagnosed (`JWL1007`).** `parse_options` now rejects incompatible explicit machine, format, subsystem, DLL, and driver selections, independent of switch order. Unit tests cover the reported `/PE32 /MACHINE:X64` and `/DRIVER /SUBSYSTEM:CONSOLE` conflicts, additional conflicting selections, and compatible combinations. See `JWlink2/JWlink2Lib/src/driver/Options.cpp` and `JWlink2/JWlink2Test/unit/CoffParserTests.cpp`.

2. **Resolved: flat-image base addresses and FLAT16 default origin are applied.** `emit_flat_binary` uses explicit `/BASE` or a default origin of `0x0100` for FLAT16 when calculating section-backed symbols and relocation addresses; raw output offsets remain unchanged. Unit tests verify the explicit base and FLAT16 default through emitted absolute relocations. See `JWlink2/JWlink2Lib/src/emit/FlatEmitter.cpp` and `JWlink2/JWlink2Test/unit/CoffParserTests.cpp`.

3. **Resolved: default entry-point inference covers documented candidates.** PE executable inference includes CRT startup and wide-character candidates (`mainCRTStartup`, `wmainCRTStartup`, `WinMainCRTStartup`, `wWinMainCRTStartup`, `wWinMain`, `wmain`); driver/native inference includes `GsDriverEntry`. Resolution and PE header generation use the same ordered candidate list, and unit tests verify these omitted names. See `JWlink2/JWlink2Lib/src/resolve/EntryPoint.cpp`, `JWlink2/JWlink2Lib/src/resolve/SymbolResolver.cpp`, `JWlink2/JWlink2Lib/src/emit/PeEmitter.cpp`, and `JWlink2/JWlink2Test/unit/CoffParserTests.cpp`.

4. **Resolved: import-library generation supports companion libraries and PE drivers.** DLL outputs with DEF exports and driver outputs generate a sibling `.lib` when `/IMPLIB` is omitted; explicit paths remain supported. PE32/PE32+ driver libraries use COFF short imports, NE DLL libraries use OMF IMPDEF records, and NE drivers without a DEF use their `DriverProc`/`WEP` exports. Integration tests cover automatic PE DLL/driver and NE DLL libraries, plus explicit PE driver `/IMPLIB`. See `JWlink2/JWlink2Lib/src/driver/Driver.cpp` and `JWlink2/JWlink2Test/unit/PeEmitterTests.cpp`.

5. **Resolved: PE image-base and input-section alignment are validated.** PE emission reports `JWL4004` when an image base is not 64-KiB aligned or an input section alignment is zero or not a power of two. Tests cover invalid values and accept aligned bases with power-of-two section alignment for PE32 and PE32+. See `JWlink2/JWlink2Lib/src/emit/PeEmitter.cpp` and `JWlink2/JWlink2Test/unit/PeEmitterTests.cpp`.

6. **PE32/PE32+ header struct size assertions are absent.** DOS, COFF, archive, import-object, and OMF wire structs are packed and size-asserted in `JWlink2/JWlink2Lib/include/jwlink2/io/FormatHeaders.h`, but PE headers are serialized field-by-field in `JWlink2/JWlink2Lib/src/emit/PeEmitter.cpp`; there are no packed PE32/PE32+ header structs or corresponding `static_assert`s as required by the coding rules.

## Verification gaps

These behaviors appear implemented in code, but the current tests do not establish the specific requirement end-to-end:

- **Kernel driver imports:** PE emission collects import metadata generically and builds `.idata`, but there is no driver integration test using `ntoskrnl.exe` or `hal.dll`. Add a test that resolves a short-import library, links a `.sys`, and verifies its import directory with `dumpbin /imports`.
- **Preserved input `.reloc` data:** The PE emitter preserves input `.reloc` bytes and appends generated base relocations, but current PE tests validate generated relocations rather than a preexisting relocation section.
- **Diagnostic edge cases:** `JWL3007` is implemented when `/MACHINE:` conflicts with an input object, but no test asserts that exact diagnostic. The option parser now has unit coverage for `/MACHINE`/subsystem conflicts; negative end-to-end CLI tests are still absent.
- **Documented entry-point variants:** CRT startup, wide-character, and `GsDriverEntry` inference candidates are covered by resolver unit tests; broader end-to-end PE emission coverage for every candidate remains absent.
