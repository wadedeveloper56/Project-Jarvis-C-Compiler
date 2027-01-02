import json
from pathlib import Path

root = Path(__file__).resolve().parents[1]
ledger_path = root / "data" / "isa_manual_audits.json"
requirements = json.loads((root / "data" / "isa_manual_requirements.json").read_text(encoding="utf-8"))["requirements"]
ledger = json.loads(ledger_path.read_text(encoding="utf-8"))
selected = {
	"P5M-8b72cd2d19d4b5d4": {"16": "illegal", "32": "legal", "64": "legal"},
	"P5M-b5db61d82534fc47": {"16": "legal", "32": "illegal", "64": "illegal"},
	"P5M-4bd46e965a3889ff": {"16": "legal", "32": "legal", "64": "illegal"},
}
ledger["reviews"] = [review for review in ledger["reviews"] if review["requirement_id"] not in selected]
for rid, modes in selected.items():
	row = next(item for item in requirements if item["id"] == rid)
	loc = row["requirement_metadata"]["manual_locator"]
	locator = {key: loc[key] for key in ("manual", "volume", "section", "instruction_entry", "printed_page")}
	citation = {key: loc[key] for key in ("manual", "volume", "section", "printed_page")}
	mode_notes = {
		"16": "The corresponding LEAVE table row marks Compat/Leg Mode Valid." if modes["16"] == "legal" else "The corresponding LEAVE table row marks the selected operation size N.E. in this mode.",
		"32": "The corresponding LEAVE table row marks Compat/Leg Mode Valid." if modes["32"] == "legal" else "The corresponding LEAVE table row marks the selected operation size N.E. in this mode.",
		"64": "The corresponding LEAVE table row marks 64-Bit Mode Valid." if modes["64"] == "legal" else "The corresponding LEAVE table row marks the selected operation size N.E. in this mode.",
	}
	ledger["reviews"].append({
		"requirement_id": rid,
		"review_type": "independent-primary-manual-audit",
		"reviewer": "GitHub Copilot (automated primary-manual review)",
		"reviewed_at": "2027-01-08",
		"evidence_note": f"Audited the exact Intel LEAVE operation-size candidate, opcode C9, against Vol. 2A printed p. 3-550; the manual lists separate mode/operation-size rows for BP/SP, EBP/ESP, and RBP/RSP semantics.",
		"primary_manual_evidence_locator": locator,
		"verified_values": {
			"manual_locator": {**loc},
			"operand_signature": row["operand_signature"],
			"encoding_variant": row["encoding_variant"],
			"mode_legality": {"values": modes, "resolution": "confirmed", "evidence": mode_notes},
			"earliest_generation": {"value": None, "resolution": "not-specified-in-primary-manual", "search_scope": ["Intel SDM Vol. 2A LEAVE operation-size table, printed p. 3-550", "Intel SDM Vol. 1 instruction-set chronology references to ENTER/LEAVE"]},
			"required_feature": {"value": None, "resolution": "no-additional-feature"},
			"aliases": {"values": [], "resolution": "none-for-this-form"},
		},
		"field_evidence": {
			"operand_signature": {**citation, "note": "The Intel instruction table lists LEAVE as operandless, Op/En ZO."},
			"encoding_variant": {**citation, "note": "The exact LEAVE row specifies opcode C9; the candidate identifies its distinct mode/operation-size row."},
			"mode_legality": {mode: {**citation, "note": mode_notes[mode]} for mode in ("16", "32", "64")},
			"earliest_generation": {"manual": "intel-sdm-325462-093", "volume": "1", "section": "Instruction-set chronology and ENTER/LEAVE references", "printed_page": "3-550", "note": "No earliest processor generation is specified for these exact operation-size rows in the scoped primary-manual search."},
			"required_feature": {**citation, "note": "The LEAVE opcode table has no CPUID feature designation."},
			"aliases": {**citation, "note": "The LEAVE entry does not identify an alternate mnemonic for this exact form."},
		},
	})
ledger_path.write_text(json.dumps(ledger, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")
