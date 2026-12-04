# Copilot Instructions

## Project Guidelines
- For jwasm2 changes, use C++20 with /std:c++20, /W4, and /permissive-; keep implementation, outputs, and tests isolated inside jwasm2/, and do not touch sibling projects. Use the Microsoft C++ Unit Test Framework for jwasm2test.
- Preserve JWasm2 output and intermediate directory settings; do not modify JWasm2 output/intermediate directory configuration. A full batch build succeeds with the current settings.
- Use the Intel and AMD reference manuals located at C:\projects\OSDev\Project-Jarvis-C-Compiler\manuals for JWasm2 Phase 5 instruction auditing and citations.

## Phase 6 Assembler Semantics
- Define a bounded core acceptance scope: support labels/constants, data, alignment/reservations, named sections/groups, public/external symbols.
- Explicitly defer PROC/PROTO/INVOKE and STRUCT/UNION/RECORD/TYPEDEF layout.