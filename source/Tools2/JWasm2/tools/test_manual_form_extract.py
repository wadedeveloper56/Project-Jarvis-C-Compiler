#!/usr/bin/env python3
"""Self-tests for the manual form candidate extractor."""

from __future__ import annotations

import unittest

from manual_form_extract import (
	amd_feature_for_entry, amd_printed_page, extract_amd_apm_bookmarked_forms,
	extract_amd_x87_forms, extract_feature_rows, merge_candidates, parse_operand_signature,
)


class ManualFormExtractTests(unittest.TestCase):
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
		self.assertEqual("not audited", rows[0]["audit_status"])

	def test_deduplicates_only_identical_requirement_rows(self) -> None:
		base = {
			"mnemonic": "vaddps", "operand_signature": "xmm1, xmm2, xmm3/m128",
			"encoding_variant": "VEX.128.0F.WIG 58 /r", "mode_support": "V/V",
			"required_feature": "AVX",
		}
		other = {**base, "encoding_variant": "VEX.256.0F.WIG 58 /r"}
		self.assertEqual(2, len(merge_candidates([[base, base], [other]])))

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


if __name__ == "__main__":
	unittest.main()