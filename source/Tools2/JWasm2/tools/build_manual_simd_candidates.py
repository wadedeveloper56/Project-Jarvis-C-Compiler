#!/usr/bin/env python3
"""Build unreviewed Intel SIMD/core/VMX and AMD media/x87 requirement candidates."""

from __future__ import annotations

import argparse
import hashlib
import json
import pathlib
import sys

try:
	from pypdf import PdfReader
except ImportError as exc:
	raise SystemExit("manual extraction requires pypdf") from exc

import tablegen
from manual_form_extract import (
	extract_amd_apm_bookmarked_forms, extract_amd_x87_forms, extract_intel_sse_avx,
	extract_amd_apm_general_forms, extract_amd_apm_media_forms, extract_intel_amd64_candidates,
	extract_intel_core_candidates,
	extract_intel_vmx_forms, merge_candidates,
)


def annotate_source_definition_status(rows: list[dict], source_rows: list[dict]) -> None:
	source_forms = {}
	for source_row in source_rows:
		key = (source_row["mnemonic"], tuple(source_row["operands"]))
		source_forms[key] = source_forms.get(key, 0) + 1
	for row in rows:
		operands = row.get("operands")
		if operands is None or any(size is None for _, size in operands):
			row["source_definition_status"] = "unresolved operand signature"
			row["source_definition_match_count"] = None
		else:
			count = source_forms.get((row["mnemonic"], tuple(tuple(item) for item in operands)), 0)
			row["source_definition_status"] = "matching operand signature" if count else "no matching operand signature"
			row["source_definition_match_count"] = count


def apply_manual_reviews(rows: list[dict], review_data: dict) -> None:
	reviews = review_data.get("reviews")
	if not isinstance(reviews, list):
		raise ValueError("manual review ledger must contain a reviews array")
	by_id = {row["id"]: row for row in rows}
	seen = set()
	for review in reviews:
		if not isinstance(review, dict):
			raise ValueError("manual review entry must be an object")
		requirement_id = review.get("requirement_id")
		if requirement_id in seen:
			raise ValueError(f"duplicate manual review for {requirement_id}")
		seen.add(requirement_id)
		row = by_id.get(requirement_id)
		if row is None:
			raise ValueError(f"manual review references unknown requirement {requirement_id}")

		if review.get("review_type") != "transcription-only":
			raise ValueError(f"unsupported review type for {requirement_id}")
		citation = row["manual_citation"]
		if (review.get("manual"), review.get("volume"), review.get("printed_page"), review.get("instruction_entry")) != (
			citation.get("manual"), citation.get("volume"), citation.get("printed_page"), citation.get("instruction_entry")):
			raise ValueError(f"manual review locator mismatch for {requirement_id}")
		if review.get("verified_operand_signature") != row["operand_signature"] or \
			review.get("verified_encoding_variant") != row["encoding_variant"] or \
			review.get("verified_mode_support") != row["mode_support"]:
			raise ValueError(f"manual review transcription mismatch for {requirement_id}")
		row["manual_review"] = {
			"review_type": "transcription-only",
			"review_status": "transcription verified; full audit pending",
			"reviewer": review["reviewer"],
			"verified_fields": ["operand_signature", "encoding_variant", "mode_support", "manual_locator"],
			"reference_note": review["reference_note"],
		}


def annotate_requirement_metadata(rows: list[dict]) -> None:
	volume_by_manual = {
		"intel-sdm-325462-093": None,
		"amd-apm-vol3-24594-r3.39": "3",
		"amd-apm-vol4-26568-r3.11": "4",
		"amd-apm-vol5-26569-r3.13": "5",
	}
	for row in rows:
		citation = row["manual_citation"]
		if not citation.get("volume"):
			citation["volume"] = volume_by_manual.get(citation.get("manual"))
		feature = row.get("required_feature")
		feature_status = "candidate feature label requires manual verification" if not feature or "verify" in feature.lower() else \
			"feature label extracted; independent availability audit pending"
		aliases = row.get("aliases", [])
		row["requirement_metadata"] = {
			"mode_legality": {
				"raw_mode_support": row.get("mode_support"),
				"raw_mode_column": row.get("mode_column"),
				"status": "raw table value retained; mode interpretation and legality audit pending",
			},
			"earliest_generation": {
				"value": row.get("earliest_generation"),
				"status": row.get("generation_status", "earliest generation not established; manual research required"),
			},
			"required_feature": {
				"value": feature,
				"status": feature_status,
			},
			"aliases": {
				"candidates": aliases,
				"status": "candidate aliases require exact-form verification" if aliases else
					"no alias established; absence not verified",
			},
			"manual_locator": {
				"manual": citation.get("manual"),
				"volume": citation.get("volume"),
				"instruction_entry": citation.get("instruction_entry"),
				"printed_page": citation.get("printed_page"),
				"status": "locator recorded; independent citation audit pending",
			},
			"form_variant": {
				"encoding_variant": row.get("encoding_variant"),
				"raw_mode_support": row.get("mode_support"),
				"status": "distinct extracted candidate row; applicability relationship pending audit",
			},
		}


def intel_core_scope_mnemonics(source_rows: list[dict]) -> tuple[str, ...]:
	base_generations = {"I8086", "I186", "I286", "I386", "I486", "Pentium", "PentiumPro"}
	base_features = {"8086", "186", "286", "386", "486", "586", "686", "PRIV"}
	return tuple(sorted({
		row["mnemonic"].upper() for row in source_rows
		if row["generation"] in base_generations or
			(row["features"] and set(row["features"]).issubset(base_features))
	}))


def main() -> int:
	root = pathlib.Path(__file__).resolve().parents[1]
	parser = argparse.ArgumentParser(description=__doc__)
	parser.add_argument("--check", action="store_true", help="fail if the candidate catalog is stale")
	args = parser.parse_args()
	manifest_path = root / "data" / "isa_manual_requirements.json"
	review_path = root / "data" / "isa_manual_reviews.json"
	manual_path = root / "references" / "325462-093-sdm-vol-1-2abcd-3abcd-4.pdf"
	amd_media_path = root / "references" / "amd64-vol4-media.pdf"
	amd_general_path = root / "references" / "24594_3.39_APM_Vol3.pdf"
	amd_manual_path = root / "references" / "26569_APM_v5-r3.13.pdf"
	try:
		manifest = json.loads(manifest_path.read_text(encoding="utf-8"))
		source_rows = tablegen.load_rows(root / "data" / "x86_isa.def")
		rows = extract_intel_sse_avx(PdfReader(str(manual_path)))
		amd_rows = extract_amd_apm_bookmarked_forms(
			PdfReader(str(amd_manual_path)),
			"amd-apm-vol5-26569-r3.13",
			"1 64-Bit Media Instruction Reference",
			"2 x87 Floating-Point Instruction Reference",
			"MMX/3DNow!",
			(30, 246),
		)
		amd_x87_rows = extract_amd_x87_forms(PdfReader(str(amd_manual_path)))
		amd_media_rows = extract_amd_apm_media_forms(PdfReader(str(amd_media_path)))
		amd_general_rows = extract_amd_apm_general_forms(PdfReader(str(amd_general_path)))
		intel_vmx_rows = extract_intel_vmx_forms(PdfReader(str(manual_path)))
		intel_core_rows = extract_intel_core_candidates(
			PdfReader(str(manual_path)), additional_mnemonics=intel_core_scope_mnemonics(source_rows))
		for row in intel_core_rows:
			if row["mnemonic"] == "crc32":
				row["category"] = "SSE4_2"
				row["required_feature"] = "SSE4_2"
				row["scope_status"] = "candidate; verify SSE4.2 applicability"
			elif row["mnemonic"] in ("movdq2q", "movq2dq"):
				row["category"] = "SSE2"
				row["required_feature"] = "SSE2"
				row["scope_status"] = "candidate; verify SSE2 applicability"
		intel_amd64_rows = [row for row in extract_intel_amd64_candidates(PdfReader(str(manual_path)))
			if row["mnemonic"] != "crc32"]
		rows.extend(amd_rows)
		rows.extend(amd_x87_rows)
		rows.extend(amd_media_rows)
		rows.extend(amd_general_rows)
		rows.extend(intel_vmx_rows)
		rows.extend(intel_core_rows)
		rows.extend(intel_amd64_rows)
		rows = merge_candidates([rows])
		annotate_source_definition_status(rows, source_rows)
		rows.sort(key=lambda row: (row["category"], row["mnemonic"], row["operand_signature"], row["encoding_variant"], row["manual_citation"]["manual"]))
		for row in rows:
			identity = "|".join((row["category"], row["mnemonic"], row["operand_signature"],
				row["encoding_variant"], row["mode_support"], row["required_feature"]))
			row["id"] = "P5M-" + hashlib.sha256(identity.encode("utf-8")).hexdigest()[:16]
		review_data = json.loads(review_path.read_text(encoding="utf-8")) if review_path.exists() else {"reviews": []}
		annotate_requirement_metadata(rows)
		apply_manual_reviews(rows, review_data)
		manifest["requirements"] = rows
		manifest["complete_manual_inventory"] = False
		result = json.dumps(manifest, indent=2, ensure_ascii=False) + "\n"
		if args.check:
			if manifest_path.read_text(encoding="utf-8") != result:
				print("manual SIMD/AVX candidate catalog is stale", file=sys.stderr)
				return 1
		else:
			manifest_path.write_text(result, encoding="utf-8", newline="\n")
	except (OSError, ValueError, KeyError, TypeError) as exc:
		print(exc, file=sys.stderr)
		return 2
	print(f"recorded {len(rows)} unreviewed Intel/AMD SIMD/core/AMD64/media/x87/VMX table forms; completeness remains false")
	return 0


if __name__ == "__main__":
	raise SystemExit(main())
