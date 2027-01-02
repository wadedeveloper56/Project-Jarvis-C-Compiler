#!/usr/bin/env python3
"""Tests for the deterministic Phase 5 ISA inventory snapshot."""

from __future__ import annotations

import pathlib
import sys
import unittest

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
import build_isa_inventory


class IsaInventoryTests(unittest.TestCase):
	@classmethod
	def setUpClass(cls) -> None:
		cls.root = pathlib.Path(__file__).resolve().parents[1]
		cls.inventory = build_isa_inventory.build_inventory(cls.root)

	def test_inventory_is_mode_expanded_and_unique(self) -> None:
		rows = build_isa_inventory.tablegen.load_rows(self.root / "data" / "x86_isa.def")
		self.assertEqual(sum(len(build_isa_inventory.source_modes(row)) for row in rows),
			self.inventory["mode_expanded_entries"])
		issues = build_isa_inventory.validate_inventory(self.inventory)
		self.assertEqual([], issues)
		keys = [
			(entry["mnemonic"], build_isa_inventory.canonical_json(entry["operands"]),
			 build_isa_inventory.canonical_json(entry["encoding"]), entry["mode"],
			 entry["earliest_generation"], tuple(entry["required_features"]))
			for entry in self.inventory["entries"]
		]
		self.assertEqual(len(keys), len(set(keys)))

	def test_manual_audit_status_is_not_inferred_from_seed_or_tests(self) -> None:
		self.assertFalse(self.inventory["complete_manual_inventory"])
		self.assertTrue(all(entry["audit_status"] == "not audited" for entry in self.inventory["entries"]))
		self.assertTrue(all(entry["manual_audit"]["citation"]["status"]
			for entry in self.inventory["entries"]))

	def test_string_citations_and_test_evidence_exclude_simd_mnemonics(self) -> None:
		string_opcodes = {0x6C, 0x6D, 0x6E, 0x6F, 0xA4, 0xA5, 0xA6, 0xA7, 0xAA, 0xAB, 0xAC, 0xAD, 0xAE, 0xAF}
		for entry in self.inventory["entries"]:
			is_string_opcode = entry["encoding"]["map"] == "1B" and int(entry["encoding"]["opcode"][0], 16) in string_opcodes
			if entry["mnemonic"] in ("movsd", "cmpsd", "cmpss") and not is_string_opcode:
				self.assertEqual("citation required", entry["manual_audit"]["citation"]["status"])
				self.assertFalse(entry["test_evidence"])

	def test_tested_status_has_exact_form_evidence(self) -> None:
		for entry in self.inventory["entries"]:
			if entry["status"] == "tested":
				self.assertTrue(entry["test_evidence"])
			self.assertIn(entry["audit_status"], ("not audited", "audited"))

	def test_pshufb_exact_form_has_named_evidence_in_all_modes(self) -> None:
		entries = [
			entry for entry in self.inventory["entries"]
			if entry["mnemonic"] == "pshufb" and entry["operands"] == [["xmm", 128], ["rm", 128]]
		]
		self.assertEqual({16, 32, 64}, {entry["mode"] for entry in entries})
		for entry in entries:
			self.assertEqual("tested", entry["status"])
			self.assertEqual([build_isa_inventory.PSHUFB_TEST_EVIDENCE], entry["test_evidence"])

	def test_ssse3_xmm_forms_have_named_evidence_in_all_modes(self) -> None:
		forms = {"pabsb", "pabsd", "pabsw", "phaddd", "phaddw", "pmaddubsw", "psignb", "psignd", "psignw"}
		for mnemonic in forms:
			entries = [entry for entry in self.inventory["entries"] if entry["mnemonic"] == mnemonic
				and entry["operands"] == [["xmm", 128], ["rm", 128]]]
			self.assertEqual({16, 32, 64}, {entry["mode"] for entry in entries}, mnemonic)
			for entry in entries:
				self.assertEqual("tested", entry["status"])
				self.assertEqual([build_isa_inventory.SSSE3_XMM_TEST_EVIDENCE], entry["test_evidence"])

	def test_sse2_packed_integer_xmm_forms_have_named_evidence_in_all_modes(self) -> None:
		forms = {"paddd", "paddw", "pcmpeqd", "pcmpgtd", "pmuludq", "psubd"}
		for mnemonic in forms:
			entries = [entry for entry in self.inventory["entries"] if entry["mnemonic"] == mnemonic
				and entry["operands"] == [["xmm", 128], ["rm", 128]]]
			self.assertEqual({16, 32, 64}, {entry["mode"] for entry in entries}, mnemonic)
			for entry in entries:
				self.assertEqual("tested", entry["status"])
				self.assertEqual([build_isa_inventory.SSE2_PACKED_INTEGER_TEST_EVIDENCE], entry["test_evidence"])

	def test_stos_width_forms_have_named_evidence_for_supported_modes(self) -> None:
		expected_modes = {8: {16, 32, 64}, 16: {16, 32, 64}, 32: {16, 32, 64}, 64: {64}}
		for width, modes in expected_modes.items():
			entries = [entry for entry in self.inventory["entries"] if entry["mnemonic"] == "stos"
				and entry["operands"] == [["mem", width]]]
			self.assertEqual(modes, {entry["mode"] for entry in entries}, width)
			for entry in entries:
				self.assertEqual("tested", entry["status"])
				self.assertEqual([build_isa_inventory.STOS_WIDTH_TEST_EVIDENCE], entry["test_evidence"])

	def test_movs_lods_scas_width_forms_have_named_evidence_for_supported_modes(self) -> None:
		expected_modes = {8: {16, 32, 64}, 16: {16, 32, 64}, 32: {16, 32, 64}, 64: {64}}
		for mnemonic in ("movs", "lods", "scas"):
			for width, modes in expected_modes.items():
				operands = [["mem", width], ["mem", width]] if mnemonic == "movs" else [["mem", width]]
				entries = [entry for entry in self.inventory["entries"]
					if entry["mnemonic"] == mnemonic and entry["operands"] == operands]
				self.assertEqual(modes, {entry["mode"] for entry in entries}, (mnemonic, width))
				for entry in entries:
					self.assertEqual("tested", entry["status"])
					self.assertEqual([build_isa_inventory.STRING_WIDTH_TEST_EVIDENCE], entry["test_evidence"])

	def test_sign_extension_forms_have_named_evidence(self) -> None:
		for mnemonic, operands, mode in sorted(build_isa_inventory.SIGN_EXTENSION_TEST_FORMS):
			entries = [entry for entry in self.inventory["entries"]
				if entry["mnemonic"] == mnemonic and entry["operands"] == [list(item) for item in operands]
				and entry["mode"] == mode]
			self.assertTrue(entries, (mnemonic, operands, mode))
			for entry in entries:
				self.assertEqual("tested", entry["status"])
				self.assertEqual([build_isa_inventory.SIGN_EXTENSION_TEST_EVIDENCE], entry["test_evidence"])

	def test_cmps_ins_outs_width_forms_have_named_evidence_for_supported_modes(self) -> None:
		expected_modes = {8: {16, 32, 64}, 16: {16, 32, 64}, 32: {16, 32, 64}, 64: {64}}
		for mnemonic in ("cmps", "ins", "outs"):
			for width, modes in expected_modes.items():
				if width == 64 and mnemonic != "cmps":
					continue
				if mnemonic == "cmps":
					operands = [["mem", width], ["mem", width]]
				elif mnemonic == "ins":
					operands = [["mem", width], ["reg", 16]]
				else:
					operands = [["reg", 16], ["mem", width]]
				entries = [entry for entry in self.inventory["entries"]
					if entry["mnemonic"] == mnemonic and entry["operands"] == operands]
				self.assertEqual(modes, {entry["mode"] for entry in entries}, (mnemonic, width))
				for entry in entries:
					self.assertEqual("tested", entry["status"])
					self.assertEqual([build_isa_inventory.CMPS_INS_OUTS_WIDTH_TEST_EVIDENCE], entry["test_evidence"])

	def test_aliases_link_to_same_mode_peer_entries(self) -> None:
		entries = self.inventory["entries"]
		by_id = {entry["id"]: entry for entry in entries}
		relations = [relation for entry in entries for relation in entry.get("alias_relationships", [])]
		self.assertTrue(relations)
		for relation in relations:
			if relation["resolution"] == "linked":
				self.assertTrue(relation["entry_ids"])
				self.assertTrue(all(entry_id in by_id for entry_id in relation["entry_ids"]))

	def test_source_mode_defaults_are_explicit(self) -> None:
		rows = build_isa_inventory.tablegen.load_rows(self.root / "data" / "x86_isa.def")
		entries_by_source = {}
		for entry in self.inventory["entries"]:
			entries_by_source.setdefault(entry["source"]["line"], []).append(entry)
		for row in rows:
			modes = build_isa_inventory.source_modes(row)
			self.assertTrue(modes)
			self.assertTrue(set(modes).issubset({16, 32, 64}))
			mode_entries = entries_by_source[row["line"]]
			self.assertEqual(set(modes), {entry["mode"] for entry in mode_entries})
			self.assertTrue(all(entry["mode_basis"] for entry in mode_entries))
			if "X64" in row["features"]:
				self.assertEqual((64,), modes)


if __name__ == "__main__":
	unittest.main()
