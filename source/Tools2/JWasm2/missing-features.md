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

### Multi-pass layout and branch relaxation

The current flat-image assembler implements a monotonic iterative layout pass for direct symbolic `JMP` and conditional branches. It initially selects `rel8`, recomputes labels, section offsets, and alignment on each pass, and promotes an out-of-range branch to the target-bitness near form (`rel16` for 16-bit, `rel32` for 32/64-bit). It rejects unresolved targets and cross-section relative branches rather than emitting partial output. This is a bounded implementation, not a general object/linker relocation pipeline.

Regression coverage includes forward/backward `rel8` boundaries, cascaded promotion, alignment recalculation, conditional-branch widening for 16/32-bit targets, and unresolved-target failure atomicity. `CALL`, indirect control transfers, cross-section/external relocations, 64-bit far-target veneers, and an independently configurable convergence/resource limit are not part of this relaxation behavior. Keep the pass monotonic and ensure each added layout-affecting fragment is included in every pass before extending the supported source scope.

## Phase 7 — object output and map files

Phase 7 is in progress. The object-output selector is established as `-f bin|obj`, with `bin` as the compatibility default. `-16 -f obj` writes a bounded 16-bit OMF object; `-32/-64 -f obj` write bounded I386/AMD64 COFF objects. COFF supports named sections, defined labels, undefined externals, absolute constants, COFF long-name string-table entries, and 32-bit PC-relative relocations only. It rejects groups, unsupported relocation forms, invalid targets, and unsupported symbol layouts. `-map <file>` is supported with flat binary output; object-mode maps remain rejected.

The initial format-neutral `ObjectModule` contract now carries sections, groups, deterministically ordered symbol records, relocations, and an optional start-address symbol. Instruction encoding can report symbolic direct-relative fixups with kind/width, PC bias, target symbol, addend, and source location; the assembler maps these to section-relative offsets, including cross-section target references. In relocatable mode, local and external `CALL`/direct-branch references are retained with zero placeholders, while direct symbolic branches use near-width encodings. In 16-bit object mode, `DB`, `DW`, and `DD` accept one label/external plus or minus an integer addend and emit segment-relative `Absolute8`, `Absolute16`, or `Absolute32` fixups (OMF FIXUPP location types 0, 1, and 9). The explicit `FARPTR <symbol>[+/-integer]` directive emits an OMF 16:16 pointer fixup (location type 3). Symbolic 16-bit memory displacements, including absolute and based 16-bit addressing forms, emit `Absolute16` fixups. These data and memory fixups require 16-bit object mode; flat-binary assembly continues resolving supported data expressions to bytes, and `FARPTR` remains rejected in flat output. Current OMF output emits checksummed THEADR/LNAMES/SEGDEF/GRPDEF/PUBDEF/EXTDEF/LEDATA/FIXUPP/MODEND records and supports 16-bit PC-relative fixups to local segment labels and declared external symbols. A single `END <label>` entry is emitted as a MODEND start address when it names a defined label within emitted section contents; invalid, external, and out-of-section entries are rejected. Complex symbolic expressions and widths beyond DB/DW/DD, pointer expressions with more than one integer addend, and memory fixups outside 16-bit address forms remain unsupported. Unsupported relocation kinds/widths, out-of-range target-plus-addend values, inconsistent or >64-KiB sections, invalid target references, and index/name limits fail with diagnostics before opening the destination file. OMF currently uses byte-aligned/public-combine segments with null class/overlay names. The OMF layouts are based on the added TIS Portable Formats Specification v1.1 at `manuals/Omfg.pdf` (not redistributed or modified by this implementation).

The COFF writer follows the section/header/symbol/string table layouts and I386 `REL32` definition in the added Microsoft PE/COFF 1999 specification. AMD64 machine/`REL32` identifiers are checked against the installed Windows SDK, as the 1999 document predates AMD64. COFF symbol auxiliaries, line-number tables, groups, section alignment metadata, `.bss` sizing metadata beyond zero-fill recognition, and unwind records are not yet modeled. The generic ObjectModule currently stores emitted section bytes and size only; zero-fill/reservation semantics need a contract extension before proper `.bss` emission can be claimed.

Map output is a separate text artifact from final assembler layout, not a linker result. The current report names the module, lists sections alphabetically with their lengths, and lists public labels in name order and section/offset order. It identifies all addresses as section-relative offsets and does not claim load addresses or RVAs. The map report intentionally omits entry-point, timestamp, section-class, and symbol-length fields because it is not a linker map and does not model those output values. Both map and binary contents are generated before destination files are opened; assembly/map-generation errors leave existing destinations untouched. Filesystem write failures after opening are not atomic across the two outputs.
