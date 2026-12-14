# Emulator Project Status

## Milestones

- [x] **1. Solution & Project Wiring** — The solution already registers DosEmulator, EmulatorLib, and EmulatorTest. Project include paths and EmulatorTest's EmulatorLib reference are wired; DosEmulator uses an emulator-local vcpkg manifest with SDL2. DosEmulator and EmulatorTest build successfully in Debug x64. Existing output/intermediate paths are preserved.
- [ ] **3. i386 CPU Core & Prefix/ModR/M/SIB Decoder** — Implement `CPU386`, general-register views, EIP/EFLAGS, control and descriptor registers, operand/address-size overrides, and full 16/32-bit ModR/M plus SIB decoding. Add decoder coverage.
- [x] **2. 32-Bit Memory & Segment Translation** — Implemented the 16 MiB default `MemoryBus`, A20 gate, little-endian 8/16/32-bit access, shared Real/Protected Mode segment descriptor cache and translation with limit/access checks, and focused Native Unit Tests. EmulatorLib, EmulatorTest, and DosEmulator build successfully; all 10 EmulatorTest tests pass.
- [ ] **4. 16-Bit Real Mode & Native Unit Tests** — Implement the core 16-bit instruction subset, INT 10h/16h/21h, `.COM` and MZ `.EXE` loading, and Native Unit Tests for flags, addressing, and execution.
- [ ] **5. 32-Bit Protected Mode & DPMI** — Implement descriptor-table/control-register instructions, protected-mode far jumps, GDT loading, 32-bit stack/call frames, basic INT 31h services, and Protected Mode tests.
- [ ] **6. VGA Renderer & Entry Point** — Add headless 80x25 text and Mode 13h framebuffer rendering to EmulatorLib; connect SDL2 presentation and input in `DosEmulator/main.cpp`.

## Current Outstanding Work

Milestones 2–6 are not implemented. Keep subsequent implementation and status updates confined to `source/Tools2/Emulator`; do not touch sibling projects. Update this file as milestones are completed and note any blockers or deferred items.
