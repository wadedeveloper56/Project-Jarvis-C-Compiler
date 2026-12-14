# JWcc2 Future Improvements

This file tracks outstanding work only. Completed milestone history and validation details have been removed; current user-facing capabilities and usage are documented in [README.md](README.md). Check an item only after implementation and validation are complete, and record target/configuration and test evidence in the completing change.

## Language and front end

- [ ] Define and document the intended C language conformance level and supported subset.
- [ ] Expand parser coverage for unsupported C99 constructs, with positive, negative, and recovery tests.
- [ ] Improve preprocessing conformance for macro expansion, token pasting/stringification, include resolution, and diagnostics.
- [ ] Test source locations through nested includes and macro expansions.

## Semantic analysis and initialization

- [ ] Extend semantic constraints and type conversions toward the documented conformance target.
- [ ] Support additional array, aggregate, and initializer forms, including broader nested-subaggregate and chained/mixed designator combinations.
- [ ] Complete flexible-array-member allocation, initialization, and access semantics, or document explicit permanent exclusions.
- [ ] Expand linkage, declaration compatibility, storage-class, and scope coverage for less common combinations.

## TAC lowering and code generation

- [ ] Close the gap between semantically accepted constructs and complete TAC lowering; diagnose unsupported constructs consistently and add a lowering regression per supported form.
- [ ] Expand integer, pointer, aggregate, and floating-point operations beyond the currently tested subset.
- [ ] Implement hexadecimal floating-constant conversion for MASM or document it as an intentional limitation.
- [ ] Broaden string, compound-literal, alignment, data-layout, and relocation coverage on Masm16, Masm32, and Masm64.
- [ ] Validate newly supported TAC with the real assembler on every applicable target.

## Symbols, ABI, and runtime interoperability

- [ ] Complete cross-target validation for the new startup modules: assemble, link, and run DOS16, Win16, Win32, and Win64 samples, including representative quoted arguments; record exact toolchain/configuration and test evidence.
- [ ] Investigate safe cross-target handling for external C symbols that collide with MASM instruction keywords; preserve clear rejection until syntax, object, link, and runtime behavior are proven.
- [ ] Expand ordinary external-function interoperability beyond the single tested x64 integer call, including additional argument and return types.
- [ ] Add calling-convention runtime coverage for Masm32 and, where supported, Masm16; distinguish assembler-only and executable tests.
- [ ] Expand x64 ABI runtime coverage for stack arguments, register preservation, floating-point positions/returns, variadic calls, and edge cases.
- [ ] Validate global and function symbol interoperability across separately compiled C and JWcc2 objects, including supported linkage cases.
- [ ] State supported ABI/toolchain combinations; do not claim exhaustive ABI conformance until systematically validated.

## Diagnostics and command-line behavior

- [ ] Add automated CLI tests for no-argument usage, `-h`/`--help`, documented options, missing values, invalid options, multiple inputs, and output failures.
- [ ] Keep CLI help synchronized with accepted warning names, target behavior, and argument syntax.
- [ ] Review diagnostic wording, recovery behavior, and warning policy as language coverage grows.

## Tests, tooling, and release

- [ ] Maintain focused tests for lexer, preprocessor, parser, semantics, TAC, and emitters.
- [ ] Maintain repeatable assembler, linker, and runtime validation scripts under `assembler-validation/`, keeping outputs inside JWcc2.
- [ ] Add automated verification of embedded JWcc2 executable file/product version metadata and document the versioning policy.
- [ ] Verify clean Debug and Release builds for Win32 and x64 without changing project output/intermediate directories.
- [ ] Document supported MASM/linker versions, target prerequisites, build steps, and platform limitations.
