#!/usr/bin/env python3
"""Generate deterministic constexpr ISA lookup tables from x86_isa.def."""

from __future__ import annotations

import argparse
import dataclasses
import pathlib
import re
import sys


OPERAND_KINDS = {
	"reg": ("Reg", 1),
	"rm": ("Rm", 2),
	"imm": ("Imm", 3),
	"rel": ("Rel", 4),
	"mem": ("Mem", 5),
	"xmm": ("Xmm", 6),
	"ymm": ("Ymm", 7),
	"mm": ("Mm", 8),
	"sreg": ("Sreg", 9),
	"cr": ("Cr", 10),
	"dr": ("Dr", 11),
}
OPERAND_SIZES = {
	8: "Bits8",
	16: "Bits16",
	32: "Bits32",
	64: "Bits64",
	80: "Bits80",
	128: "Bits128",
	256: "Bits256",
}
FEATURES = {
	"8086": ("F8086", 1 << 0),
	"186": ("F186", 1 << 1),
	"286": ("F286", 1 << 2),
	"386": ("F386", 1 << 3),
	"486": ("F486", 1 << 4),
	"586": ("F586", 1 << 5),
	"686": ("F686", 1 << 6),
	"X64": ("X64", 1 << 7),
	"PRIV": ("Priv", 1 << 8),
	"MMX": ("Mmx", 1 << 9),
	"K3D": ("K3D", 1 << 10),
	"SSE": ("Sse", 1 << 11),
	"SSE2": ("Sse2", 1 << 12),
	"SSE3": ("Sse3", 1 << 13),
	"SSSE3": ("Ssse3", 1 << 14),
	"SSE4_1": ("Sse4_1", 1 << 15),
	"SSE4_2": ("Sse4_2", 1 << 16),
	"AVX": ("Avx", 1 << 17),
	"VMX": ("Vmx", 1 << 18),
}
OPCODE_MAPS = {
	"1B": ("OneByte", 0),
	"0F": ("Map0F", 1),
	"0F38": ("Map0F38", 2),
	"0F3A": ("Map0F3A", 3),
	"0F0F": ("Map0F0F", 4),
}
PREFIXES = {"none": "None", "66": "P66", "F2": "PF2", "F3": "PF3"}
VEX_PP = {"none": ("None", 0), "66": ("P66", 1), "F3": ("PF3", 2), "F2": ("PF2", 3)}
VEX_MAPS = {"0F": ("Map0F", 1), "0F38": ("Map0F38", 2), "0F3A": ("Map0F3A", 3)}
MNEMONIC_PATTERN = re.compile(r"[a-z][a-z0-9_]*\Z")
FIELD_COUNT = 14


@dataclasses.dataclass(frozen=True)
class Instruction:
	mnemonic: str
	operands: tuple[tuple[str, int], ...]
	features: tuple[str, ...]
	feature_mask: int
	opcode_map: str
	opcode_map_value: int
	opcode_primary: int
	opcode_secondary: int
	modrm: str
	modrm_kind: str
	modrm_extension: int
	prefix: str
	rex_w: bool
	vex_l: int | None
	vex_pp: str | None
	vex_map: str | None
	vex_w: int | None
	vvvv_operand: int | None
	line: int


def fail(path: pathlib.Path, line: int, message: str) -> ValueError:
	return ValueError(f"{path}:{line}: {message}")


def parse_operand_list(value: str, path: pathlib.Path, line: int) -> tuple[tuple[str, int], ...]:
	if value == "-":
		return ()
	result = []
	for token in value.split(","):
		pieces = token.split(":")
		if len(pieces) != 2 or pieces[0] not in OPERAND_KINDS:
			raise fail(path, line, f"invalid operand pattern '{token}'")
		try:
			size = int(pieces[1], 10)
		except ValueError as exc:
			raise fail(path, line, f"invalid operand size in '{token}'") from exc
		if size not in OPERAND_SIZES:
			raise fail(path, line, f"unsupported operand size {size}")
		kind = pieces[0]
		if kind == "xmm" and size != 128:
			raise fail(path, line, "xmm operands must be 128 bits")
		if kind == "ymm" and size != 256:
			raise fail(path, line, "ymm operands must be 256 bits")
		if kind == "mm" and size != 64:
			raise fail(path, line, "mm operands must be 64 bits")
		if kind == "sreg" and size != 16:
			raise fail(path, line, "segment-register operands must be 16 bits")
		result.append((kind, size))
	if len(result) > 3:
		raise fail(path, line, "at most three operands are supported")
	return tuple(result)


def parse_features(value: str, path: pathlib.Path, line: int) -> tuple[tuple[str, ...], int]:
	names = tuple(value.split("|"))
	if not names or any(name not in FEATURES for name in names):
		unknown = next((name for name in names if name not in FEATURES), value)
		raise fail(path, line, f"unknown CPU feature '{unknown}'")
	if len(set(names)) != len(names):
		raise fail(path, line, "duplicate CPU feature")
	mask = 0
	for name in names:
		mask |= FEATURES[name][1]
	return names, mask


def parse_byte(value: str, label: str, path: pathlib.Path, line: int) -> int:
	try:
		result = int(value, 16)
	except ValueError as exc:
		raise fail(path, line, f"invalid {label} byte '{value}'") from exc
	if not 0 <= result <= 0xFF:
		raise fail(path, line, f"{label} byte is outside 00..FF")
	return result


def parse_row(fields: list[str], path: pathlib.Path, line: int) -> Instruction:
	if len(fields) != FIELD_COUNT:
		raise fail(path, line, f"expected {FIELD_COUNT} pipe-delimited fields, found {len(fields)}")
	(mnemonic, operand_text, feature_text, map_text, opcode1_text, opcode2_text,
	 modrm_text, prefix_text, rex_text, vex_l_text, vex_pp_text, vex_map_text,
	 vex_w_text, vvvv_text) = fields

	if not MNEMONIC_PATTERN.fullmatch(mnemonic):
		raise fail(path, line, f"invalid mnemonic '{mnemonic}' (use lowercase ASCII names)")
	operands = parse_operand_list(operand_text, path, line)
	features, feature_mask = parse_features(feature_text, path, line)
	if map_text not in OPCODE_MAPS:
		raise fail(path, line, f"unknown opcode map '{map_text}'")
	if prefix_text not in PREFIXES:
		raise fail(path, line, f"unknown mandatory prefix '{prefix_text}'")
	if rex_text not in ("0", "1"):
		raise fail(path, line, "REX.W must be 0 or 1")
	opcode_primary = parse_byte(opcode1_text, "primary opcode", path, line)
	opcode_secondary = parse_byte(opcode2_text, "secondary opcode", path, line)

	if modrm_text == "none":
		modrm_kind, modrm_extension = "None", 0xFF
	elif modrm_text == "/r":
		modrm_kind, modrm_extension = "RegRm", 0xFF
	elif re.fullmatch(r"/[0-7]", modrm_text):
		modrm_kind, modrm_extension = "OpcodeExtension", int(modrm_text[1])
	else:
		raise fail(path, line, f"invalid ModR/M selector '{modrm_text}'")

	vex_fields = (vex_l_text, vex_pp_text, vex_map_text, vex_w_text, vvvv_text)
	if all(value == "-" for value in vex_fields):
		vex_l = vex_w = vvvv_operand = None
		vex_pp = vex_map = None
	elif any(value == "-" for value in vex_fields):
		raise fail(path, line, "VEX fields must be either all set or all '-' for a legacy encoding")
	else:
		if vex_l_text not in ("0", "1") or vex_w_text not in ("0", "1"):
			raise fail(path, line, "VEX.L and VEX.W must be 0 or 1")
		if vex_pp_text not in VEX_PP:
			raise fail(path, line, f"invalid VEX.pp value '{vex_pp_text}'")
		if vex_map_text not in VEX_MAPS:
			raise fail(path, line, f"invalid VEX.mmmmm map '{vex_map_text}'")
		if map_text not in ("0F", "0F38", "0F3A") or map_text != vex_map_text:
			raise fail(path, line, "VEX.mmmmm must match a 0F, 0F38, or 0F3A opcode map")
		if "AVX" not in features:
			raise fail(path, line, "VEX encodings must declare the AVX feature")
		try:
			vex_l = int(vex_l_text)
			vex_w = int(vex_w_text)
			vvvv_operand = int(vvvv_text, 10)
		except ValueError as exc:
			raise fail(path, line, "invalid VEX numeric field") from exc
		if vvvv_operand != 0xFF and not 0 <= vvvv_operand < len(operands):
			raise fail(path, line, "vvvv operand index is outside the operand list")
		if bool(vex_l) != any(kind == "ymm" for kind, _ in operands):
			raise fail(path, line, "VEX.L must be 1 exactly for a YMM operand form")
		vex_pp, vex_map = vex_pp_text, vex_map_text

	return Instruction(
		mnemonic, operands, features, feature_mask, map_text, OPCODE_MAPS[map_text][1],
		opcode_primary, opcode_secondary, modrm_text, modrm_kind, modrm_extension,
		prefix_text, rex_text == "1", vex_l, vex_pp, vex_map, vex_w, vvvv_operand, line)


def load_instructions(path: pathlib.Path) -> list[Instruction]:
	instructions = []
	seen_rows = set()
	for line_number, source_line in enumerate(path.read_text(encoding="utf-8").splitlines(), 1):
		stripped = source_line.strip()
		if not stripped or stripped.startswith("#"):
			continue
		fields = [field.strip() for field in source_line.split("|")]
		instruction = parse_row(fields, path, line_number)
		identity = tuple(fields)
		if identity in seen_rows:
			raise fail(path, line_number, "duplicate instruction definition")
		seen_rows.add(identity)
		instructions.append(instruction)
	if not instructions:
		raise ValueError(f"{path}: no instruction definitions found")
	return instructions


def operand_sort_key(operand: tuple[str, int] | None) -> tuple[int, int]:
	if operand is None:
		return (0, 0)
	return (OPERAND_KINDS[operand[0]][1], list(OPERAND_SIZES).index(operand[1]) + 1)


def instruction_sort_key(item: Instruction, mnemonic_ids: dict[str, int]) -> tuple[object, ...]:
	padded = item.operands + ((None, 0),) * (3 - len(item.operands))
	return (
		mnemonic_ids[item.mnemonic],
		len(item.operands),
		*(operand_sort_key(operand) for operand in padded),
		item.feature_mask,
		item.opcode_map_value,
		item.opcode_primary,
		item.opcode_secondary,
	)


def feature_cpp(names: tuple[str, ...]) -> str:
	return " | ".join(f"feature_mask(CpuFeature::{FEATURES[name][0]})" for name in names)


def operand_cpp(operands: tuple[tuple[str, int], ...]) -> str:
	padded = operands + (("none", 0),) * (3 - len(operands))
	return "{ " + ", ".join(
		"{ OperandKind::None, OperandSize::None }" if kind == "none" else
		f"{{ OperandKind::{OPERAND_KINDS[kind][0]}, OperandSize::{OPERAND_SIZES[size]} }}"
		for kind, size in padded
	) + " }"


def vex_cpp(item: Instruction) -> str:
	if item.vex_l is None:
		return "VexAttributes{ VexLength::None, VexPp::None, VexMap::None, 0, NoOperand }"
	pp_name = VEX_PP[item.vex_pp][0]
	map_name = VEX_MAPS[item.vex_map][0]
	vvvv = "NoOperand" if item.vvvv_operand == 0xFF else str(item.vvvv_operand)
	return (f"VexAttributes{{ VexLength::{'L256' if item.vex_l else 'L128'}, "
			f"VexPp::{pp_name}, VexMap::{map_name}, {item.vex_w}, {vvvv} }}")


def render(instructions: list[Instruction]) -> str:
	names = sorted({item.mnemonic for item in instructions})
	mnemonic_ids = {name: index + 1 for index, name in enumerate(names)}
	ordered = sorted(instructions, key=lambda item: instruction_sort_key(item, mnemonic_ids))
	output = ["// Generated by tools/tablegen.py from data/x86_isa.def. Do not edit."]
	output.append(f"inline constexpr std::array<MnemonicRecord, {len(names)}> kMnemonicRecords{{{{")
	output.extend(f'    {{ MnemonicId{{ {mnemonic_ids[name]} }}, "{name}" }},' for name in names)
	output.append("}};")
	output.append("")
	output.append(f"inline constexpr std::array<InstructionDef, {len(ordered)}> kInstructionTable{{{{")
	for item in ordered:
		flags = (1 if item.rex_w else 0) | (2 if item.vex_l is not None else 0)
		prefix = PREFIXES[item.prefix]
		output.append(
			"    { "
			f"MnemonicId{{ {mnemonic_ids[item.mnemonic]} }}, {feature_cpp(item.features)}, "
			f"{operand_cpp(item.operands)}, {len(item.operands)}, "
			f"OpcodeMap::{OPCODE_MAPS[item.opcode_map][0]}, 0x{item.opcode_primary:02X}, "
			f"0x{item.opcode_secondary:02X}, ModRmKind::{item.modrm_kind}, "
			f"{item.modrm_extension if item.modrm_extension != 0xFF else 'NoOperand'}, "
			f"MandatoryPrefix::{prefix}, {flags}, {vex_cpp(item)} }},"
		)
	output.extend(("}};", ""))
	return "\n".join(output)


def main() -> int:
	parser = argparse.ArgumentParser(description=__doc__)
	parser.add_argument("--input", type=pathlib.Path)
	parser.add_argument("--output", type=pathlib.Path)
	parser.add_argument("--check", action="store_true", help="fail if output is missing or stale")
	args = parser.parse_args()

	root = pathlib.Path(__file__).resolve().parents[1]
	input_path = args.input or root / "data" / "x86_isa.def"
	output_path = args.output or root / "JWasm2Lib" / "src" / "generated_isa.inc"
	try:
		generated = render(load_instructions(input_path))
	except (OSError, ValueError) as error:
		print(error, file=sys.stderr)
		return 1

	if args.check:
		try:
			existing = output_path.read_text(encoding="utf-8")
		except OSError:
			print(f"generated file is missing: {output_path}", file=sys.stderr)
			return 1
		if existing != generated:
			print(f"generated file is stale: {output_path}", file=sys.stderr)
			return 1
		return 0

	output_path.parent.mkdir(parents=True, exist_ok=True)
	output_path.write_text(generated, encoding="utf-8", newline="\n")
	return 0


if __name__ == "__main__":
	raise SystemExit(main())
