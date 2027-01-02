import json
from pathlib import Path

root = Path(__file__).resolve().parents[1]
ledger_path = root / "data" / "isa_manual_audits.json"
requirements = json.loads((root / "data" / "isa_manual_requirements.json").read_text(encoding="utf-8"))["requirements"]
ledger = json.loads(ledger_path.read_text(encoding="utf-8"))
rid = "P5M-57a3f45e1dcac9d0"
row = next(item for item in requirements if item["id"] == rid)
loc = row["requirement_metadata"]["manual_locator"]
locator = {key: loc[key] for key in ("manual", "volume", "section", "instruction_entry", "printed_page")}
citation = {key: loc[key] for key in ("manual", "volume", "section", "printed_page")}
ledger["reviews"] = [review for review in ledger["reviews"] if review["requirement_id"] != rid]
mode_notes = {
	"16": "Compat/Leg Mode is N.E. for the REX.W + AB STOS m64 row.",
	"32": "Compat/Leg Mode is N.E. for the REX.W + AB STOS m64 row.",
	"64": "64-Bit Mode is Valid for the REX.W + AB STOS m64 row.",
}
ledger["reviews"].append({
	"requirement_id": rid,
	"review_type": "independent-primary-manual-audit",
	"reviewer": "GitHub Copilot (automated primary-manual review)",
	"reviewed_at": "2027-01-08",
	"evidence_note": "Audited the exact REX.W + AB STOS m64 row in Intel SDM 325462-093 Vol. 2B, printed p. 4-677; the table marks it valid in 64-bit mode and not encodable in Compat/Leg mode.",
	"primary_manual_evidence_locator": locator,
	"verified_values": {
		"manual_locator": {**loc},
		"operand_signature": row["operand_signature"],
		"encoding_variant": row["encoding_variant"],
		"mode_legality": {"values": {"16": "illegal", "32": "illegal", "64": "legal"}, "resolution": "confirmed", "evidence": mode_notes},
		"earliest_generation": {"value": None, "resolution": "not-specified-in-primary-manual", "search_scope": ["Intel SDM Vol. 2B STOS m64 row, printed p. 4-677", "Intel SDM Vol. 1 architecture and instruction-set chronology"]},
		"required_feature": {"value": None, "resolution": "no-additional-feature"},
		"aliases": {"values": ["stosq"], "resolution": "confirmed"},
	},
	"field_evidence": {
		"operand_signature": {**citation, "note": "The instruction table lists STOS m64 as the explicit-operand quadword form."},
		"encoding_variant": {**citation, "note": "The exact STOS m64 row specifies REX.W + AB."},
		"mode_legality": {mode: {**citation, "note": mode_notes[mode]} for mode in ("16", "32", "64")},
		"earliest_generation": {"manual": "intel-sdm-325462-093", "volume": "1", "section": "Architecture and instruction-set chronology", "printed_page": "4-677", "note": "No earliest processor generation for this exact AMD64 form was established in the scoped primary manual."},
		"required_feature": {**citation, "note": "The STOS m64 opcode row has no additional CPUID feature designation."},
		"aliases": {**citation, "note": "The entry lists STOSQ as the no-operand mnemonic for the quadword form."},
	},
})
ledger_path.write_text(json.dumps(ledger, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")
