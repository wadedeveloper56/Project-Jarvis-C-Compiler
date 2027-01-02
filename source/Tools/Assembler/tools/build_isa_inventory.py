#!/usr/bin/env python3
"""Build/check a mode-expanded Phase 5 inventory snapshot from the ISA seed."""

from __future__ import annotations

import argparse
import hashlib
import json
import pathlib
import sys
from collections import Counter

import tablegen

SCHEMA_VERSION = 1
STATUS_VALUES = ["not audited", "audited", "implemented", "tested", "intentionally unsupported"]

# These cases have explicit byte-vector tests in the current test suite.
TEST_EVIDENCE = {
	("K3D", 32): ["JWasm2Test/Phase3Tests.cpp::EncoderCoversThreeDNowInstructionVectors"],
}
CMPS_INS_OUTS_WIDTH_TEST_EVIDENCE = "JWasm2Test/Phase3Tests.cpp::EncoderEmitsCmpsInsAndOutsWidthFormsByExecutionMode"
CMPS_INS_OUTS_WIDTH_TEST_FORMS = {
	("cmps", (("mem", width), ("mem", width)), mode)
	for width, modes in ((8, (16, 32, 64)), (16, (16, 32, 64)), (32, (16, 32, 64)), (64, (64,)))
	for mode in modes
} | {
	("ins", (("mem", width), ("reg", 16)), mode)
	for width in (8, 16, 32)
	for mode in (16, 32, 64)
} | {
	("outs", (("reg", 16), ("mem", width)), mode)
	for width in (8, 16, 32)
	for mode in (16, 32, 64)
}
CMPS_INS_OUTS_WIDTH_TEST_EVIDENCE = "JWasm2Test/Phase3Tests.cpp::EncoderEmitsCmpsInsAndOutsWidthFormsByExecutionMode"
CMPS_INS_OUTS_WIDTH_TEST_FORMS = {
	("cmps", (("mem", width), ("mem", width)), mode)
	for width, modes in ((8, (16, 32, 64)), (16, (16, 32, 64)), (32, (16, 32, 64)), (64, (64,)))
	for mode in modes
} | {
	("ins", (("mem", width), ("reg", 16)), mode)
	for width in (8, 16, 32)
	for mode in (16, 32, 64)
} | {
	("outs", (("reg", 16), ("mem", width)), mode)
	for width in (8, 16, 32)
	for mode in (16, 32, 64)
}
PSHUFB_TEST_EVIDENCE = "JWasm2Test/Phase3Tests.cpp::EncoderEmitsPshufbRegisterAndMemoryFormsInAllExecutionModes"
PSHUFB_TEST_FORMS = {
	("pshufb", (("xmm", 128), ("rm", 128)), mode) for mode in (16, 32, 64)
}
SSSE3_XMM_TEST_EVIDENCE = "JWasm2Test/Phase3Tests.cpp::EncoderEmitsSsse3XmmLegacyFormsInAllExecutionModes"
SSSE3_XMM_TEST_FORMS = {
	(mnemonic, (("xmm", 128), ("rm", 128)), mode)
	for mnemonic in ("pabsb", "pabsd", "pabsw", "phaddd", "phaddw", "pmaddubsw", "psignb", "psignd", "psignw")
	for mode in (16, 32, 64)
}
SSE2_PACKED_INTEGER_TEST_EVIDENCE = "JWasm2Test/Sse2PackedIntegerTests.cpp::EncoderEmitsPackedIntegerXmmFormsInAllExecutionModes"
SSE2_PACKED_INTEGER_TEST_FORMS = {
	(mnemonic, (("xmm", 128), ("rm", 128)), mode)
	for mnemonic in ("paddd", "paddw", "pcmpeqd", "pcmpgtd", "pmuludq", "psubd")
	for mode in (16, 32, 64)
}
STOS_WIDTH_TEST_EVIDENCE = "JWasm2Test/StosWidthTests.cpp::EncoderEmitsStosWidthFormsByExecutionMode"
STOS_WIDTH_TEST_FORMS = {
	("stos", (("mem", width),), mode)
	for width, modes in ((8, (16, 32, 64)), (16, (16, 32, 64)), (32, (16, 32, 64)), (64, (64,)))
	for mode in modes
}
STRING_WIDTH_TEST_EVIDENCE = "JWasm2Test/StringWidthTests.cpp::EncoderEmitsMovsLodsAndScasWidthFormsByExecutionMode"
STRING_WIDTH_TEST_FORMS = {
	("movs", (("mem", width), ("mem", width)), mode)
	for width in (8, 16, 32)
	for mode in (16, 32, 64)
} | {
	(mnemonic, (("mem", width),), mode)
	for mnemonic in ("lods", "scas")
	for width in (8, 16, 32)
	for mode in (16, 32, 64)
} | {
	(mnemonic, signature, 64)
	for mnemonic, signature in (
		("movs", (("mem", 64), ("mem", 64))),
		("lods", (("mem", 64),)),
		("scas", (("mem", 64),)),
	)
}

VMX_TEST_FORMS = {
	("vmcall", (), 64), ("vmxoff", (), 64), ("vmlaunch", (), 64), ("vmresume", (), 64),
	("vmptrld", (("mem", 32),), 32), ("vmptrld", (("mem", 64),), 64),
	("vmptrst", (("mem", 32),), 32), ("vmptrst", (("mem", 64),), 64),
	("vmclear", (("mem", 32),), 32), ("vmclear", (("mem", 64),), 64),
	("vmxon", (("mem", 32),), 32), ("vmxon", (("mem", 64),), 64),
	("vmread", (("reg", 32), ("reg", 32)), 32),
	("vmread", (("reg", 32), ("rm", 32)), 64),
	("vmread", (("reg", 64), ("reg", 64)), 64),
	("vmwrite", (("rm", 32), ("reg", 32)), 32),
	("vmwrite", (("rm", 32), ("reg", 32)), 64),
	("vmwrite", (("rm", 64), ("reg", 64)), 64),
	("invept", (("reg", 32), ("mem", 128)), 32),
	("invept", (("reg", 32), ("mem", 128)), 64),
	("invept", (("reg", 64), ("mem", 128)), 64),
	("invvpid", (("reg", 32), ("mem", 128)), 32),
	("invvpid", (("reg", 32), ("mem", 128)), 64),
	("invvpid", (("reg", 64), ("mem", 128)), 64),
}

STRING_TEST_FORMS = {
	("movs", (('mem', 8), ('mem', 8)), 32), ("movs", (('mem', 8), ('mem', 8)), 64),
	("movs", (('mem', 32), ('mem', 32)), 16),
	("stos", (('mem', 8),), 32), ("stos", (('mem', 8),), 64), ("stos", (('mem', 32),), 16),
	("lods", (('mem', 8),), 32), ("lods", (('mem', 8),), 64), ("lods", (('mem', 32),), 16),
	("scas", (('mem', 8),), 32), ("scas", (('mem', 8),), 64), ("scas", (('mem', 32),), 16),
	("cmps", (('mem', 8), ('mem', 8)), 32), ("cmps", (('mem', 8), ('mem', 8)), 64),
	("cmps", (('mem', 32), ('mem', 32)), 16),
	("ins", (('mem', 8), ('reg', 16)), 32), ("ins", (('mem', 8), ('reg', 16)), 64),
	("ins", (('mem', 32), ('reg', 16)), 16),
	("outs", (('reg', 16), ('mem', 8)), 32), ("outs", (('reg', 16), ('mem', 8)), 64),
	("outs", (('reg', 16), ('mem', 32)), 16),
}

K3D_PAGES = {
	"pavgusb": "70-71", "pf2id": "88-89", "pf2iw": "90-91",
	"pfcmpeq": "96-97", "pfcmpge": "98-99", "pfcmpgt": "100-101",
	"pfmax": "103-104", "pfmin": "105-106", "pfmul": "107-108",
	"pfacc": "92-93", "pfadd": "94-95", "pfnacc": "109-111",
	"pfrcp": "115-117", "pfrcpit1": "118-120", "pfrcpit2": "121-123",
	"pfrsqit1": "124-126", "pfrsqrt": "127-129", "pfsub": "130-131",
	"pfsubr": "132-133", "pswapd": "200-202",
}

STRING_CITATIONS = {
	"cmps": ("3-171", "CMPS"), "ins": ("3-451", "INS"),
	"lods": ("3-539", "LODS"), "movs": ("4-107", "MOVS"),
	"outs": ("4-176", "OUTS"), "scas": ("4-592", "SCAS"),
	"stos": ("4-648", "STOS"),
}


def canonical_json(value: object) -> str:
	return json.dumps(value, ensure_ascii=False, sort_keys=True, separators=(",", ":"))


def entry_id(entry: dict) -> str:
	identity = {
		field: entry[field] for field in (
			"mnemonic", "operands", "encoding", "mode", "earliest_generation", "required_features")
	}
	digest = hashlib.sha256(canonical_json(identity).encode("utf-8")).hexdigest()[:16]
	return f"P5-{digest}"


def source_modes(row: dict) -> tuple[int, ...]:
	if row["modes"]:
		return tuple(sorted(row["modes"]))
	return (64,) if "X64" in row["features"] else (16, 32, 64)


def encoding_record(row: dict) -> dict:
	result = {
		"map": row["map"], "opcode": [f"{row['op1']:02X}", f"{row['op2']:02X}"],
		"modrm_kind": row["modrm_kind"], "modrm_extension": row["extension"],
		"fixed_modrm": None if row["fixed_modrm"] is None else f"{row['fixed_modrm']:02X}",
		"opcode_register": row["opcode_register"], "mandatory_prefix": row["prefix"],
		"rex_w": row["rexw"], "vex": {
			"length": row["vex_l"], "pp": row["vex_pp"], "map": row["vex_map"],
			"w": row["vex_w"], "vvvv_operand": row["vvvv"],
		},
		"fixed_operand_size": row["operand_size"],
	}
	return result


def citation_for(row: dict) -> dict:
	mnemonic = row["mnemonic"]
	features = tuple(row["features"])
	if "K3D" in features and mnemonic in K3D_PAGES:
		return {
			"status": "citation recorded; pending independent audit",
			"manual": "26569_APM_v5-r3.13.pdf",
			"reference": f"AMD APM Volume 5, {mnemonic.upper()} instruction entry",
			"printed_pages": K3D_PAGES[mnemonic],
			"evidence_note": "data/isa_phase5_references.md#batch-p5-k3d-core-02",
		}
	string_opcodes = {0x6C, 0x6D, 0x6E, 0x6F, 0xA4, 0xA5, 0xA6, 0xA7, 0xAA, 0xAB, 0xAC, 0xAD, 0xAE, 0xAF}
	string_name = next((name for name in STRING_CITATIONS
		if (mnemonic == name or mnemonic in (name + "b", name + "w", name + "q")
			or (mnemonic == name + "d" and not row["operands"]))
		and row["map"] == "1B" and row["op1"] in string_opcodes), None)
	if string_name:
		page, instruction = STRING_CITATIONS[string_name]
		return {
			"status": "citation recorded; pending independent audit",
			"manual": "64-ia-32-architectures-software-developer-vol-2b-manual.pdf",
			"reference": f"Intel SDM Volume 2B, {instruction} instruction entry",
			"printed_pages": page,
			"evidence_note": "data/isa_phase5_references.md#batch-p5-string-addr-rep-01",
		}
	return {
		"status": "citation required",
		"manual": None,
		"reference": None,
		"printed_pages": None,
		"evidence_note": None,
		"reason": "Entry-level primary-manual citation has not yet been recorded and checked.",
	}


def build_inventory(root: pathlib.Path) -> dict:
	seed = root / "data" / "x86_isa.def"
	manifest_path = root / "data" / "isa_coverage.json"
	rows = tablegen.load_rows(seed)
	manifest = json.loads(manifest_path.read_text(encoding="utf-8"))
	alias_forms: dict[tuple[str, tuple], list[str]] = {}
	alias_groups: dict[tuple[str, str, tuple], dict] = {}
	for group in manifest.get("alias_groups", []):
		for form in group["operands"]:
			signature = tuple((item.split(":", 1)[0], int(item.split(":", 1)[1])) for item in form)
			alias_groups[(group["family"], group["members"][0], signature)] = group
			for member in group["members"]:
				alias_forms.setdefault((member, signature), []).append(group["family"])

	entries = []
	for row in rows:
		operands = [[kind, size] for kind, size in row["operands"]]
		for mode in source_modes(row):
			features = list(row["features"])
			mode_basis = "explicit source modes" if row["modes"] else (
				"X64 feature default" if "X64" in features else
				"source modes omitted; checker interprets as 16+32+64")
			entry = {
				"mnemonic": row["mnemonic"],
				"operands": operands,
				"encoding": encoding_record(row),
				"mode": mode,
				"earliest_generation": row["generation"],
				"required_features": features,
				"mode_basis": mode_basis,
			}
			aliases = sorted(set(alias_forms.get((row["mnemonic"], row["operands"]), [])))
			if aliases:
				entry["alias_groups"] = aliases
			entry["source"] = {"file": "data/x86_isa.def", "line": row["line"]}
			entry["status"] = "implemented"
			entry["status_reason"] = "A matching source definition exists; named test evidence and independent manual audit are tracked separately."
			entry["audit_status"] = "not audited"
			entry["audit_reason"] = "The citation and exact encoding/availability metadata have not been independently checked against the primary manual."
			entry["manual_audit"] = {
				"citation": citation_for(row),
			}
			signature = tuple((kind, size) for kind, size in row["operands"])
			evidence = []
			if "K3D" in features and mode == 32 and signature == (("mm", 64), ("rm", 64)):
				evidence = TEST_EVIDENCE[("K3D", 32)]
			elif (row["mnemonic"], signature, mode) in PSHUFB_TEST_FORMS:
				evidence = [PSHUFB_TEST_EVIDENCE]
			elif (row["mnemonic"], signature, mode) in SSSE3_XMM_TEST_FORMS:
				evidence = [SSSE3_XMM_TEST_EVIDENCE]
			elif (row["mnemonic"], signature, mode) in SSE2_PACKED_INTEGER_TEST_FORMS:
				evidence = [SSE2_PACKED_INTEGER_TEST_EVIDENCE]
			elif (row["mnemonic"], signature, mode) in STOS_WIDTH_TEST_FORMS:
				evidence = [STOS_WIDTH_TEST_EVIDENCE]
			elif (row["mnemonic"], signature, mode) in STRING_WIDTH_TEST_FORMS:
				evidence = [STRING_WIDTH_TEST_EVIDENCE]
			elif (row["mnemonic"], signature, mode) in CMPS_INS_OUTS_WIDTH_TEST_FORMS:
				evidence = [CMPS_INS_OUTS_WIDTH_TEST_EVIDENCE]
			elif (row["mnemonic"], signature, mode) in STRING_TEST_FORMS:
				evidence = ["JWasm2Test/Phase3Tests.cpp::EncoderCoversStringAddressOverridesAndRepeatAliases"]
			elif (row["mnemonic"], signature, mode) in VMX_TEST_FORMS:
				evidence = ["JWasm2Test/Phase3Tests.cpp::EncoderCoversVmxInstructionEncodings"]
			entry["test_evidence"] = evidence
			if evidence:
				entry["status"] = "tested"
				entry["status_reason"] = "The listed vector test exercises this source form and mode; manual audit remains separately pending."
			entry["id"] = entry_id(entry)
			entries.append(entry)

	# Link alias members to concrete inventory entries only when the alias manifest
	# declares an equivalent operand signature and an entry exists in the same mode.
	by_key: dict[tuple, list[dict]] = {}
	for entry in entries:
		key = (entry["mnemonic"], tuple(tuple(item) for item in entry["operands"]), entry["mode"])
		by_key.setdefault(key, []).append(entry)
	for entry in entries:
		links = []
		for group_name in entry.get("alias_groups", []):
			signature = tuple((item[0], item[1]) for item in entry["operands"])
			group = next(group for (family, _, form), group in alias_groups.items()
				if family == group_name and form == signature and entry["mnemonic"] in group["members"])
			for peer in group["members"]:
				if peer == entry["mnemonic"]:
					continue
				peer_key = (peer, tuple(tuple(item) for item in entry["operands"]), entry["mode"])
				peer_entries = by_key.get(peer_key, [])
				links.append({
					"mnemonic": peer,
					"entry_ids": sorted(item["id"] for item in peer_entries),
					"resolution": "linked" if peer_entries else "declared alias, peer form absent in seed for this mode",
				})
		if links:
			entry["alias_relationships"] = links

	# Stable order independent of source-file insertion changes.
	entries.sort(key=lambda item: (item["mnemonic"], item["operands"], item["mode"], item["id"]))
	result = {
		"schema_version": SCHEMA_VERSION,
		"inventory_scope": "Mode-expanded snapshot of current x86_isa.def source rows, enriched from the current curated alias manifest.",
		"complete_manual_inventory": False,
		"inventory_gap": "The architectural manual-derived list of every required instruction/form has not yet been enumerated. Entries absent from the source seed are not represented as individual requirements and must be added from reference-manual review.",
		"status_values": STATUS_VALUES,
		"status_semantics": {
			"not audited": "The requirement has not yet been independently reviewed against the cited primary manual.",
			"audited": "Manual citation and encoding/availability metadata independently reviewed, but not necessarily implemented.",
			"implemented": "A matching source definition exists but lacks named exact-form test evidence.",
			"tested": "Named test evidence exercises the exact form and mode; manual audit remains independently recorded in manual_audit.",
			"intentionally unsupported": "The requirement is in scope but deliberately unsupported, with an explicit reason.",
		},
		"source_rows": len(rows),
		"source_mnemonics": len({row["mnemonic"] for row in rows}),
		"mode_expanded_entries": len(entries),
		"entries": entries,
	}
	result["status_counts"] = dict(sorted(Counter(entry["status"] for entry in entries).items()))
	result["audit_status_counts"] = dict(sorted(Counter(entry["audit_status"] for entry in entries).items()))
	result["citation_status_counts"] = dict(sorted(
		Counter(entry["manual_audit"]["citation"]["status"] for entry in entries).items()))
	return result


def validate_inventory(inventory: dict) -> list[str]:
	issues = []
	if inventory.get("schema_version") != SCHEMA_VERSION:
		issues.append("unsupported inventory schema version")
	if inventory.get("complete_manual_inventory") is not False:
		issues.append("manual inventory completeness must remain false until manual-derived requirements are enumerated")
	entries = inventory.get("entries")
	if not isinstance(entries, list):
		return issues + ["entries must be an array"]
	ids = set()
	keys = set()
	for index, entry in enumerate(entries):
		context = f"entry {index}"
		if entry.get("status") not in STATUS_VALUES:
			issues.append(f"{context}: unsupported status")
		if not entry.get("status_reason"):
			issues.append(f"{context}: missing status reason")
		if entry.get("audit_status") not in STATUS_VALUES[:2] or not entry.get("audit_reason"):
			issues.append(f"{context}: invalid manual audit state")
		if entry.get("mode") not in (16, 32, 64):
			issues.append(f"{context}: invalid execution mode")
		citation = entry.get("manual_audit", {}).get("citation", {})
		if citation.get("status") != "citation required" and not all(
			citation.get(field) for field in ("manual", "reference", "printed_pages", "evidence_note")):
			issues.append(f"{context}: incomplete citation record")
		if entry.get("status") == "tested" and not entry.get("test_evidence"):
			issues.append(f"{context}: tested status requires exact test evidence")
		identity = (entry.get("mnemonic"), canonical_json(entry.get("operands")),
			canonical_json(entry.get("encoding")), entry.get("mode"),
			entry.get("earliest_generation"), canonical_json(entry.get("required_features")))
		if identity in keys:
			issues.append(f"{context}: duplicate encoding/mode requirement")
		keys.add(identity)
		entry_id_value = entry.get("id")
		if not isinstance(entry_id_value, str) or entry_id_value in ids:
			issues.append(f"{context}: missing or duplicate entry id")
		ids.add(entry_id_value)
	for entry in entries:
		for relation in entry.get("alias_relationships", []):
			if relation.get("resolution") == "linked":
				peers = [candidate for candidate in entries if candidate.get("id") in relation.get("entry_ids", [])]
				if not peers or any(peer.get("mode") != entry.get("mode") or
					peer.get("mnemonic") != relation.get("mnemonic") for peer in peers):
					issues.append(f"{entry.get('id')}: alias points to missing or mismatched mode peer")
			elif not relation.get("mnemonic"):
				issues.append(f"{entry.get('id')}: unresolved alias has no peer mnemonic")
	return issues


def main() -> int:
	parser = argparse.ArgumentParser(description=__doc__)
	parser.add_argument("--check", action="store_true", help="fail if the inventory is stale")
	args = parser.parse_args()
	root = pathlib.Path(__file__).resolve().parents[1]
	destination = root / "data" / "isa_requirement_inventory.json"
	try:
		inventory = build_inventory(root)
		issues = validate_inventory(inventory)
		if issues:
			for issue in issues:
				print(issue, file=sys.stderr)
			return 2
		result = json.dumps(inventory, indent=2, ensure_ascii=False) + "\n"
		if args.check:
			current = destination.read_text(encoding="utf-8")
			if current != result:
				print(f"inventory is stale: {destination}", file=sys.stderr)
				return 1
		else:
			destination.write_text(result, encoding="utf-8", newline="\n")
	except (OSError, ValueError, KeyError, TypeError, json.JSONDecodeError) as exc:
		print(exc, file=sys.stderr)
		return 2
	return 0


if __name__ == "__main__":
	raise SystemExit(main())
