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
INTEL_JCC_MNEMONICS = {
	"JA", "JAE", "JB", "JBE", "JC", "JCXZ", "JE", "JECXZ", "JG", "JGE", "JL", "JLE",
	"JNA", "JNAE", "JNB", "JNBE", "JNC", "JNE", "JNG", "JNGE", "JNL", "JNLE",
	"JNO", "JNP", "JNS", "JNZ", "JO", "JP", "JPE", "JPO", "JS", "JZ", "JRCXZ",
}
INTEL_CONDITIONAL_MNEMONICS = {
	"CMOVA", "CMOVAE", "CMOVB", "CMOVBE", "CMOVC", "CMOVE", "CMOVG", "CMOVGE",
	"CMOVL", "CMOVLE", "CMOVNA", "CMOVNAE", "CMOVNB", "CMOVNBE", "CMOVNC",
	"CMOVNE", "CMOVNG", "CMOVNGE", "CMOVNL", "CMOVNLE", "CMOVNO", "CMOVNP",
	"CMOVNS", "CMOVNZ", "CMOVO", "CMOVP", "CMOVPE", "CMOVPO", "CMOVS", "CMOVZ",
	"SETA", "SETAE", "SETB", "SETBE", "SETC", "SETE", "SETG", "SETGE", "SETL",
	"SETLE", "SETNA", "SETNAE", "SETNB", "SETNBE", "SETNC", "SETNE", "SETNG",
	"SETNGE", "SETNL", "SETNLE", "SETNO", "SETNP", "SETNS", "SETNZ", "SETO",
	"SETP", "SETPE", "SETPO", "SETS", "SETZ",
}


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
			(r"moffs(8|16|32|64)\d*", "mem"),
		(r"m(16|32|64)&(16|32|64)", "mem"),
		(r"m16:(16|32|64)", "mem"),
			(r"r(16|32|64)/r(16|32|64)/m(16|32|64)", "rm"),
			(r"(?:cr|dr)\d+[–-](?:cr|dr)?\d+", "reg"),
			(r"reg(8|16|32|64)/(?:m|mem)\1", "rm"),
			(r"r/m(8|16|32|64)", "rm"),
		(r"r/m(16|32|64)/m(16|32|64)", "rm"),
			(r"r(8|16|32|64)", "reg"),
			(r"moffs(8|16|32|64)", "mem"),
			(r"(al|ah|bl|bh|cl|ch|dl|dh)", "reg"),
			(r"(ax|bx|cx|dx|si|di|bp|sp)", "reg"),
			(r"(eax|ebx|ecx|edx|esi|edi|ebp|esp)", "reg"),
			(r"(rax|rbx|rcx|rdx|rsi|rdi|rbp|rsp)", "reg"),
		(r"(?:cs|ds|es|fs|gs|ss)", "sreg"),
		(r"sreg\d*", "sreg"),
		(r"cr(\d+)", "cr"), (r"dr(\d+)", "dr"),
			(r"(?:xmm|ymm|mm)\d*/m(\d+)", "rm"),
			(r"(?:xmm|ymm|mmx?)\d*/(?:m|mem)(\d+)", "rm"),
			(r"(?:r\d*|reg)/(?:m|mem)(\d+)", "rm"),
			(r"reg(8|16|32|64)", "reg"), (r"r(\d+)", "reg"), (r"reg", "reg"),
			(r"ax", "reg"), (r"imm(\d+)", "imm"), (r"rel(8|16|32)", "rel"),
			(r"xmm\d*", "xmm"), (r"ymm\d*", "ymm"), (r"mmx?\d*", "mm"),
			(r"(?:m|mem)(\d+)(?:fp|int|bcd|real|env|dec)?", "mem"),
			(r"(?:mem|m)\d+/(?:\d+)?env", "mem"), (r"st\(0\)", "st0"),
			(r"mem", "mem"), (r"st\((?:i|\d+)\)", "st"), (r"cl", "cl"),
		)
		matched = False
		for pattern, kind in patterns:
			match = re.fullmatch(pattern, value)
			if match:
				group_value = match.group(1) if match.lastindex else None
				size = int(group_value) if group_value and group_value.isdigit() else {
					"al": 8, "ah": 8, "bl": 8, "bh": 8, "cl": 8, "ch": 8, "dl": 8, "dh": 8,
					"ax": 16, "bx": 16, "cx": 16, "dx": 16, "si": 16, "di": 16, "bp": 16, "sp": 16,
					"eax": 32, "ebx": 32, "ecx": 32, "edx": 32, "esi": 32, "edi": 32, "ebp": 32, "esp": 32,
					"rax": 64, "rbx": 64, "rcx": 64, "rdx": 64, "rsi": 64, "rdi": 64, "rbp": 64, "rsp": 64,
				}.get(group_value, {
					"xmm": 128, "ymm": 256, "mm": 64, "sreg": 16, "st": 80, "st0": 80, "cl": 8,
				}.get(kind))
				if pattern == r"m(16|32|64)&(16|32|64)":
					size += int(match.group(2))
				elif pattern == r"m16:(16|32|64)":
					size += 16
				operands.append([kind, size])
				matched = True
				break
		if not matched:
			return None
	return operands


def parse_intel_operand_signature(text: str) -> list[list] | None:
	"""Normalize Intel table footnote digits for parsing without altering the raw citation text."""
	text = re.sub(r"\b(r/m(?:8|16|32|64)),[1-9]\s+(?=1\b)", r"\1, ", text, flags=re.IGNORECASE)
	text = re.sub(r"\b(r(?:8|16|32|64)),[1-9]\s+(?=r/m)", r"\1, ", text, flags=re.IGNORECASE)
	text = re.sub(r"\bimm16,\s*[01]\b", "imm16, imm8", text, flags=re.IGNORECASE)
	value = re.sub(r"\b(r/m|r|m)(8|16|32|64|80|128|256)([1-9])\b", r"\1\2", text, flags=re.IGNORECASE)
	value = re.sub(r"\b(r/m(?:8|16|32|64)),\s*1\b", r"\1, imm8", value, flags=re.IGNORECASE)
	value = re.sub(r"\b(CR0[–-]CR7|DR0[–-]DR7|CR8),\s*r(32|64)\b",
		lambda match: f"{match.group(1)[:2].lower()}{match.group(2)}, r{match.group(2)}", value,
		flags=re.IGNORECASE)
	value = re.sub(r"\br(32|64),\s*(CR0[–-]CR7|DR0[–-]DR7|CR8)\b",
		lambda match: f"r{match.group(1)}, {match.group(2)[:2].lower()}{match.group(1)}", value,
		flags=re.IGNORECASE)
	return parse_operand_signature(value)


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
		encoding_index = next((candidate for candidate in range(index - 2, max(-1, index - 4), -1)
			if ENCODING_ROW.match(lines[candidate])), -1)
		if encoding_index < 0 or encoding_index + 1 >= index:
			continue
		instruction_index = encoding_index + 1
		instruction = lines[instruction_index]
		encoding = lines[encoding_index]
		if feature == "AVX" and not encoding.startswith("VEX."):
			continue
		if encoding.startswith("EVEX."):
			continue
		mnemonic, separator, operands = instruction.partition(" ")
		if not re.fullmatch(r"[A-Z][A-Z0-9]*", mnemonic):
			continue
		operand_text = operands.strip() if separator else ""
		if operand_text.endswith(",") and instruction_index + 1 < index:
			continuation = lines[instruction_index + 1]
			operand_text = operand_text + continuation
		normalized_operands = parse_operand_signature(operand_text)
		aliases = []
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
			"aliases": aliases,
			"manual_citation": {
				"manual": manual,
				"volume": volume,
				"section": f"Volume {volume} Instruction Reference",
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
			if identity not in unique:
				unique[identity] = row
				continue
			citation = row.get("manual_citation")
			if citation and citation != unique[identity].get("manual_citation"):
				corroborating = unique[identity].setdefault("corroborating_citations", [])
				if citation not in corroborating:
					corroborating.append(citation)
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


def extract_amd_apm_general_forms(reader: object,
		manual: str = "amd-apm-vol3-24594-r3.39") -> list[dict]:
	"""Extract operand/opcode rows from AMD APM Volume 3 instruction references."""
	def flatten(items: list) -> list:
		return [item for child in items for item in (flatten(child) if isinstance(child, list) else [child])]

	bookmarks = [item for item in flatten(reader.outline) if hasattr(item, "get")]
	start = next(index for index, item in enumerate(bookmarks)
		if item.get("/Title") == "3 General-Purpose Instruction Reference")
	end = next(index for index in range(start + 1, len(bookmarks))
		if item_title(bookmarks[index]) == "4 System Instruction Reference")
	entries = []
	for item in bookmarks[start + 1:end]:
		title = item.get("/Title", "")
		if re.fullmatch(r"[A-Z][A-Z0-9]*(?:\s+[A-Z][A-Z0-9]*)*(?:\s+\([^)]*\))?", title):
			entries.append((title, reader.get_destination_page_number(item)))
	rows = []
	row_pattern = re.compile(
		r"\b(?P<mnemonic>[A-Z][A-Z0-9]*)\s+(?P<operands>.*?)\s+"
		r"(?P<encoding>(?:(?:F2|F3|66|F0)\s+)*(?:REX(?:\.W)?\s+)?(?:0F\s+)?[0-9A-F]{2}"
		r"(?:\s+(?:[0-9A-F]{2}|/[0-7r]|i[bwd]|c[bwdp]))*)")
	for entry_index, (title, page) in enumerate(entries):
		page_end = max(page + 1, entries[entry_index + 1][1]) if entry_index + 1 < len(entries) else page + 2
		text = "\n".join(reader.pages[index].extract_text() or ""
			for index in range(page, min(page_end, len(reader.pages))))
		printed_page = re.search(r"General-Purpose\s+(\d+)\s+Instruction Reference", text)
		if not printed_page:
			continue
		entry_names = set(re.findall(r"[A-Z][A-Z0-9]*", re.sub(r"\s*\([^)]*\)", "", title)))
		table_header = list(re.finditer(r"Mnemonic\s+(?:Encoding\s+Notes|Opcode\s+Description)", text, re.IGNORECASE))
		if not table_header:
			continue
		table_text = text[table_header[-1].end():]
		for match in row_pattern.finditer(table_text):
			if match.group("mnemonic") not in entry_names:
				continue
			mnemonic = match.group("mnemonic")
			operand_text = re.sub(r"\s*,\s*", ", ", match.group("operands").strip())
			operands = parse_operand_signature(operand_text)
			rows.append({
				"category": "amd64-general-candidate",
				"mnemonic": mnemonic.lower(),
				"operand_signature": operand_text,
				"operands": operands,
				"operand_parse_status": "normalized" if operands is not None else "unparsed; manual review required",
				"encoding_variant": " ".join(match.group("encoding").split()),
				"mode_support": "AMD APM Volume 3 instruction-table scope; mode legality requires audit",
				"mode_column": "not recorded in AMD instruction-reference table row",
				"scope_status": "candidate; verify AMD64 Phase 5 inclusion",
				"earliest_generation": None,
				"generation_status": "not established from this instruction-table row",
				"required_feature": "AMD64 candidate; verify manually",
				"aliases": sorted(alias.lower() for alias in entry_names if alias != mnemonic),
				"manual_citation": {
					"manual": manual,
					"section": "3 General-Purpose Instruction Reference",
					"instruction_entry": title,
					"printed_page": printed_page.group(1),
				},
				"audit_status": "not audited",
				"audit_note": "Automatic table extraction is a review aid; verify scope, generation, mode, aliases, and opcode fields against the cited AMD manual.",
			})
	return merge_candidates([rows])


def extract_amd_apm_media_forms(reader: object,
		manual: str = "amd-apm-vol4-26568-r3.11") -> list[dict]:
	"""Extract in-scope MMX/SSE/AVX forms from AMD APM Volume 4 instruction tables."""
	feature_names = {
		"MMX": "MMX", "SSE": "SSE", "SSE2": "SSE2", "SSE3": "SSE3",
		"SSSE3": "SSSE3", "SSE4": "SSE4_1", "SSE4.1": "SSE4_1",
		"SSE4.2": "SSE4_2", "AVX": "AVX",
	}
	row_pattern = re.compile(
		r"^\s*(?P<mnemonic>[A-Z][A-Z0-9]*)\s+(?P<operands>.+?)\s+"
		r"(?P<encoding>(?:C4\s+RXB\.[A-Z0-9.]+\s+[A-Z0-9.]+\s+[0-9A-F]{2}\s+/[0-7r](?:\s+ib)?)|"
		r"(?:(?:(?:66|F2|F3|F0)(?:\s+\(W[01]\))?\s+)*"
		r"(?:[0-9A-F]{2}\s+)+/[0-7r](?:\s+ib)?))\s+(?!ib\b)(?P<description>.+)$",
		re.IGNORECASE)
	encoding_row_pattern = re.compile(
		r"^\s*(?P<mnemonic>[A-Z][A-Z0-9]*)\s+(?P<operands>.+?)\s+"
		r"(?P<encoding>C4\s+RXB\.[A-Z0-9.]+\s+[A-Z0-9.]+\s+[0-9A-F]{2}\s+/[0-7r](?:\s+ib)?)\s*$",
		re.IGNORECASE)
	rows = []
	for page in reader.pages:
		text = page.extract_text() or ""
		if "Mnemonic Opcode Description" not in text and "Mnemonic Encoding" not in text:
			continue
		page_match = re.search(r"Instruction Reference[ \t]+(.+?)[ \t]+(\d+)[ \t]*$", text, re.MULTILINE)
		if page_match:
			entry_title, printed_page = page_match.groups()
		else:
			header = re.search(r"Instruction Reference[ \t]+(.+?)[ \t]+(\d+)[ \t]*$", text.splitlines()[0])
			if not header:
				continue
			entry_title, printed_page = header.groups()
		feature_by_mnemonic = {
			mnemonic.upper(): feature_names[feature.upper()]
			for mnemonic, feature in re.findall(
				r"\b([A-Z][A-Z0-9]*)\s+is\s+an?\s+(MMX|SSE4\.1|SSE4\.2|SSSE3|SSE2|SSE3|SSE|AVX)\s+instruction\b",
				text, re.IGNORECASE)
			if feature.upper() in feature_names
		}
		aliases = [name.strip().upper() for name in entry_title.split(",")]
		for line in text.splitlines():
			match = row_pattern.match(line) or encoding_row_pattern.match(line)
			if not match:
				continue
			mnemonic = match.group("mnemonic").upper()
			feature = feature_by_mnemonic.get(mnemonic)
			if feature is None:
				continue
			raw_operand_text = re.sub(r"\s*,\s*", ", ", match.group("operands").strip())
			operands = parse_operand_signature(re.sub(r"/{2,}", "/", raw_operand_text))
			rows.append({
				"category": feature,
				"mnemonic": mnemonic.lower(),
				"operand_signature": raw_operand_text,
				"operands": operands,
				"operand_parse_status": "normalized" if operands is not None else "unparsed; manual review required",
				"encoding_variant": " ".join(match.group("encoding").split()),
				"mode_support": "AMD APM Volume 4 instruction-table scope; mode legality requires audit",
				"mode_column": "not recorded in AMD instruction-reference table row",
				"earliest_generation": None,
				"generation_status": "not established from this instruction-table row",
				"required_feature": feature,
				"aliases": [alias.lower() for alias in aliases if alias != mnemonic],
				"manual_citation": {
					"manual": manual,
					"section": "2 Instruction Reference",
					"instruction_entry": entry_title,
					"printed_page": printed_page,
				},
				"audit_status": "not audited",
				"audit_note": "Automatic table extraction is a review aid; verify the row and its mode/feature metadata in the cited manual.",
			})
	return merge_candidates([rows])


def extract_intel_core_entry(text: str, manual: str, volume: str,
		instruction_entry: str, aliases: tuple[str, ...] = ()) -> list[dict]:
	"""Extract candidate forms from one Intel core entry; generation/scope stay unaudited."""
	entry_mnemonic = re.split(r"[—–-]", instruction_entry, maxsplit=1)[0].strip().upper()
	entry_mnemonics = set(entry_mnemonic.split("/"))
	lines = [line.strip() for line in text.splitlines() if line.strip()]
	joined_lines = []
	index = 0
	while index < len(lines):
		line = lines[index]
		if (index + 1 < len(lines) and re.fullmatch(
			r"(?:NP\s+)?(?:(?:REX\.W\s*\+\s*)|(?:66\s+|F2\s+|F3\s+))*"
			r"[0-9A-F]{2}(?:\s+[0-9A-F]{2})*(?:\s+/(?:r|[0-7]))?", line, re.IGNORECASE)
			and re.match(r"^[A-Z][A-Z0-9]*(?:/[A-Z][A-Z0-9]*)*(?:\s|$)", lines[index + 1], re.IGNORECASE)):
			joined_lines.append(line + " " + lines[index + 1])
			index += 2
		else:
			joined_lines.append(line)
			index += 1
	lines = joined_lines
	rows = []
	for index, line in enumerate(lines):
		row_prefix = re.match(
			r"^(?P<encoding>(?:NP\s+)?(?:(?:REX\.[A-Z]|66|F2|F3)\s*\+?\s*)*(?:[0-9A-F]{2}\s*\+\s*r[wd]\d*|[0-9A-F]{2}|i[bwd]|c[bwdp]|/r|/[0-7])(?:\s+(?:[0-9A-F]{2}\s*\+\s*r[wd]\d*|[0-9A-F]{2}|i[bwd]|c[bwdp]|/r|/[0-7]))*)\s+"
			r"(?P<mnemonic>[A-Z][A-Z0-9]*(?:/[A-Z][A-Z0-9]*)*)(?:\s+(?P<tail>.*))?$", line, re.IGNORECASE)
		if not row_prefix:
			continue
		row_mnemonics = row_prefix.group("mnemonic").upper().split("/")
		matched_mnemonics = row_mnemonics
		is_jcc_entry = entry_mnemonic == "JCC" and any(mnemonic in INTEL_JCC_MNEMONICS for mnemonic in matched_mnemonics)
		is_loop_entry = entry_mnemonic.startswith("LOOP/") and any(
			mnemonic in ("LOOP", "LOOPE", "LOOPNE") for mnemonic in matched_mnemonics)
		is_conditional_entry = entry_mnemonic in ("CMOVCC", "SETCC") and any(
			mnemonic in INTEL_CONDITIONAL_MNEMONICS for mnemonic in matched_mnemonics)
		if not entry_mnemonics.intersection(matched_mnemonics) and not is_jcc_entry and not is_loop_entry and not is_conditional_entry:
			continue
		encoding = row_prefix.group("encoding").strip()
		tail = row_prefix.group("tail") or ""
		mode_pattern = r"(?:V/N\.E\.|V/V|Valid\*?1?|N\.\s*E\.|N\.E\.|N\.S\.|V/[VN]|N\.P\.|Invalid|Inv\.|N/A|NA)"
		operand_text = re.split(
			r"(?:^|\s+)(?:MRI|MRC|RMI|MI|MR|RM|FD|TD|OI|M1|MC|ZO|II|M|D|I|S|O)\s*(?=" + mode_pattern + r"(?:\s|$))",
			tail, maxsplit=1)[0].rstrip(" ,")
		direct_mode = re.search(r"(?:^|\s)(" + mode_pattern + r")\s+(" + mode_pattern + r")(?:\s|$)", tail)
		direct_mode_text = None
		if direct_mode:
			mode_start = direct_mode.start(1)
			before_mode = tail[:mode_start].rstrip(" ,")
			op_en_match = re.search(r"(?:^|\s)(MRI|MRC|RMI|MI|MR|RM|FD|TD|OI|M1|MC|ZO|II|M|D|I|S|O)\b\s*", before_mode)
			if op_en_match:
				operand_text = before_mode[:op_en_match.start()].rstrip(" ,")
				direct_mode_text = " ".join((op_en_match.group(1), *direct_mode.groups()))
			else:
				operand_text = before_mode
				direct_mode_text = " ".join(direct_mode.groups())
		operand_text = re.sub(r"\s+", " ", operand_text)
		page_match = re.search(r"Vol\.\s*(2[ABCD])\s+([0-9]+-[0-9]+)", text)
		if not page_match:
			continue
		op_en_pattern = r"MRI|MRC|RMI|MI|MR|RM|FD|TD|OI|M1|MC|ZO|II|M|D|I|S|O"
		compact_mode = re.search(r"\b(" + op_en_pattern + r")(?=" + mode_pattern + r")(" + mode_pattern + r")"
			r"(?:\s+(" + mode_pattern + r"))?", tail)
		mode_support = compact_mode or re.search(r"\b(" + op_en_pattern + r")\b\s*"
			+ "(" + mode_pattern + r")(?:\s+(" + mode_pattern + r"))?", tail)
		if mode_support:
			mode_support_text = " ".join(part for part in mode_support.groups() if part)
		elif direct_mode_text:
			mode_support_text = direct_mode_text
		else:
			mode_support_text = "Intel SDM mode support not extracted; review required"
		if not mode_support and index + 1 < len(lines):
			for continuation in lines[index + 1:index + 8]:
				mode_support = re.match(
					r"^(?:MRI|MRC|RMI|MI|MR|RM|FD|TD|OI|M1|MC|ZO|II|M|D|I|S|O)\b\s+" + mode_pattern +
					r"(?:\s+" + mode_pattern + r")?",
					continuation)
				if mode_support:
					mode_support_text = mode_support.group(0)
				if mode_support or re.match(r"^(?:REX\.|(?:F2\s+)?(?:0F\s+)?[0-9A-F]{2})", continuation):
					break
		for mnemonic in matched_mnemonics:
			rows.append({
				"category": "base-core-candidate",
				"mnemonic": mnemonic.lower(),
				"operand_signature": operand_text,
				"operands": parse_intel_operand_signature(operand_text),
				"operand_parse_status": "normalized" if parse_intel_operand_signature(operand_text) is not None else "unparsed; manual review required",
				"encoding_variant": encoding,
				"mode_support": mode_support_text,
				"mode_column": "Intel SDM 64-Bit Mode and Compat/Leg Mode columns",
				"scope_status": "candidate; verify 8086-through-Pentium-Pro inclusion",
				"earliest_generation": None,
				"generation_status": "not established from this instruction-table row",
				"required_feature": "none specified for the one-byte base NOP form" if mnemonic == "NOP" and encoding == "NP 90" else "base/core candidate; verify manually",
				"aliases": ["xchg"] if mnemonic == "NOP" and encoding == "NP 90" else
					sorted({alias.lower() for alias in ("SAL", "SHL") if alias != mnemonic})
					if mnemonic in ("SAL", "SHL") else sorted(
						{alias.lower() for alias in ("SAR", "SHR") if alias != mnemonic})
					if mnemonic in ("SAR", "SHR") else [],
				"manual_citation": {
					"manual": manual,
					"volume": page_match.group(1),
					"section": f"Volume {page_match.group(1)} Instruction Reference",
					"instruction_entry": instruction_entry.split("—", 1)[0].strip(),
					"printed_page": page_match.group(2),
				},
				"audit_status": "not audited",
				"audit_note": "Candidate extraction only; verify row boundaries, generation, mode, feature, and agreed scope manually.",
			})
	return merge_candidates([rows])


def extract_intel_core_candidates(reader: object,
		mnemonics: tuple[str, ...] = (
			"ADD", "MOV", "ADC", "CMP", "SUB", "AND", "OR", "XOR", "TEST", "NEG", "NOT",
		"INC", "DEC", "MUL", "IMUL", "DIV", "IDIV", "PUSH", "POP", "CALL", "JMP", "RET",
		"CLTS", "IN", "OUT", "INT1", "INT3", "INTO", "IRET", "IRETD", "IRETQ",
		"MOVDQ2Q", "MOVQ2DQ", "CRC32",
		"LGDT", "LIDT", "LLDT", "LMSW", "LTR", "SGDT", "SIDT", "SLDT", "SMSW", "STR",
		"POPF", "POPFD", "POPFQ", "PUSHF", "PUSHFD", "PUSHFQ", "RSM",
			"JA", "JAE", "JB", "JBE", "JC", "JCXZ", "JE", "JECXZ", "JG", "JGE", "JL", "JLE",
			"JNA", "JNAE", "JNB", "JNBE", "JNC", "JNE", "JNG", "JNGE", "JNL", "JNLE",
			"JNO", "JNP", "JNS", "JNZ", "JO", "JP", "JPE", "JPO", "JS", "JZ", "JRCXZ",
			"LOOP", "LOOPE", "LOOPNE", "BT", "BTC", "BTR", "BTS", "BSF", "BSR", "BSWAP",
			"CMOVA", "CMOVAE", "CMOVB", "CMOVBE", "CMOVC", "CMOVE", "CMOVG", "CMOVGE",
			"CMOVL", "CMOVLE", "CMOVNA", "CMOVNAE", "CMOVNB", "CMOVNBE", "CMOVNC",
			"CMOVNE", "CMOVNG", "CMOVNGE", "CMOVNL", "CMOVNLE", "CMOVNO", "CMOVNP",
			"CMOVNS", "CMOVNZ", "CMOVO", "CMOVP", "CMOVPE", "CMOVPO", "CMOVS", "CMOVZ",
			"SETA", "SETAE", "SETB", "SETBE", "SETC", "SETE", "SETG", "SETGE", "SETL",
			"SETLE", "SETNA", "SETNAE", "SETNB", "SETNBE", "SETNC", "SETNE", "SETNG",
			"SETNGE", "SETNL", "SETNLE", "SETNO", "SETNP", "SETNS", "SETNZ", "SETO",
			"SETP", "SETPE", "SETPO", "SETS", "SETZ",
			"CLC", "CLD", "CLI", "CMC", "STC", "STD", "STI",
		"RCL", "RCR", "ROL", "ROR", "SAL", "SAR", "SHL", "SHR", "SHLD", "SHRD"),
		manual: str = "intel-sdm-325462-093",
		additional_mnemonics: tuple[str, ...] = ()) -> list[dict]:
	"""Extract a review-only prototype slice for explicitly named Intel core entries."""
	def flatten(items: list) -> list:
		return [item for child in items for item in (flatten(child) if isinstance(child, list) else [child])]

	rows = []
	for item in flatten(reader.outline):
		if not hasattr(item, "get"):
			continue
		title = item.get("/Title", "")
		mnemonic = re.split(r"[—–-]", title, maxsplit=1)[0].strip().upper()
		entry_mnemonics = set(mnemonic.split("/"))
		if not entry_mnemonics.intersection(set(mnemonics).union(additional_mnemonics)) and mnemonic not in ("JCC", "LOOP/LOOPCC", "CMOVCC", "SETCC"):
			continue
		page = reader.get_destination_page_number(item)
		text = "\n".join((reader.pages[index].extract_text() or "")
			for index in range(page, min(page + 8, len(reader.pages))))
		rows.extend(extract_intel_core_entry(text, manual, "", title))
	return merge_candidates([rows])


def extract_intel_amd64_candidates(reader: object,
		manual: str = "intel-sdm-325462-093") -> list[dict]:
	"""Extract SDM rows with explicit REX.W or 64-bit-only mode availability."""
	def flatten(items: list) -> list:
		return [item for child in items for item in (flatten(child) if isinstance(child, list) else [child])]

	feature_flags = re.compile(
		r"\b(?:ADX|AES|AVX\d*|BMI\d?|F16C|FMA|INVPCID|LZCNT|MMX|MONITOR|MOVBE|PCLMULQDQ|POPCNT|RDRAND|RDSEED|SHA|SMX|SSE\d*|VMX|XSAVE)\b",
		re.IGNORECASE,
	)
	opcode_encoding = re.compile(r"(?:[0-9A-F]{2}|i[bwd]|/r|/[0-7])", re.IGNORECASE)
	rows = []
	for item in flatten(reader.outline):
		if not hasattr(item, "get"):
			continue
		title = item.get("/Title", "")
		if not re.search(r"[—–-]", title):
			continue
		entry_mnemonic = re.split(r"[—–-]", title, maxsplit=1)[0].strip().upper()
		if not re.fullmatch(r"[A-Z][A-Z0-9]*(?:/[A-Z][A-Z0-9]*)*", entry_mnemonic):
			continue
		page = reader.get_destination_page_number(item)
		text = "\n".join((reader.pages[index].extract_text() or "")
			for index in range(page, min(page + 8, len(reader.pages))))
		citation = re.search(r"Vol\.\s*(2[ABCD])\s+([0-9]+-[0-9]+)", text)
		if not citation:
			continue
		lines = [line.strip() for line in text.splitlines() if line.strip()]
		for index, line in enumerate(lines):
			mnemonic = entry_mnemonic.split("/", 1)[0]
			if not ("REX.W" in line.upper()
				or ("VALID" in line.upper() and ("INVALID" in line.upper() or "N.E." in line.upper()))):
				continue
			instruction_match = None
			for match in re.finditer(rf"\b{re.escape(mnemonic)}\b", line):
				prefix = line[:match.start()].strip()
				prefix_tokens = [token for token in re.split(r"[\s+]+", prefix) if token]
				if prefix_tokens and all(token.upper().startswith("REX.")
					or opcode_encoding.fullmatch(token) for token in prefix_tokens):
					instruction_match = match
					break
			if not instruction_match:
				continue
			encoding = line[:instruction_match.start()].strip()
			remainder = line[instruction_match.end():].strip()
			feature = feature_flags.search(line)
			if feature:
				continue
			mode_only = "valid" in line.lower() and ("invalid" in line.lower() or "n.e." in line.lower())
			rex_w = bool(re.search(r"\bREX\.W\b", encoding, re.IGNORECASE))
			if not rex_w and not mode_only:
				continue
			operand_text = remainder.strip()
			metadata = re.search(r"\s+(?:ZO|I|MI|MR|RM|M|D|FD|TD|OI)\s+(?=(?:Valid|N\.E\.|Invalid|NA)\b)", operand_text)
			if metadata:
				operand_text = operand_text[:metadata.start()].strip()
			operands = parse_operand_signature(operand_text)
			rows.append({
				"category": "amd64-form-candidate",
				"mnemonic": mnemonic.lower(),
				"operand_signature": operand_text,
				"operands": operands,
				"operand_parse_status": "normalized" if operands is not None else "unparsed; manual review required",
				"encoding_variant": encoding,
				"mode_support": remainder.strip() if mode_only else "REX.W encoding row; mode legality requires audit",
				"mode_column": "Intel SDM 64-bit/Compat-Legacy mode table; raw row text retained when detected",
				"scope_status": "candidate; verify AMD64-specific and agreed Phase 5 inclusion",
				"earliest_generation": None,
				"generation_status": "not established from this instruction-table row",
				"required_feature": "AMD64 candidate; verify manually",
				"aliases": [],
				"manual_citation": {
					"manual": manual,
					"volume": citation.group(1),
					"instruction_entry": entry_mnemonic,
					"printed_page": citation.group(2),
				},
				"audit_status": "not audited",
				"audit_note": "Candidate extraction only; verify row boundaries, feature exclusions, mode, generation, and agreed scope manually.",
			})
	return merge_candidates([rows])


def extract_intel_vmx_forms(reader: object, manual: str = "intel-sdm-325462-093") -> list[dict]:
	"""Extract operand/encoding rows from the SDM's VMX instruction reference chapter."""
	def flatten(items: list) -> list:
		return [item for child in items for item in (flatten(child) if isinstance(child, list) else [child])]

	bookmarks = [item for item in flatten(reader.outline) if hasattr(item, "get")]
	start = next(index for index, item in enumerate(bookmarks)
		if item.get("/Title") == "33.3 VMX Instructions")
	end = next(index for index in range(start + 1, len(bookmarks))
		if item_title(bookmarks[index]) == "33.4 VM Instruction Error Numbers")
	entries = []
	for item in bookmarks[start + 1:end]:
		title = item.get("/Title", "")
		match = re.match(r"^([A-Z]+)(?:/([A-Z]+))?\s*[—-]", title)
		if match:
			entries.append((match.group(1), match.group(2), title,
				reader.get_destination_page_number(item)))
	rows = []
	for mnemonic, alias, title, page in entries:
		text = "\n".join((reader.pages[index].extract_text() or "")
			for index in range(page, min(page + 5, len(reader.pages))))
		printed_page_match = re.search(r"\b(33-\d+)\s+Vol\.\s*3C", text)
		if not printed_page_match:
			continue
		lines = [line.strip() for line in text.splitlines() if line.strip()]
		for index, line in enumerate(lines):
			if not re.fullmatch(r"(?:NP\s+)?(?:[0-9A-F]{2}\s+)+[0-9A-F]{2}(?:\s+/[0-7])?", line):
				continue
			encoding = line
			if index + 1 >= len(lines):
				continue
			instruction_match = re.match(r"^([A-Z]+)(?:\s+(.+))?$", lines[index + 1])
			if not instruction_match or instruction_match.group(1) not in title.split("—", 1)[0].replace("/", " ").split():
				continue
			instruction = instruction_match.group(1)
			operands = instruction_match.group(2) or ""
			if not operands and index + 2 < len(lines) and re.fullmatch(r"[rRmM]\d+(?:,\s*[rRmM]\d+)?", lines[index + 2]):
				operands = lines[index + 2]
			normalized = parse_operand_signature(operands)
			rows.append({
				"category": "VMX",
				"mnemonic": instruction.lower(),
				"operand_signature": operands,
				"operands": normalized,
				"operand_parse_status": "normalized" if normalized is not None else "unparsed; manual review required",
				"encoding_variant": encoding,
				"mode_support": "Intel SDM VMX instruction table; mode legality requires audit",
				"mode_column": "not recorded in VMX instruction encoding table",
				"earliest_generation": None,
				"generation_status": "not established from this instruction-table row",
				"required_feature": "VMX",
				"aliases": [name.lower() for name in title.split("—", 1)[0].replace("/", " ").split()
					if name != instruction],
				"manual_citation": {
					"manual": manual,
					"volume": "3C",
					"instruction_entry": title,
					"printed_page": printed_page_match.group(1),
				},
				"audit_status": "not audited",
				"audit_note": "Automatic table extraction is a review aid; verify the row and its mode/feature metadata in the cited manual.",
			})
	return merge_candidates([rows])


def item_title(item: object) -> str:
	return item.get("/Title", "") if hasattr(item, "get") else ""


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
