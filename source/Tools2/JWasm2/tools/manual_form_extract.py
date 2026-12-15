#!/usr/bin/env python3
"""Extract scoped SIMD/AVX form candidates from the staged Intel SDM tables.

This is an offline review aid, not an authority for accepting or auditing a
requirement. Every extracted row must be checked against its cited manual page.
"""

from __future__ import annotations

import re
from collections.abc import Iterable

SCOPED_FEATURES = {"SSE", "SSE2", "SSE3", "SSSE3", "SSE4_1", "SSE4_2", "AVX"}
FEATURE_ROW = re.compile(r"^\s*[A-Z][A-Z0-9]*\s+\S+/\S+\s+(SSE(?:2|3|4[_\.][12])?|SSSE3|AVX)\b")
ENCODING_ROW = re.compile(r"^(?:NP\b|(?:REX\.W|VEX\.[A-Z0-9.]+|EVEX\.[A-Z0-9.]+)\b|(?:[0-9A-F]{2}\s+)+[0-9A-F]{2}\b)")
AMD_OPCODE = re.compile(r"^(?:[0-9A-F]{2}\s+)+(?:/[0-7r](?:\s+|$))?(?:[0-9A-F]{2}(?:\s+|$))*")


def parse_operand_signature(text: str) -> list[list] | None:
	"""Normalize the register/vector/immediate/memory forms used by scoped SIMD rows."""
	if not text:
		return []
	parts = []
	start = 0
	depth = 0
	for index, char in enumerate(text):
		if char in "(<":
			depth += 1
		elif char in ")>":
			depth -= 1
		elif char == "," and depth == 0:
			parts.append(text[start:index].strip())
			start = index + 1
	parts.append(text[start:].strip())
	operands = []
	for part in parts:
		value = part.replace(" ", "").strip("<>").lower()
		patterns = (
			(r"(?:xmm|ymm|mm)\d*/m(\d+)", "rm"),
			(r"(?:xmm|ymm|mmx?)\d*/(?:m|mem)(\d+)", "rm"),
			(r"(?:r\d*|reg)/(?:m|mem)(\d+)", "rm"),
			(r"r(\d+)", "reg"), (r"reg", "reg"), (r"ax", "reg"), (r"imm(\d+)", "imm"),
			(r"xmm\d*", "xmm"), (r"ymm\d*", "ymm"), (r"mmx?\d*", "mm"),
			(r"(?:m|mem)(\d+)(?:fp|int|bcd|real|env|dec)?", "mem"),
			(r"(?:mem|m)\d+/(?:\d+)?env", "mem"), (r"st\(0\)", "st0"),
			(r"mem", "mem"), (r"st\((?:i|\d+)\)", "st"), (r"cl", "cl"),
		)
		matched = False
		for pattern, kind in patterns:
			match = re.fullmatch(pattern, value)
			if match:
				size = int(match.group(1)) if match.lastindex else {
					"xmm": 128, "ymm": 256, "mm": 64, "st": 80, "st0": 80, "cl": 8,
				}.get(kind)
				operands.append([kind, size])
				matched = True
				break
		if not matched:
			return None
	return operands


def extract_feature_rows(text: str, manual: str, volume: str, printed_page: str) -> list[dict]:
	"""Return raw syntax/encoding rows whose CPUID feature is in the Phase 5 SIMD scope."""
	lines = [line.strip() for line in text.splitlines() if line.strip()]
	rows = []
	for index, line in enumerate(lines):
		match = FEATURE_ROW.match(line)
		if not match:
			continue
		feature = match.group(1).replace(".", "_")
		if feature not in SCOPED_FEATURES or index < 2:
			continue
		instruction = lines[index - 1]
		encoding = lines[index - 2]
		if not ENCODING_ROW.match(encoding):
			continue
		if feature == "AVX" and not encoding.startswith("VEX."):
			continue
		if encoding.startswith("EVEX."):
			continue
		mnemonic, separator, operands = instruction.partition(" ")
		if not re.fullmatch(r"[A-Z][A-Z0-9]*", mnemonic):
			continue
		operand_text = operands.strip() if separator else ""
		normalized_operands = parse_operand_signature(operand_text)
		rows.append({
			"category": feature,
			"mnemonic": mnemonic.lower(),
			"operand_signature": operand_text,
			"operands": normalized_operands,
			"operand_parse_status": "normalized" if normalized_operands is not None else "unparsed; manual review required",
			"encoding_variant": encoding,
			"mode_support": line.split()[1],
			"mode_column": "Intel SDM 64/32-bit Mode Support",
			"earliest_generation": None,
			"generation_status": "not established from this instruction-table row",
			"required_feature": feature,
			"aliases": [],
			"manual_citation": {
				"manual": manual,
				"volume": volume,
				"instruction_entry": mnemonic,
				"printed_page": printed_page,
			},
			"audit_status": "not audited",
			"audit_note": "Automatic table extraction is a review aid; verify the row and its mode/feature metadata in the cited manual.",
		})
	return rows


def merge_candidates(groups: Iterable[list[dict]]) -> list[dict]:
	"""Deduplicate repeated page extraction without collapsing encoding variants."""
	unique = {}
	for group in groups:
		for row in group:
			identity = (row["mnemonic"], row["operand_signature"], row["encoding_variant"],
				row["mode_support"], row["required_feature"])
			unique.setdefault(identity, row)
	return [unique[key] for key in sorted(unique)]


def amd_feature_for_entry(text: str) -> str | None:
	"""Classify AMD media entries only when the entry text names an in-scope feature."""
	value = text.lower()
	features = []
	for pattern, feature in (
		(r"(?:amd\s+)?3dnow!?(?:™)?\s+instruction", "3DNow!"),
		(r"mmx(?:™)?\s+instructions?", "MMX"),
	):
		if re.search(pattern, value):
			features.append(feature)
	if features:
		return features[0]
	if re.search(r"sse2\s+instructions?", value):
		return "SSE2"
	if re.search(r"sse(?:1)?\s+instructions?", value):
		return "SSE"
	return None


def amd_printed_page(text: str, mnemonic: str, section: str) -> str | None:
	"""Read an AMD entry's printed page from its page header, including joined text."""
	patterns = (
		r"\b(\d+)\s+" + re.escape(mnemonic) + r"\s+64-Bit Media",
		r"64-Bit Media\s+" + re.escape(mnemonic) + r"\s+(\d+)\b",
		r"\b" + re.escape(mnemonic) + r"\s+(\d+)\s+64-Bit Media",
		r"^(\d+)" + re.escape(mnemonic) + r"\s*64-Bit Media",
	)
	if section.startswith("2 "):
		patterns += (
			r"x87 Floating-Point\s+" + re.escape(mnemonic) + r"x?\s+(\d+)\b",
			r"(\d+)\s+" + re.escape(mnemonic) + r"x?\s*x87",
			r"(\d+)\s+" + re.escape(mnemonic) + r"\s+\([^)]*\)\s+x87",
			r"x87 Floating-Point\s+" + re.escape(mnemonic) + r"\s+\([^)]*\)\s+(\d+)\b",
			r"x87 Floating-Point\s+" + re.escape(mnemonic) + r"\s+(\d+)\b",
			r"\b(\d+)\s+" + re.escape(mnemonic) + r"x?\s+x87",
		)
	for pattern in patterns:
		match = re.search(pattern, text, re.MULTILINE)
		if match:
			return match.group(1)
	return None


def extract_intel_sse_avx(reader: object, manual: str = "intel-sdm-325462-093") -> list[dict]:
	"""Extract raw SSE-family and AVX opcode-table rows from the SDM instruction section."""
	def flatten(items: list) -> list:
		return [item for child in items for item in (flatten(child) if isinstance(child, list) else [child])]

	bookmarks = [item for item in flatten(reader.outline)
		if hasattr(item, "get") and "—" in item.get("/Title", "")]
	pages = sorted({reader.get_destination_page_number(item) for item in bookmarks
		if 686 <= reader.get_destination_page_number(item) < 2949})
	groups = []
	for page_index, page in enumerate(pages):
		page_end = pages[page_index + 1] if page_index + 1 < len(pages) else page + 1
		text = "\n".join((reader.pages[index].extract_text() or "")
			for index in range(page, min(page_end, page + 8)))
		locator = re.search(r"Vol\.\s*(2[ABCD])\s+([0-9]+-[0-9]+)", text)
		if not locator:
			continue
		groups.append(extract_feature_rows(text, manual, locator.group(1), locator.group(2)))
	return merge_candidates(groups)


def extract_amd_apm_bookmarked_forms(reader: object, manual: str, section_title: str,
		section_end_title: str, category: str, page_range: tuple[int, int]) -> list[dict]:
	"""Extract raw operand/opcode rows from the bookmarked AMD APM instruction tables."""
	def flatten(items: list) -> list:
		return [item for child in items for item in (flatten(child) if isinstance(child, list) else [child])]

	bookmarks = [item for item in flatten(reader.outline) if hasattr(item, "get")]
	start = next(index for index, item in enumerate(bookmarks)
		if item.get("/Title") == section_title)
	end = next(index for index in range(start + 1, len(bookmarks))
		if bookmarks[index].get("/Title") == section_end_title)
	entries = []
	for item in bookmarks[start + 1:end]:
		title = item.get("/Title", "")
		if re.fullmatch(r"[A-Z0-9]+(?:\s+[A-Z0-9]+)*", title):
			page = reader.get_destination_page_number(item)
			if page_range[0] <= page < page_range[1]:
				entries.append((title, page))
	rows = []
	for title, page in entries:
		text = reader.pages[page].extract_text() or ""
		feature = amd_feature_for_entry(text)
		if feature is None:
			continue
		lines = text.splitlines()
		for index, line in enumerate(lines):
			match = re.match(r"^\s*([A-Z][A-Z0-9]*)\s+(.+?)\s+((?:0F\s+)?(?:[0-9A-F]{2}\s+)+(?:/[0-7r])?(?:\s+[0-9A-F]{2})*)\s*$", line)
			if match and match.group(1) in title.split():
				mnemonic, operand_text, opcode_text = match.groups()
			else:
				if not re.match(r"^\s*(?:" + "|".join(map(re.escape, title.split())) + r")\s+", line):
					continue
				mnemonic = line.strip().split()[0]
				if mnemonic not in title.split() or not re.match(r"^[A-Z][A-Z0-9]*\s+(?:mmx|xmm|mem|m\d|ST\(|r\d|reg)", line.strip(), re.IGNORECASE):
					continue
				cursor = index + 1
				while cursor < len(lines) and not re.match(r"^\s*(?:0F|[0-9A-F]{2})\b", lines[cursor]):
					cursor += 1
				if cursor == len(lines):
					continue
				operand_text = " ".join(part.strip() for part in lines[index:cursor])
				opcode_text = lines[cursor].strip()
				if cursor + 1 < len(lines) and re.fullmatch(r"[0-9A-F]{2}", lines[cursor + 1].strip()):
					opcode_text += " " + lines[cursor + 1].strip()
				operand_text = re.sub(r"\s+", " ", operand_text[len(mnemonic):]).strip()
				operand_text = re.sub(r"\s*,\s*", ", ", operand_text)
				match = re.match(r"^([A-Z][A-Z0-9]*)\s+(.+?)\s+((?:0F\s+)+(?:/[0-7r](?:\s+[0-9A-F]{2})+|[0-9A-F]{2}(?:\s+[0-9A-F]{2})*))$", f"{mnemonic} {operand_text} {opcode_text}")
			if not match or match.group(1) not in title.split():
				continue
			mnemonic, operand_text, opcode = match.groups()
			operand_text = re.sub(r"\s+", " ", operand_text)
			operand_text = re.sub(r"\s*,\s*", ", ", operand_text)
			operands = parse_operand_signature(operand_text)
			printed_page = amd_printed_page(text, mnemonic, section_title)
			rows.append({
				"category": feature,
				"mnemonic": mnemonic.lower(),
				"operand_signature": operand_text,
				"operands": operands,
				"operand_parse_status": "normalized" if operands is not None else "unparsed; manual review required",
				"encoding_variant": " ".join(opcode.split()),
				"mode_support": "AMD APM instruction-table scope; mode legality requires audit",
				"mode_column": "not recorded in AMD instruction-reference table row",
				"earliest_generation": None,
				"generation_status": "not established from this instruction-table row",
				"required_feature": feature,
				"aliases": [],
				"manual_citation": {
					"manual": manual,
					"section": section_title,
					"instruction_entry": title,
					"printed_page": printed_page,
				},
				"audit_status": "not audited",
				"audit_note": "Automatic table extraction is a review aid; verify the row and its mode/feature metadata in the cited manual.",
			})
	return merge_candidates([rows])


def extract_amd_x87_forms(reader: object, manual: str = "amd-apm-vol5-26569-r3.13") -> list[dict]:
	"""Extract distinct AMD APM Volume 5 x87 mnemonic/operand/opcode table rows."""
	def flatten(items: list) -> list:
		return [item for child in items for item in (flatten(child) if isinstance(child, list) else [child])]

	bookmarks = [item for item in flatten(reader.outline) if hasattr(item, "get")]
	start = next(index for index, item in enumerate(bookmarks)
		if item.get("/Title") == "2 x87 Floating-Point Instruction Reference")
	end = next(index for index in range(start + 1, len(bookmarks))
		if bookmarks[index].get("/Title") == "Appendix A Recommended Substitutions for 3DNow!™ Instructions")
	rows = []
	for item in bookmarks[start + 1:end]:
		title = item.get("/Title", "")
		if not re.fullmatch(r"[A-Z0-9]+(?:\s+[A-Z0-9]+)*(?:\s+\([A-Z0-9]+\))?", title):
			continue
		page = reader.get_destination_page_number(item)
		text = reader.pages[page].extract_text() or ""
		printed_page = amd_printed_page(text, title.split()[0], "2 x87 Floating-Point Instruction Reference")
		lines = text.splitlines()
		for index, line in enumerate(lines):
			if line.strip() != "Mnemonic Opcode Description":
				continue
			for table_line in lines[index + 1:]:
				if re.match(r"^\s*(?:Exception|x87 Condition Code|Table \d|Note:|C[0-3]\s)", table_line):
					break
				row_match = re.match(r"^\s*([A-Z][A-Z0-9]*)\s+(.*)$", table_line)
				if not row_match or row_match.group(1) not in title.replace("(", " ").replace(")", " ").split():
					continue
				mnemonic, tail = row_match.groups()
				opcode_match = re.search(r"(?<![A-Z0-9])(?:9B\s+)?(?:9B|D[89A-F]|0F\s+AE)\s*(?:[0-9A-F]{2}(?:\+i)?|/[0-7])?", tail)
				if not opcode_match:
					continue
				operand_text = tail[:opcode_match.start()].strip()
				opcode = opcode_match.group(0)
				operand_text = re.sub(r"\s*,\s*", ", ", (operand_text or "").strip())
				operands = parse_operand_signature(operand_text)
				alias_title = title.replace("(", " ").replace(")", " ").split()
				aliases = [alias.lower() for alias in alias_title if alias != mnemonic]
				rows.append({
					"category": "x87",
					"mnemonic": mnemonic.lower(),
					"operand_signature": operand_text,
					"operands": operands,
					"operand_parse_status": "normalized" if operands is not None else "unparsed; manual review required",
					"encoding_variant": " ".join(opcode.split()),
					"mode_support": "AMD APM x87 instruction-reference scope; mode legality requires audit",
					"mode_column": "not recorded in AMD instruction-reference table row",
					"earliest_generation": None,
					"generation_status": "not established from this instruction-table row",
					"required_feature": "x87",
					"aliases": aliases,
					"manual_citation": {
						"manual": manual,
						"section": "2 x87 Floating-Point Instruction Reference",
						"instruction_entry": title,
						"printed_page": printed_page,
					},
					"audit_status": "not audited",
					"audit_note": "Automatic table extraction is a review aid; verify each variant, alias, and mode in the cited manual.",
				})
	return merge_candidates([rows])
