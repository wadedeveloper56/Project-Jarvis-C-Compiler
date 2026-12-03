#!/usr/bin/env python3
"""Self-tests for the JWasm2 ISA coverage checker."""

from __future__ import annotations

import pathlib
import unittest

import coverage_check
import tablegen


class CoverageCheckTests(unittest.TestCase):
	def setUp(self) -> None:
		self.manifest = {
			"schema_version": 1,
			"families": {
				"test": [{"mnemonic": "je", "operands": ["rel:8"], "feature": "8086"}]
			},
			"alias_groups": [{"family": "cc", "members": ["je", "jz"], "operands": [["rel:8"]]}],
		}
		self.rows = [
			tablegen.parse_row("je|rel:8|8086|1B|74|00|none|none|0|-|-|-|-|-".split("|"), pathlib.Path("test.def"), 1),
			tablegen.parse_row("jz|rel:8|8086|1B|74|00|none|none|0|-|-|-|-|-".split("|"), pathlib.Path("test.def"), 2),
		]

	def test_complete_requirement_and_equivalent_alias_pass(self) -> None:
		issues, summary = coverage_check.validate(self.manifest, self.rows)
		self.assertEqual([], issues)
		self.assertEqual(1, summary["covered_forms"])
		self.assertEqual(1, summary["alias_forms_checked"])

	def test_missing_required_form_is_reported(self) -> None:
		issues, summary = coverage_check.validate(self.manifest, self.rows[1:])
		self.assertEqual(1, summary["missing_forms"])
		self.assertTrue(any("missing [test] je|rel:8|8086" in issue for issue in issues))

	def test_composite_feature_requirement_matches_feature_set(self) -> None:
		self.manifest["families"]["test"] = [
			{"mnemonic": "vmcall", "operands": [], "feature": "VMX+PRIV"}
		]
		self.manifest["alias_groups"] = []
		row = tablegen.parse_row(
			"vmcall|-|VMX+PRIV|0F|01|00|none|none|0|-|-|-|-|-|C1".split("|"),
			pathlib.Path("test.def"), 4)
		issues, summary = coverage_check.validate(self.manifest, [row])
		self.assertEqual([], issues)
		self.assertEqual(1, summary["covered_forms"])

	def test_alias_encoding_mismatch_is_reported(self) -> None:
		mismatched = [self.rows[0], tablegen.parse_row(
			"jz|rel:8|8086|1B|75|00|none|none|0|-|-|-|-|-".split("|"), pathlib.Path("test.def"), 3)]
		issues, summary = coverage_check.validate(self.manifest, mismatched)
		self.assertEqual(1, summary["issues"])
		self.assertTrue(any("encoding mismatch" in issue for issue in issues))

	def test_ambiguous_requirement_and_alias_candidates_are_all_checked(self) -> None:
		conflicting_je = tablegen.parse_row(
			"je|rel:8|8086|1B|75|00|none|none|0|-|-|-|-|-".split("|"), pathlib.Path("test.def"), 7)
		issues, summary = coverage_check.validate(self.manifest, [self.rows[0], conflicting_je, self.rows[1]])
		self.assertEqual(1, summary["covered_forms"])
		self.assertTrue(any("ambiguous [test] je|rel:8|8086" in issue for issue in issues))
		self.assertTrue(any("alias group cc encoding mismatch" in issue for issue in issues))

	def test_fixed_register_operand_is_part_of_coverage_signature(self) -> None:
		self.manifest["families"]["test"] = [
			{"mnemonic": "shl", "operands": ["rm:8", "cl:8"], "feature": "8086"}
		]
		self.manifest["alias_groups"] = []
		cl_row = tablegen.parse_row(
			"shl|rm:8,cl:8|8086|1B|D2|00|/4|none|0|-|-|-|-|-".split("|"),
			pathlib.Path("test.def"), 5)
		reg_row = tablegen.parse_row(
			"shl|rm:8,reg:8|8086|1B|D2|00|/4|none|0|-|-|-|-|-".split("|"),
			pathlib.Path("test.def"), 6)
		issues, summary = coverage_check.validate(self.manifest, [cl_row])
		self.assertEqual([], issues)
		self.assertEqual(1, summary["covered_forms"])
		issues, summary = coverage_check.validate(self.manifest, [reg_row])
		self.assertEqual(1, summary["missing_forms"])
		self.assertTrue(any("missing [test] shl|rm:8,cl:8|8086" in issue for issue in issues))


if __name__ == "__main__":
	unittest.main()
