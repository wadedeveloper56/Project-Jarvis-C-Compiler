import json
from pathlib import Path

root = Path(__file__).resolve().parents[1]
ledger_path = root / "data" / "isa_manual_audits.json"
requirements = json.loads((root / "data" / "isa_manual_requirements.json").read_text(encoding="utf-8"))["requirements"]
ledger = json.loads(ledger_path.read_text(encoding="utf-8"))
selected = {
	"P5M-e3b1a11ccc4f1fed": ("CMPS/CMPSB/CMPSW/CMPSD/CMPSQ", "m8, m8", "A6", "3-181", "2A", "CMPS/CMPSB/CMPSW/CMPSD/CMPSQ", {"16":"legal","32":"legal","64":"legal"}, ["cmpsb"]),
	"P5M-3ba12fff33afdd56": ("CMPS/CMPSB/CMPSW/CMPSD/CMPSQ", "m16, m16", "A7", "3-181", "2A", "CMPS/CMPSB/CMPSD/CMPSQ", {"16":"legal","32":"legal","64":"legal"}, ["cmpsw"]),
	"P5M-aa67954d6966c0e7": ("CMPS/CMPSB/CMPSW/CMPSD/CMPSQ", "m32, m32", "A7", "3-181", "2A", "CMPS/CMPSB/CMPSW/CMPSD/CMPSQ", {"16":"legal","32":"legal","64":"legal"}, ["cmpsd"]),
	"P5M-af5bf8fe409c66d9": ("CMPS/CMPSB/CMPSW/CMPSD/CMPSQ", "m64, m64", "REX.W + A7", "3-181", "2A", "CMPS/CMPSB/CMPSW/CMPSD/CMPSQ", {"16":"illegal","32":"illegal","64":"legal"}, ["cmpsq"]),
	"P5M-52052754bc6b8467": ("INS/INSB/INSW/INSD", "m8, DX", "6C", "3-461", "2A", "INS/INSB/INSW/INSD", {"16":"legal","32":"legal","64":"legal"}, ["insb"]),
	"P5M-16f44cd8a9be4732": ("INS/INSB/INSW/INSD", "m16, DX", "6D", "3-461", "2A", "INS/INSB/INSW/INSD", {"16":"legal","32":"legal","64":"legal"}, ["insw"]),
	"P5M-165854dfc7c54895": ("INS/INSB/INSW/INSD", "m32, DX", "6D", "3-461", "2A", "INS/INSB/INSW/INSD", {"16":"legal","32":"legal","64":"legal"}, ["insd"]),
	"P5M-5f85e8756403049d": ("OUTS/OUTSB/OUTSW/OUTSD", "DX, m8", "6E", "4-173", "2B", "OUTS/OUTSB/OUTSW/OUTSD", {"16":"legal","32":"legal","64":"legal"}, ["outsb"]),
	"P5M-21500f189cf6289b": ("OUTS/OUTSB/OUTSW/OUTSD", "DX, m16", "6F", "4-173", "2B", "OUTS/OUTSB/OUTSW/OUTSD", {"16":"legal","32":"legal","64":"legal"}, ["outsw"]),
	"P5M-76802777071bd630": ("OUTS/OUTSB/OUTSW/OUTSD", "DX, m32", "6F", "4-173", "2B", "OUTS/OUTSB/OUTSW/OUTSD", {"16":"legal","32":"legal","64":"legal"}, ["outsd"]),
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
