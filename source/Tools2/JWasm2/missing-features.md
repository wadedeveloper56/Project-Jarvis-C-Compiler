# Refinements, Out-of-Scope Work, and Possible Additions

This document is limited to work that is not currently implemented or is intentionally bounded. The implemented feature inventory is in [README.md](README.md). Parser recognition of a construct does not imply assembler layout, encoding, or output support.

## Refinements to supported behavior

- **Broader compatibility validation:** Differential tests cover a curated set of OMF16, I386 COFF, and AMD64 COFF cases, not the full MASM/JWasm language or instruction corpus. Increase representative source coverage and reference-assembler comparisons as compatible tools are available. Reference assemblers are optional; when one is unavailable, the C++ test currently logs `SKIP` and returns, which Test Explorer counts as passed rather than skipped.
- **More complete ISA coverage:** The instruction table implements many families, but it is not exhaustive. Continue auditing exact instruction forms, mode constraints, CPU generations, and feature gates against the Intel/AMD manuals and add corresponding tests.
- **Preprocessor and diagnostics robustness:** Continue improving edge-case compatibility and test coverage for nested includes, macro substitutions/local labels, conditional expressions, malformed input, and source-location fidelity.
- **Output and map hardening:** Expand validation of unusual but legal object combinations and document toolchain interoperability limits. Map output remains a pre-link, section-relative report; it cannot provide linker load addresses or RVAs.

## Explicitly out of scope for the bounded assembler semantics

The current assembler semantics deliberately focus on labels/constants, data, alignment/reservations, named sections/groups, and public/external symbols, with a bounded AMD64 `PROC FRAME` object-output subset. The following MASM layout and high-level constructs remain deferred:

- General `PROC`/`ENDP` behavior, procedure parameter/local-variable layout, `PROTO`, and `INVOKE` expansion/code generation.
- `STRUCT`, `UNION`, `RECORD`, and `TYPEDEF` type/layout semantics.
- Full MASM `.MODEL`, `ASSUME`, high-level control-flow, and runtime calling-convention semantics.

Some of these forms may be recognized or represented by parser nodes; that is not a promise of complete assembly support. Unsupported or incomplete cases should continue to produce diagnostics rather than silently emit partial output.

## Possible future additions

- A richer standalone differential runner or reporting adapter that records genuine PASS/FAIL/SKIP outcomes even when the unit-test framework has no dynamic skip result.
- Additional object formats, relocation kinds, addressing forms, and linker-oriented metadata beyond the currently bounded OMF/COFF writers.
- Broader symbol/type metadata, debug information, line tables, and richer map reports, if needed by downstream tools.
- Optional resource/convergence limits and expanded branch-relaxation strategies for larger or more complex inputs.
- Further assembler front-end compatibility features, selected according to concrete source and toolchain needs.
