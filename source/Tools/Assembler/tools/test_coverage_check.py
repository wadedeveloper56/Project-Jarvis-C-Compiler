#!/usr/bin/env python3
"""Self-tests for the Assembler ISA coverage checker."""

from __future__ import annotations

import pathlib
import json
import tempfile
import unittest

import coverage_check
import tablegen


class CoverageCheckTests(unittest.TestCase):
	def setUp(self) -> None:
		self.manifest = {
			"schema_version": 1,
			"scope": "checker tests",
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

	def test_global_conflicting_form_is_reported_outside_manifest(self) -> None:
		conflicting_je = tablegen.parse_row(
			"je|rel:8|8086|1B|75|00|none|none|0|-|-|-|-|-".split("|"), pathlib.Path("test.def"), 8)
		unlisted = {"schema_version": 1, "families": {}, "alias_groups": []}
		issues, summary = coverage_check.validate(unlisted, [self.rows[0], conflicting_je])
		self.assertEqual(0, summary["required_forms"])
		self.assertTrue(any("conflicting definition je|rel:8" in issue for issue in issues))

	def test_disjoint_mode_variants_are_not_conflicting(self) -> None:
		word16 = tablegen.parse_row(
			"movs|-|8086|1B|A5|00|none|none|0|-|-|-|-|-|-|-|16|16|I8086".split("|"),
			pathlib.Path("test.def"), 10)
		word32 = tablegen.parse_row(
			"movs|-|386|1B|A5|00|none|none|0|-|-|-|-|-|-|-|32|32|I386".split("|"),
			pathlib.Path("test.def"), 11)
		unlisted = {"schema_version": 1, "families": {}, "alias_groups": []}
		issues, summary = coverage_check.validate(unlisted, [word16, word32])
		self.assertEqual([], issues)
		self.assertEqual(0, summary["issues"])

	def test_manifest_rejects_duplicate_features_and_alias_members(self) -> None:
		invalid_manifests = [
			({"families": {"test": [{"mnemonic": "je", "operands": ["rel:8"], "feature": "8086+8086"}]},
				"alias_groups": []}, "unsupported or duplicate feature"),
			({"families": {}, "alias_groups": [{"family": "cc", "members": ["je", "je"], "operands": [["rel:8"]]}]},
				"unique mnemonic members"),
		]
		with tempfile.TemporaryDirectory() as directory:
			path = pathlib.Path(directory) / "coverage.json"
			for manifest_fields, message in invalid_manifests:
				manifest = {"schema_version": 1, "scope": "invalid test", **manifest_fields}
				path.write_text(json.dumps(manifest), encoding="utf-8")
				with self.subTest(message=message), self.assertRaisesRegex(ValueError, message):
					coverage_check.load_manifest(path)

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

	def test_mode_and_generation_requirements_are_checked(self) -> None:
		self.manifest["families"]["test"] = [
			{"mnemonic": "je", "operands": ["rel:8"], "feature": "8086", "modes": [16], "generation": "I8086"}
		]
		self.manifest["alias_groups"] = []
		row = tablegen.parse_row(
			"je|rel:8|8086|1B|74|00|none|none|0|-|-|-|-|-|-|-|16|I8086".split("|"),
			pathlib.Path("test.def"), 9)
		issues, summary = coverage_check.validate(self.manifest, [row])
		self.assertEqual([], issues)
		self.assertEqual(1, summary["covered_forms"])

		self.manifest["families"]["test"][0]["modes"] = [32]
		issues, summary = coverage_check.validate(self.manifest, [row])
		self.assertEqual(1, summary["missing_forms"])


if __name__ == "__main__":
	unittest.main()
