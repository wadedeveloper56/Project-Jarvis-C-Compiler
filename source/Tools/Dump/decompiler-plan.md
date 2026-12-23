# Decompiler C to C++20 Migration Plan

## Understanding
The target is `source/Tools/Dump/Decompiler/Decompiler.vcxproj`. The project contains a large C implementation with shared decompiler/decoder code and many architecture-specific C source files. The immediate deliverable is a migration plan only; no project files or source files will be changed until the plan is reviewed.

## Assumptions
- Scope is limited to the Decompiler project and files it owns; sibling projects remain untouched.
- The goal is to build the decompiler as C++20 while preserving existing behavior and externally visible C interfaces where required.
- Architecture-specific and generated/vendor-derived sources should be evaluated before bulk conversion; the migration should distinguish conversion necessity from ownership/licensing constraints.
- Build outputs, intermediate directories, and runtime behavior should remain unchanged unless an explicit compatibility requirement demands otherwise.

## Approach
Start by auditing the project configuration and source ownership to establish the actual conversion boundary, then record a passing baseline and representative behavioral checks. Pilot the language transition on shared, non-generated code to expose C-to-C++ incompatibilities and settle ABI/header conventions before converting architecture modules in controlled batches. Keep each batch buildable, add or adapt regression checks for decoding/decompiler output, then remove temporary C compilation paths and validate the final project configuration and full behavior.

## Key Files
- `source/Tools/Dump/Decompiler/Decompiler.vcxproj` - language standard, compile settings, source inclusion, and output/intermediate directories.
- `source/Tools/Dump/Decompiler/Decompiler.c` - application entry point and top-level behavior.
- Shared C sources and public headers under `source/Tools/Dump/Decompiler/` - initial pilot and ABI boundary candidates.
- Architecture directories under `source/Tools/Dump/Decompiler/arch/` - staged conversion groups and architecture coverage.

## Risks & Open Questions
- The project includes a broad architecture decoder implementation; complete conversion may require many source and header edits and could expose C-only constructs or compiler extensions.
- Some sources may be generated or third-party-derived. Their provenance, update workflow, and acceptable modification scope must be confirmed before converting them.
- Public headers or consumers may rely on C linkage; exported symbol names and calling conventions must be preserved.
- Existing automated tests and golden outputs need to be identified; if absent, representative regression coverage will be needed before source conversion.

## Steps
1. Audit Decompiler project settings, source lists, ownership/provenance, and existing tests.
2. Establish the current build and representative output baseline without changing source behavior.
3. Define C++20 compiler settings and C ABI compatibility rules for the Decompiler project.
4. Convert shared, non-generated implementation code as a buildable pilot and resolve C++ compatibility errors.
5. Convert architecture-specific implementation sources in controlled batches while preserving behavior.
6. Add or adapt regression checks for representative architectures and decompiler outputs.
7. Remove temporary C-language compilation paths and finalize the C++20 project configuration.
8. Run the full Decompiler build and regression suite, then document completed conversion scope and remaining exceptions.
