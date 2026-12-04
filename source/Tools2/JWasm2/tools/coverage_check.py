#!/usr/bin/env python3
"""Check a curated ISA coverage manifest against data/x86_isa.def."""

from __future__ import annotations

import argparse
import json
import pathlib
import sys

import tablegen


def operand_signature(text_operands: list[str] | tuple) -> tuple:
	return tuple((kind, int(size)) for kind, size in (item.split(":", 1) for item in text_operands))


def encoding_signature(row: dict) -> tuple:
	return (
		row["map"], row["op1"], row["op2"], row["modrm_kind"], row["extension"], row["prefix"],
		row["rexw"], row["vex_l"], row["vex_pp"], row["vex_map"], row["vex_w"], row["vvvv"],
		row["opcode_register"], row["fixed_modrm"],
		row.get("operand_size", 0),
	)


def manifest_operand_signature(operands: object, path: pathlib.Path, context: str) -> tuple:
	if not isinstance(operands, list) or len(operands) > 3:
		raise ValueError(f"{path}: {context} must be an operand array with at most three entries")
	signature = []
	for item in operands:
		if not isinstance(item, str):
			raise ValueError(f"{path}: invalid operand pattern in {context}")
		pieces = item.split(":")
		if len(pieces) != 2 or pieces[0] not in tablegen.KINDS:
			raise ValueError(f"{path}: invalid operand pattern '{item}' in {context}")
		try:
			size = int(pieces[1], 10)
		except ValueError as exc:
			raise ValueError(f"{path}: invalid operand size in '{item}' in {context}") from exc
		kind = pieces[0]
		if size not in tablegen.SIZES:
			raise ValueError(f"{path}: unsupported operand size {size} in {context}")
		required_size = {"acc": None, "xmm": 128, "ymm": 256, "mm": 64, "sreg": 16, "st": 80, "st0": 80, "cl": 8}.get(kind)
		if required_size is not None and size != required_size:
			raise ValueError(f"{path}: {kind} operands must be {required_size} bits in {context}")
		signature.append((kind, size))
	return tuple(signature)


def load_manifest(path: pathlib.Path) -> dict:
	manifest = json.loads(path.read_text(encoding="utf-8"))
	if not isinstance(manifest, dict) or type(manifest.get("schema_version")) is not int or \
		manifest.get("schema_version") != 1 or not isinstance(manifest.get("families"), dict):
		raise ValueError(f"{path}: unsupported coverage manifest schema")
	if not isinstance(manifest.get("scope"), str) or not manifest["scope"].strip():
		raise ValueError(f"{path}: coverage manifest needs a non-empty scope")
	if set(manifest) - {"schema_version", "scope", "families", "alias_groups"}:
		raise ValueError(f"{path}: unsupported coverage manifest field")
	if not isinstance(manifest.get("alias_groups"), list):
		raise ValueError(f"{path}: alias_groups must be an array")
	required = set()
	for family, entries in manifest["families"].items():
		if not isinstance(family, str) or not family.strip() or not isinstance(entries, list):
			raise ValueError(f"{path}: family '{family}' must be an array")
		for entry in entries:
			if not isinstance(entry, dict) or set(entry) not in (
				{"mnemonic", "operands", "feature"}, {"mnemonic", "operands", "feature", "modes"},
				{"mnemonic", "operands", "feature", "modes", "generation"}):
				raise ValueError(f"{path}: invalid requirement in family '{family}'")
			if not isinstance(entry["mnemonic"], str) or not tablegen.MNEMONIC.fullmatch(entry["mnemonic"]):
				raise ValueError(f"{path}: invalid mnemonic in family '{family}'")
			if not isinstance(entry["feature"], str) or not entry["feature"]:
				raise ValueError(f"{path}: invalid requirement field in family '{family}'")
			features = entry["feature"].split("+")
			if len(set(features)) != len(features) or any(feature not in tablegen.FEATURES for feature in features):
				raise ValueError(f"{path}: unsupported or duplicate feature in family '{family}'")
			operand_pattern = manifest_operand_signature(entry["operands"], path, f"family '{family}'")
			if "modes" in entry and (not isinstance(entry["modes"], list) or not entry["modes"] or
				any(type(mode) is not int or mode not in (16, 32, 64) for mode in entry["modes"]) or
				len(set(entry["modes"])) != len(entry["modes"])):
				raise ValueError(f"{path}: invalid execution modes in family '{family}'")
			if "generation" in entry and (not isinstance(entry["generation"], str) or
				entry["generation"] not in tablegen.GENERATION_NAMES):
				raise ValueError(f"{path}: invalid CPU generation in family '{family}'")
			signature = (entry["mnemonic"], operand_pattern, entry["feature"])
			if signature in required:
				raise ValueError(f"{path}: duplicate requirement {signature}")
			required.add(signature)
	for group in manifest["alias_groups"]:
		if not isinstance(group, dict) or set(group) != {"family", "members", "operands"}:
			raise ValueError(f"{path}: invalid alias group")
		if not isinstance(group["family"], str) or not group["family"].strip():
			raise ValueError(f"{path}: alias group needs a family name")
		members = group["members"]
		if not isinstance(members, list) or len(members) < 2 or \
			any(not isinstance(member, str) or not tablegen.MNEMONIC.fullmatch(member) for member in members) or \
			len(set(members)) != len(members):
			raise ValueError(f"{path}: alias group needs at least two unique mnemonic members")
		if not isinstance(group["operands"], list) or not group["operands"]:
			raise ValueError(f"{path}: each alias group needs at least two members and operand forms")
		forms = [manifest_operand_signature(form, path, f"alias group '{group['family']}'") for form in group["operands"]]
		if len(set(forms)) != len(forms):
			raise ValueError(f"{path}: alias group '{group['family']}' has duplicate operand forms")
	return manifest


def validate(manifest: dict, rows: list[dict]) -> tuple[list[str], dict]:
	by_mnemonic: dict[str, list[dict]] = {}
	by_form: dict[tuple, list[dict]] = {}
	for row in rows:
		by_mnemonic.setdefault(row["mnemonic"], []).append(row)
		by_form.setdefault((row["mnemonic"], row["operands"]), []).append(row)

	issues = []
	for (mnemonic, operands), candidates in by_form.items():
		conflicting = False
		for index, left in enumerate(candidates):
			left_modes = set(left["modes"]) or {16, 32, 64}
			for right in candidates[index + 1:]:
				right_modes = set(right["modes"]) or {16, 32, 64}
				if left_modes & right_modes and encoding_signature(left) != encoding_signature(right):
					conflicting = True
					break
			if conflicting:
				break
		if conflicting:
			readable = ",".join(f"{kind}:{size}" for kind, size in operands) or "-"
			issues.append(f"conflicting definition {mnemonic}|{readable}")
	required_count = 0
	covered_count = 0
	for family, entries in manifest["families"].items():
		for entry in entries:
			required_count += 1
			operands = operand_signature(entry["operands"])
			required_features = set(entry["feature"].split("+"))
			candidates = [row for row in by_mnemonic.get(entry["mnemonic"], [])
				if row["operands"] == operands and required_features.issubset(row["features"]) and
				("generation" not in entry or entry["generation"] == row["generation"])]
			if "modes" in entry and candidates:
				available_modes = set().union(*(set(row["modes"]) or {16, 32, 64} for row in candidates))
				if not set(entry["modes"]).issubset(available_modes):
					candidates = []
			if candidates:
				covered_count += 1
				conflicting = False
				for index, left in enumerate(candidates):
					left_modes = set(left["modes"]) or {16, 32, 64}
					for right in candidates[index + 1:]:
						right_modes = set(right["modes"]) or {16, 32, 64}
						if left_modes & right_modes and encoding_signature(left) != encoding_signature(right):
							conflicting = True
							break
					if conflicting:
						break
				if conflicting:
					readable = ",".join(entry["operands"]) or "-"
					issues.append(f"ambiguous [{family}] {entry['mnemonic']}|{readable}|{entry['feature']}")
			else:
				readable = ",".join(entry["operands"]) or "-"
				issues.append(f"missing [{family}] {entry['mnemonic']}|{readable}|{entry['feature']}")

	aliases_checked = 0
	for group in manifest.get("alias_groups", []):
		operands = [operand_signature(form) for form in group["operands"]]
		for operand_pattern in operands:
			signatures = []
			missing_members = []
			for mnemonic in group["members"]:
				candidates = [row for row in by_mnemonic.get(mnemonic, []) if row["operands"] == operand_pattern]
				if not candidates:
					missing_members.append(mnemonic)
				else:
					signatures.append((mnemonic, candidates))
			if missing_members:
				issues.append(f"alias group {group['family']} missing {'/'.join(missing_members)} form {','.join(f'{k}:{v}' for k, v in operand_pattern) or '-'}")
				continue
			reference = encoding_signature(signatures[0][1][0])
			if any(encoding_signature(candidate) != reference
				for _, candidates in signatures for candidate in candidates):
				issues.append(f"alias group {group['family']} encoding mismatch: {'/'.join(group['members'])} form {','.join(f'{k}:{v}' for k, v in operand_pattern) or '-'}")
			else:
				aliases_checked += 1

	summary = {
		"seed_rows": len(rows),
		"seed_mnemonics": len(by_mnemonic),
		"required_forms": required_count,
		"covered_forms": covered_count,
		"missing_forms": required_count - covered_count,
		"alias_forms_checked": aliases_checked,
		"issues": len(issues),
	}
	return issues, summary


def _run_self_tests() -> None:
	manifest = {
		"schema_version": 1,
		"families": {
			"shift": [
				{"mnemonic": "shl", "operands": ["cl:8"], "feature": "BASE"},
			],
		},
		"alias_groups": [],
	}

	rows_exact = [{
		"mnemonic": "shl", "operands": operand_signature(["cl:8"]), "features": {"BASE"},
		"map": "1B", "op1": 0xd2, "op2": 0, "modrm_kind": "OpcodeExtension", "extension": 4,
		"prefix": "None", "rexw": False, "vex_l": None, "vex_pp": None, "vex_map": None,
		"vex_w": None, "vvvv": None, "opcode_register": False, "fixed_modrm": None, "operand_size": 0,
		"modes": [],
	}]
	issues, summary = validate(manifest, rows_exact)
	assert not issues
	assert summary["required_forms"] == 1
	assert summary["covered_forms"] == 1

	rows_mismatch = [
		{"mnemonic": "shl", "operands": operand_signature(["r:8"]), "features": {"BASE"}, "modes": []},
	]
	issues, summary = validate(manifest, rows_mismatch)
	assert issues
	assert summary["required_forms"] == 1
	assert summary["covered_forms"] == 0


def main() -> int:
	parser = argparse.ArgumentParser(description=__doc__)
	parser.add_argument("--manifest", type=pathlib.Path)
	parser.add_argument("--input", type=pathlib.Path)
	parser.add_argument("--self-test", action="store_true", help="run internal self-checks and exit")
	parser.add_argument("--strict", action="store_true", help="return failure when any coverage gap is found")
	args = parser.parse_args()
	if args.self_test:
		_run_self_tests()
		return 0
	root = pathlib.Path(__file__).resolve().parents[1]
	manifest_path = args.manifest or root / "data" / "isa_coverage.json"
	seed_path = args.input or root / "data" / "x86_isa.def"
	try:
		manifest = load_manifest(manifest_path)
		rows = tablegen.load_rows(seed_path)
		issues, summary = validate(manifest, rows)
	except (OSError, ValueError, json.JSONDecodeError) as exc:
		print(exc, file=sys.stderr)
		return 2

	print(json.dumps(summary, indent=2, sort_keys=True))
	for issue in issues:
		print(issue, file=sys.stderr)
	return 1 if args.strict and issues else 0


if __name__ == "__main__":
	raise SystemExit(main())
