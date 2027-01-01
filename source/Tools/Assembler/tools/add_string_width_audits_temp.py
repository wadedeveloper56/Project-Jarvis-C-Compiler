import json
from pathlib import Path

root = Path(__file__).resolve().parents[1]
ledger_path = root / "data" / "isa_manual_audits.json"
requirements = json.loads((root / "data" / "isa_manual_requirements.json").read_text(encoding="utf-8"))["requirements"]
ledger = json.loads(ledger_path.read_text(encoding="utf-8"))
selected = {
	"P5M-85ea3eaa4c5e6611": ("LODS", "m8", "AC", "3-567", "2A", "LODS/LODSB/LODSW/LODSD/LODSQ", {"16":"legal","32":"legal","64":"legal"}, ["lodsb"]),
	"P5M-6f7740fef123d520": ("LODS", "m16", "AD", "3-567", "2A", "LODS/LODSB/LODSW/LODSD/LODSQ", {"16":"legal","32":"legal","64":"legal"}, ["lodsw"]),
	"P5M-f4b7cf13d8db25d0": ("LODS", "m32", "AD", "3-567", "2A", "LODS/LODSB/LODSW/LODSD/LODSQ", {"16":"legal","32":"legal","64":"legal"}, ["lodsd"]),
	"P5M-f483c69ad83c8045": ("LODS", "m64", "REX.W + AD", "3-567", "2A", "LODS/LODSB/LODSW/LODSD/LODSQ", {"16":"illegal","32":"illegal","64":"legal"}, ["lodsq"]),
	"P5M-39a095f39dd4d097": ("MOVS", "m8, m8", "A4", "4-113", "2B", "MOVS/MOVSB/MOVSW/MOVSD/MOVSQ", {"16":"legal","32":"legal","64":"legal"}, ["movsb"]),
	"P5M-962844b5a6f1efb0": ("MOVS", "m16, m16", "A5", "4-113", "2B", "MOVS/MOVSB/MOVSW/MOVSD/MOVSQ", {"16":"legal","32":"legal","64":"legal"}, ["movsw"]),
	"P5M-9313eae502948972": ("MOVS", "m32, m32", "A5", "4-113", "2B", "MOVS/MOVSB/MOVSW/MOVSD/MOVSQ", {"16":"legal","32":"legal","64":"legal"}, ["movsd"]),
	"P5M-380e2db4672461ad": ("MOVS", "m64, m64", "REX.W + A5", "4-113", "2B", "MOVS/MOVSB/MOVSW/MOVSD/MOVSQ", {"16":"illegal","32":"illegal","64":"legal"}, ["movsq"]),
	"P5M-ec964a5e479eaf02": ("SCAS", "m8", "AE", "4-616", "2B", "SCAS/SCASB/SCASW/SCASD", {"16":"legal","32":"legal","64":"legal"}, ["scasb"]),
	"P5M-12a8693729d1c6db": ("SCAS", "m16", "AF", "4-616", "2B", "SCAS/SCASB/SCASW/SCASD", {"16":"legal","32":"legal","64":"legal"}, ["scasw"]),
	"P5M-a89370dded4ddfa0": ("SCAS", "m32", "AF", "4-616", "2B", "SCAS/SCASB/SCASD", {"16":"legal","32":"legal","64":"legal"}, ["scasd"]),
	"P5M-6df2ad24eb369827": ("SCAS", "m64", "REX.W + AF", "4-616", "2B", "SCAS/SCASB/SCASD", {"16":"illegal","32":"illegal","64":"legal"}, ["scasq"]),
}
ledger["reviews"] = [review for review in ledger["reviews"] if review["requirement_id"] not in selected]
for rid, (entry, signature, encoding, page, volume, title, mode_values, aliases) in selected.items():
	row = next(item for item in requirements if item["id"] == rid)
	citation = {"manual":"intel-sdm-325462-093","volume":volume,"section":f"Volume {volume} Instruction Reference","printed_page":page}
	loc = row["requirement_metadata"]["manual_locator"]
	evidence_loc = {key: loc[key] for key in ("manual", "volume", "section", "instruction_entry", "printed_page")}
	mode_notes = {
	   "16": "Compat/Leg Mode is Valid; Vol. 1 section 3.7.4.1 defines compatibility-mode execution using 16-/32-bit legacy protected-mode semantics." if mode_values["16"]=="legal" else "Compat/Leg Mode is N.E.",
	   "32": "Compat/Leg Mode is Valid." if mode_values["32"]=="legal" else "Compat/Leg Mode is N.E.",
	   "64": "64-Bit Mode is Valid." if mode_values["64"]=="legal" else "64-Bit Mode is N.E.",
	}
	ledger["reviews"].append({
	  "requirement_id":rid,"review_type":"independent-primary-manual-audit","reviewer":"GitHub Copilot (automated primary-manual review)","reviewed_at":"2027-01-08",
	  "evidence_note":f"Audited exact Intel {entry} {signature} row; suffixed mnemonic spellings are separately listed aliases, while byte/word/dword/qword encodings remain distinct.",
	  "primary_manual_evidence_locator":evidence_loc,
	  "verified_values":{
		"manual_locator":{**loc,"status":"locator recorded; independent citation audit pending"},
		"operand_signature":signature,"encoding_variant":encoding,
		"mode_legality":{"values":mode_values,"resolution":"confirmed","evidence":{k:mode_notes[k] for k in mode_values}},
		"earliest_generation":{"value":None,"resolution":"not-specified-in-primary-manual","search_scope":[f"Intel SDM 325462-093 Vol. {volume} {entry} instruction entry, printed p. {page}","Intel SDM 325462-093 Vol. 1 §3.7.4.1 and legacy instruction-set references"]},
		"required_feature":{"value":None,"resolution":"no-additional-feature"},
		"aliases":{"values":aliases,"resolution":"confirmed"}},
	  "field_evidence":{
		"operand_signature":{**citation,"note":f"The instruction table lists {entry} {signature} as a distinct explicit-operand row."},
		"encoding_variant":{**citation,"note":f"The exact {signature} row specifies {encoding}."},
		"mode_legality":{k:{**citation,"note":mode_notes[k]} for k in mode_values},
		"earliest_generation":{"manual":"intel-sdm-325462-093","volume":"1","section":"Instruction set and cited string-instruction entry","printed_page":page,"note":"The instruction entry does not state first processor generation; the scoped manual search did not establish one for this exact form."},
		"required_feature":{**citation,"note":"The row does not specify an additional CPUID feature requirement."},
		"aliases":{**citation,"note":f"The manual lists {', '.join(aliases).upper()} as the matching suffixed mnemonic for this operand width."}}})
ledger_path.write_text(json.dumps(ledger,indent=2,ensure_ascii=False)+"\n",encoding="utf-8")
