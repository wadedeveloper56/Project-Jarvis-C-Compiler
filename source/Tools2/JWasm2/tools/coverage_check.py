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
	)


def load_manifest(path: pathlib.Path) -> dict:
	manifest = json.loads(path.read_text(encoding="utf-8"))
	if manifest.get("schema_version") != 1 or not isinstance(manifest.get("families"), dict):
		raise ValueError(f"{path}: unsupported coverage manifest schema")
	required = set()
	for family, entries in manifest["families"].items():
		if not isinstance(entries, list):
			raise ValueError(f"{path}: family '{family}' must be an array")
		for entry in entries:
			if set(entry) != {"mnemonic", "operands", "feature"}:
				raise ValueError(f"{path}: invalid requirement in family '{family}'")
			if not isinstance(entry["mnemonic"], str) or not isinstance(entry["feature"], str) or not isinstance(entry["operands"], list):
				raise ValueError(f"{path}: invalid requirement field in family '{family}'")
			operand_pattern = operand_signature(entry["operands"])
			if any(kind not in tablegen.KINDS or size not in tablegen.SIZES for kind, size in operand_pattern):
				raise ValueError(f"{path}: unsupported operand pattern in family '{family}'")
			signature = (entry["mnemonic"], operand_pattern, entry["feature"])
			if signature in required:
				raise ValueError(f"{path}: duplicate requirement {signature}")
			required.add(signature)
	for group in manifest.get("alias_groups", []):
		if not isinstance(group, dict) or len(group.get("members", [])) < 2 or not group.get("operands"):
			raise ValueError(f"{path}: each alias group needs at least two members and operand forms")
	return manifest


def validate(manifest: dict, rows: list[dict]) -> tuple[list[str], dict]:
	by_mnemonic: dict[str, list[dict]] = {}
	for row in rows:
		by_mnemonic.setdefault(row["mnemonic"], []).append(row)

	issues = []
	required_count = 0
	covered_count = 0
	for family, entries in manifest["families"].items():
		for entry in entries:
			required_count += 1
			operands = operand_signature(entry["operands"])
			required_features = set(entry["feature"].split("+"))
			candidates = [row for row in by_mnemonic.get(entry["mnemonic"], [])
				if row["operands"] == operands and required_features.issubset(row["features"])]
			if candidates:
				covered_count += 1
				if len({encoding_signature(row) for row in candidates}) > 1:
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

	rows_exact = [
		{"mnemonic": "shl", "operands": operand_signature(["cl:8"]), "features": {"BASE"}},
	]
	issues, summary = validate(manifest, rows_exact)
	assert not issues
	assert summary["required_forms"] == 1
	assert summary["covered_forms"] == 1

	rows_mismatch = [
		{"mnemonic": "shl", "operands": operand_signature(["r:8"]), "features": {"BASE"}},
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
