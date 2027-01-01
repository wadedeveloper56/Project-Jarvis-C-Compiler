# Copilot Instructions

## Project Guidelines
- For jwasm2 changes, use C++20 with /std:c++20, /W4, and /permissive-; keep implementation, outputs, and tests isolated inside jwasm2/, and do not touch sibling projects. Use the Microsoft C++ Unit Test Framework for jwasm2test.
- Preserve JWasm2 output and intermediate directory settings; do not modify JWasm2 output/intermediate directory configuration. A full batch build succeeds with the current settings; treat a full batch build and full test run as authoritative validation, preferring the repository's full batch workflow over isolated project paths.
- For JWasm2 Phase 1 acceptance, `JWasm2.rc` is a required resource alongside `main.cpp`; its inclusion is intentional and should be reflected as completed, not treated as an acceptance deviation.
- For JWasm2 Phase 5 work, MASM or the reference assembler at C:\projects\OSDev\temp\originals\JWasm_v221_win32\jwasm.exe are available for comparison. Treat them as corroborating compatibility/output references, not substitutes for independent primary-manual evidence when marking entries audited.

## jwcc2 Guidelines
- Treat jwcc2/** as part of a larger solution; strictly confine inspection and changes to jwcc2/**; do not access or modify sibling projects.
- Preserve the current output and intermediate directory settings for jwcc2 projects; do not modify them in future changes.
- Maintain source/Tools2/JWcc2/missing-pieces.md with each milestone's completion status and outstanding items for jwcc2 milestone work.
- For JWcc2's Masm16 output, ensure that `.386` intended for 16-bit code is followed by `OPTION SEGMENT:USE16`.

## jwrc2 Guidelines
- Maintain jwrc2/missing-pieces.md with each milestone's completion status and outstanding items for jwrc2 milestone work.

## Dump Project Guidelines
- Track project/milestone status in source/Tools2/Dump/missing-pieces.md.

## Emulator Guidelines
- Keep the emulator separate from all sibling projects in the solution; do not inspect, modify, or otherwise touch sibling project files. Confine work to emulator-specific files and only make solution-level changes strictly needed to register/build the emulator.
- Maintain emulator project milestone status and outstanding work in source/Tools2/Emulator/missing-pieces.md, updating it as milestones are completed; keep emulator status tracking separate from sibling projects.

## Phase 6 Assembler Semantics
- Define a bounded core acceptance scope: support labels/constants, data, alignment/reservations, named sections/groups, public/external symbols.
- Explicitly defer PROC/PROTO/INVOKE and STRUCT/UNION/RECORD/TYPEDEF layout.
- Ensure MASM tests use the exact identifier syntax being evaluated (plain `add` versus angle-bracket `<add>`); do not infer syntax behavior from malformed fixture ordering.

## Assembler References
- Verify paths with the absolute workspace location rather than assuming the terminal's current directory. The Assembler primary manuals are located in `C:\projects\OSDev\Project-Jarvis-C-Compiler\source\Tools\Assembler\references`.