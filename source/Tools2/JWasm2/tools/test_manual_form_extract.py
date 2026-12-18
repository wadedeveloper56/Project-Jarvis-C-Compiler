#!/usr/bin/env python3
"""Self-tests for the manual form candidate extractor."""

from __future__ import annotations

import unittest

from manual_form_extract import (
	amd_feature_for_entry, amd_printed_page, extract_amd_apm_bookmarked_forms,
	extract_amd_apm_general_forms, extract_amd_apm_media_forms, extract_amd_x87_forms,
	extract_feature_rows, extract_intel_vmx_forms,
	merge_candidates,
	extract_intel_amd64_candidates, extract_intel_core_candidates, extract_intel_core_entry,
	parse_intel_operand_signature, parse_operand_signature,
)
from build_manual_simd_candidates import (
	AUDIT_EVIDENCE_FIELDS, AUDIT_REVIEWED_FIELDS, annotate_requirement_metadata, annotate_source_definition_status,
	apply_independent_audits, apply_manual_reviews,
	intel_core_scope_mnemonics,
)


class ManualFormExtractTests(unittest.TestCase):
	def _auditable_candidate_and_review(self):
		row = {
			"id": "P5M-audit-example", "mnemonic": "vaddps", "operand_signature": "xmm1, xmm2, xmm3/m128",
			"encoding_variant": "VEX.128.0F.WIG 58 /r", "mode_support": "V/V", "mode_column": "64/32-bit",
			"earliest_generation": None, "generation_status": "not established",
			"required_feature": "AVX", "aliases": [], "status": "implemented", "test_evidence": [],
			"manual_citation": {"manual": "amd-apm-vol4-26568-r3.11", "volume": "4",
				"section": "2 Instruction Reference", "instruction_entry": "VADDPS", "printed_page": "100"},
		}
		annotate_requirement_metadata([row])
		verified = {
			"manual_locator": row["requirement_metadata"]["manual_locator"],
			"operand_signature": row["operand_signature"],
			"encoding_variant": row["encoding_variant"],
			"mode_legality": {"values": {"16": "illegal", "32": "legal", "64": "legal"},
				"resolution": "confirmed", "evidence": {mode: "manual page citation" for mode in ("16", "32", "64")}},
			"earliest_generation": {"value": "K8", "resolution": "confirmed"},
			"required_feature": {"value": "AVX", "resolution": "confirmed"},
			"aliases": {"values": [], "resolution": "none-for-this-form"},
		}
		review = {
			"requirement_id": row["id"], "review_type": "independent-primary-manual-audit",
			"reviewer": "reviewer", "reviewed_at": "2026-03-15", "evidence_note": "checked primary manual",
			"primary_manual_evidence_locator": {key: row["requirement_metadata"]["manual_locator"][key]
				for key in ("manual", "volume", "section", "instruction_entry", "printed_page")},
			"verified_values": verified,
			"field_evidence": {
				field: {"manual": "amd-apm-vol4-26568-r3.11", "volume": "4",
					"section": "2 Instruction Reference", "printed_page": "100", "note": "verified in primary manual"}
				for field in AUDIT_EVIDENCE_FIELDS if field != "mode_legality"
			} | {"mode_legality": {mode: {"manual": "amd-apm-vol4-26568-r3.11", "volume": "4",
				"section": "2 Instruction Reference", "printed_page": "100", "note": "verified mode"}
				for mode in ("16", "32", "64")}},
		}
		return row, review

	def test_independent_audit_is_separate_from_implementation_and_test_status(self) -> None:
		row, review = self._auditable_candidate_and_review()
		apply_independent_audits([row], {"schema_version": 1, "reviews": [review]})
		self.assertEqual("audited", row["audit_status"])
		self.assertEqual("implemented", row["status"])
		self.assertEqual([], row["test_evidence"])
		self.assertEqual({"16": "illegal", "32": "legal", "64": "legal"},
			row["requirement_metadata"]["mode_legality"]["per_execution_mode"])

	def test_independent_audit_rejects_missing_field_or_wrong_evidence_locator(self) -> None:
		row, review = self._auditable_candidate_and_review()
		missing = dict(review)
		missing["verified_values"] = dict(review["verified_values"])
		missing["verified_values"].pop("aliases")
		with self.assertRaisesRegex(ValueError, "every required field"):
			apply_independent_audits([row], {"schema_version": 1, "reviews": [missing]})
		wrong_locator = dict(review)
		wrong_locator["primary_manual_evidence_locator"] = dict(review["primary_manual_evidence_locator"])
		wrong_locator["primary_manual_evidence_locator"]["printed_page"] = "101"
		with self.assertRaisesRegex(ValueError, "evidence locator"):
			apply_independent_audits([row], {"schema_version": 1, "reviews": [wrong_locator]})

	def test_independent_audit_rejects_missing_field_specific_manual_locator(self) -> None:
		row, review = self._auditable_candidate_and_review()
		invalid = dict(review)
		invalid["field_evidence"] = dict(review["field_evidence"])
		invalid["field_evidence"].pop("aliases")
		with self.assertRaisesRegex(ValueError, "evidence for every reviewed field"):
			apply_independent_audits([row], {"schema_version": 1, "reviews": [invalid]})

	def test_requirement_metadata_preserves_raw_facts_and_marks_unresolved_fields(self) -> None:
		rows = [{
			"mnemonic": "vaddps", "encoding_variant": "VEX.128.0F.WIG 58 /r",
			"mode_support": "V/V", "mode_column": "Intel SDM 64/32-bit Mode Support",
			"earliest_generation": None, "generation_status": "not established from this instruction-table row",
			"required_feature": "AVX", "aliases": [],
			"manual_citation": {"manual": "amd-apm-vol4-26568-r3.11", "section": "2 Instruction Reference",
				"instruction_entry": "VADDPS", "printed_page": "100"},
		}]
		annotate_requirement_metadata(rows)
		metadata = rows[0]["requirement_metadata"]
		self.assertEqual("4", rows[0]["manual_citation"]["volume"])
		self.assertEqual("V/V", metadata["mode_legality"]["raw_mode_support"])
		self.assertIn("pending", metadata["mode_legality"]["status"])
		self.assertIsNone(metadata["earliest_generation"]["value"])
		self.assertEqual("AVX", metadata["required_feature"]["value"])
		self.assertIn("pending", metadata["required_feature"]["status"])
		self.assertIn("not verified", metadata["aliases"]["status"])
		self.assertEqual("VEX.128.0F.WIG 58 /r", metadata["form_variant"]["encoding_variant"])
		self.assertEqual("100", metadata["manual_locator"]["printed_page"])

	def test_candidate_mode_and_encoding_variants_remain_distinct(self) -> None:
		base = {"category": "AVX", "mnemonic": "vaddps", "operand_signature": "xmm1, xmm2, xmm3/m128",
			"required_feature": "AVX", "manual_citation": {"manual": "intel-sdm"}}
		rows = merge_candidates([[
			base | {"encoding_variant": "VEX.128.0F.WIG 58 /r", "mode_support": "V/V"},
			base | {"encoding_variant": "VEX.256.0F.WIG 58 /r", "mode_support": "V/V"},
			base | {"encoding_variant": "EVEX.128.66.0F.W0 58 /r", "mode_support": "V/V"},
		]])
		self.assertEqual(3, len(rows))

	def test_manual_transcription_review_is_attached_without_promoting_full_audit(self) -> None:
		row = {
			"id": "P5M-example", "operand_signature": "ptr16:16", "encoding_variant": "9A cd",
			"mode_support": "D Invalid Valid",
			"manual_citation": {"manual": "intel-sdm", "volume": "2A", "instruction_entry": "CALL", "printed_page": "3-121"},
			"audit_status": "not audited",
		}
		review = {
			"requirement_id": "P5M-example", "review_type": "transcription-only", "reviewer": "test",
			"manual": "intel-sdm", "volume": "2A", "instruction_entry": "CALL", "printed_page": "3-121",
			"verified_operand_signature": "ptr16:16", "verified_encoding_variant": "9A cd",
			"verified_mode_support": "D Invalid Valid", "reference_note": "review note",
		}
		apply_manual_reviews([row], {"reviews": [review]})
		self.assertEqual("transcription verified; full audit pending", row["manual_review"]["review_status"])
		self.assertEqual("not audited", row["audit_status"])

	def test_manual_transcription_review_rejects_mismatched_manual_fields(self) -> None:
		row = {
			"id": "P5M-example", "operand_signature": "ptr16:16", "encoding_variant": "9A cd",
			"mode_support": "D Invalid Valid", "manual_citation": {"manual": "intel-sdm", "volume": "2A",
				"instruction_entry": "CALL", "printed_page": "3-121"},
		}
		review = {
			"requirement_id": "P5M-example", "review_type": "transcription-only", "reviewer": "test",
			"manual": "intel-sdm", "volume": "2A", "instruction_entry": "CALL", "printed_page": "3-121",
			"verified_operand_signature": "wrong", "verified_encoding_variant": "9A cd",
			"verified_mode_support": "D Invalid Valid", "reference_note": "review note",
		}
		with self.assertRaisesRegex(ValueError, "transcription mismatch"):
			apply_manual_reviews([row], {"reviews": [review]})

	def test_extracts_scoped_legacy_sse_and_vex_rows(self) -> None:
		text = """\
Opcode/Instruction
Op/En 64/32 bit Mode Support CPUID Feature Flag Description
66 0F 38 10 /r
PBLENDVB xmm1, xmm2/m128, <XMM0>
RM V/V SSE4_1 Select bytes.
VEX.128.66.0F3A.W0 4C /r /is4
VPBLENDVB xmm1, xmm2, xmm3/m128, xmm4
RVMR V/V AVX Select bytes.
VEX.256.66.0F3A.W0 4C /r /is4
VPBLENDVB ymm1, ymm2, ymm3/m256, ymm4
RVMR V/V AVX2 Select bytes.
EVEX.512.66.0F3A.W0 4C /r /is4
VPBLENDVB zmm1, zmm2, zmm3/m512, zmm4
C V/V AVX512BW Select bytes.
"""
		rows = extract_feature_rows(text, "intel-sdm-325462-093", "2A", "3-595")
		self.assertEqual([
			("pblendvb", "SSE4_1", "66 0F 38 10 /r"),
			("vpblendvb", "AVX", "VEX.128.66.0F3A.W0 4C /r /is4"),
		], [(row["mnemonic"], row["required_feature"], row["encoding_variant"]) for row in rows])
		self.assertEqual("xmm1, xmm2/m128, <XMM0>", rows[0]["operand_signature"])
		self.assertEqual([["xmm", 128], ["rm", 128], ["xmm", 128]], rows[0]["operands"])
		self.assertEqual("V/V", rows[0]["mode_support"])
		self.assertEqual("3-595", rows[0]["manual_citation"]["printed_page"])
		self.assertEqual("Volume 2A Instruction Reference", rows[0]["manual_citation"]["section"])
		self.assertEqual("not audited", rows[0]["audit_status"])

	def test_extracts_intel_avx_rows_with_wrapped_operands_and_lig_width(self) -> None:
		text = """\
VEX.128.66.0F.WIG 58 /r
VADDPD xmm1,xmm2,
xmm3/m128
B V/V AVX Add packed values.
VEX.256.66.0F.WIG 58 /r
VADDPD ymm1, ymm2,
ymm3/m256
B V/V AVX Add packed values.
VEX.LIG.F2.0F.WIG 58 /r
VADDSD xmm1, xmm2,
xmm3/m64
B V/V AVX Add scalar values.
VEX.LIG.F3.0F.WIG 58 /r
VADDSS xmm1,xmm2,
xmm3/m32
B V/V AVX Add scalar values.
VEX.128.0F 54 /r
VANDPS xmm1,xmm2,
xmm3/m128
B V/V AVX And packed values.
VEX.256.0F 54 /r
VANDPS ymm1, ymm2,
ymm3/m256
B V/V AVX And packed values.
VEX.256.66.0F38.W0 36 /r
VPERMD ymm1, ymm2, ymm3/m256
A V/V AVX2 Permute packed values.
"""
		rows = extract_feature_rows(text, "intel-sdm", "2A", "3-100")
		actual = {(row["mnemonic"], row["operand_signature"], row["encoding_variant"])
			for row in rows}
		self.assertEqual({
			("vaddpd", "xmm1,xmm2,xmm3/m128", "VEX.128.66.0F.WIG 58 /r"),
			("vaddpd", "ymm1, ymm2,ymm3/m256", "VEX.256.66.0F.WIG 58 /r"),
			("vaddsd", "xmm1, xmm2,xmm3/m64", "VEX.LIG.F2.0F.WIG 58 /r"),
			("vaddss", "xmm1,xmm2,xmm3/m32", "VEX.LIG.F3.0F.WIG 58 /r"),
			("vandps", "xmm1,xmm2,xmm3/m128", "VEX.128.0F 54 /r"),
			("vandps", "ymm1, ymm2,ymm3/m256", "VEX.256.0F 54 /r"),
		}, actual)

	def test_deduplicates_only_identical_requirement_rows(self) -> None:
		base = {
			"mnemonic": "vaddps", "operand_signature": "xmm1, xmm2, xmm3/m128",
			"encoding_variant": "VEX.128.0F.WIG 58 /r", "mode_support": "V/V",
			"required_feature": "AVX",
		}
		other = {**base, "encoding_variant": "VEX.256.0F.WIG 58 /r"}
		self.assertEqual(2, len(merge_candidates([[base, base], [other]])))

	def test_identical_manual_forms_keep_corroborating_manual_citations(self) -> None:
		intel = {
			"mnemonic": "add", "operand_signature": "r/m32, r32", "encoding_variant": "01 /r",
			"mode_support": "MR Valid Valid", "required_feature": "base-core",
			"manual_citation": {"manual": "intel-sdm", "printed_page": "3-14"},
		}
		amd = {**intel, "manual_citation": {"manual": "amd-apm", "printed_page": "90"}}
		self.assertEqual([intel | {"corroborating_citations": [amd["manual_citation"]]}],
			merge_candidates([[intel], [amd]]))

	def test_source_definition_status_does_not_drop_absent_or_unparsed_forms(self) -> None:
		rows = [
			{"mnemonic": "mov", "operands": [["rm", 8]]},
			{"mnemonic": "add", "operands": [["reg", 32], ["imm", 8]]},
			{"mnemonic": "unknown", "operands": None},
		]
		annotate_source_definition_status(rows, [
			{"mnemonic": "mov", "operands": (("rm", 8),)},
		])
		self.assertEqual("matching operand signature", rows[0]["source_definition_status"])
		self.assertEqual("no matching operand signature", rows[1]["source_definition_status"])
		self.assertEqual("unresolved operand signature", rows[2]["source_definition_status"])
		self.assertEqual(1, rows[0]["source_definition_match_count"])
		self.assertIsNone(rows[2]["source_definition_match_count"])

	def test_intel_core_candidate_selection_includes_base_generations_only(self) -> None:
		rows = [
			{"mnemonic": "aaa", "generation": "I8086", "features": ("8086",)},
			{"mnemonic": "cmovz", "generation": "PentiumPro", "features": ("686",)},
			{"mnemonic": "vaddps", "generation": "Unspecified", "features": ("AVX",)},
			{"mnemonic": "syscall", "generation": "X64", "features": ("X64",)},
		]
		self.assertEqual(("AAA", "CMOVZ"), intel_core_scope_mnemonics(rows))

	def test_intel_core_candidates_include_manual_only_clts(self) -> None:
		class Destination(dict):
			pass

		class FakeReader:
			outline = [Destination({"/Title": "CLTS—Clear Task-Switched Flag", "page": 0})]
			pages = [type("Page", (), {"extract_text": lambda self: """Vol. 2A 3-152
0F 06 CLTS ZO Valid Valid Clear task-switched flag."""})()]

			@staticmethod
			def get_destination_page_number(destination: Destination) -> int:
				return destination["page"]

		rows = extract_intel_core_candidates(FakeReader())
		self.assertEqual(["clts"], [row["mnemonic"] for row in rows])
		self.assertEqual("0F 06", rows[0]["encoding_variant"])

	def test_intel_core_candidates_join_detached_opcode_and_instruction_rows(self) -> None:
		class Destination(dict):
			pass

		class FakeReader:
			outline = [
				Destination({"/Title": "NOP—No Operation", "page": 0}),
				Destination({"/Title": "RDMSR—Read Model Specific Register", "page": 1}),
				Destination({"/Title": "VERR/VERW—Verify Segment", "page": 2}),
			]
			pages = [
				type("Page", (), {"extract_text": lambda self: """Vol. 2B 4-160
NP 90
NOP
ZO Valid Valid One byte no-operation.
NP 0F 1F /0
NOP r/m16
M Valid Valid Multi-byte no-operation.
"""})(),
				type("Page", (), {"extract_text": lambda self: """Vol. 2B 4-544
0F 32
RDMSR
ZO Valid Read MSR specified by ECX.
"""})(),
				type("Page", (), {"extract_text": lambda self: """Vol. 2C 5-163
0F 00 /4
VERR r/m16
M Valid Valid Set ZF if readable.
0F 00 /5
VERW r/m16
M Valid Valid Set ZF if writable.
"""})(),
			]

			@staticmethod
			def get_destination_page_number(destination: Destination) -> int:
				return destination["page"]

		rows = extract_intel_core_candidates(FakeReader(), additional_mnemonics=("NOP", "RDMSR", "VERR", "VERW"))
		forms = {(row["mnemonic"], row["operand_signature"], row["encoding_variant"], row["mode_support"])
			for row in rows if row["mnemonic"] in {"nop", "rdmsr", "verr", "verw"}}
		self.assertEqual({
			("nop", "", "NP 90", "ZO Valid Valid"),
			("nop", "r/m16", "NP 0F 1F /0", "M Valid Valid"),
			("rdmsr", "", "0F 32", "ZO Valid"),
			("verr", "r/m16", "0F 00 /4", "M Valid Valid"),
			("verw", "r/m16", "0F 00 /5", "M Valid Valid"),
		}, forms)
		nop = next(row for row in rows if row["mnemonic"] == "nop" and row["encoding_variant"] == "NP 90")
		self.assertEqual("Intel SDM 64-Bit Mode and Compat/Leg Mode columns", nop["mode_column"])
		self.assertEqual(["xchg"], nop["aliases"])
		self.assertEqual("Volume 2B Instruction Reference", nop["manual_citation"]["section"])

	def test_amd_apm_volume4_normalizes_duplicate_slash_without_losing_raw_operand(self) -> None:
		class Page:
			def extract_text(self) -> str:
				return """Instruction Reference CVTSS2SI, VCVTSS2SI 122
CVTSS2SI is an SSE instruction and VCVTSS2SI is an AVX instruction.
Mnemonic Opcode Description
CVTSS2SI reg64, xmm1//mem64 F3 (W1) 0F 2D /r Converts a single-precision value.
"""

		class Reader:
			pages = [Page()]

		rows = extract_amd_apm_media_forms(Reader())
		self.assertEqual(1, len(rows))
		self.assertEqual("reg64, xmm1//mem64", rows[0]["operand_signature"])
		self.assertEqual([["reg", 64], ["rm", 64]], rows[0]["operands"])
		self.assertEqual("F3 (W1) 0F 2D /r", rows[0]["encoding_variant"])

	def test_amd_apm_volume4_extracts_split_vex_mnemonic_encoding_table(self) -> None:
		class Page:
			def extract_text(self) -> str:
				return """Instruction Reference PSLLW, VPSLLW 436
VPSLLW is an AVX instruction.
VPSLLW
Mnemonic Encoding
VEX RXB.mmmmm W.vvvv.L.pp Opcode
VPSLLW xmm1, xmm2, xmm3/mem128 C4 RXB.00001 X.src.0.01 F1 /r
VPSLLW xmm1, xmm2, imm8 C4 RXB.00001 X.dest.0.01 71 /6 ib
"""

		class Reader:
			pages = [Page()]

		rows = extract_amd_apm_media_forms(Reader())
		self.assertEqual({
			("vpsllw", "xmm1, xmm2, xmm3/mem128", (("xmm", 128), ("xmm", 128), ("rm", 128)),
				"C4 RXB.00001 X.src.0.01 F1 /r"),
			("vpsllw", "xmm1, xmm2, imm8", (("xmm", 128), ("xmm", 128), ("imm", 8)),
				"C4 RXB.00001 X.dest.0.01 71 /6 ib"),
		}, {(row["mnemonic"], row["operand_signature"], tuple(tuple(x) for x in row["operands"]), row["encoding_variant"])
			for row in rows})

	def test_intel_crc32_form_keeps_sdm_text_and_normalizes_footnote(self) -> None:
		rows = extract_intel_core_entry("""Vol. 2A 3-205
F2 0F 38 F0 /r CRC32 r32, r/m81
NOTES:
1. REX can alter byte-register selection.
RM Valid Valid SSE4_2 Compute CRC32.
""", "intel-sdm", "", "CRC32—Compute CRC32")
		self.assertEqual(1, len(rows))
		self.assertEqual("r32, r/m81", rows[0]["operand_signature"])
		self.assertEqual([["reg", 32], ["rm", 8]], rows[0]["operands"])
		self.assertEqual("RM Valid Valid", rows[0]["mode_support"])
		self.assertEqual("F2 0F 38 F0 /r", rows[0]["encoding_variant"])

	def test_intel_x87_rows_without_operand_encoding_column_parse_mode_cells(self) -> None:
		text = """Vol. 2A 3-309
D9 E1 FABS Valid Valid Replace ST with its absolute value.
Vol. 2A 3-311
D8 /0 FADD m32fp Valid Valid Add m32fp to ST(0) and store result in ST(0).
D9 E8 FLD1 Valid Valid Push +1.0 onto the FPU register stack.
"""
		fabs = extract_intel_core_entry(text, "intel-sdm", "2A", "FABS—Absolute Value")
		fadd = extract_intel_core_entry(text, "intel-sdm", "2A", "FADD—Add")
		fld1 = extract_intel_core_entry(text, "intel-sdm", "2A", "FLD1—Load +1.0")
		self.assertEqual(("", [], "Valid Valid"),
			(fabs[0]["operand_signature"], fabs[0]["operands"], fabs[0]["mode_support"]))
		self.assertEqual(("m32fp", [["mem", 32]], "Valid Valid"),
			(fadd[0]["operand_signature"], fadd[0]["operands"], fadd[0]["mode_support"]))
		self.assertEqual(("", [], "Valid Valid"),
			(fld1[0]["operand_signature"], fld1[0]["operands"], fld1[0]["mode_support"]))

	def test_intel_core_rows_parse_adjacent_op_en_mode_cells_and_split_ne(self) -> None:
		text = """Vol. 2B 4-550
0F 98 SETS r/m81 MValid Valid Set byte if sign.
0F 94 SETZ r/m81 MValid Valid Set byte if zero.
0F 01 /1 SIDT m MValid Valid Store IDTR to m.
Vol. 2A 3-75
63 /r ARPL r/m16, r16 MR N. E. Valid Adjust RPL.
"""
		rows = []
		for mnemonic in ("SETS", "SETZ", "SIDT", "ARPL"):
			rows.extend(extract_intel_core_entry(text, "intel-sdm", "", mnemonic))
		forms = {row["mnemonic"]: row for row in rows}
		self.assertEqual(("r/m81", [["rm", 8]], "M Valid Valid"),
			(forms["sets"]["operand_signature"], forms["sets"]["operands"], forms["sets"]["mode_support"]))
		self.assertEqual(("m", None, "M Valid Valid"),
			(forms["sidt"]["operand_signature"], forms["sidt"]["operands"], forms["sidt"]["mode_support"]))
		self.assertEqual(("r/m16, r16", [["rm", 16], ["reg", 16]], "MR N. E. Valid"),
			(forms["arpl"]["operand_signature"], forms["arpl"]["operands"], forms["arpl"]["mode_support"]))

	def test_intel_bound_pair_memory_operand_normalizes_total_width(self) -> None:
		text = """Vol. 2A 3-106
62 /r BOUND r16, m16&16 RM Invalid Valid Check index against bounds.
62 /r BOUND r32, m32&32 RM Invalid Valid Check index against bounds.
"""
		rows = extract_intel_core_entry(text, "intel-sdm", "2A", "BOUND—Check Array Index Against Bounds")
		self.assertEqual({
			("r16, m16&16", (("reg", 16), ("mem", 32)), "RM Invalid Valid"),
			("r32, m32&32", (("reg", 32), ("mem", 64)), "RM Invalid Valid"),
		}, {(row["operand_signature"], tuple(tuple(x) for x in row["operands"]), row["mode_support"])
			for row in rows})

	def test_intel_descriptor_table_pair_memory_uses_combined_width(self) -> None:
		self.assertEqual([["mem", 48]], parse_intel_operand_signature("m16&32"))
		self.assertEqual([["mem", 80]], parse_intel_operand_signature("m16&64"))
		rows = extract_intel_core_entry("""Vol. 2A 3-553
0F 01 /2 LGDT m16&32 M Valid Valid Load GDTR.
0F 01 /2 LGDT m16&64 M Valid N.E. Load GDTR.
""", "intel-sdm", "2A", "LGDT/LIDT—Load Global Descriptor Table Register")
		self.assertEqual({("m16&32", (("mem", 48),)), ("m16&64", (("mem", 80),))},
			{(row["operand_signature"], tuple(tuple(operand) for operand in row["operands"])) for row in rows})

	def test_intel_far_memory_pointer_operands_use_combined_selector_offset_width(self) -> None:
		for signature, width in (("m16:16", 32), ("m16:32", 48), ("m16:64", 80)):
			with self.subTest(signature=signature):
				self.assertEqual([["mem", width]], parse_intel_operand_signature(signature))
		self.assertIsNone(parse_intel_operand_signature("ptr16:32"))

	def test_intel_relative_branch_signatures_normalize_to_relative_operands(self) -> None:
		self.assertEqual([["rel", 8]], parse_intel_operand_signature("rel8"))
		self.assertEqual([["rel", 16]], parse_intel_operand_signature("rel16"))
		self.assertEqual([["rel", 32]], parse_intel_operand_signature("rel32"))

	def test_intel_enter_literal_nesting_level_parses_as_encoded_imm8(self) -> None:
		self.assertEqual([["imm", 16], ["imm", 8]], parse_intel_operand_signature("imm16, 0"))
		self.assertEqual([["imm", 16], ["imm", 8]], parse_intel_operand_signature("imm16,1"))

	def test_intel_shift_count_one_signatures_normalize_to_imm8(self) -> None:
		for width in (8, 16, 32, 64):
			with self.subTest(width=width):
				self.assertEqual([["rm", width], ["imm", 8]],
					parse_intel_operand_signature(f"r/m{width}, 1"))
		self.assertEqual([["rm", 8], ["imm", 8]], parse_intel_operand_signature("r/m82, 1"))
		self.assertEqual([["rm", 8], ["imm", 8]], parse_intel_operand_signature("r/m8,2 1"))
		self.assertEqual([["rm", 16], ["imm", 8]], parse_intel_operand_signature("r/m16, imm8"))
		self.assertEqual([["reg", 8], ["rm", 8]], parse_intel_operand_signature("r8,1 r/m81"))

	def test_intel_segment_register_names_normalize_to_sreg16(self) -> None:
		for segment in ("CS", "DS", "ES", "FS", "GS", "SS", "Sreg"):
			with self.subTest(segment=segment):
				self.assertEqual([["sreg", 16]], parse_intel_operand_signature(segment))
		self.assertEqual([["sreg", 16], ["rm", 16]],
			parse_intel_operand_signature("Sreg, r/m16"))

	def test_intel_control_and_debug_register_ranges_use_paired_register_width(self) -> None:
		self.assertEqual([["cr", 32], ["reg", 32]],
			parse_intel_operand_signature("CR0–CR7, r32"))
		self.assertEqual([["cr", 64], ["reg", 64]],
			parse_intel_operand_signature("CR0–CR7, r64"))
		self.assertEqual([["dr", 32], ["reg", 32]],
			parse_intel_operand_signature("DR0–DR7, r32"))
		self.assertEqual([["dr", 64], ["reg", 64]],
			parse_intel_operand_signature("DR0–DR7, r64"))
		self.assertEqual([["reg", 64], ["cr", 64]],
			parse_intel_operand_signature("r64, CR8"))

	def test_intel_core_rows_with_trailing_op_en_marker_exclude_it_from_operands(self) -> None:
		text = """Vol. 2A 3-111
0F C8+rd BSWAP r32 O Valid* Valid Reverses byte order.
0F C8+rd BSWAP r64 O Valid N.E. Reverses byte order.
Vol. 2A 3-295
C8 iw 00 ENTER imm16, 0 II Valid Valid Create a stack frame.
C8 iw ib ENTER imm16, imm8 II Valid Valid Create a stack frame.
"""
		bswap = extract_intel_core_entry(text, "intel-sdm", "2A", "BSWAP—Byte Swap")
		enter = extract_intel_core_entry(text, "intel-sdm", "2A", "ENTER—Make Stack Frame")
		self.assertEqual({
			("r32", (("reg", 32),), "O Valid* Valid"),
			("r64", (("reg", 64),), "O Valid N.E."),
		}, {(r["operand_signature"], None if r["operands"] is None else tuple(tuple(x) for x in r["operands"]), r["mode_support"])
			for r in bswap})
		self.assertEqual({
			("imm16, 0", (("imm", 16), ("imm", 8)), "II Valid Valid"),
			("imm16, imm8", (("imm", 16), ("imm", 8)), "II Valid Valid"),
		}, {(r["operand_signature"], None if r["operands"] is None else tuple(tuple(x) for x in r["operands"]), r["mode_support"])
			for r in enter})

	def test_extracts_amd_apm_volume4_operand_signatures_and_avx_width_variants(self) -> None:
		class Page:
			def extract_text(self) -> str:
				return """Instruction Reference ADDPS, VADDPS 46
ADDPS is an SSE2 instruction and VADDPS is an AVX instruction.
Mnemonic Opcode Description
ADDPS xmm1, xmm2/mem128 0F 58 /r Adds packed values.
VADDPS xmm1, xmm2, xmm3/mem128 C4 RXB.00001 X.src.0.00 58 /r Adds packed values.
VADDPS ymm1, ymm2, ymm3/mem256 C4 RXB.00001 X.src.1.00 58 /r Adds packed values.
"""

		class Reader:
			pages = [Page()]

		rows = extract_amd_apm_media_forms(Reader())
		self.assertEqual(3, len(rows))
		self.assertEqual({"addps", "vaddps"}, {row["mnemonic"] for row in rows})
		avx_forms = [row for row in rows if row["mnemonic"] == "vaddps"]
		self.assertEqual({
			"C4 RXB.00001 X.src.0.00 58 /r",
			"C4 RXB.00001 X.src.1.00 58 /r",
		}, {row["encoding_variant"] for row in avx_forms})
		self.assertEqual({"AVX"}, {row["required_feature"] for row in avx_forms})
		self.assertTrue(all(row["manual_citation"]["printed_page"] == "46" for row in rows))
		self.assertEqual(["xmm", 128], rows[0]["operands"][0])

	def test_amd_apm_volume4_keeps_prefix_w_marker_and_immediate_shift_encoding(self) -> None:
		class Page:
			def extract_text(self) -> str:
				return """Instruction Reference CVTSI2SS, VCVTSI2SS 118
CVTSI2SS is an SSE instruction and VCVTSI2SS is an AVX instruction.
Mnemonic Opcode Description
CVTSI2SS xmm1, reg32/mem32 F3 (W0) 0F 2A /r Converts integer.
CVTSI2SS xmm1, reg64/mem64 F3 (W1) 0F 2A /r Converts integer.
VPSLLW is an AVX instruction.
VPSLLW xmm1, xmm2, imm8 C4 RXB.00001 X.dest.0.01 71 /6 ib Shift words.
"""

		class Reader:
			pages = [Page()]

		rows = extract_amd_apm_media_forms(Reader())
		forms = {(row["mnemonic"], row["operand_signature"], tuple(tuple(x) for x in row["operands"]), row["encoding_variant"])
			for row in rows}
		self.assertEqual({
			("cvtsi2ss", "xmm1, reg32/mem32", (("xmm", 128), ("rm", 32)), "F3 (W0) 0F 2A /r"),
			("cvtsi2ss", "xmm1, reg64/mem64", (("xmm", 128), ("rm", 64)), "F3 (W1) 0F 2A /r"),
			("vpsllw", "xmm1, xmm2, imm8", (("xmm", 128), ("xmm", 128), ("imm", 8)),
				"C4 RXB.00001 X.dest.0.01 71 /6 ib"),
		}, forms)

	def test_extracts_amd_apm_volume3_general_instruction_forms(self) -> None:
		class Destination(dict):
			pass

		class FakeReader:
			outline = [
				Destination({"/Title": "3 General-Purpose Instruction Reference", "page": 0}),
				Destination({"/Title": "ADD", "page": 0}),
				Destination({"/Title": "4 System Instruction Reference", "page": 1}),
			]
			pages = [type("Page", (), {"extract_text": lambda self: """General-Purpose 89
Instruction Reference
Mnemonic Opcode Description
ADD AL, imm8 04 ib Add imm8 to AL.
ADD reg/mem8, imm8 80 /0 ib Add imm8 to reg/mem8.
"""})()]

			@staticmethod
			def get_destination_page_number(destination: Destination) -> int:
				return destination["page"]

		rows = extract_amd_apm_general_forms(FakeReader())
		self.assertEqual([("AL, imm8", "04 ib"), ("reg/mem8, imm8", "80 /0 ib")], [
			(row["operand_signature"], row["encoding_variant"]) for row in rows
		])
		self.assertEqual("candidate; verify AMD64 Phase 5 inclusion", rows[0]["scope_status"])

	def test_amd_apm_volume3_keeps_crc32_prefix_and_map_bytes(self) -> None:
		class Destination(dict):
			pass

		class FakeReader:
			outline = [
				Destination({"/Title": "3 General-Purpose Instruction Reference", "page": 0}),
				Destination({"/Title": "CRC32", "page": 0}),
				Destination({"/Title": "4 System Instruction Reference", "page": 1}),
			]
			pages = [type("Page", (), {"extract_text": lambda self: """General-Purpose 150
Instruction Reference
Mnemonic Encoding Notes
CRC32 reg32, reg/mem8 F2 0F 38 F0 /r Accumulate CRC32.
CRC32 reg64, reg/mem8 F2 REX.W 0F 38 F0 /r Accumulate CRC32.
"""})()]

			@staticmethod
			def get_destination_page_number(destination: Destination) -> int:
				return destination["page"]

		rows = extract_amd_apm_general_forms(FakeReader())
		self.assertEqual({"F2 0F 38 F0 /r", "F2 REX.W 0F 38 F0 /r"},
			{row["encoding_variant"] for row in rows})
		self.assertEqual({("reg32, reg/mem8", (("reg", 32), ("rm", 8))),
			("reg64, reg/mem8", (("reg", 64), ("rm", 8)))}, {
				(row["operand_signature"], tuple(tuple(operand) for operand in row["operands"]))
				for row in rows
			})

	def test_extracts_rexw_and_64bit_only_rows_but_excludes_feature_extensions(self) -> None:
		class Destination(dict):
			pass

		class FakeReader:
			outline = [Destination({"/Title": "ADD—Add", "page": 0}),
				Destination({"/Title": "SYSCALL—Fast System Call", "page": 1}),
				Destination({"/Title": "ADCX—Unsigned Integer Addition", "page": 2})]
			pages = [
				type("Page", (), {"extract_text": lambda self: "ADD—Add Vol. 2A 3-14\nREX.W + 01 /r ADD r/m64, r64 MR Valid N.E. Add r64.\n"})(),
				type("Page", (), {"extract_text": lambda self: "SYSCALL—Fast System Call Vol. 2B 4-361\n0F 05 SYSCALL ZO Valid Invalid Fast call.\n"})(),
				type("Page", (), {"extract_text": lambda self: "ADCX—Unsigned Integer Addition Vol. 2A 3-10\n66 REX.W 0F 38 F6 /r ADCX r64, r/m64 RM V/N.E. ADX Unsigned addition.\n"})(),
			]

			@staticmethod
			def get_destination_page_number(destination: Destination) -> int:
				return destination["page"]

		rows = extract_intel_amd64_candidates(FakeReader())
		self.assertEqual(["add", "syscall"], [row["mnemonic"] for row in rows])
		self.assertEqual(2, len(rows))
		self.assertEqual("REX.W + 01 /r", rows[0]["encoding_variant"])
		self.assertEqual("r/m64, r64", rows[0]["operand_signature"])
		self.assertEqual("candidate; verify AMD64-specific and agreed Phase 5 inclusion", rows[0]["scope_status"])
		self.assertEqual("not audited", rows[1]["audit_status"])

	def test_operand_normalization_preserves_order_and_reports_unknown_syntax(self) -> None:
		self.assertEqual([["xmm", 128], ["rm", 128], ["imm", 8]],
			parse_operand_signature("xmm1, xmm2/m128, imm8"))
		self.assertIsNone(parse_operand_signature("ymm1 {k1}{z}, m512"))

	def test_normalizes_generic_registers_and_unsized_memory_notation(self) -> None:
		self.assertEqual([["mm", 64], ["rm", 128]],
			parse_operand_signature("mm, xmm/m128"))
		self.assertEqual([["mm", 64], ["rm", 64]],
			parse_operand_signature("mmx1, mmx2/mem64"))
		self.assertEqual([["xmm", 128], ["rm", 32]],
			parse_operand_signature("xmm1, r32/m32"))
		self.assertEqual([["xmm", 128], ["mem", None]],
			parse_operand_signature("xmm1, mem"))
		self.assertEqual([["reg", None], ["xmm", 128]],
			parse_operand_signature("reg, xmm"))
		self.assertEqual([["rm", 8], ["xmm", 128], ["imm", 8]],
			parse_operand_signature("reg/m8, xmm2, imm8"))

	def test_classifies_amd_feature_from_explicit_entry_text(self) -> None:
		self.assertEqual("3DNow!", amd_feature_for_entry(
			"The PFRCP instruction is an AMD 3DNow! instruction."))
		self.assertEqual("MMX", amd_feature_for_entry(
			"The PADDB instruction is an MMX instruction."))
		self.assertEqual("SSE2", amd_feature_for_entry(
			"The PADDQ instruction is an SSE2 instruction."))
		self.assertIsNone(amd_feature_for_entry("This instruction operates on MMX registers."))

	def test_reads_amd_printed_page_from_joined_header(self) -> None:
		self.assertEqual("88", amd_printed_page("88PF2ID 64-Bit Media", "PF2ID", "media"))
		self.assertEqual("222", amd_printed_page("222 FADDx87 Floating-Point", "FADD", "2 x87 Floating-Point Instruction Reference"))

	def test_extracts_amd_3dnow_forms_from_wrapped_table_rows(self) -> None:
		class Destination(dict):
			pass

		class FakeReader:
			outline = [
				Destination({"/Title": "1 64-Bit Media Instruction Reference", "page": 0}),
				Destination({"/Title": "PFRCP", "page": 1}),
				Destination({"/Title": "2 x87 Floating-Point Instruction Reference", "page": 2}),
				Destination({"/Title": "FADD", "page": 3}),
			]
			pages = [
				type("Page", (), {"extract_text": lambda self: ""})(),
				type("Page", (), {"extract_text": lambda self: """115 PFRCP 64-Bit Media
Instruction Reference
The PFRCP instruction is an AMD 3DNow! instruction.
Mnemonic Opcode Description
PFRCP mmx1,
mmx2/mem64
0F 0F /r
96
"""})(),
				type("Page", (), {"extract_text": lambda self: ""})(),
				type("Page", (), {"extract_text": lambda self: ""})(),
			]

			@staticmethod
			def get_destination_page_number(destination: Destination) -> int:
				return destination["page"]

		rows = extract_amd_apm_bookmarked_forms(
			FakeReader(), "amd-apm-vol5", "1 64-Bit Media Instruction Reference",
			"2 x87 Floating-Point Instruction Reference", "MMX/3DNow!", (0, 3))
		self.assertEqual(1, len(rows))
		self.assertEqual("pfrcp", rows[0]["mnemonic"])
		self.assertEqual([["mm", 64], ["rm", 64]], rows[0]["operands"])
		self.assertEqual("0F 0F /r 96", rows[0]["encoding_variant"])
		self.assertEqual("115", rows[0]["manual_citation"]["printed_page"])

	def test_extracts_amd_x87_register_memory_and_alias_variants(self) -> None:
		class Destination(dict):
			pass

		class FakeReader:
			outline = [
				Destination({"/Title": "2 x87 Floating-Point Instruction Reference", "page": 0}),
				Destination({"/Title": "FADD FADDP FIADD", "page": 1}),
				Destination({"/Title": "FWAIT (WAIT)", "page": 2}),
				Destination({"/Title": "Appendix A Recommended Substitutions for 3DNow!™ Instructions", "page": 3}),
			]
			pages = [
				type("Page", (), {"extract_text": lambda self: ""})(),
				type("Page", (), {"extract_text": lambda self: """x87 Floating-Point FADDx 223
FADD
FADDP
FIADD
Mnemonic Opcode Description
FADD ST(0),ST(i)D8 C0+i Replace ST(0).
FADD mem32real D8 /0 Replace ST(0).
FADDP DE C1 Replace ST(1).
FIADD mem16int DE /0 Replace ST(0).
"""})(),
				type("Page", (), {"extract_text": lambda self: """x87 Floating-Point FWAIT 351
FWAIT (WAIT)
Mnemonic Opcode Description
FWAIT 9B Check pending exceptions.
"""})(),
			]

			@staticmethod
			def get_destination_page_number(destination: Destination) -> int:
				return destination["page"]

		rows = extract_amd_x87_forms(FakeReader())
		self.assertEqual(5, len(rows))
		register_form = next(row for row in rows if row["mnemonic"] == "fadd" and row["operand_signature"])
		self.assertEqual("ST(0), ST(i)", register_form["operand_signature"])
		self.assertEqual("D8 C0+i", register_form["encoding_variant"])
		self.assertIn("faddp", register_form["aliases"])
		wait = next(row for row in rows if row["mnemonic"] == "fwait")
		self.assertEqual("wait", wait["aliases"][0])
		self.assertEqual("351", wait["manual_citation"]["printed_page"])

	def test_extracts_intel_vmx_mode_forms_and_separate_opcode_variants(self) -> None:
		class Destination(dict):
			pass

		class FakeReader:
			outline = [
				Destination({"/Title": "33.3 VMX Instructions", "page": 0}),
				Destination({"/Title": "VMREAD—Read Field", "page": 1}),
				Destination({"/Title": "VMPTRST—Store Pointer", "page": 2}),
				Destination({"/Title": "VMLAUNCH/VMRESUME—Launch/Resume", "page": 3}),
				Destination({"/Title": "33.4 VM Instruction Error Numbers", "page": 4}),
			]
			pages = [
				type("Page", (), {"extract_text": lambda self: ""})(),
				type("Page", (), {"extract_text": lambda self: """VMREAD—Read Field
VMX INSTRUCTION REFERENCE
33-21 Vol. 3C
Opcode/Instruction
Op/En Description
NP 0F 78
VMREAD r/m64, r64
MR Reads field.
NP 0F 78
VMREAD r/m32, r32
MR Reads field.
"""})(),
				type("Page", (), {"extract_text": lambda self: """VMPTRST—Store Pointer
VMX INSTRUCTION REFERENCE
33-19 Vol. 3C
Opcode/Instruction
NP 0F C7 /7
VMPTRST
m64
M Stores pointer.
"""})(),
				type("Page", (), {"extract_text": lambda self: """VMLAUNCH/VMRESUME—Launch/Resume
VMX INSTRUCTION REFERENCE
33-14 Vol. 3C
Opcode/Instruction
0F 01 C2
VMLAUNCH
ZO Launch.
0F 01 C3
VMRESUME
ZO Resume.
"""})(),
			]

			@staticmethod
			def get_destination_page_number(destination: Destination) -> int:
				return destination["page"]

		rows = extract_intel_vmx_forms(FakeReader())
		self.assertEqual(5, len(rows))
		vmreads = [row for row in rows if row["mnemonic"] == "vmread"]
		self.assertEqual({"r/m32, r32", "r/m64, r64"}, {row["operand_signature"] for row in vmreads})
		self.assertEqual({"33-21"}, {row["manual_citation"]["printed_page"] for row in vmreads})
		vmptrst = next(row for row in rows if row["mnemonic"] == "vmptrst")
		self.assertEqual("m64", vmptrst["operand_signature"])
		self.assertEqual("NP 0F C7 /7", vmptrst["encoding_variant"])
		self.assertEqual({"vmlaunch", "vmresume"}, {row["mnemonic"] for row in rows if row["mnemonic"] in ("vmlaunch", "vmresume")})

	def test_extracts_intel_core_arithmetic_forms_and_excludes_unselected_extensions(self) -> None:
		class Destination(dict):
			pass

		class FakeReader:
			outline = [
				Destination({"/Title": "ADD—Add", "page": 0}),
				Destination({"/Title": "ADCX—Unsigned Integer Addition With Carry", "page": 1}),
				Destination({"/Title": "MOV—Move", "page": 2}),
				Destination({"/Title": "ADC—Add With Carry", "page": 3}),
				Destination({"/Title": "CMP—Compare Two Operands", "page": 4}),
				Destination({"/Title": "SUB—Subtract", "page": 5}),
				Destination({"/Title": "AND—Logical AND", "page": 6}),
				Destination({"/Title": "OR—Logical Inclusive OR", "page": 7}),
				Destination({"/Title": "XOR—Logical Exclusive OR", "page": 8}),
				Destination({"/Title": "TEST—Logical Compare", "page": 9}),
				Destination({"/Title": "NEG—Two's Complement Negation", "page": 10}),
				Destination({"/Title": "NOT—One's Complement Negation", "page": 11}),
				Destination({"/Title": "DEC—Decrement by 1", "page": 12}),
				Destination({"/Title": "INC—Increment by 1", "page": 13}),
				Destination({"/Title": "DIV—Unsigned Divide", "page": 14}),
				Destination({"/Title": "IDIV—Signed Divide", "page": 15}),
				Destination({"/Title": "IMUL—Signed Multiply", "page": 16}),
				Destination({"/Title": "MUL—Unsigned Multiply", "page": 17}),
			]
			pages = [
				type("Page", (), {"extract_text": lambda self: """Vol. 2A 3-14
Opcode Instruction Op/En 64-bit Mode Compat/Leg Mode
04 ib ADD AL, imm8 I Valid Valid Add imm8 to AL.
REX.W + 05 id ADD RAX, imm32 I Valid N.E. Add sign-extended immediate.
"""})(),
				type("Page", (), {"extract_text": lambda self: """Vol. 2A 3-12
66 0F 38 F6 /r ADCX r32, r/m32
RM V/V ADX Unsigned integer addition.
"""})(),
				type("Page", (), {"extract_text": lambda self: """Vol. 2B 4-28
88 /r MOV r/m81, r81
MR Valid Valid Move r8 to r/m8.
"""})(),
				type("Page", (), {"extract_text": lambda self: """Vol. 2A 3-14
11 /r ADC r/m32, r32 MR Valid Valid Add with carry.
REX.W + 11 /r ADC r/m64, r64 MR Valid N.E. Add with carry.
"""})(),
				type("Page", (), {"extract_text": lambda self: """Vol. 2A 3-14
39 /r CMP r/m32, r32 MR Valid Valid Compare.
REX.W + 39 /r CMP r/m64, r64 MR Valid N.E. Compare.
"""})(),
				type("Page", (), {"extract_text": lambda self: """Vol. 2B 4-685
29 /r SUB r/m32, r32 MR Valid Valid Subtract.
REX.W + 29 /r SUB r/m64, r64 MR Valid N.E. Subtract.
"""})(),
				type("Page", (), {"extract_text": lambda self: """Vol. 2A 3-32
80 /4 ib AND r/m8, imm8 MI Valid Valid AND imm8.
REX.W + 21 /r AND r/m64, r64 MR Valid N.E. AND r64.
"""})(),
				type("Page", (), {"extract_text": lambda self: """Vol. 2B 4-400
09 /r OR r/m32, r32 MR Valid Valid Performs logical inclusive operation.
REX.W + 09 /r OR r/m64, r64 MR Valid N.E. Performs logical inclusive operation.
"""})(),
				type("Page", (), {"extract_text": lambda self: """Vol. 2B 4-910
31 /r XOR r/m32, r32 MR Valid Valid Performs logical exclusive operation.
REX.W + 31 /r XOR r/m64, r64 MR Valid N.E. Performs logical exclusive operation.
"""})(),
				type("Page", (), {"extract_text": lambda self: """Vol. 2B 4-684
F7 /0 id TEST r/m32, imm32 MI Valid Valid Test immediate.
REX.W + F7 /0 id TEST r/m64, imm32 MI Valid N.E. Test immediate.
"""})(),
				type("Page", (), {"extract_text": lambda self: """Vol. 2B 4-510
F7 /3 NEG r/m32 M Valid Valid Negate.
REX.W + F7 /3 NEG r/m64 M Valid N.E. Negate.
"""})(),
				type("Page", (), {"extract_text": lambda self: """Vol. 2B 4-511
F7 /2 NOT r/m32 M Valid Valid Complement.
REX.W + F7 /2 NOT r/m64 M Valid N.E. Complement.
"""})(),
				type("Page", (), {"extract_text": lambda self: """Vol. 2B 4-111
FE /1 DEC r/m8 M Valid Valid Decrement by 1.
FF /1 DEC r/m16 M Valid Valid Decrement by 1.
FF /1 DEC r/m32 M Valid Valid Decrement by 1.
REX.W + FF /1 DEC r/m64 M Valid N.E. Decrement by 1.
48+ rw2 DEC r16 O N.E. Valid Decrement word register by 1.
48+ rd DEC r32 O N.E. Valid Decrement doubleword register by 1.
"""})(),
				type("Page", (), {"extract_text": lambda self: """Vol. 2B 4-445
FE /0 INC r/m8 M Valid Valid Increment by 1.
FF /0 INC r/m16 M Valid Valid Increment by 1.
FF /0 INC r/m32 M Valid Valid Increment by 1.
REX.W + FF /0 INC r/m64 M Valid N.E. Increment by 1.
40+ rw2 INC r16 O N.E. Valid Increment word register by 1.
40+ rd INC r32 O N.E. Valid Increment doubleword register by 1.
"""})(),
				type("Page", (), {"extract_text": lambda self: """Vol. 2A 3-194
F6 /6 DIV r/m8 M Valid Valid Divide AX by r/m8.
F7 /6 DIV r/m16 M Valid Valid Divide DX:AX by r/m16.
F7 /6 DIV r/m32 M Valid Valid Divide EDX:EAX by r/m32.
REX.W + F7 /6 DIV r/m64 M Valid N.E. Divide RDX:RAX by r/m64.
"""})(),
				type("Page", (), {"extract_text": lambda self: """Vol. 2A 3-427
F6 /7 IDIV r/m8 M Valid Valid Signed divide AX by r/m8.
F7 /7 IDIV r/m16 M Valid Valid Signed divide DX:AX by r/m16.
F7 /7 IDIV r/m32 M Valid Valid Signed divide EDX:EAX by r/m32.
REX.W + F7 /7 IDIV r/m64 M Valid N.E. Signed divide RDX:RAX by r/m64.
"""})(),
				type("Page", (), {"extract_text": lambda self: """Vol. 2B 4-158
F6 /5 IMUL r/m8 M Valid Valid AX := AL * r/m8.
F7 /5 IMUL r/m16 M Valid Valid DX:AX := AX * r/m16.
F7 /5 IMUL r/m32 M Valid Valid EDX:EAX := EAX * r/m32.
REX.W + F7 /5 IMUL r/m64 M Valid N.E. RDX:RAX := RAX * r/m64.
0F AF /r IMUL r16, r/m16 RM Valid Valid Multiply.
0F AF /r IMUL r32, r/m32 RM Valid Valid Multiply.
REX.W + 0F AF /r IMUL r64, r/m64 RM Valid N.E. Multiply.
6B /r ib IMUL r16, r/m16, imm8 RMI Valid Valid Multiply immediate.
6B /r ib IMUL r32, r/m32, imm8 RMI Valid Valid Multiply immediate.
REX.W + 6B /r ib IMUL r64, r/m64, imm8 RMI Valid N.E. Multiply immediate.
69 /r iw IMUL r16, r/m16, imm16 RMI Valid Valid Multiply immediate.
69 /r id IMUL r32, r/m32, imm32 RMI Valid Valid Multiply immediate.
REX.W + 69 /r id IMUL r64, r/m64, imm32 RMI Valid N.E. Multiply immediate.
"""})(),
				type("Page", (), {"extract_text": lambda self: """Vol. 2B 4-782
F6 /4 MUL r/m8 M Valid Valid Unsigned multiply.
F7 /4 MUL r/m16 M Valid Valid Unsigned multiply.
F7 /4 MUL r/m32 M Valid Valid Unsigned multiply.
REX.W + F7 /4 MUL r/m64 M Valid N.E. Unsigned multiply.
"""})(),
			]

			@staticmethod
			def get_destination_page_number(destination: Destination) -> int:
				return destination["page"]

		rows = extract_intel_core_candidates(FakeReader())
		self.assertEqual(58, len(rows))
		self.assertEqual({"add", "mov", "adc", "cmp", "sub", "and", "or", "xor", "test", "neg", "not", "inc", "dec", "mul", "imul", "div", "idiv"},
			{row["mnemonic"] for row in rows})
		self.assertEqual({"AL, imm8", "RAX, imm32"},
			{row["operand_signature"] for row in rows if row["mnemonic"] == "add"})
		self.assertIn("r/m64, r64", {row["operand_signature"] for row in rows if row["mnemonic"] == "adc"})
		self.assertEqual(1, sum(row["mnemonic"] == "cmp" and "REX.W" in row["encoding_variant"] for row in rows))
		self.assertIn("r/m8, imm8", {row["operand_signature"] for row in rows if row["mnemonic"] == "and"})
		self.assertEqual({"r/m32, r32", "r/m64, r64"},
			{row["operand_signature"] for row in rows if row["mnemonic"] == "or"})
		self.assertEqual({"r/m32, r32", "r/m64, r64"},
			{row["operand_signature"] for row in rows if row["mnemonic"] == "xor"})
		self.assertIn("r/m64, imm32", {row["operand_signature"] for row in rows if row["mnemonic"] == "test"})
		self.assertTrue(all(any("REX.W" in row["encoding_variant"] for row in rows if row["mnemonic"] == name)
			for name in ("or", "xor", "neg", "not")))
		self.assertIn("candidate; verify 8086-through-Pentium-Pro inclusion", rows[0]["scope_status"])
		self.assertTrue(all(row["manual_citation"]["printed_page"] for row in rows))
		self.assertTrue(all(row["audit_status"] == "not audited" for row in rows))
		for mnemonic, register_opcode in (("inc", "40+ rw2"), ("dec", "48+ rw2")):
			forms = [row for row in rows if row["mnemonic"] == mnemonic]
			self.assertIn(register_opcode, {row["encoding_variant"] for row in forms})
			self.assertIn("r/m64", {row["operand_signature"] for row in forms})
			self.assertTrue(any("REX.W" in row["encoding_variant"] for row in forms))
			self.assertTrue(all(row["manual_citation"]["printed_page"] for row in forms))
		self.assertEqual({"r16, r/m16", "r32, r/m32", "r64, r/m64",
			"r16, r/m16, imm8", "r32, r/m32, imm8", "r64, r/m64, imm8",
			"r16, r/m16, imm16", "r32, r/m32, imm32", "r64, r/m64, imm32",
			"r/m8", "r/m16", "r/m32", "r/m64"},
			{row["operand_signature"] for row in rows if row["mnemonic"] == "imul"})
		for mnemonic in ("mul", "div", "idiv"):
			self.assertEqual({"r/m8", "r/m16", "r/m32", "r/m64"},
				{row["operand_signature"] for row in rows if row["mnemonic"] == mnemonic})

	def test_core_entry_keeps_full_operand_and_encoding_text(self) -> None:
		text = """MOV—Move Vol. 2B 4-28
88 /r MOV r/m81, r81
MR Valid Valid Move r8 to r/m8.
"""
		rows = extract_intel_core_entry(text, "intel-sdm", "", "MOV—Move")
		self.assertEqual(1, len(rows))
		self.assertEqual("r/m81, r81", rows[0]["operand_signature"])
		self.assertEqual("88 /r", rows[0]["encoding_variant"])
		self.assertEqual("4-28", rows[0]["manual_citation"]["printed_page"])
		self.assertEqual("not audited", rows[0]["audit_status"])

	def test_extracts_push_pop_stack_and_segment_forms_with_mode_rows(self) -> None:
		push = extract_intel_core_entry("""Vol. 2B 4-543
FF /6 PUSH r/m16 M Valid Valid Push r/m16.
FF /6 PUSH r/m32 M N.E. Valid Push r/m32.
FF /6 PUSH r/m64 M Valid N.E. Push r/m64.
50+rw PUSH r16 O Valid Valid Push r16.
50+rd PUSH r32 O N.E. Valid Push r32.
50+rd PUSH r64 O Valid N.E. Push r64.
6A ib PUSH imm8 I Valid Valid Push imm8.
68 iw PUSH imm16 I Valid Valid Push imm16.
68 id PUSH imm32 I Valid Valid Push imm32.
0E PUSH CS ZO Invalid Valid Push CS.
16 PUSH SS ZO Invalid Valid Push SS.
1E PUSH DS ZO Invalid Valid Push DS.
06 PUSH ES ZO Invalid Valid Push ES.
0F A0 PUSH FS ZO Valid Valid Push FS.
0F A8 PUSH GS ZO Valid Valid Push GS.
""", "intel-sdm", "", "PUSH—Push")
		pop = extract_intel_core_entry("""Vol. 2B 4-500
8F /0 POP r/m16 M Valid Valid Pop r/m16.
8F /0 POP r/m32 M N.E. Valid Pop r/m32.
8F /0 POP r/m64 M Valid N.E. Pop r/m64.
58+rw POP r16 O Valid Valid Pop r16.
58+rd POP r32 O N.E. Valid Pop r32.
58+rd POP r64 O Valid N.E. Pop r64.
1F POP DS ZO Invalid Valid Pop DS.
07 POP ES ZO Invalid Valid Pop ES.
17 POP SS ZO Invalid Valid Pop SS.
0F A1 POP FS ZO Valid Valid Pop FS.
0F A1 POP FS ZO N.E. Valid Pop FS.
0F A1 POP FS ZO Valid N.E. Pop FS.
0F A9 POP GS ZO Valid Valid Pop GS.
0F A9 POP GS ZO N.E. Valid Pop GS.
0F A9 POP GS ZO Valid N.E. Pop GS.
""", "intel-sdm", "", "POP—Pop")
		self.assertEqual(15, len(push))
		self.assertEqual(15, len(pop))
		self.assertIn("50+rw", {row["encoding_variant"] for row in push})
		self.assertIn("6A ib", {row["encoding_variant"] for row in push})
		self.assertEqual({"CS", "SS", "DS", "ES", "FS", "GS"},
			{row["operand_signature"] for row in push if row["encoding_variant"].startswith(("0E", "16", "1E", "06", "0F"))})
		self.assertEqual({"0F A1", "0F A9"},
			{row["encoding_variant"] for row in pop if row["operand_signature"] in ("FS", "GS")})
		self.assertEqual({"ZO Valid Valid", "ZO N.E. Valid", "ZO Valid N.E."},
			{row["mode_support"] for row in pop if row["operand_signature"] in ("FS", "GS")})
		self.assertTrue(all(row["operands"] == [["sreg", 16]]
			for row in push + pop if row["operand_signature"] in ("CS", "DS", "ES", "FS", "GS", "SS")))
		self.assertTrue(all(row["manual_citation"]["printed_page"] and row["audit_status"] == "not audited"
			for row in push + pop))

	def test_extracts_control_transfer_relative_indirect_far_and_return_forms(self) -> None:
		call = extract_intel_core_entry("""Vol. 2A 3-88
E8 cw CALL rel16 D N.S. Valid Near relative call.
E8 cd CALL rel32 D Valid Valid Near relative call.
FF /2 CALL r/m16 M N.E. Valid Near indirect call.
FF /2 CALL r/m32 M N.E. Valid Near indirect call.
FF /2 CALL r/m64 M Valid N.E. Near indirect call.
9A cd CALL ptr16:16 D Invalid Valid Far absolute call.
9A cp CALL ptr16:32 D Invalid Valid Far absolute call.
FF /3 CALL m16:16 M Valid Valid Far indirect call.
FF /3 CALL m16:32 M Valid Valid Far indirect call.
REX.W FF /3 CALL m16:64 M Valid N.E. Far indirect call.
""", "intel-sdm", "", "CALL—Call")
		jmp = extract_intel_core_entry("""Vol. 2B 4-38
EB cb JMP rel8 D Valid Valid Short jump.
E9 cw JMP rel16 D N.S. Valid Near relative jump.
E9 cd JMP rel32 D Valid Valid Near relative jump.
FF /4 JMP r/m16 M N.S. Valid Near indirect jump.
FF /4 JMP r/m32 M N.S. Valid Near indirect jump.
FF /4 JMP r/m64 M Valid N.E. Near indirect jump.
EA cd JMP ptr16:16 S Inv. Valid Far absolute jump.
EA cp JMP ptr16:32 S Inv. Valid Far absolute jump.
FF /5 JMP m16:16 M Valid Valid Far indirect jump.
FF /5 JMP m16:32 M Valid Valid Far indirect jump.
REX.W FF /5 JMP m16:64 M Valid N.E. Far indirect jump.
""", "intel-sdm", "", "JMP—Jump")
		ret = extract_intel_core_entry("""Vol. 2B 4-550
C3 RET ZO Valid Valid Near return.
CB RET ZO Valid Valid Far return.
C2 iw RET imm16 I Valid Valid Near return and pop immediate bytes.
CA iw RET imm16 I Valid Valid Far return and pop immediate bytes.
""", "intel-sdm", "", "RET—Return")
		self.assertEqual(10, len(call))
		self.assertEqual(11, len(jmp))
		self.assertEqual(4, len(ret))
		self.assertIn("rel16", {row["operand_signature"] for row in call})
		self.assertIn("ptr16:32", {row["operand_signature"] for row in call})
		self.assertEqual("D N.S. Valid", next(row["mode_support"] for row in call if row["operand_signature"] == "rel16"))
		self.assertEqual([["rel", 16]], next(row["operands"] for row in call if row["operand_signature"] == "rel16"))
		self.assertIn("m16:64", {row["operand_signature"] for row in jmp})
		self.assertEqual("S Inv. Valid", next(row["mode_support"] for row in jmp if row["operand_signature"] == "ptr16:16"))
		self.assertEqual({"C3", "CB", "C2 iw", "CA iw"}, {row["encoding_variant"] for row in ret})
		self.assertEqual({"RET", "RET"}, {row["manual_citation"]["instruction_entry"] for row in ret})
		self.assertTrue(all(row["manual_citation"]["printed_page"] and row["audit_status"] == "not audited"
			for row in call + jmp + ret))

	def test_extracts_grouped_jcc_and_loop_rows_without_inferred_aliases(self) -> None:
		class Destination(dict):
			pass

		class FakeReader:
			outline = [
				Destination({"/Title": "Jcc—Jump if Condition Is Met", "page": 0}),
				Destination({"/Title": "LOOP/LOOPcc—Loop According to ECX Counter", "page": 1}),
			]
			pages = [
				type("Page", (), {"extract_text": lambda self: """Vol. 2A 3-501
74 cb JE rel8 D Valid Valid Jump short if equal.
74 cb JZ rel8 D Valid Valid Jump short if zero.
0F 84 cw JE rel16 D N.S. Valid Jump near if equal.
0F 84 cd JE rel32 D Valid Valid Jump near if equal.
0F 84 cd JZ rel32 D Valid Valid Jump near if zero.
E3 cb JCXZ rel8 D N.E. Valid Jump if CX is zero.
E3 cb JECXZ rel8 D Valid Valid Jump if ECX is zero.
E3 cb JRCXZ rel8 D Valid N.E. Jump if RCX is zero.
"""})(),
				type("Page", (), {"extract_text": lambda self: """Vol. 2A 3-570
E2 cb LOOP rel8 D Valid Valid Loop while count nonzero.
E1 cb LOOPE rel8 D Valid Valid Loop while count nonzero and ZF=1.
E0 cb LOOPNE rel8 D Valid Valid Loop while count nonzero and ZF=0.
"""})(),
			]

			@staticmethod
			def get_destination_page_number(destination: Destination) -> int:
				return destination["page"]

		rows = extract_intel_core_candidates(FakeReader())
		self.assertEqual({"je", "jz", "jcxz", "jecxz", "jrcxz", "loop", "loope", "loopne"},
			{row["mnemonic"] for row in rows})
		self.assertEqual({"rel8", "rel16", "rel32"},
			{row["operand_signature"] for row in rows if row["mnemonic"] == "je"})
		self.assertEqual({"74 cb", "0F 84 cw", "0F 84 cd"},
			{row["encoding_variant"] for row in rows if row["mnemonic"] == "je"})
		self.assertEqual("D N.S. Valid",
			next(row["mode_support"] for row in rows if row["mnemonic"] == "je" and row["operand_signature"] == "rel16"))
		self.assertEqual({"D N.E. Valid", "D Valid N.E."},
			{row["mode_support"] for row in rows if row["mnemonic"] in ("jcxz", "jrcxz")})
		self.assertTrue(all(row["aliases"] == [] for row in rows))
		self.assertTrue(all(row["manual_citation"]["printed_page"] and row["audit_status"] == "not audited"
			for row in rows))

	def test_extracts_bit_test_scan_and_byte_swap_rows(self) -> None:
		entries = {
			"BT": "0F A3 /r BT r/m16, r16 MR Valid Valid Test bit.\n0F A3 /r BT r/m32, r32 MR Valid Valid Test bit.\nREX.W + 0F A3 /r BT r/m64, r64 MR Valid N.E. Test bit.\n0F BA /4 ib BT r/m16, imm8 MI Valid Valid Test immediate bit.\n0F BA /4 ib BT r/m32, imm8 MI Valid Valid Test immediate bit.\nREX.W + 0F BA /4 ib BT r/m64, imm8 MI Valid N.E. Test immediate bit.",
			"BTC": "0F BB /r BTC r/m16, r16 MR Valid Valid Complement bit.\nREX.W + 0F BB /r BTC r/m64, r64 MR Valid N.E. Complement bit.\n0F BA /7 ib BTC r/m16, imm8 MI Valid Valid Complement immediate bit.",
			"BTR": "0F B3 /r BTR r/m16, r16 MR Valid Valid Reset bit.\nREX.W + 0F B3 /r BTR r/m64, r64 MR Valid N.E. Reset bit.\n0F BA /6 ib BTR r/m32, imm8 MI Valid Valid Reset immediate bit.",
			"BTS": "0F AB /r BTS r/m16, r16 MR Valid Valid Set bit.\nREX.W + 0F AB /r BTS r/m64, r64 MR Valid N.E. Set bit.\n0F BA /5 ib BTS r/m32, imm8 MI Valid Valid Set immediate bit.",
			"BSF": "0F BC /r BSF r16, r/m16 RM Valid Valid Scan forward.\n"
				"0F BC /r BSF r32, r/m32 RM Valid Valid Scan forward.\n"
				"REX.W + 0F BC /r BSF r64, r/m64 RM Valid N.E. Scan forward.",
			"BSR": "0F BD /r BSR r16, r/m16 RM Valid Valid Scan reverse.\nREX.W + 0F BD /r BSR r64, r/m64 RM Valid N.E. Scan reverse.",
			"BSWAP": "0F C8+rd BSWAP r32 O Valid* Valid Reverse bytes.\nREX.W + 0F C8+rd BSWAP r64 O Valid N.E. Reverse bytes.",
		}
		rows = [row for mnemonic, text in entries.items()
			for row in extract_intel_core_entry(("Vol. 2B 4-100\\n" + text).replace("\\n", "\n"),
				"intel-sdm", "", mnemonic + "—Entry")]
		self.assertEqual(set(entries), {row["mnemonic"].upper() for row in rows})
		self.assertEqual({"r/m16, imm8", "r/m32, imm8", "r/m64, imm8"},
			{row["operand_signature"] for row in rows if row["mnemonic"] == "bt" and "imm8" in row["operand_signature"]})
		self.assertEqual({"r16, r/m16", "r32, r/m32", "r64, r/m64"},
			{row["operand_signature"] for row in rows if row["mnemonic"] == "bsf"})
		self.assertEqual({"0F C8+rd", "REX.W + 0F C8+rd"},
			{row["encoding_variant"] for row in rows if row["mnemonic"] == "bswap"})
		self.assertTrue(all(row["audit_status"] == "not audited" and row["manual_citation"]["printed_page"]
			for row in rows))

	def test_extracts_grouped_cmovcc_and_setcc_rows(self) -> None:
		class Destination(dict):
			pass

		class FakeReader:
			outline = [
				Destination({"/Title": "CMOVcc—Conditional Move", "page": 0}),
				Destination({"/Title": "SETcc—Set Byte on Condition", "page": 1}),
			]
			pages = [
				type("Page", (), {"extract_text": lambda self: """Vol. 2A 3-157
0F 47 /r CMOVA r16, r/m16 RM Valid Valid Move if above.
0F 47 /r CMOVA r32, r/m32 RM Valid Valid Move if above.
REX.W + 0F 47 /r CMOVA r64, r/m64 RM Valid N.E. Move if above.
REX.W + 0F 4F /r CMOVG r64, r/m64 RM V/N.E. N/A Move if greater.
0F 44 /r CMOVE r32, r/m32 RM Valid Valid Move if equal.
0F 44 /r CMOVZ r32, r/m32 RM Valid Valid Move if zero.
"""})(),
				type("Page", (), {"extract_text": lambda self: """Vol. 2B 4-623
0F 97 SETA r/m81 M Valid Valid Set if above.
0F 93 SETAE r/m81 M Valid Valid Set if above or equal.
0F 94 SETE r/m81 M Valid Valid Set if equal.
0F 94 SETZ r/m81 M Valid Valid Set if zero.
0F 95 SETNE r/m81 M Valid Valid Set if not equal.
0F 95 SETNZ r/m81 M Valid Valid Set if not zero.
"""})(),
			]

			@staticmethod
			def get_destination_page_number(destination: Destination) -> int:
				return destination["page"]

		rows = extract_intel_core_candidates(FakeReader())
		self.assertEqual({"cmova", "cmovg", "cmove", "cmovz", "seta", "setae", "sete", "setz", "setne", "setnz"},
			{row["mnemonic"] for row in rows})
		self.assertEqual({"r16, r/m16", "r32, r/m32", "r64, r/m64"},
			{row["operand_signature"] for row in rows if row["mnemonic"] == "cmova"})
		self.assertEqual("RM V/N.E. N/A", next(row["mode_support"] for row in rows if row["mnemonic"] == "cmovg"))
		self.assertEqual("REX.W + 0F 4F /r", next(row["encoding_variant"] for row in rows if row["mnemonic"] == "cmovg"))
		self.assertEqual({"r/m81"}, {row["operand_signature"] for row in rows if row["mnemonic"].startswith("set")})
		self.assertTrue(all(row["aliases"] == [] for row in rows))
		self.assertTrue(all(row["audit_status"] == "not audited" and row["manual_citation"]["printed_page"]
			for row in rows))

	def test_extracts_flag_control_zero_operand_rows(self) -> None:
		entries = {
			"CLC": "F8 CLC ZO Valid Valid Clear CF flag.",
			"CLD": "FC CLD ZO Valid Valid Clear DF flag.",
			"CLI": "FA CLI ZO Valid Valid Clear interrupt flag.",
			"CMC": "F5 CMC ZO Valid Valid Complement CF flag.",
			"STC": "F9 STC ZO Valid Valid Set CF flag.",
			"STD": "FD STD ZO Valid Valid Set DF flag.",
			"STI": "FB STI ZO Valid Valid Set interrupt flag.",
		}
		rows = [row for mnemonic, text in entries.items()
			for row in extract_intel_core_entry(("Vol. 2B 4-100\\n" + text).replace("\\n", "\n"),
				"intel-sdm", "", mnemonic + "—Entry")]
		self.assertEqual(set(entries), {row["mnemonic"].upper() for row in rows})
		self.assertEqual({"F8", "FC", "FA", "F5", "F9", "FD", "FB"},
			{row["encoding_variant"] for row in rows})
		self.assertTrue(all(row["operand_signature"] == "" for row in rows))
		self.assertTrue(all(row["mode_support"] == "ZO Valid Valid" for row in rows))
		self.assertTrue(all(row["manual_citation"]["printed_page"] and row["audit_status"] == "not audited"
			for row in rows))

	def test_extracts_combined_shift_rotate_aliases_and_count_variants(self) -> None:
		class Destination(dict):
			pass

		class FakeReader:
			outline = [
				Destination({"/Title": "RCL/RCR/ROL/ROR—Rotate", "page": 0}),
				Destination({"/Title": "SAL/SAR/SHL/SHR—Shift", "page": 1}),
				Destination({"/Title": "SHLD—Double Precision Shift Left", "page": 2}),
				Destination({"/Title": "SHRD—Double Precision Shift Right", "page": 3}),
			]
			pages = [
				type("Page", (), {"extract_text": lambda self: """Vol. 2B 4-478
D0 /2 RCL r/m8, 1 M1 Valid Valid Rotate through carry once.
D2 /2 RCL r/m8, CL MC Valid Valid Rotate through carry by CL.
D0 /3 RCR r/m8, 1 M1 Valid Valid Rotate through carry once.
D0 /1 ROR r/m8, 1 M1 Valid Valid Rotate right once.
D0 /0 ROL r/m8, 1 M1 Valid Valid Rotate once.
D2 /0 ROL r/m8, CL MC Valid Valid Rotate CL times.
C0 /0 ib ROL r/m8, imm8 MI Valid Valid Rotate imm8 times.
REX.W + D1 /0 ROL r/m64, 1 M1 Valid N.E. Rotate once.
"""})(),
				type("Page", (), {"extract_text": lambda self: """Vol. 2B 4-685
D0 /4 SAL r/m8, 1 M1 Valid Valid Shift left once.
D0 /7 SAR r/m8, 1 M1 Valid Valid Shift right arithmetically.
D0 /5 SHR r/m8, 1 M1 Valid Valid Shift right logically.
D0 /4 SHL r/m8, 1 M1 Valid Valid Shift once.
D2 /4 SHL r/m8, CL MC Valid Valid Shift CL times.
C0 /4 ib SHL r/m8, imm8 MI Valid Valid Shift imm8 times.
"""})(),
				type("Page", (), {"extract_text": lambda self: """Vol. 2B 4-693
0F A4 /r ib SHLD r/m32, r32, imm8 MRI Valid Valid Shift immediate.
REX.W + 0F A5 /r SHLD r/m64, r64, CL MRC Valid N.E. Shift by CL.
"""})(),
				type("Page", (), {"extract_text": lambda self: """Vol. 2B 4-696
0F AC /r ib SHRD r/m32, r32, imm8 MRI Valid Valid Shift immediate.
REX.W + 0F AD /r SHRD r/m64, r64, CL MRC Valid N.E. Shift by CL.
"""})(),
			]

			@staticmethod
			def get_destination_page_number(destination: Destination) -> int:
				return destination["page"]

		rows = extract_intel_core_candidates(FakeReader())
		self.assertEqual({"rcl", "rcr", "rol", "ror", "sal", "sar", "shl", "shr", "shld", "shrd"},
			{row["mnemonic"] for row in rows})
		self.assertEqual({"r/m8, 1", "r/m8, CL", "r/m8, imm8", "r/m64, 1"},
			{row["operand_signature"] for row in rows if row["mnemonic"] == "rol"})
		self.assertIn("sal", next(row for row in rows if row["mnemonic"] == "shl")["aliases"])
		self.assertIn("shl", next(row for row in rows if row["mnemonic"] == "sal")["aliases"])
		self.assertIn("r/m64, r64, CL", {row["operand_signature"] for row in rows if row["mnemonic"] == "shld"})
		self.assertEqual({"4-693"}, {row["manual_citation"]["printed_page"] for row in rows if row["mnemonic"] == "shld"})
		self.assertEqual({"4-696"}, {row["manual_citation"]["printed_page"] for row in rows if row["mnemonic"] == "shrd"})
		self.assertTrue(all(row["manual_citation"]["printed_page"] for row in rows))


if __name__ == "__main__":
	unittest.main()