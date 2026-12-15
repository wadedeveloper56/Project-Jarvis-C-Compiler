# Emulator Project Status

## Milestones

- [x] **1. Solution & Project Wiring** — The solution already registers DosEmulator, EmulatorLib, and EmulatorTest. Project include paths and EmulatorTest's EmulatorLib reference are wired; DosEmulator uses an emulator-local vcpkg manifest with SDL2. DosEmulator and EmulatorTest build successfully in Debug x64. Existing output/intermediate paths are preserved.
- [x] **2. 32-Bit Memory & Segment Translation** — Implemented the 16 MiB default `MemoryBus`, A20 gate, little-endian 8/16/32-bit access, shared Real/Protected Mode segment descriptor cache and translation with limit/access checks, and focused Native Unit Tests. EmulatorLib, EmulatorTest, and DosEmulator build successfully; all 10 EmulatorTest tests pass.
- [x] **3. i386 CPU Core & Prefix/ModR/M/SIB Decoder** — Implemented `CPU386` with 32-bit union-backed register storage and 16-/8-bit views, EIP/EFLAGS, CR0–CR3, GDTR/IDTR, 0x66/0x67 operand/address-size overrides, and 16-/32-bit ModR/M decoding with SIB, signed displacements, and default segment selection. EmulatorLib, EmulatorTest, and DosEmulator build successfully; all 23 EmulatorTest tests pass.
- [x] **4. 16-Bit Real Mode & Native Unit Tests** — Added a bounded 16-bit execution subset (data movement, arithmetic/logic, stack, branches/calls/returns, segment operations, software interrupts, and HLT), host INT 10h/16h/20h/21h services, `.COM` and MZ `.EXE` loading with relocation support, and focused Native Unit Tests. EmulatorLib, EmulatorTest, and DosEmulator build successfully; all 27 EmulatorTest tests pass. Interrupts are serviced directly by the host API rather than through emulated IVT handlers; unsupported instructions/services remain deferred.
- [x] **5. 32-Bit Protected Mode & DPMI** — Added LGDT/LIDT, MOV CR0–CR3, GDT descriptor decoding (including granularity/default-size flags), protected-mode segment-cache loads, far JMP/CALL/RET support for same-privilege transfers, and 32-bit stack/call behavior. Added a bounded DPMI INT 31h subset for LDT selector allocation/free and descriptor base/limit/access configuration, DOS memory allocate/resize/free, and linear memory allocate/free. EmulatorLib, EmulatorTest, and DosEmulator build successfully; all 33 EmulatorTest tests pass. Paging, privilege-changing transfers, LDT hardware task state, and broader DPMI services remain deferred.
- [ ] **6. VGA Renderer & Entry Point** — Add headless 80x25 text and Mode 13h framebuffer rendering to EmulatorLib; connect SDL2 presentation and input in `DosEmulator/main.cpp`.

## Current Outstanding Work

Milestone 6 remains outstanding. Keep subsequent implementation and status updates confined to `source/Tools2/Emulator`; do not touch sibling projects. Update this file as milestones are completed and note any blockers or deferred items.

## Possible Future Improvements

- Add a real command-line interface with `--help`, explicit image-type selection, and clear argument validation. `DosEmulator` currently accepts a COM/MZ image path as its first argument but always opens the SDL window; it is not a DOS command prompt or a headless CLI.
- Add a headless execution mode with configurable instruction limits, deterministic handling of guest keyboard reads, and terminal reporting of guest output and exit status.
- Improve SDL keyboard translation and guest input semantics, including queued input while a program waits, broader scan-code coverage, and explicit handling for full input queues.
- Expand VGA behavior beyond the current basic text/Mode 13h framebuffer renderer, including BIOS mode tracking, font coverage, DAC palette state, and guest-controlled mode transitions.
- Copy or package static SDL2's applicable license notices with distributable builds and document exact vcpkg setup/build prerequisites for clean environments.
- Expand the supported x86 instruction, BIOS, DOS, protected-mode, and DPMI subsets with regression tests; currently unsupported instructions/services remain errors or deferred functionality.
