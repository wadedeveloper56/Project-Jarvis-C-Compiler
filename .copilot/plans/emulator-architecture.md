# Emulator C++20 Solution Implementation Plan

## Understanding
Implement the emulator solution in six sequential milestones. The target architecture is `EmulatorLib` as a static library containing all core emulator functionality, `DosEmulator.exe` as an application whose only translation unit is `main.cpp`, and `EmulatorTest` using Microsoft's Native Unit Test Framework.

## Assumptions
- Emulator projects are under `source/Tools2/Emulator`:
  - `EmulatorLib/EmulatorLib.vcxproj`
  - `EmulatorTest/EmulatorTest.vcxproj`
  - `DosEmulator/DosEmulator.vcxproj`
- The solution is `source/Tools2/Tools2.slnx`. Inspect or update only its emulator registration/configuration as strictly necessary; do not inspect or modify sibling project files.
- Keep all implementation, test, and dependency configuration changes within emulator-owned files/directories. Do not change shared manifests, sibling projects, or other solution projects; if SDL2 integration cannot be done emulator-locally, document the blocker instead of changing shared configuration.
- Preserve all current output/intermediate directory settings.
- Configure SDL2 with vcpkg using emulator-owned configuration only.
- `DosEmulator/main.cpp` handles only process startup and SDL integration; emulation behavior remains in `EmulatorLib`.

## Existing Project Findings
- `EmulatorLib.vcxproj` is already a C++20 static library with Win32/x64 Debug/Release configurations and PCH enabled. It currently builds only starter implementation code.
- `EmulatorTest.vcxproj` is a Native Unit Test dynamic library using `CppUnitTest.h`, with an empty starter test. Its project reference currently points to `..\Emulator\EmulatorLib\EmulatorLib.vcxproj`, which does not match the provided EmulatorLib location and needs correction. Limit the correction to this emulator-owned project file.
- `DosEmulator.vcxproj` is a C++20 console application that builds only `main.cpp` and references EmulatorLib. It currently preserves shared `bin/tools` and `bin/intermediate` output paths.
- EmulatorLib and EmulatorTest also use shared `bin` output/intermediate directories; keep these settings unchanged.

## Milestones

### 1. Solution & Project Wiring
Inspect `source/Tools2/Tools2.slnx` only as needed to check emulator registration; do not inspect or modify sibling project files. Make only strictly necessary solution-level edits for emulator registration, and otherwise keep all changes in emulator-owned project files/directories. Configure EmulatorLib include directories and project references so DosEmulator and EmulatorTest build/link against it in all supported configurations. Correct EmulatorTest's currently mismatched EmulatorLib reference. Integrate SDL2 through vcpkg using emulator-owned configuration only; do not change shared dependency manifests or sibling projects. Preserve all current output/intermediate paths and validate emulator projects without building or changing sibling projects.

### 2. 32-Bit Memory & Segment Translation (EmulatorLib)
Replace the library starter implementation with a `MemoryBus` backed by `std::vector<uint8_t>`, defaulting to 16 MiB, with configurable A20 behavior and bounds-safe little-endian `read8/16/32` and `write8/16/32` operations. Add segment-register hidden descriptor caches for selector, base, limit, `is_32bit`, and access attributes. Centralize translation and ensure the same cache/translation model supports both 16-bit Real Mode and 32-bit Protected Mode. Cover address limits, A20 wrapping/enabling, and access/width behavior as applicable.

### 3. i386 CPU Core & Prefix/ModR/M/SIB Decoder (EmulatorLib)
Implement `CPU386` with 32-bit general-register storage and consistent EAX/AX/AH/AL-style views, EIP, EFLAGS, CR0–CR3, GDTR, and IDTR. Add instruction-prefix handling for `0x66` and `0x67`, plus full 16-bit and 32-bit ModR/M effective-address decoding including SIB, displacement forms, and default segment selection. Keep decoding/address calculation separately testable and establish decoder coverage before execution depends on it.

### 4. 16-Bit Real Mode & Native Unit Tests (EmulatorLib + EmulatorTest)
Implement the agreed core 16-bit instruction subset and Real Mode execution loop, BIOS/DOS interrupt services INT 10h/16h/21h, and `.COM`/MZ `.EXE` loading. Add categorized Native Unit Test classes using `Microsoft::VisualStudio::CppUnitTestFramework` to verify arithmetic/status flags, ModR/M addressing, interrupt behavior, loader setup, and representative Real Mode instruction sequences. Run these tests under supported solution configurations.

### 5. 32-Bit Protected Mode & DPMI (EmulatorLib + EmulatorTest)
Implement LGDT, LIDT, MOV CR0, protected-mode far jumps, GDT descriptor loading into segment caches, and correct 32-bit stack/call-frame behavior. Add a bounded set of basic INT 31h DPMI services using the emulator's memory and descriptor abstractions. Add Protected Mode/DPMI Native Unit Tests for mode transitions, descriptor/cache contents, control-register effects, far transfers, stack/call behavior, and supported services.

### 6. VGA Renderer & Entry Point (EmulatorLib + DosEmulator.exe)
Implement headless framebuffer generation in EmulatorLib for 80×25 text mode at `0xB8000` and Mode 13h (320×200) at `0xA0000`, independently testable without SDL. In `DosEmulator/main.cpp`, initialize SDL2, present library-produced frames in a window, forward keyboard/input events to the emulator, and handle shutdown/errors. Keep `main.cpp` as the sole executable translation unit and confirm the emulator executable and Native Unit Test project build and run with vcpkg SDL2 available.

## Risks & Open Questions
- SDL2 may currently rely on shared vcpkg configuration; do not modify that shared configuration. If emulator-local SDL2 integration cannot be achieved, record the dependency as a blocker for user direction.
- The desired supported 16-bit and 32-bit instruction/service subsets need explicit acceptance coverage as implementation milestones are executed.
