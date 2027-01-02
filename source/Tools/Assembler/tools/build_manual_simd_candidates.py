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


AUDIT_REVIEWED_FIELDS = {
	"manual_locator", "operand_signature", "encoding_variant", "mode_legality",
	"earliest_generation", "required_feature", "aliases",
}
AUDIT_EVIDENCE_FIELDS = AUDIT_REVIEWED_FIELDS - {"manual_locator"}


def apply_independent_audits(rows: list[dict], audit_data: dict) -> None:
	reviews = audit_data.get("reviews")
	if audit_data.get("schema_version") != 1 or not isinstance(reviews, list):
		raise ValueError("independent audit ledger must have schema_version 1 and a reviews array")
	by_id = {row["id"]: row for row in rows}
	seen = set()
	for review in reviews:
		if not isinstance(review, dict):
			raise ValueError("independent audit entry must be an object")
		requirement_id = review.get("requirement_id")
		if requirement_id in seen:
			raise ValueError(f"duplicate independent audit for {requirement_id}")
		seen.add(requirement_id)
		row = by_id.get(requirement_id)
		if row is None:
			raise ValueError(f"independent audit references unknown requirement {requirement_id}")
		if not all(isinstance(review.get(key), str) and review[key].strip()
			for key in ("reviewer", "reviewed_at", "evidence_note")):
			raise ValueError(f"independent audit for {requirement_id} lacks reviewer/date/evidence")
		if review.get("review_type") != "independent-primary-manual-audit":
			raise ValueError(f"unsupported independent audit type for {requirement_id}")
		verified = review.get("verified_values")
		if not isinstance(verified, dict) or set(verified) != AUDIT_REVIEWED_FIELDS:
			raise ValueError(f"independent audit for {requirement_id} must verify every required field")
		field_evidence = review.get("field_evidence")
		if not isinstance(field_evidence, dict) or set(field_evidence) != AUDIT_EVIDENCE_FIELDS:
			raise ValueError(f"independent audit for {requirement_id} needs evidence for every reviewed field")
		for field_name, evidence in field_evidence.items():
			evidence_items = evidence.values() if field_name == "mode_legality" and isinstance(evidence, dict) else [evidence]
			if field_name == "mode_legality" and set(evidence) != {"16", "32", "64"}:
				raise ValueError(f"independent audit for {requirement_id} needs evidence for each mode")
			if any(not isinstance(item, dict) or not all(
				isinstance(item.get(key), str) and item[key].strip()
				for key in ("manual", "volume", "section", "printed_page", "note")) for item in evidence_items):
				raise ValueError(f"independent audit for {requirement_id} has incomplete evidence for {field_name}")
		metadata = row["requirement_metadata"]
		for key, value in (("manual_locator", metadata["manual_locator"]),
			("operand_signature", row["operand_signature"]), ("encoding_variant", row["encoding_variant"])):
			if verified.get(key) != value:
				raise ValueError(f"independent audit value mismatch for {requirement_id}: {key}")
		mode_review = verified.get("mode_legality")
		if not isinstance(mode_review, dict) or set(mode_review) != {"values", "resolution", "evidence"} or \
			mode_review.get("resolution") != "confirmed":
			raise ValueError(f"independent audit for {requirement_id} needs confirmed mode legality")
		mode_legality = mode_review.get("values")
		if not isinstance(mode_legality, dict) or set(mode_legality) != {"16", "32", "64"} or \
			any(value not in {"legal", "illegal", "conditional", "not-applicable"}
				for value in mode_legality.values()):
			raise ValueError(f"independent audit for {requirement_id} needs explicit 16/32/64 legality")
		generation = verified.get("earliest_generation")
		if not isinstance(generation, dict) or not {"value", "resolution"}.issubset(generation) or \
			set(generation) - {"value", "resolution", "search_scope"} or \
			generation.get("resolution") not in {"confirmed", "not-specified-in-primary-manual"} or \
			(generation.get("resolution") == "confirmed" and not generation.get("value")) or \
			(generation.get("resolution") == "not-specified-in-primary-manual" and generation.get("value") is not None):
			raise ValueError(f"independent audit for {requirement_id} leaves generation unresolved")
		if generation["resolution"] == "not-specified-in-primary-manual" and \
			(not isinstance(generation.get("search_scope"), list) or not generation["search_scope"]):
			raise ValueError(f"independent audit for {requirement_id} must record search scope for unspecified generation")
		feature = verified.get("required_feature")
		if not isinstance(feature, dict) or set(feature) != {"value", "resolution"} or \
			feature.get("resolution") not in {"confirmed", "no-additional-feature"} or \
			(feature.get("resolution") == "confirmed" and not feature.get("value")) or \
			(feature.get("resolution") == "no-additional-feature" and feature.get("value") is not None):
			raise ValueError(f"independent audit for {requirement_id} leaves feature requirement unresolved")
		aliases = verified.get("aliases")
		if not isinstance(aliases, dict) or set(aliases) != {"values", "resolution"} or \
			not isinstance(aliases.get("values"), list) or \
			aliases.get("resolution") not in {"confirmed", "none-for-this-form"} or \
			(aliases.get("resolution") == "confirmed" and not aliases["values"]) or \
			(aliases.get("resolution") == "none-for-this-form" and aliases["values"]):
			raise ValueError(f"independent audit for {requirement_id} leaves alias relationship unresolved")
		locator = metadata["manual_locator"]
		locator_fields = ("manual", "volume", "section", "instruction_entry", "printed_page")
		if not all(locator.get(key) for key in locator_fields):
			raise ValueError(f"independent audit for {requirement_id} has incomplete manual locator")
		evidence_locator = review.get("primary_manual_evidence_locator")
		if evidence_locator != {key: locator[key] for key in locator_fields}:
			raise ValueError(f"independent audit for {requirement_id} has mismatched primary-manual evidence locator")
		row["audit_status"] = "audited"
		row["requirement_metadata"]["mode_legality"] = {
			"raw_mode_support": row.get("mode_support"),
			"raw_mode_column": row.get("mode_column"),
			"per_execution_mode": mode_legality,
			"status": "independently audited",
		}
		row["requirement_metadata"]["earliest_generation"] = {
			"value": generation["value"], "status": generation["resolution"],
		}
		row["requirement_metadata"]["required_feature"] = {
			"value": feature["value"], "status": feature["resolution"],
		}
		row["requirement_metadata"]["aliases"] = {
			"candidates": aliases["values"], "status": aliases["resolution"],
		}
		row["audit_evidence"] = {
			"review_type": review["review_type"],
			"reviewer": review["reviewer"],
			"reviewed_at": review["reviewed_at"],
			"evidence_note": review["evidence_note"],
			"primary_manual_evidence_locator": evidence_locator,
			"field_evidence": field_evidence,
			"verified_values": verified,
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
				"section": citation.get("section") or f"Volume {citation.get('volume')} Instruction Reference",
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
	audit_path = root / "data" / "isa_manual_audits.json"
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
		audit_data = json.loads(audit_path.read_text(encoding="utf-8")) if audit_path.exists() else {
			"schema_version": 1, "description": "Independent primary-manual audit evidence; empty until reviews are completed.",
			"reviews": [],
		}
		annotate_requirement_metadata(rows)
		apply_manual_reviews(rows, review_data)
		for row in rows:
			row["audit_status"] = "not audited"
			row["audit_reason"] = "Citation and every encoding/availability field require independent primary-manual review."
		apply_independent_audits(rows, audit_data)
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
	audited_count = sum(row["audit_status"] == "audited" for row in rows)
	print(f"recorded {len(rows)} Intel/AMD SIMD/core/AMD64/media/x87/VMX table forms; "
		f"{audited_count} audited, {len(rows) - audited_count} unaudited; completeness remains false")
	return 0


if __name__ == "__main__":
	raise SystemExit(main())
