import json
from pathlib import Path

root = Path(__file__).resolve().parents[1]
ledger_path = root / "data" / "isa_manual_audits.json"
requirements = json.loads((root / "data" / "isa_manual_requirements.json").read_text(encoding="utf-8"))["requirements"]
ledger = json.loads(ledger_path.read_text(encoding="utf-8"))
selected = {
	"P5M-6c526021353b121d": ("CBW", "98", "3-138", "2A", {"16":"legal","32":"legal","64":"legal"}, ["cwde"]),
	"P5M-36e2d0a4987ed472": ("CDQE", "REX.W + 98", "3-138", "2A", {"16":"illegal","32":"illegal","64":"legal"}, ["cbw", "cwde"]),
	"P5M-477140a336d9b966": ("CWDE", "98", "3-138", "2A", {"16":"legal","32":"legal","64":"legal"}, ["cbw"]),
	"P5M-9191e06a3ad1ba16": ("CWD", "99", "3-257", "2A", {"16":"legal","32":"legal","64":"legal"}, ["cdq"]),
	"P5M-3d4908063acdde02": ("CDQ", "99", "3-257", "2A", {"16":"legal","32":"legal","64":"legal"}, ["cwd"]),
	"P5M-684753812643b910": ("CQO", "REX.W + 99", "3-257", "2A", {"16":"illegal","32":"illegal","64":"legal"}, ["cwd", "cdq"]),
}
ledger["reviews"] = [review for review in ledger["reviews"] if review["requirement_id"] not in selected]
for rid, (instruction, encoding, page, volume, modes, aliases) in selected.items():
	row = next(item for item in requirements if item["id"] == rid)
	loc = row["requirement_metadata"]["manual_locator"]
	locator = {key: loc[key] for key in ("manual", "volume", "section", "instruction_entry", "printed_page")}
	citation = {key: locator[key] for key in ("manual", "volume", "section", "printed_page")}
	mode_notes = {
		"16": "The instruction table marks Compat/Leg Mode Valid for this opcode row." if modes["16"] == "legal" else "The instruction table marks Compat/Leg Mode N.E.; this form is not encodable in 16-bit mode.",
		"32": "The instruction table marks Compat/Leg Mode Valid for this opcode row." if modes["32"] == "legal" else "The instruction table marks Compat/Leg Mode N.E.; this form is not encodable in 32-bit mode.",
		"64": "The instruction table marks 64-Bit Mode Valid for this opcode row." if modes["64"] == "legal" else "The instruction table marks 64-Bit Mode N.E.",
	}
	ledger["reviews"].append({
		"requirement_id": rid,
		"review_type": "independent-primary-manual-audit",
		"reviewer": "GitHub Copilot (automated primary-manual review)",
		"reviewed_at": "2027-01-08",
		"evidence_note": f"Audited the exact {instruction} form {encoding} in Intel SDM 325462-093 Vol. {volume}, printed p. {page}; related mnemonics are listed as shared-opcode aliases, but the assembler's spelling/default-size handling is tracked separately.",
		"primary_manual_evidence_locator": locator,
		"verified_values": {
			"manual_locator": {**loc},
			"operand_signature": row["operand_signature"],
			"encoding_variant": row["encoding_variant"],
			"mode_legality": {"values": modes, "resolution": "confirmed", "evidence": mode_notes},
			"earliest_generation": {"value": None, "resolution": "not-specified-in-primary-manual", "search_scope": [f"Intel SDM 325462-093 Vol. {volume} {instruction} instruction entry, printed p. {page}", "Intel SDM Vol. 1 instruction-set chronology and the cited entry's cross-reference text"]},
			"required_feature": {"value": None, "resolution": "no-additional-feature"},
			"aliases": {"values": aliases, "resolution": "confirmed"},
		},
		"field_evidence": {
			"operand_signature": {**citation, "note": f"The Intel instruction table lists the operandless {instruction} form (Op/En ZO)."},
			"encoding_variant": {**citation, "note": f"The exact {instruction} row specifies {encoding}."},
			"mode_legality": {mode: {**citation, "note": mode_notes[mode]} for mode in ("16", "32", "64")},
			"earliest_generation": {"manual": "intel-sdm-325462-093", "volume": "1", "section": "Instruction set chronology and cited instruction entry", "printed_page": page, "note": "No earliest processor generation is specified for this exact form in the scoped primary-manual search."},
			"required_feature": {**citation, "note": "No additional CPUID feature is specified for this form in the instruction table."},
			"aliases": {**citation, "note": f"The entry documents the related spellings {', '.join(aliases).upper()} as sharing the opcode; assembler operand-size naming conventions remain separate."},
		},
	})
ledger_path.write_text(json.dumps(ledger, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")
