```
Create a phased implementation plan in .copilot/plans/ for the emulator Visual C++20 solution consisting of emulatorlib (static lib with 100% of core functionality), emulator (emulator.exe containing only main.cpp), and emulatortest (Microsoft Native Unit Test framework using Microsoft::VisualStudio::CppUnitTestFramework).

Structure the plan into 6 sequential milestones:
1. Solution & Project Wiring: Configure include directories and project references so emulator and emulatortest link cleanly against emulatorlib (with SDL2 linked via vcpkg).
2. 32-Bit Memory & Segment Translation (emulatorlib): Implement MemoryBus (std::vector<uint8_t>, 16MB default, A20 gate, little-endian read8/16/32 & write8/16/32) and SegmentRegister hidden descriptor caches (selector, base, limit, is_32bit, access) used identically by 16-bit Real Mode and 32-bit Protected Mode.
3. i386 CPU Core & Prefix/ModR/M/SIB Decoder (emulatorlib): Implement CPU386 with 32-bit union registers (EAX/AX/AH/AL), EIP, EFLAGS, CR0-CR3, GDTR/IDTR, 0x66/0x67 overrides, and full 16/32-bit ModR/M + SIB decoding.
4. 16-Bit Real Mode & Native Unit Tests (emulatorlib + emulatortest): Implement core 16-bit instructions, INT 10h/16h/21h, and .COM/MZ .EXE loading. Write CppUnitTest test classes in emulatortest verifying flags, ModR/M addressing, and Real Mode execution.
5. 32-Bit Protected Mode & DPMI (emulatorlib + emulatortest): Implement LGDT, LIDT, MOV CR0, far jumps, GDT descriptor loading, 32-bit stack/call frames, and basic INT 31h DPMI services. Add Protected Mode unit tests to emulatortest.
6. VGA Renderer & Entry Point (emulatorlib + emulator.exe): Implement headless framebuffer rendering in emulatorlib (80x25 text mode at 0xB8000 + Mode 13h 320x200 at 0xA0000) and wire SDL2 window presentation + input inside emulator/main.cpp.
 
Inspect the existing .vcxproj files first and ask any clarifying questions before generating the plan.
```