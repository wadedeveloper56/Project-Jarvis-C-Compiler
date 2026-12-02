#!/usr/bin/env python3
"""Generate deterministic constexpr ISA lookup tables from data/x86_isa.def."""

from __future__ import annotations

import argparse
import pathlib
import re
import sys

KINDS = {
	"reg": ("Reg", 1), "rm": ("Rm", 2), "imm": ("Imm", 3), "rel": ("Rel", 4),
	"mem": ("Mem", 5), "xmm": ("Xmm", 6), "ymm": ("Ymm", 7), "mm": ("Mm", 8),
	"sreg": ("Sreg", 9), "cr": ("Cr", 10), "dr": ("Dr", 11), "st": ("St", 12), "st0": ("St0", 13), "cl": ("Cl", 14),
}
SIZES = {8: "Bits8", 16: "Bits16", 32: "Bits32", 48: "Bits48", 64: "Bits64", 80: "Bits80", 128: "Bits128", 256: "Bits256"}
FEATURES = {
	"8086": ("F8086", 1 << 0), "186": ("F186", 1 << 1), "286": ("F286", 1 << 2),
	"386": ("F386", 1 << 3), "486": ("F486", 1 << 4), "586": ("F586", 1 << 5),
	"686": ("F686", 1 << 6), "X64": ("X64", 1 << 7), "PRIV": ("Priv", 1 << 8),
	"MMX": ("Mmx", 1 << 9), "K3D": ("K3D", 1 << 10), "SSE": ("Sse", 1 << 11),
	"SSE2": ("Sse2", 1 << 12), "SSE3": ("Sse3", 1 << 13), "SSSE3": ("Ssse3", 1 << 14),
	"SSE4_1": ("Sse4_1", 1 << 15), "SSE4_2": ("Sse4_2", 1 << 16),
	"AVX": ("Avx", 1 << 17), "VMX": ("Vmx", 1 << 18),
}
MAPS = {"1B": ("OneByte", 0), "0F": ("Map0F", 1), "0F38": ("Map0F38", 2), "0F3A": ("Map0F3A", 3), "0F0F": ("Map0F0F", 4)}
PREFIXES = {"none": "None", "66": "P66", "F2": "PF2", "F3": "PF3"}
VEX_PP = {"none": ("None", 0), "66": ("P66", 1), "F3": ("PF3", 2), "F2": ("PF2", 3)}
VEX_MAP = {"0F": ("Map0F", 1), "0F38": ("Map0F38", 2), "0F3A": ("Map0F3A", 3)}
MNEMONIC = re.compile(r"[a-z][a-z0-9_]*\Z")


def error(path: pathlib.Path, line: int, message: str) -> ValueError:
	return ValueError(f"{path}:{line}: {message}")


def parse_row(fields: list[str], path: pathlib.Path, line: int) -> dict:
	if len(fields) not in (14, 15, 16):
		raise error(path, line, f"expected 14, 15, or 16 fields, found {len(fields)}")
	(mnemonic, operand_text, feature_text, map_text, op1_text, op2_text, modrm_text,
	 prefix_text, rex_text, vex_l_text, vex_pp_text, vex_map_text, vex_w_text, vvvv_text) = fields[:14]
	opcode_register_text = fields[14] if len(fields) >= 15 else "-"
	if len(fields) == 15 and re.fullmatch(r"[0-9A-Fa-f]{2}", fields[14]):
		fixed_modrm_text = fields[14]
		opcode_register_text = "-"
	elif len(fields) == 16 and fields[14] == "-" and re.fullmatch(r"[0-9A-Fa-f]{2}", fields[15]):
		fixed_modrm_text = fields[15]
		opcode_register_text = "-"
	else:
		fixed_modrm_text = fields[15] if len(fields) == 16 else "-"
	if opcode_register_text not in ("-", "opreg"):
		raise error(path, line, "opcode-register field must be '-' or 'opreg'")
	if fixed_modrm_text != "-" and not re.fullmatch(r"[0-9A-Fa-f]{2}", fixed_modrm_text):
		raise error(path, line, "fixed ModR/M byte must be '-' or a hexadecimal byte")
	if not MNEMONIC.fullmatch(mnemonic):
		raise error(path, line, f"invalid mnemonic '{mnemonic}'")
	operands = []
	if operand_text != "-":
		for item in operand_text.split(","):
			pieces = item.split(":")
			if len(pieces) != 2 or pieces[0] not in KINDS:
				raise error(path, line, f"invalid operand pattern '{item}'")
			try:
				size = int(pieces[1], 10)
			except ValueError as exc:
				raise error(path, line, f"invalid operand size in '{item}'") from exc
			if size not in SIZES:
				raise error(path, line, f"unsupported operand size {size}")
			kind = pieces[0]
			required = {"xmm": 128, "ymm": 256, "mm": 64, "sreg": 16, "st": 80, "st0": 80, "cl": 8}.get(kind)
			if required is not None and size != required:
				raise error(path, line, f"{kind} operands must be {required} bits")
			operands.append((kind, size))
	if len(operands) > 3:
		raise error(path, line, "at most three operands are supported")

	features = feature_text.split("+")
	if not features or any(feature not in FEATURES for feature in features):
		unknown = next((feature for feature in features if feature not in FEATURES), feature_text)
		raise error(path, line, f"unknown CPU feature '{unknown}'")
	if len(set(features)) != len(features):
		raise error(path, line, "duplicate CPU feature")
	if map_text not in MAPS or prefix_text not in PREFIXES:
		raise error(path, line, "unknown opcode map or mandatory prefix")
	if rex_text not in ("0", "1"):
		raise error(path, line, "REX.W must be 0 or 1")
	try:
		op1, op2 = int(op1_text, 16), int(op2_text, 16)
	except ValueError as exc:
		raise error(path, line, "opcodes must be hexadecimal bytes") from exc
	if not 0 <= op1 <= 255 or not 0 <= op2 <= 255:
		raise error(path, line, "opcode byte is outside 00..FF")

	if modrm_text == "none":
		modrm_kind, extension = "None", 255
	elif modrm_text == "/r":
		modrm_kind, extension = "RegRm", 255
	elif re.fullmatch(r"/[0-7]", modrm_text):
		modrm_kind, extension = "OpcodeExtension", int(modrm_text[1])
	else:
		raise error(path, line, f"invalid ModR/M selector '{modrm_text}'")

	vex = (vex_l_text, vex_pp_text, vex_map_text, vex_w_text, vvvv_text)
	if all(value == "-" for value in vex):
		vex_l = vex_pp = vex_map = vex_w = vvvv = None
	elif any(value == "-" for value in vex):
		raise error(path, line, "VEX fields must be all set or all '-' for a legacy encoding")
	else:
		if vex_l_text not in ("0", "1") or vex_w_text not in ("0", "1"):
			raise error(path, line, "VEX.L and VEX.W must be 0 or 1")
		if vex_pp_text not in VEX_PP or vex_map_text not in VEX_MAP:
			raise error(path, line, "invalid VEX.pp or VEX.mmmmm value")
		if map_text not in ("0F", "0F38", "0F3A") or map_text != vex_map_text:
			raise error(path, line, "VEX.mmmmm must match map 0F, 0F38, or 0F3A")
		if "AVX" not in features:
			raise error(path, line, "VEX encodings must declare AVX")
		try:
			vex_l, vex_w, vvvv = int(vex_l_text), int(vex_w_text), int(vvvv_text, 10)
		except ValueError as exc:
			raise error(path, line, "invalid VEX numeric field") from exc
		if not 0 <= vvvv < len(operands):
			raise error(path, line, "vvvv operand index is outside the operand list")
		if bool(vex_l) != any(kind == "ymm" for kind, _ in operands):
			raise error(path, line, "VEX.L must be set exactly for YMM forms")
		vex_pp, vex_map = vex_pp_text, vex_map_text

	return {
		"mnemonic": mnemonic, "operands": tuple(operands), "features": tuple(features),
		"feature_mask": sum(FEATURES[item][1] for item in features), "map": map_text,
		"map_value": MAPS[map_text][1], "op1": op1, "op2": op2,
		"modrm_kind": modrm_kind, "extension": extension, "prefix": PREFIXES[prefix_text],
		"rexw": rex_text == "1", "vex_l": vex_l, "vex_pp": vex_pp,
		"vex_map": vex_map, "vex_w": vex_w, "vvvv": vvvv,
		"opcode_register": opcode_register_text == "opreg", "fixed_modrm": int(fixed_modrm_text, 16) if fixed_modrm_text != "-" else None, "line": line,
		"fields": tuple(fields),
	}


def load_rows(path: pathlib.Path) -> list[dict]:
	rows, seen = [], set()
	for number, line in enumerate(path.read_text(encoding="utf-8").splitlines(), 1):
		text = line.strip()
		if not text or text.startswith("#"):
			continue
		row = parse_row([field.strip() for field in line.split("|")], path, number)
		if row["fields"] in seen:
			raise error(path, number, "duplicate instruction definition")
		seen.add(row["fields"])
		rows.append(row)
	if not rows:
		raise ValueError(f"{path}: no instruction definitions found")
	return rows


def sort_key(row: dict, ids: dict[str, int]) -> tuple:
	operands = list(row["operands"]) + [("none", 0)] * (3 - len(row["operands"]))
	op_key = tuple((0, 0) if kind == "none" else (KINDS[kind][1], size) for kind, size in operands)
	return (ids[row["mnemonic"]], len(row["operands"]), op_key, row["feature_mask"],
			row["map_value"], row["op1"], row["op2"])


def operand_cpp(operands: tuple) -> str:
	padded = list(operands) + [("none", 0)] * (3 - len(operands))
	text = []
	for kind, size in padded:
		if kind == "none":
			text.append("{ OperandKind::None, OperandSize::None }")
		else:
			text.append(f"{{ OperandKind::{KINDS[kind][0]}, OperandSize::{SIZES[size]} }}")
	return "{{ " + ", ".join(text) + " }}"


def render(rows: list[dict]) -> str:
	names = sorted({row["mnemonic"] for row in rows})
	ids = {name: index + 1 for index, name in enumerate(names)}
	rows = sorted(rows, key=lambda row: sort_key(row, ids))
	output = ["// Generated by tools/tablegen.py from data/x86_isa.def. Do not edit."]
	output.append(f"inline constexpr std::array<MnemonicRecord, {len(names)}> kMnemonicRecords{{{{")
	output.extend(f'    {{ MnemonicId{{ {ids[name]} }}, "{name}" }},' for name in names)
	output.extend(("}};", "", f"inline constexpr std::array<InstructionDef, {len(rows)}> kInstructionTable{{{{"))
	for row in rows:
		flags = (1 if row["rexw"] else 0) | (2 if row["vex_l"] is not None else 0) | (4 if row["opcode_register"] else 0) | (8 if row["fixed_modrm"] is not None else 0)
		feature_expr = " | ".join(f"feature_mask(CpuFeature::{FEATURES[f][0]})" for f in row["features"])
		if row["vex_l"] is None:
			vex = "VexAttributes{ VexLength::None, VexPp::None, VexMap::None, 0, NoOperand }"
		else:
			vex = (f"VexAttributes{{ VexLength::{'L256' if row['vex_l'] else 'L128'}, "
				   f"VexPp::{VEX_PP[row['vex_pp']][0]}, VexMap::{VEX_MAP[row['vex_map']][0]}, "
				   f"{row['vex_w']}, {row['vvvv']} }}")
		extension = "NoOperand" if row["extension"] == 255 else str(row["extension"])
		output.append(
			f"    {{ MnemonicId{{ {ids[row['mnemonic']]} }}, {feature_expr}, {operand_cpp(row['operands'])}, "
			f"{len(row['operands'])}, OpcodeMap::{MAPS[row['map']][0]}, 0x{row['op1']:02X}, "
			f"0x{(row['fixed_modrm'] if row['fixed_modrm'] is not None else row['op2']):02X}, ModRmKind::{row['modrm_kind']}, {extension}, "
			f"MandatoryPrefix::{row['prefix']}, {flags}, {vex} }},"
		)
	output.extend(("}};", ""))
	return "\n".join(output)


def main() -> int:
	parser = argparse.ArgumentParser(description=__doc__)
	parser.add_argument("--input", type=pathlib.Path)
	parser.add_argument("--output", type=pathlib.Path)
	parser.add_argument("--check", action="store_true", help="fail when the generated output is missing or stale")
	args = parser.parse_args()
	root = pathlib.Path(__file__).resolve().parents[1]
	source = args.input or root / "data" / "x86_isa.def"
	destination = args.output or root / "JWasm2Lib" / "src" / "generated_isa.inc"
	try:
		result = render(load_rows(source))
	except (OSError, ValueError) as exc:
		print(exc, file=sys.stderr)
		return 1
	if args.check:
		try:
			current = destination.read_text(encoding="utf-8")
		except OSError:
			print(f"generated file is missing: {destination}", file=sys.stderr)
			return 1
		if current != result:
			print(f"generated file is stale: {destination}", file=sys.stderr)
			return 1
		return 0
	destination.parent.mkdir(parents=True, exist_ok=True)
	destination.write_text(result, encoding="utf-8", newline="\n")
	return 0


if __name__ == "__main__":
	raise SystemExit(main())
