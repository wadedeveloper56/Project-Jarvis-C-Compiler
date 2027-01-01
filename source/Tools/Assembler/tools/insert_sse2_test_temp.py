from pathlib import Path
p = Path(__file__).resolve().parents[1] / "AssemblerTest" / "Phase3Tests.cpp"
s = p.read_text(encoding="utf-8")
marker = "\t\tTEST_METHOD(EncoderEmitsLahfAndSahfInAllExecutionModes)"
if "EncoderEmitsSse2PackedIntegerXmmFormsInAllExecutionModes" in s:
	raise SystemExit("test already present")
test = '''\t\tTEST_METHOD(EncoderEmitsSse2PackedIntegerXmmFormsInAllExecutionModes)
\t\t{
\t\t\tconst std::array<std::pair<std::string_view, std::uint8_t>, 6> forms{{
\t\t\t\t{ "paddd", 0xfe }, { "paddw", 0xfd }, { "pcmpeqd", 0x76 },
\t\t\t\t{ "pcmpgtd", 0x66 }, { "pmuludq", 0xf4 }, { "psubd", 0xfa }
\t\t\t}};
\t\t\tfor (const std::uint8_t bitness : { std::uint8_t{ 16 }, std::uint8_t{ 32 }, std::uint8_t{ 64 } })
\t\t\t{
\t\t\t\tDiagnosticEngine diagnostics;
\t\t\t\tEncoder encoder({ bitness }, diagnostics);
\t\t\t\tconst auto memory_operand = bitness == 16 ? "xmm0, OWORD PTR [bx]" :
\t\t\t\t\tbitness == 32 ? "xmm0, OWORD PTR [eax]" : "xmm0, OWORD PTR [rax]";
\t\t\t\tconst auto memory_modrm = bitness == 16 ? std::uint8_t{ 0x07 } : std::uint8_t{ 0x00 };
\t\t\t\tfor (const auto& [mnemonic, opcode] : forms)
\t\t\t\t{
\t\t\t\t\tfor (const auto& [operands, modrm] : std::array<std::pair<std::string_view, std::uint8_t>, 2>{{
\t\t\t\t\t\t{ "xmm0, xmm1", 0xc1 }, { memory_operand, memory_modrm }
\t\t\t\t\t}})
\t\t\t\t\t{
\t\t\t\t\t\tAstNode instruction{ AstKind::Instruction, {}, std::string(mnemonic), std::string(operands) };
\t\t\t\t\t\tstd::vector<std::uint8_t> bytes;
\t\t\t\t\t\tAssert::IsTrue(encoder.encode_instruction(instruction, bytes));
\t\t\t\t\t\tAssert::IsTrue((bytes == std::vector<std::uint8_t>{ 0x66, 0x0f, opcode, modrm }));
\t\t\t\t\t}
\t\t\t\t}
\t\t\t\tAssert::IsFalse(diagnostics.has_errors());
\t\t\t}
\t\t}

'''
if s.count(marker) != 1:
	raise SystemExit(f"marker occurrences: {s.count(marker)}")
p.write_text(s.replace(marker, test + marker), encoding="utf-8", newline="")
print("Inserted SSE2 test method")
