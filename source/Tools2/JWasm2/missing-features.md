# JWasm2 missing features and completion roadmap

## Phase 5 — Intel/AMD ISA requirements

Phase 5 remains in progress. The durable working register is [`data/isa_requirement_inventory.json`](data/isa_requirement_inventory.json), generated from current source rows by `tools/build_isa_inventory.py`. It expands each source operand signature and encoding variant into execution-mode records, tracks generation/feature requirements, declared aliases, status and rationale, audit citations, and exact-form test evidence. See [`data/isa_phase5_references.md`](data/isa_phase5_references.md) for cited manual batches and the inventory schema/commands.

The current artifact is expressly **not a complete ISA requirements inventory**. It only enumerates forms already in `data/x86_isa.def`; documented forms absent from the source have not yet been added as individual requirements. Most records still need checked primary-manual citations, mode defaults and feature/generation data require independent review, and alias coverage is limited to the curated manifest. Therefore, `complete_manual_inventory` remains false. Entry/mnemonic/source-row counts are diagnostics only and are not acceptance criteria.

### Required work

1. Enumerate the agreed Phase 5 instruction/form scope from the applicable Intel SDM and AMD APM instruction tables, including all relevant operand signatures and encoding variants. Record each requirement even when no source definition exists.
2. Record mode-specific legality, earliest generation, required feature/extension, aliases, and a precise manual locator for each entry. Resolve alias relationships and mode variants explicitly; do not infer them from mnemonic counts or source defaults.
3. Independently audit each citation and each encoding/availability field. Mark an entry `audited` only after review; keep the audit state distinct from `implemented` and `tested`.
4. Reconcile every audited requirement with implementation. Add named exact-form/mode tests where appropriate; mark intentionally unsupported items only with a specific rationale.
5. Set `complete_manual_inventory` true only after a documented reconciliation demonstrates every in-scope manual requirement has a record and explicit disposition.

### Local workflow

From the JWasm2 root:

- Regenerate the source-derived snapshot: `python tools/build_isa_inventory.py`
- Check that the committed snapshot is current: `python tools/build_isa_inventory.py --check`
- Run Python tooling tests: `python -m unittest discover -s tools -p "test_*.py"`

The JSON is generated; do not edit it manually. A checked-in citation locator is not, by itself, proof that the entry was audited. The generator's mode expansion and test evidence are aids to review, not substitutes for consulting the manuals.

## Phase 6 — bounded assembler semantics

Phase 6 is a separate assembler-semantics milestone, not an extension of the Phase 5 inventory. Its bounded acceptance scope is labels/constants, data, alignment/reservations, named sections/groups, and public/external symbols. `PROC`/`PROTO`/`INVOKE` and `STRUCT`/`UNION`/`RECORD`/`TYPEDEF` layout are explicitly deferred.

Acceptance requires focused parser/assembler tests for each in-scope feature, correct symbol and layout behavior, stable diagnostics for invalid or unresolved input, and no changes to preserved JWasm2 output/intermediate directory configuration. Keep implementation, tests, and generated outputs inside JWasm2.