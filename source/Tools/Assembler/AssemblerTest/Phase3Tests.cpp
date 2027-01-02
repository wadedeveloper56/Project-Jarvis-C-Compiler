#include "pch.h"
#include "CppUnitTest.h"

#include "lexer.hpp"
#include "encoder.hpp"
#include "assembler.hpp"
#include "parser.hpp"
#include "preprocessor.hpp"
#include "omf_emitter.hpp"
#include "coff_emitter.hpp"
#include "map_emitter.hpp"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;
using namespace assemblerlib;

namespace JWasm2Test
{
	TEST_CLASS(Phase3Tests)
	{
	public:
		TEST_METHOD(MapEmitterSortsSectionsAndPublicSymbolsDeterministically)
		{
			AssemblyResult module;
			module.sections.push_back({ "ZETA", {}, { 0x90, 0xC3 }, 2 });
			module.sections.push_back({ "ALPHA", {}, { 0xCC }, 1 });
			Symbol zeta{ "Z_ENTRY", SymbolKind::Label, "ZETA", 0, 0, {} };
			zeta.binding = SymbolBinding::Public;
			Symbol alpha{ "A_ENTRY", SymbolKind::Label, "ALPHA", 0, 0, {} };
			alpha.binding = SymbolBinding::Public;
			Symbol local{ "LOCAL", SymbolKind::Label, "ZETA", 1, 0, {} };
			module.symbol_records = { zeta, alpha, local };
			DiagnosticEngine diagnostics;
			std::string map;

			Assert::IsTrue(emit_map(module, "unit.asm", map, diagnostics));
			Assert::IsFalse(diagnostics.has_errors());
			Assert::IsTrue(map.find("Assembler section-relative map") < map.find("Sections (name-sorted)"));
			Assert::IsTrue(map.find("ALPHA") < map.find("ZETA"));
			Assert::IsTrue(map.find("A_ENTRY") < map.find("Z_ENTRY"));
			Assert::IsTrue(map.find("Public symbols (section/offset-sorted)") != std::string::npos);
			Assert::IsTrue(map.find("Addresses are section-relative offsets; load addresses and RVAs are unavailable before linking.") != std::string::npos);
			Assert::IsTrue(map.find("LOCAL") == std::string::npos);
		}

		TEST_METHOD(EncoderEmitsMovapsLoadAndStoreFormsInAllExecutionModes)
		{
			for (const std::uint8_t bitness : { std::uint8_t{ 16 }, std::uint8_t{ 32 }, std::uint8_t{ 64 } })
			{
				DiagnosticEngine diagnostics;
				Encoder encoder({ bitness }, diagnostics);
				const auto source_memory = bitness == 16 ? "xmm0, OWORD PTR [bx]" :
					bitness == 32 ? "xmm0, OWORD PTR [eax]" : "xmm0, OWORD PTR [rax]";
				const auto destination_memory = bitness == 16 ? "OWORD PTR [bx], xmm0" :
					bitness == 32 ? "OWORD PTR [eax], xmm0" : "OWORD PTR [rax], xmm0";
				const std::vector<std::uint8_t> load_memory = bitness == 16 ?
					std::vector<std::uint8_t>{ 0x0f, 0x28, 0x07 } : std::vector<std::uint8_t>{ 0x0f, 0x28, 0x00 };
				const std::vector<std::uint8_t> store_memory = bitness == 16 ?
					std::vector<std::uint8_t>{ 0x0f, 0x29, 0x07 } : std::vector<std::uint8_t>{ 0x0f, 0x29, 0x00 };
				for (const auto& [operands, expected] : std::array<std::pair<std::string_view, std::vector<std::uint8_t>>, 2>{{
					{ source_memory, load_memory }, { destination_memory, store_memory }
				}})
				{
					AstNode instruction{ AstKind::Instruction, {}, "movaps", std::string(operands) };
					std::vector<std::uint8_t> bytes;
					Assert::IsTrue(encoder.encode_instruction(instruction, bytes));
					Assert::IsTrue(bytes == expected);
				}
				Assert::IsFalse(diagnostics.has_errors());
			}
		}

		TEST_METHOD(CoffEmitterWritesSectionDefinitionAuxiliaryRecords)
		{
			ObjectModule module;
			module.bitness = 32;
			ObjectSection code{ ".text", {}, { 0x90, 0xC3 }, 2 };
			code.class_name = "CODE";
			ObjectSection data{ ".data", {}, { 1, 2, 3 }, 3 };
			data.class_name = "DATA";
			module.sections = { code, data };
			Symbol local{ "LOCAL", SymbolKind::Label, ".text", 0, 0, {} };
			module.symbol_records.push_back(local);
			DiagnosticEngine diagnostics;
			std::vector<std::uint8_t> object;

			Assert::IsTrue(emit_coff(module, object, diagnostics));
			const auto symbol_table = static_cast<std::size_t>(object[8]) |
				(static_cast<std::size_t>(object[9]) << 8) | (static_cast<std::size_t>(object[10]) << 16) |
				(static_cast<std::size_t>(object[11]) << 24);
			const auto symbol_count = static_cast<std::uint32_t>(object[12]) |
				(static_cast<std::uint32_t>(object[13]) << 8) | (static_cast<std::uint32_t>(object[14]) << 16) |
				(static_cast<std::uint32_t>(object[15]) << 24);
			Assert::AreEqual(std::uint32_t(5), symbol_count);
			const auto first_section_symbol = symbol_table + 18;
			Assert::AreEqual(std::uint8_t(3), object[first_section_symbol + 16]);
			Assert::AreEqual(std::uint8_t(1), object[first_section_symbol + 17]);
			const auto first_auxiliary = first_section_symbol + 18;
			Assert::AreEqual(std::uint32_t(2), static_cast<std::uint32_t>(object[first_auxiliary]) |
				(static_cast<std::uint32_t>(object[first_auxiliary + 1]) << 8) |
				(static_cast<std::uint32_t>(object[first_auxiliary + 2]) << 16) |
				(static_cast<std::uint32_t>(object[first_auxiliary + 3]) << 24));
			const auto second_section_symbol = first_auxiliary + 18;
			Assert::AreEqual(std::uint8_t(3), object[second_section_symbol + 16]);
			Assert::AreEqual(std::uint8_t(1), object[second_section_symbol + 17]);
			Assert::AreEqual(std::uint8_t(2), object[second_section_symbol + 30]);
			Assert::AreEqual(std::uint32_t(3), static_cast<std::uint32_t>(object[second_section_symbol + 18]) |
				(static_cast<std::uint32_t>(object[second_section_symbol + 19]) << 8) |
				(static_cast<std::uint32_t>(object[second_section_symbol + 20]) << 16) |
				(static_cast<std::uint32_t>(object[second_section_symbol + 21]) << 24));
		}

		TEST_METHOD(CoffEmitterRelocationCanTargetSectionSymbol)
		{
			ObjectModule module;
			module.bitness = 32;
			module.sections.push_back({ ".text", {}, { 0x90 }, 1 });
			module.sections.push_back({ ".data", {}, { 0, 0, 0, 0 }, 4 });
			module.symbol_records.push_back({ "LOCAL", SymbolKind::Label, ".text", 0, 0, {} });
			module.relocations.push_back({ 1, 0, RelocationKind::Absolute32, 4, 0, ".text", 0, {} });
			DiagnosticEngine diagnostics;
			std::vector<std::uint8_t> object;

			Assert::IsTrue(emit_coff(module, object, diagnostics));
			const auto relocation_table = static_cast<std::size_t>(object[20 + 40 + 24]) |
				(static_cast<std::size_t>(object[20 + 40 + 25]) << 8) |
				(static_cast<std::size_t>(object[20 + 40 + 26]) << 16) |
				(static_cast<std::size_t>(object[20 + 40 + 27]) << 24);
			const auto symbol_index = static_cast<std::uint32_t>(object[relocation_table + 4]) |
				(static_cast<std::uint32_t>(object[relocation_table + 5]) << 8) |
				(static_cast<std::uint32_t>(object[relocation_table + 6]) << 16) |
				(static_cast<std::uint32_t>(object[relocation_table + 7]) << 24);
			Assert::AreEqual(std::uint32_t(1), symbol_index);
		}

		TEST_METHOD(AssemblerRejectsCOFFDataFixupsWithMultipleSymbols)
		{
			for (const auto bitness : { std::uint8_t(32), std::uint8_t(64) })
			{
				DiagnosticEngine diagnostics;
				Parser parser({ bitness }, diagnostics);
				const auto parsed = parser.parse("FIRST:\nDD FIRST+SECOND\nSECOND:\nDD 0\n");
				Assembler assembler({ bitness, false, true }, diagnostics);
				const auto module = assembler.assemble(parsed);
				Assert::IsTrue(diagnostics.has_errors());
				Assert::IsTrue(module.sections.empty());
			}
		}

		TEST_METHOD(AssemblerTracksAmd64FrameUnwindMetadata)
		{
			DiagnosticEngine diagnostics;
			Parser parser({ 64 }, diagnostics);
			const auto parsed = parser.parse(
				"start PROC PUBLIC FRAME\npush rbx\n.pushreg rbx\nsub rsp, 40\n.allocstack 40\n.endprolog\nret\nstart ENDP\n");
			Assembler assembler({ 64, false, true }, diagnostics);
			const auto result = assembler.assemble(parsed);
			Assert::IsFalse(diagnostics.has_errors());
			Assert::AreEqual(std::size_t(1), result.unwind_procedures.size());
			Assert::AreEqual(std::string("START"), result.unwind_procedures[0].name);
			Assert::AreEqual(std::uint8_t(5), result.unwind_procedures[0].prologue_size);
			Assert::AreEqual(std::size_t(2), result.unwind_procedures[0].codes.size());
			Assert::IsTrue(result.unwind_procedures[0].codes[0].operation == 0);
			Assert::IsTrue(result.unwind_procedures[0].codes[1].operation == 2);
			const auto entry = std::find_if(result.symbol_records.begin(), result.symbol_records.end(),
				[](const Symbol& symbol) { return symbol.name == "START"; });
			Assert::IsTrue(entry != result.symbol_records.end());
			Assert::IsTrue(entry->binding == SymbolBinding::Public);

			std::vector<std::uint8_t> object;
			Assert::IsTrue(emit_coff(result, object, diagnostics));
			Assert::IsFalse(diagnostics.has_errors());
			const auto pdata = std::search(object.begin(), object.end(), ".pdata", ".pdata" + 6);
			const auto xdata = std::search(object.begin(), object.end(), ".xdata", ".xdata" + 6);
			Assert::IsTrue(pdata != object.end());
			Assert::IsTrue(xdata != object.end());
			const auto pdata_header = static_cast<std::size_t>(std::distance(object.begin(), pdata));
			const auto pdata_relocations = static_cast<std::size_t>(object[pdata_header + 24]) |
				(static_cast<std::size_t>(object[pdata_header + 25]) << 8) |
				(static_cast<std::size_t>(object[pdata_header + 26]) << 16) |
				(static_cast<std::size_t>(object[pdata_header + 27]) << 24);
			Assert::AreEqual(std::uint16_t(3), static_cast<std::uint16_t>(object[pdata_header + 32] |
				(static_cast<std::uint16_t>(object[pdata_header + 33]) << 8)));
			for (std::size_t index = 0; index < 3; ++index)
			{
				const auto relocation = pdata_relocations + index * 10;
				const auto offset = static_cast<std::uint32_t>(object[relocation]) |
					(static_cast<std::uint32_t>(object[relocation + 1]) << 8) |
					(static_cast<std::uint32_t>(object[relocation + 2]) << 16) |
					(static_cast<std::uint32_t>(object[relocation + 3]) << 24);
				const auto type = static_cast<std::uint16_t>(object[relocation + 8] |
					(static_cast<std::uint16_t>(object[relocation + 9]) << 8));
				Assert::AreEqual(static_cast<std::uint32_t>(index * 4), offset);
				Assert::AreEqual(std::uint16_t(3), type);
			}
			const auto xdata_raw = static_cast<std::size_t>(*(xdata + 20)) |
				(static_cast<std::size_t>(*(xdata + 21)) << 8) |
				(static_cast<std::size_t>(*(xdata + 22)) << 16) |
				(static_cast<std::size_t>(*(xdata + 23)) << 24);
			Assert::AreEqual(std::uint8_t(1), object[xdata_raw]);
			Assert::AreEqual(std::uint8_t(5), object[xdata_raw + 1]);
			Assert::AreEqual(std::uint8_t(2), object[xdata_raw + 2]);
			Assert::AreEqual(std::uint8_t(0), object[xdata_raw + 3]);
			Assert::AreEqual(std::uint8_t(5), object[xdata_raw + 4]);
			Assert::AreEqual(std::uint8_t(0x42), object[xdata_raw + 5]);
			Assert::AreEqual(std::uint8_t(1), object[xdata_raw + 6]);
			Assert::AreEqual(std::uint8_t(0x30), object[xdata_raw + 7]);
		}

		TEST_METHOD(AssemblerRejectsMismatchedFrameUnwindDirectives)
		{
			DiagnosticEngine diagnostics;
			Parser parser({ 64 }, diagnostics);
			const auto parsed = parser.parse("start PROC FRAME\npush rbx\n.pushreg r12\n.endprolog\nret\nstart ENDP\n");
			Assembler assembler({ 64, false, true }, diagnostics);
			const auto result = assembler.assemble(parsed);
			Assert::IsTrue(diagnostics.has_errors());
			Assert::IsTrue(result.sections.empty());
		}

		TEST_METHOD(AssemblerEncodesLargeAllocationAndFrameRegisterUnwindInfo)
		{
			DiagnosticEngine diagnostics;
			Parser parser({ 64 }, diagnostics);
			const auto parsed = parser.parse(
				"start PROC FRAME\npush rbp\n.pushreg rbp\nlea rbp, [rsp+32]\n.setframe rbp, 32\n"
				"sub rsp, 136\n.allocstack 136\n.endprolog\nret\nstart ENDP\n");
			Assembler assembler({ 64, false, true }, diagnostics);
			const auto result = assembler.assemble(parsed);
			Assert::IsFalse(diagnostics.has_errors());
			Assert::AreEqual(std::uint8_t(5), result.unwind_procedures[0].frame_register);
			Assert::AreEqual(std::uint8_t(2), result.unwind_procedures[0].frame_offset);
			Assert::AreEqual(std::size_t(3), result.unwind_procedures[0].codes.size());
			Assert::AreEqual(std::uint8_t(1), result.unwind_procedures[0].codes[2].operation);
			Assert::AreEqual(std::uint8_t(1), result.unwind_procedures[0].codes[2].extra_slots);
			Assert::AreEqual(std::uint32_t(17), result.unwind_procedures[0].codes[2].extra);
		}

		TEST_METHOD(CoffEmitterRejectsInvalidAmd64UnwindRegisterMetadata)
		{
			ObjectModule module;
			module.bitness = 64;
			ObjectSection code{ ".text", {}, { 0x90, 0xC3 }, 2 };
			code.alignment = 16;
			code.class_name = "CODE";
			module.sections.push_back(std::move(code));
			UnwindProcedure procedure;
			procedure.name = "ENTRY";
			procedure.section = ".text";
			procedure.begin_offset = 0;
			procedure.end_offset = 2;
			procedure.prologue_size = 1;
			procedure.codes.push_back({ 1, 0, 4, 0, 0 });
			module.unwind_procedures.push_back(std::move(procedure));
			DiagnosticEngine diagnostics;
			std::vector<std::uint8_t> output{ 0xAA };

			Assert::IsFalse(emit_coff(module, output, diagnostics));
			Assert::IsTrue(diagnostics.has_errors());
			Assert::AreEqual(std::size_t(1), output.size());
			Assert::AreEqual(std::uint8_t(0xAA), output[0]);
		}

		TEST_METHOD(AssemblerRejectsUnannotatedFramePrologueInstruction)
		{
			DiagnosticEngine diagnostics;
			Parser parser({ 64 }, diagnostics);
			const auto parsed = parser.parse("start PROC FRAME\npush rbx\n.endprolog\nret\nstart ENDP\n");
			Assembler assembler({ 64, false, true }, diagnostics);
			const auto result = assembler.assemble(parsed);
			Assert::IsTrue(diagnostics.has_errors());
			Assert::IsTrue(result.sections.empty());
		}

		TEST_METHOD(OmfEmitterWritesSegmentAlignmentAndClassMetadata)
		{
			ObjectModule module;
			module.bitness = 16;
			ObjectSection section{ "DATASEG", {}, {}, 8 };
			section.alignment = 16;
			section.class_name = "DATA";
			section.uninitialized_size = 8;
			module.sections.push_back(section);
			DiagnosticEngine diagnostics;
			std::vector<std::uint8_t> object;

			Assert::IsTrue(emit_omf(module, object, diagnostics));
			const auto segdef = std::find(object.begin(), object.end(), std::uint8_t(0x98));
			Assert::IsTrue(segdef != object.end());
			const auto payload = static_cast<std::size_t>(std::distance(object.begin(), segdef)) + 3;
			Assert::AreEqual(std::uint8_t(0x68), object[payload]);
			Assert::AreEqual(std::uint8_t(8), object[payload + 1]);
			Assert::AreEqual(std::uint8_t(0), object[payload + 2]);
			Assert::AreEqual(std::uint8_t(3), object[payload + 4]);
			Assert::IsTrue(std::find(object.begin(), object.end(), std::uint8_t(0xA0)) == object.end());
		}

		TEST_METHOD(AssemblerTracksSegmentMetadataAndVirtualReservations)
		{
			DiagnosticEngine diagnostics;
			Parser parser({ 32 }, diagnostics);
			const auto parsed = parser.parse("DATASEG SEGMENT PARA PUBLIC 'DATA'\nBUFFER RESB 8\nDATASEG ENDS\n");
			AssemblerOptions options{ 32, false, true };
			Assembler assembler(options, diagnostics);
			const auto result = assembler.assemble(parsed);

			Assert::IsFalse(diagnostics.has_errors());
			Assert::AreEqual(std::size_t(1), result.sections.size());
			Assert::AreEqual(std::uint64_t(8), result.sections[0].size);
			Assert::AreEqual(std::uint64_t(8), result.sections[0].uninitialized_size);
			Assert::AreEqual(std::uint32_t(16), result.sections[0].alignment);
			Assert::AreEqual(std::string("DATA"), result.sections[0].class_name);
			Assert::IsTrue(result.sections[0].bytes.empty());

			DiagnosticEngine flat_diagnostics;
			Parser flat_parser({ 32 }, flat_diagnostics);
			Assembler flat_assembler({ 32, true, false }, flat_diagnostics);
			const auto flat = flat_assembler.assemble(flat_parser.parse("BUFFER RESW 3\n"));
			Assert::IsFalse(flat_diagnostics.has_errors());
			Assert::IsTrue((flat.bytes == std::vector<std::uint8_t>{ 0, 0, 0, 0, 0, 0 }));
		}

		TEST_METHOD(AssemblerRejectsMixedInitializedAndUninitializedObjectSections)
		{
			DiagnosticEngine diagnostics;
			Parser parser({ 32 }, diagnostics);
			Assembler assembler({ 32, false, true }, diagnostics);
			const auto result = assembler.assemble(parser.parse("DATASEG SEGMENT\ndb 1\nBUFFER RESB 2\nDATASEG ENDS\n"));
			Assert::IsTrue(diagnostics.has_errors());
			Assert::IsTrue(result.sections.empty());
			Assert::IsTrue(diagnostics.diagnostics().back().code == DiagCode::UnsupportedConstruct);
		}

		TEST_METHOD(AssemblerReportsStableDiagnosticsForDeferredPhase6Constructs)
		{
			const std::vector<std::pair<std::string, std::string>> cases{
				{ "start PROC\nstart ENDP\n", "procedure layout without FRAME remains unsupported" },
				{ "foo PROTO arg:DWORD\n", "construct is not supported by Phase 6 layout" },
				{ "INVOKE foo, 1\n", "construct is not supported by Phase 6 layout" },
				{ "Thing STRUCT\nvalue DD ?\nThing ENDS\n", "construct is not supported by Phase 6 layout" },
				{ "Flags RECORD low:1\n", "construct is not supported by Phase 6 layout" },
				{ "DWORDPTR TYPEDEF PTR DWORD\n", "construct is not supported by Phase 6 layout" }
			};

			for (const auto& [source, expected_message] : cases)
			{
				DiagnosticEngine diagnostics;
				Parser parser({ 64 }, diagnostics);
				const auto parsed = parser.parse(source, "phase6-deferred.asm");
				Assert::IsFalse(diagnostics.has_errors());
				Assembler assembler({ 64, false, true }, diagnostics);
				const auto result = assembler.assemble(parsed);
				Assert::IsTrue(diagnostics.has_errors());
				Assert::IsTrue(result.sections.empty());
				Assert::IsTrue(diagnostics.diagnostics().back().code == DiagCode::UnsupportedConstruct);
				Assert::AreEqual(expected_message, diagnostics.diagnostics().back().message);
				Assert::AreEqual(std::string("phase6-deferred.asm"), diagnostics.diagnostics().back().location.file);
			}
		}

		TEST_METHOD(CoffEmitterWritesSectionAlignmentAndBssVirtualSize)
		{
			ObjectModule module;
			module.bitness = 32;
			ObjectSection text{ ".text", {}, { 0x90 }, 1 };
			text.alignment = 16;
			module.sections.push_back(text);
			ObjectSection bss{ ".bss", {}, {}, 32 };
			bss.uninitialized_size = 32;
			bss.alignment = 16;
			module.sections.push_back(bss);
			DiagnosticEngine diagnostics;
			std::vector<std::uint8_t> object;

			Assert::IsTrue(emit_coff(module, object, diagnostics));
			const auto text_characteristics = static_cast<std::uint32_t>(object[56]) |
				(static_cast<std::uint32_t>(object[57]) << 8) | (static_cast<std::uint32_t>(object[58]) << 16) |
				(static_cast<std::uint32_t>(object[59]) << 24);
			const auto bss_header = std::size_t(60);
			const auto bss_virtual_size = static_cast<std::uint32_t>(object[bss_header + 8]) |
				(static_cast<std::uint32_t>(object[bss_header + 9]) << 8) |
				(static_cast<std::uint32_t>(object[bss_header + 10]) << 16) |
				(static_cast<std::uint32_t>(object[bss_header + 11]) << 24);
			const auto bss_raw_size = static_cast<std::uint32_t>(object[bss_header + 16]) |
				(static_cast<std::uint32_t>(object[bss_header + 17]) << 8) |
				(static_cast<std::uint32_t>(object[bss_header + 18]) << 16) |
				(static_cast<std::uint32_t>(object[bss_header + 19]) << 24);
			const auto bss_characteristics = static_cast<std::uint32_t>(object[bss_header + 36]) |
				(static_cast<std::uint32_t>(object[bss_header + 37]) << 8) | (static_cast<std::uint32_t>(object[bss_header + 38]) << 16) |
				(static_cast<std::uint32_t>(object[bss_header + 39]) << 24);
			Assert::AreEqual(std::uint32_t(0x00500000), text_characteristics & 0x00F00000);
			Assert::AreEqual(std::uint32_t(32), bss_virtual_size);
			Assert::AreEqual(std::uint32_t(0), bss_raw_size);
			Assert::AreEqual(std::uint32_t(0x00500000), bss_characteristics & 0x00F00000);
			Assert::AreEqual(std::uint32_t(0x00000080), bss_characteristics & 0x00000080);
		}

		TEST_METHOD(CoffEmitterUsesCodeAndConstClassesForSectionCharacteristics)
		{
			ObjectModule module;
			module.bitness = 32;
			ObjectSection code{ "CODESEG", {}, { 0x90 }, 1 };
			code.class_name = "CODE";
			ObjectSection constants{ "CONSTSEG", {}, { 0x01 }, 1 };
			constants.class_name = "CONST";
			module.sections = { code, constants };
			DiagnosticEngine diagnostics;
			std::vector<std::uint8_t> object;

			Assert::IsTrue(emit_coff(module, object, diagnostics));
			const auto characteristics = [&](std::size_t section_index)
			{
				const auto offset = 20 + section_index * 40 + 36;
				return static_cast<std::uint32_t>(object[offset]) |
					(static_cast<std::uint32_t>(object[offset + 1]) << 8) |
					(static_cast<std::uint32_t>(object[offset + 2]) << 16) |
					(static_cast<std::uint32_t>(object[offset + 3]) << 24);
			};
			const auto code_flags = characteristics(0);
			const auto const_flags = characteristics(1);
			Assert::AreEqual(std::uint32_t(0x00000020), code_flags & 0x00000020);
			Assert::AreEqual(std::uint32_t(0x20000000), code_flags & 0x20000000);
			Assert::AreEqual(std::uint32_t(0x00000040), const_flags & 0x00000040);
			Assert::AreEqual(std::uint32_t(0), const_flags & 0x80000000);
		}

		TEST_METHOD(MapEmitterIncludesEntryAndSectionMetadata)
		{
			AssemblyResult module;
			ObjectSection section{ "CODE", {}, { 0x90 }, 1 };
			section.alignment = 16;
			section.class_name = "CODECLASS";
			module.sections.push_back(section);
			Symbol entry{ "ENTRY", SymbolKind::Label, "CODE", 0, 0, {} };
			entry.binding = SymbolBinding::Public;
			module.symbol_records.push_back(entry);
			module.start_address_symbol = "ENTRY";
			DiagnosticEngine diagnostics;
			std::string map;

			Assert::IsTrue(emit_map(module, "unit.asm", map, diagnostics));
			Assert::IsTrue(map.find("Entry point: ENTRY (CODE:00000000)") != std::string::npos);
			Assert::IsTrue(map.find("CODECLASS") != std::string::npos);
			Assert::IsTrue(map.find("16") != std::string::npos);
		}

		TEST_METHOD(CoffEmitterWritesAmd64Absolute64FixupsForSymbolicQwords)
		{
			DiagnosticEngine diagnostics;
			Parser parser({ 64 }, diagnostics);
			const auto parsed = parser.parse("EXTERN IMPORTED:QWORD\nDQ IMPORTED-7\n");
			Assembler assembler({ 64, false, true }, diagnostics);
			const auto module = assembler.assemble(parsed);
			Assert::IsFalse(diagnostics.has_errors());
			Assert::AreEqual(std::size_t(1), module.relocations.size());
			Assert::IsTrue(module.relocations[0].kind == RelocationKind::Absolute64);
			Assert::AreEqual(std::uint8_t(8), module.relocations[0].width);
			Assert::AreEqual(std::int64_t(-7), module.relocations[0].addend);

			std::vector<std::uint8_t> object;
			Assert::IsTrue(emit_coff(module, object, diagnostics));
			const auto raw_offset = static_cast<std::size_t>(object[40]) |
				(static_cast<std::size_t>(object[41]) << 8) |
				(static_cast<std::size_t>(object[42]) << 16) |
				(static_cast<std::size_t>(object[43]) << 24);
			const auto reloc_offset = static_cast<std::size_t>(object[44]) |
				(static_cast<std::size_t>(object[45]) << 8) |
				(static_cast<std::size_t>(object[46]) << 16) |
				(static_cast<std::size_t>(object[47]) << 24);
			for (std::size_t index = 0; index < 8; ++index)
				Assert::AreEqual(std::uint8_t(index == 0 ? 0xF9 : 0xFF), object[raw_offset + index]);
			Assert::AreEqual(std::uint8_t(0x01), object[reloc_offset + 8]);
			Assert::AreEqual(std::uint8_t(0x00), object[reloc_offset + 9]);
		}

		TEST_METHOD(CoffEmitterWritesAbsolute32FixupsForSymbolicDwords)
		{
			for (const auto bitness : { std::uint8_t(32), std::uint8_t(64) })
			{
				DiagnosticEngine diagnostics;
				Parser parser({ bitness }, diagnostics);
				const auto parsed = parser.parse("BIAS EQU 4\nEXTERN IMPORTED:DWORD\nDD IMPORTED-7+BIAS+2\nDD TARGET+5+BIAS\nTARGET:\nDD 0\n");
				Assembler assembler({ bitness, false, true }, diagnostics);
				const auto module = assembler.assemble(parsed);
				Assert::IsFalse(diagnostics.has_errors());
				Assert::AreEqual(std::size_t(2), module.relocations.size());
				Assert::IsTrue(module.relocations[0].kind == RelocationKind::Absolute32);
				Assert::IsTrue(module.relocations[1].kind == RelocationKind::Absolute32);
				Assert::AreEqual(std::int64_t(-1), module.relocations[0].addend);
				Assert::AreEqual(std::int64_t(9), module.relocations[1].addend);

				std::vector<std::uint8_t> object;
				Assert::IsTrue(emit_coff(module, object, diagnostics));
				const auto raw_offset = static_cast<std::size_t>(object[40]) |
					(static_cast<std::size_t>(object[41]) << 8) |
					(static_cast<std::size_t>(object[42]) << 16) |
					(static_cast<std::size_t>(object[43]) << 24);
				const auto reloc_offset = static_cast<std::size_t>(object[44]) |
					(static_cast<std::size_t>(object[45]) << 8) |
					(static_cast<std::size_t>(object[46]) << 16) |
					(static_cast<std::size_t>(object[47]) << 24);
				Assert::AreEqual(std::uint8_t(0xFF), object[raw_offset]);
				Assert::AreEqual(std::uint8_t(0xFF), object[raw_offset + 1]);
				Assert::AreEqual(std::uint8_t(0xFF), object[raw_offset + 2]);
				Assert::AreEqual(std::uint8_t(0xFF), object[raw_offset + 3]);
				Assert::AreEqual(std::uint8_t(9), object[raw_offset + 4]);
				Assert::AreEqual(std::uint8_t(0), object[raw_offset + 5]);
				Assert::AreEqual(std::uint8_t(0), object[raw_offset + 6]);
				Assert::AreEqual(std::uint8_t(0), object[raw_offset + 7]);
				const auto expected_type = bitness == 32 ? std::uint8_t(0x06) : std::uint8_t(0x02);
				Assert::AreEqual(expected_type, object[reloc_offset + 8]);
				Assert::AreEqual(std::uint8_t(0), object[reloc_offset + 9]);
				Assert::AreEqual(expected_type, object[reloc_offset + 18]);
				Assert::AreEqual(std::uint8_t(0), object[reloc_offset + 19]);
			}
		}

		TEST_METHOD(AssemblerEmits16BitSymbolAddendsAndDataWidthFixups)
		{
			DiagnosticEngine diagnostics;
			Parser parser({ 16 }, diagnostics);
			const auto parsed = parser.parse("BIAS EQU 4\nEXTERN IMPORTED:WORD\nDB LOCAL+1+2-1, IMPORTED-1+BIAS\nDW LOCAL+2, IMPORTED+3\nDD LOCAL-1\nFARPTR LOCAL+BIAS+2\nLOCAL:\nDB 0\n");
			Assembler assembler({ 16, false, true }, diagnostics);
			const auto module = assembler.assemble(parsed);

			Assert::IsFalse(diagnostics.has_errors());
			Assert::AreEqual(std::size_t(6), module.relocations.size());
			Assert::IsTrue(module.relocations[0].kind == RelocationKind::Absolute8);
			Assert::IsTrue(module.relocations[1].kind == RelocationKind::Absolute8);
			Assert::IsTrue(module.relocations[2].kind == RelocationKind::Absolute16);
			Assert::IsTrue(module.relocations[3].kind == RelocationKind::Absolute16);
			Assert::IsTrue(module.relocations[4].kind == RelocationKind::Absolute32);
			Assert::IsTrue(module.relocations[5].kind == RelocationKind::Pointer16_16);
			Assert::AreEqual(std::int64_t(2), module.relocations[0].addend);
			Assert::AreEqual(std::int64_t(3), module.relocations[1].addend);
			Assert::AreEqual(std::int64_t(2), module.relocations[2].addend);
			Assert::AreEqual(std::int64_t(3), module.relocations[3].addend);
			Assert::AreEqual(std::int64_t(-1), module.relocations[4].addend);
			Assert::AreEqual(std::int64_t(6), module.relocations[5].addend);
			std::vector<std::uint8_t> object;
			Assert::IsTrue(emit_omf(module, object, diagnostics));
			Assert::IsFalse(diagnostics.has_errors());
		}

		TEST_METHOD(AssemblerEmits16BitSymbolicMemoryFixups)
		{
			DiagnosticEngine diagnostics;
			Parser parser({ 16 }, diagnostics);
			const auto parsed = parser.parse("EXTERN IMPORTED:WORD\nMOV AX, [TARGET]\nMOV AX, [BX+TARGET+3]\nMOV AX, [BX+IMPORTED-1]\nTARGET:\nDW 0\n");
			Assembler assembler({ 16, false, true }, diagnostics);
			const auto module = assembler.assemble(parsed);

			Assert::IsFalse(diagnostics.has_errors());
			Assert::AreEqual(std::size_t(3), module.relocations.size());
			for (const auto& relocation : module.relocations)
			{
				Assert::IsTrue(relocation.kind == RelocationKind::Absolute16);
				Assert::AreEqual(std::uint8_t(2), relocation.width);
			}
			Assert::AreEqual(std::string("TARGET"), module.relocations[0].target_symbol);
			Assert::AreEqual(std::int64_t(0), module.relocations[0].addend);
			Assert::AreEqual(std::string("TARGET"), module.relocations[1].target_symbol);
			Assert::AreEqual(std::int64_t(3), module.relocations[1].addend);
			Assert::AreEqual(std::string("IMPORTED"), module.relocations[2].target_symbol);
			Assert::AreEqual(std::int64_t(-1), module.relocations[2].addend);
			Assert::IsTrue(module.relocations[0].offset < module.relocations[1].offset);
			Assert::IsTrue(module.relocations[1].offset < module.relocations[2].offset);
		}

		TEST_METHOD(AssemblerEmitsCoffSymbolicMemoryFixups)
		{
			for (const auto bitness : { std::uint8_t(32), std::uint8_t(64) })
			{
				DiagnosticEngine diagnostics;
				Parser parser({ bitness }, diagnostics);
				const auto source = bitness == 32 ?
					"EXTERN IMPORTED:DWORD\nMOV EAX, DWORD PTR [IMPORTED+5]\n" :
					"EXTERN IMPORTED:DWORD\nMOV EAX, DWORD PTR [REL IMPORTED+5]\nMOV EAX, DWORD PTR [RAX+IMPORTED+7]\n";
				Assembler assembler({ bitness, false, true }, diagnostics);
				const auto module = assembler.assemble(parser.parse(source));
				Assert::IsFalse(diagnostics.has_errors());
				const auto expected_count = bitness == 32 ? std::size_t(1) : std::size_t(2);
				Assert::AreEqual(expected_count, module.relocations.size());
				Assert::IsTrue(module.relocations[0].kind == (bitness == 32 ?
					RelocationKind::Absolute32 : RelocationKind::PcRelative32));
				Assert::AreEqual(std::int64_t(5), module.relocations[0].addend);
				if (bitness == 64)
				{
					Assert::IsTrue(module.relocations[1].kind == RelocationKind::Absolute32);
					Assert::AreEqual(std::int64_t(7), module.relocations[1].addend);
				}

				std::vector<std::uint8_t> object;
				Assert::IsTrue(emit_coff(module, object, diagnostics));
				Assert::IsFalse(diagnostics.has_errors());
			}
		}

		TEST_METHOD(CoffEmitterWritesI386HeaderSectionsSymbolsAndRelocation)
		{
			ObjectModule module;
			module.bitness = 32;
			ObjectSection text;
			text.name = ".text";
			text.bytes = { 0xE8, 0, 0, 0, 0xC3 };
			text.size = text.bytes.size();
			module.sections.push_back(text);
			Symbol target{ "long_external_target", SymbolKind::External, {}, 0, 0, {} };
			target.binding = SymbolBinding::External;
			target.defined = false;
			module.symbol_records.push_back(target);
			module.relocations.push_back({ 0, 1, RelocationKind::PcRelative32, 4, 4,
				target.name, 0, {} });
			DiagnosticEngine diagnostics;
			std::vector<std::uint8_t> object;

			const auto emitted = emit_coff(module, object, diagnostics);
			Assert::IsTrue(emitted, L"COFF emission failed; inspect DiagnosticEngine output");
			Assert::IsFalse(diagnostics.has_errors());
			Assert::AreEqual(std::uint8_t(0x4C), object[0]);
			Assert::AreEqual(std::uint8_t(0x01), object[1]);
			Assert::AreEqual(std::uint8_t(0x01), object[2]);
			Assert::AreEqual(std::uint8_t(0x00), object[3]);
			const auto raw_offset = static_cast<std::size_t>(object[20 + 20]) |
				(static_cast<std::size_t>(object[20 + 21]) << 8) |
				(static_cast<std::size_t>(object[20 + 22]) << 16) |
				(static_cast<std::size_t>(object[20 + 23]) << 24);
			const auto reloc_offset = static_cast<std::size_t>(object[20 + 24]) |
				(static_cast<std::size_t>(object[20 + 25]) << 8) |
				(static_cast<std::size_t>(object[20 + 26]) << 16) |
				(static_cast<std::size_t>(object[20 + 27]) << 24);
			Assert::AreEqual(std::uint8_t(1), object[20 + 32]);
			Assert::AreEqual(std::uint8_t('.'), object[20]);
			Assert::AreEqual(std::uint8_t(0xE8), object[raw_offset]);
			Assert::AreEqual(std::uint8_t(0), object[raw_offset + 1]);
			Assert::AreEqual(std::uint8_t(0), object[raw_offset + 2]);
			Assert::AreEqual(std::uint8_t(0), object[raw_offset + 3]);
			Assert::AreEqual(std::uint8_t(0), object[raw_offset + 4]);
			Assert::AreEqual(std::uint8_t(1), object[reloc_offset]);
			Assert::AreEqual(std::uint8_t(0), object[reloc_offset + 4]);
			Assert::AreEqual(std::uint8_t(0x14), object[reloc_offset + 8]);
			const auto symbol_offset = static_cast<std::size_t>(object[8]) |
				(static_cast<std::size_t>(object[9]) << 8) |
				(static_cast<std::size_t>(object[10]) << 16) |
				(static_cast<std::size_t>(object[11]) << 24);
			const auto string_offset = symbol_offset + 18 + 2 * 18;
			Assert::AreEqual(static_cast<std::size_t>(object.size()), string_offset + 4 + target.name.size() + 1);
			Assert::AreEqual(std::uint8_t(4), object[symbol_offset + 4]);
			Assert::AreEqual(std::uint8_t(0), object[symbol_offset + 5]);
			Assert::AreEqual(std::uint8_t('l'), object[string_offset + 4]);
		}

		TEST_METHOD(CoffEmitterStoresRelocationAddendsInField)
		{
			ObjectModule module;
			module.bitness = 32;
			ObjectSection text;
			text.name = ".text";
			text.bytes = { 0xE8, 0, 0, 0, 0 };
			text.size = text.bytes.size();
			module.sections.push_back(text);
			Symbol target{ "TARGET", SymbolKind::External, {}, 0, 0, {} };
			target.binding = SymbolBinding::External;
			target.defined = false;
			module.symbol_records.push_back(target);
			module.relocations.push_back({ 0, 1, RelocationKind::PcRelative32, 4, 4,
				target.name, -7, {} });
			DiagnosticEngine diagnostics;
			std::vector<std::uint8_t> object;

			Assert::IsTrue(emit_coff(module, object, diagnostics));
			const auto raw_offset = static_cast<std::size_t>(object[40]) |
				(static_cast<std::size_t>(object[41]) << 8) |
				(static_cast<std::size_t>(object[42]) << 16) |
				(static_cast<std::size_t>(object[43]) << 24);
			Assert::AreEqual(std::uint8_t(0xF9), object[raw_offset + 1]);
			Assert::AreEqual(std::uint8_t(0xFF), object[raw_offset + 2]);
			Assert::AreEqual(std::uint8_t(0xFF), object[raw_offset + 3]);
			Assert::AreEqual(std::uint8_t(0xFF), object[raw_offset + 4]);
		}

		TEST_METHOD(CoffEmitterRejectsUnsupportedAbsoluteRelocationWidthsAtomically)
		{
			for (const auto bitness : { std::uint8_t(32), std::uint8_t(64) })
			{
				ObjectModule module;
				module.bitness = bitness;
				module.sections.push_back({ ".data", {}, { 0, 0 }, 2 });
				Symbol target{ "TARGET", SymbolKind::External, {}, 0, 0, {} };
				target.binding = SymbolBinding::External;
				target.defined = false;
				module.symbol_records.push_back(target);
				module.relocations.push_back({ 0, 0, RelocationKind::Absolute16, 2, 0, "TARGET", 0, {} });
				DiagnosticEngine diagnostics;
				std::vector<std::uint8_t> output{ 0xAA };

				Assert::IsFalse(emit_coff(module, output, diagnostics));
				Assert::IsTrue(diagnostics.has_errors());
				Assert::AreEqual(std::size_t(1), output.size());
				Assert::AreEqual(std::uint8_t(0xAA), output[0]);
			}
		}

		TEST_METHOD(CoffEmitterSelectsAmd64AndRejectsUnsupportedRelocationsAtomically)
		{
			ObjectModule module;
			module.bitness = 64;
			ObjectSection text;
			text.name = ".text";
			text.bytes = { 0x90 };
			text.size = 1;
			module.sections.push_back(text);
			DiagnosticEngine diagnostics;
			std::vector<std::uint8_t> object;
			Assert::IsTrue(emit_coff(module, object, diagnostics));
			Assert::AreEqual(std::uint8_t(0x64), object[0]);
			Assert::AreEqual(std::uint8_t(0x86), object[1]);

			Symbol external{ "TARGET", SymbolKind::External, {}, 0, 0, {} };
			external.binding = SymbolBinding::External;
			external.defined = false;
			module.symbol_records.push_back(external);
			module.relocations.push_back({ 0, 0, RelocationKind::Absolute16, 2, 0, "TARGET", 0, {} });
			const std::vector<std::uint8_t> prior{ 0xAA };
			object = prior;
			Assert::IsFalse(emit_coff(module, object, diagnostics));
			Assert::IsTrue(object == prior);
			Assert::IsTrue(diagnostics.diagnostics().back().code == DiagCode::InvalidCoffRelocation);
		}
		TEST_METHOD(OmfEmitterWritesChecksummedRelocationFreeModule)
		{
			ObjectModule module;
			module.bitness = 16;
			module.sections.push_back({ "CODE", {}, { 0x90, 0xC3 }, 2 });
			Symbol symbol{ "ENTRY", SymbolKind::Label, "CODE", 0, 0, {} };
			symbol.binding = SymbolBinding::Public;
			module.symbol_records.push_back(symbol);
			DiagnosticEngine diagnostics;
			std::vector<std::uint8_t> object;

			Assert::IsTrue(emit_omf(module, object, diagnostics));
			Assert::IsFalse(diagnostics.has_errors());
			std::size_t offset = 0;
			std::vector<std::uint8_t> record_types;
			while (offset < object.size())
			{
				Assert::IsTrue(object.size() - offset >= 4);
				const auto type = object[offset];
				const auto length = static_cast<std::size_t>(object[offset + 1]) |
					(static_cast<std::size_t>(object[offset + 2]) << 8);
				Assert::IsTrue(length >= 1 && object.size() - offset >= length + 3);
				std::uint8_t checksum = 0;
				for (std::size_t index = offset; index < offset + length + 3; ++index)
					checksum = static_cast<std::uint8_t>(checksum + object[index]);
				Assert::AreEqual(std::uint8_t(0), checksum);
				record_types.push_back(type);
				offset += length + 3;
			}
			Assert::IsTrue(offset == object.size());
			Assert::IsTrue((record_types == std::vector<std::uint8_t>{ 0x80, 0x96, 0x98, 0x90, 0xA0, 0x8A }));
			const auto lnames_offset = std::find_if(object.begin(), object.end(), [](std::uint8_t value) {
				return value == 0x96;
			});
			Assert::IsTrue(lnames_offset != object.end());
			const auto lnames_payload = static_cast<std::size_t>(std::distance(object.begin(), lnames_offset)) + 3;
			Assert::AreEqual(std::uint8_t(4), object[lnames_payload + 1]);
			Assert::AreEqual(std::uint8_t('C'), object[lnames_payload + 2]);
			Assert::AreEqual(std::uint8_t('O'), object[lnames_payload + 3]);
			Assert::AreEqual(std::uint8_t('D'), object[lnames_payload + 4]);
			Assert::AreEqual(std::uint8_t('E'), object[lnames_payload + 5]);

			Assert::IsTrue(std::find(record_types.begin(), record_types.end(), std::uint8_t(0x80)) != record_types.end());
			Assert::IsTrue(std::find(record_types.begin(), record_types.end(), std::uint8_t(0x98)) != record_types.end());
			Assert::IsTrue(std::find(record_types.begin(), record_types.end(), std::uint8_t(0x90)) != record_types.end());
			Assert::IsTrue(std::find(record_types.begin(), record_types.end(), std::uint8_t(0xA0)) != record_types.end());
			Assert::AreEqual(std::uint8_t(0x8A), record_types.back());
			Assert::AreEqual(std::uint8_t(0x02), object[object.size() - 4]);
			Assert::AreEqual(std::uint8_t(0x00), object[object.size() - 2]);
		}

		TEST_METHOD(OmfEmitterWritesStartAddressInModend)
		{
			ObjectModule module;
			module.bitness = 16;
			module.sections.push_back({ "CODE", {}, { 0x90, 0xC3 }, 2 });
			module.symbol_records.push_back({ "ENTRY", SymbolKind::Label, "CODE", 1, 0, {} });
			module.start_address_symbol = "ENTRY";
			DiagnosticEngine diagnostics;
			std::vector<std::uint8_t> object;

			Assert::IsTrue(emit_omf(module, object, diagnostics));
			Assert::IsFalse(diagnostics.has_errors());
			Assert::IsTrue(object.size() >= 10);
			const auto modend = object.size() - 10;
			Assert::AreEqual(std::uint8_t(0x8A), object[modend]);
			Assert::AreEqual(std::uint8_t(0x07), object[modend + 1]);
			Assert::AreEqual(std::uint8_t(0x00), object[modend + 2]);
			Assert::AreEqual(std::uint8_t(0xC1), object[modend + 3]);
			Assert::AreEqual(std::uint8_t(0x00), object[modend + 4]);
			Assert::AreEqual(std::uint8_t(0x01), object[modend + 5]);
			Assert::AreEqual(std::uint8_t(0x01), object[modend + 6]);
			Assert::AreEqual(std::uint8_t(0x01), object[modend + 7]);
			Assert::AreEqual(std::uint8_t(0x00), object[modend + 8]);
			std::uint8_t checksum = 0;
			for (std::size_t index = modend; index < object.size(); ++index)
				checksum = static_cast<std::uint8_t>(checksum + object[index]);
			Assert::AreEqual(std::uint8_t(0), checksum);
		}

		TEST_METHOD(OmfEmitterRejectsExternalStartAddressWithoutPartialOutput)
		{
			ObjectModule module;
			module.bitness = 16;
			module.sections.push_back({ "CODE", {}, { 0x90 }, 1 });
			Symbol external{ "ENTRY", SymbolKind::External, {}, 0, 0, {} };
			external.binding = SymbolBinding::External;
			external.defined = false;
			module.symbol_records.push_back(external);
			module.start_address_symbol = "ENTRY";
			DiagnosticEngine diagnostics;
			std::vector<std::uint8_t> object{ 0xAA };

			Assert::IsFalse(emit_omf(module, object, diagnostics));
			Assert::IsTrue(object == std::vector<std::uint8_t>{ 0xAA });
			Assert::IsTrue(diagnostics.diagnostics().back().code == DiagCode::InvalidRelocationTarget);
		}

		TEST_METHOD(OmfEmitterWritesSelfRelativeFixupsForLocalAndExternalTargets)
		{
			ObjectModule module;
			module.bitness = 16;
			ObjectSection section;
			section.name = "CODE";
			section.bytes = { 0xE8, 0, 0, 0xE8, 0, 0 };
			section.size = 6;
			module.sections.push_back(section);
			Symbol target{ "TARGET", SymbolKind::Label, "CODE", 2, 0, {} };
			module.symbol_records.push_back(target);
			Symbol external{ "IMPORTED", SymbolKind::External, {}, 0, 0, {} };
			external.binding = SymbolBinding::External;
			module.symbol_records.push_back(external);
			module.relocations.push_back({ 0, 1, RelocationKind::PcRelative16, 2, 2, "TARGET", 0, {} });
			module.relocations.push_back({ 0, 4, RelocationKind::PcRelative16, 2, 2, "IMPORTED", 0, {} });
			DiagnosticEngine diagnostics;
			std::vector<std::uint8_t> object;

			Assert::IsTrue(emit_omf(module, object, diagnostics));
			std::size_t offset = 0;
			std::vector<std::vector<std::uint8_t>> records;
			while (offset < object.size())
			{
				const auto length = static_cast<std::size_t>(object[offset + 1]) |
					(static_cast<std::size_t>(object[offset + 2]) << 8);
				records.emplace_back(object.begin() + offset, object.begin() + offset + length + 3);
				offset += length + 3;
			}
			const auto fixup = std::find_if(records.begin(), records.end(),
				[](const auto& record) { return record[0] == 0x9C; });
			Assert::IsTrue(fixup != records.end());
			Assert::AreEqual(std::uint8_t(0x84), (*fixup)[3]);
			Assert::AreEqual(std::uint8_t(0x01), (*fixup)[4]);
			Assert::AreEqual(std::uint8_t(0x40), (*fixup)[5]);
			Assert::AreEqual(std::uint8_t(0x01), (*fixup)[6]);
			Assert::AreEqual(std::uint8_t(0x02), (*fixup)[7]);
			Assert::AreEqual(std::uint8_t(0x00), (*fixup)[8]);
			Assert::AreEqual(std::uint8_t(0x84), (*fixup)[9]);
			Assert::AreEqual(std::uint8_t(0x04), (*fixup)[10]);
			Assert::AreEqual(std::uint8_t(0x42), (*fixup)[11]);
			Assert::AreEqual(std::uint8_t(0x01), (*fixup)[12]);
			Assert::AreEqual(std::uint8_t(0x00), (*fixup)[13]);
			Assert::AreEqual(std::uint8_t(0x00), (*fixup)[14]);
		}

		TEST_METHOD(OmfEmitterWritesSegmentRelativeOffsetFixups)
		{
			ObjectModule module;
			module.bitness = 16;
			module.sections.push_back({ "DATA", {}, { 0, 0, 0, 0 }, 4 });
			module.symbol_records.push_back({ "LOCAL", SymbolKind::Label, "DATA", 3, 0, {} });
			Symbol external{ "IMPORTED", SymbolKind::External, {}, 0, 0, {} };
			external.binding = SymbolBinding::External;
			external.defined = false;
			module.symbol_records.push_back(external);
			module.relocations.push_back({ 0, 0, RelocationKind::Absolute16, 2, 0, "LOCAL", 0, {} });
			module.relocations.push_back({ 0, 2, RelocationKind::Absolute16, 2, 0, "IMPORTED", 0, {} });
			DiagnosticEngine diagnostics;
			std::vector<std::uint8_t> object;

			Assert::IsTrue(emit_omf(module, object, diagnostics));
			Assert::IsFalse(diagnostics.has_errors());
			std::size_t offset = 0;
			std::vector<std::vector<std::uint8_t>> records;
			while (offset < object.size())
			{
				const auto length = static_cast<std::size_t>(object[offset + 1]) |
					(static_cast<std::size_t>(object[offset + 2]) << 8);
				records.emplace_back(object.begin() + offset, object.begin() + offset + length + 3);
				offset += length + 3;
			}
			const auto ledata = std::find_if(records.begin(), records.end(),
				[](const auto& record) { return record[0] == 0xA0; });
			const auto fixup = std::find_if(records.begin(), records.end(),
				[](const auto& record) { return record[0] == 0x9C; });
			Assert::IsTrue(ledata != records.end());
			Assert::IsTrue(fixup != records.end());
			Assert::AreEqual(std::uint8_t(0), (*ledata)[6]);
			Assert::AreEqual(std::uint8_t(0), (*ledata)[7]);
			Assert::AreEqual(std::uint8_t(0), (*ledata)[8]);
			Assert::AreEqual(std::uint8_t(0), (*ledata)[9]);
			Assert::AreEqual(std::uint8_t(0xC4), (*fixup)[3]);
			Assert::AreEqual(std::uint8_t(0x00), (*fixup)[4]);
			Assert::AreEqual(std::uint8_t(0x40), (*fixup)[5]);
			Assert::AreEqual(std::uint8_t(0x01), (*fixup)[6]);
			Assert::AreEqual(std::uint8_t(0x03), (*fixup)[7]);
			Assert::AreEqual(std::uint8_t(0x00), (*fixup)[8]);
			Assert::AreEqual(std::uint8_t(0xC4), (*fixup)[9]);
			Assert::AreEqual(std::uint8_t(0x02), (*fixup)[10]);
			Assert::AreEqual(std::uint8_t(0x42), (*fixup)[11]);
			Assert::AreEqual(std::uint8_t(0x01), (*fixup)[12]);
			Assert::AreEqual(std::uint8_t(0x00), (*fixup)[13]);
			Assert::AreEqual(std::uint8_t(0x00), (*fixup)[14]);
		}

		TEST_METHOD(AssemblerEmits16BitWordSymbolFixupsAndPreservesFlatValues)
		{
			DiagnosticEngine diagnostics;
			Parser parser({ 16 }, diagnostics);
			const auto parsed = parser.parse("EXTERN IMPORTED:WORD\nDW LOCAL, 2 DUP(IMPORTED)\nLOCAL:\nDW 0\n");
			Assembler assembler({ 16, false, true }, diagnostics);
			const auto module = assembler.assemble(parsed);

			Assert::IsFalse(diagnostics.has_errors());
			Assert::AreEqual(std::size_t(3), module.relocations.size());
			Assert::AreEqual(std::uint64_t(0), module.relocations[0].offset);
			Assert::AreEqual(std::uint64_t(2), module.relocations[1].offset);
			Assert::AreEqual(std::uint64_t(4), module.relocations[2].offset);
			Assert::IsTrue(module.relocations[0].kind == RelocationKind::Absolute16);
			Assert::AreEqual(std::string("LOCAL"), module.relocations[0].target_symbol);
			Assert::AreEqual(std::string("IMPORTED"), module.relocations[1].target_symbol);
			Assert::AreEqual(std::string("IMPORTED"), module.relocations[2].target_symbol);
			Assert::IsTrue((module.sections[0].bytes == std::vector<std::uint8_t>{ 0, 0, 0, 0, 0, 0, 0, 0 }));

			DiagnosticEngine flat_diagnostics;
			Parser flat_parser({ 16 }, flat_diagnostics);
			const auto flat_parsed = flat_parser.parse("DW ENTRY\nENTRY:\nDW 0\n");
			Assembler flat_assembler({ 16, true, false }, flat_diagnostics);
			const auto flat_module = flat_assembler.assemble(flat_parsed);
			Assert::IsFalse(flat_diagnostics.has_errors());
			Assert::IsTrue(flat_module.relocations.empty());
			Assert::IsTrue((flat_module.bytes == std::vector<std::uint8_t>{ 2, 0, 0, 0 }));
		}

		TEST_METHOD(AssemblerRejectsUnsupported16BitSymbolicDataFixups)
		{
			auto is_rejected = [](std::string_view source)
			{
				DiagnosticEngine diagnostics;
				Parser parser({ 16 }, diagnostics);
				const auto parsed = parser.parse(source);
				Assembler assembler({ 16, false, true }, diagnostics);
				assembler.assemble(parsed);
				return !diagnostics.diagnostics().empty() &&
					diagnostics.diagnostics().back().code == DiagCode::UnsupportedConstruct;
			};

			Assert::IsFalse(is_rejected("ENTRY:\nDW ENTRY+1+2-1\nDW 0\n"));
			Assert::IsTrue(is_rejected("ENTRY:\nDW ENTRY+OTHER\nOTHER:\nDW 0\n"));
		}

		TEST_METHOD(OmfEmitterWrites16_16PointerFixups)
		{
			ObjectModule module;
			module.bitness = 16;
			module.sections.push_back({ "DATA", {}, { 0, 0, 0, 0, 0, 0, 0, 0 }, 8 });
			module.symbol_records.push_back({ "LOCAL", SymbolKind::Label, "DATA", 6, 0, {} });
			Symbol external{ "IMPORTED", SymbolKind::External, {}, 0, 0, {} };
			external.binding = SymbolBinding::External;
			external.defined = false;
			module.symbol_records.push_back(external);
			module.relocations.push_back({ 0, 0, RelocationKind::Pointer16_16, 4, 0, "LOCAL", 0, {} });
			module.relocations.push_back({ 0, 4, RelocationKind::Pointer16_16, 4, 0, "IMPORTED", 0, {} });
			DiagnosticEngine diagnostics;
			std::vector<std::uint8_t> object;

			Assert::IsTrue(emit_omf(module, object, diagnostics));
			std::size_t offset = 0;
			std::vector<std::vector<std::uint8_t>> records;
			while (offset < object.size())
			{
				const auto length = static_cast<std::size_t>(object[offset + 1]) |
					(static_cast<std::size_t>(object[offset + 2]) << 8);
				records.emplace_back(object.begin() + offset, object.begin() + offset + length + 3);
				offset += length + 3;
			}
			const auto ledata = std::find_if(records.begin(), records.end(),
				[](const auto& record) { return record[0] == 0xA0; });
			const auto fixup = std::find_if(records.begin(), records.end(),
				[](const auto& record) { return record[0] == 0x9C; });
			Assert::IsTrue(ledata != records.end());
			Assert::IsTrue(fixup != records.end());
			for (std::size_t index = 6; index < 14; ++index)
				Assert::AreEqual(std::uint8_t(0), (*ledata)[index]);
			Assert::AreEqual(std::uint8_t(0xCC), (*fixup)[3]);
			Assert::AreEqual(std::uint8_t(0x00), (*fixup)[4]);
			Assert::AreEqual(std::uint8_t(0x40), (*fixup)[5]);
			Assert::AreEqual(std::uint8_t(0x01), (*fixup)[6]);
			Assert::AreEqual(std::uint8_t(0x06), (*fixup)[7]);
			Assert::AreEqual(std::uint8_t(0x00), (*fixup)[8]);
			Assert::AreEqual(std::uint8_t(0xCC), (*fixup)[9]);
			Assert::AreEqual(std::uint8_t(0x04), (*fixup)[10]);
			Assert::AreEqual(std::uint8_t(0x42), (*fixup)[11]);
			Assert::AreEqual(std::uint8_t(0x01), (*fixup)[12]);
			Assert::AreEqual(std::uint8_t(0x00), (*fixup)[13]);
			Assert::AreEqual(std::uint8_t(0x00), (*fixup)[14]);
		}

		TEST_METHOD(AssemblerEmitsFarPointerFixupsOnlyFor16BitObjects)
		{
			DiagnosticEngine diagnostics;
			Parser parser({ 16 }, diagnostics);
			const auto parsed = parser.parse("EXTERN IMPORTED:WORD\nFARPTR LOCAL\nLOCAL:\nFARPTR IMPORTED\n");
			Assembler assembler({ 16, false, true }, diagnostics);
			const auto module = assembler.assemble(parsed);
			Assert::IsFalse(diagnostics.has_errors());
			Assert::AreEqual(std::size_t(2), module.relocations.size());
			Assert::IsTrue(module.relocations[0].kind == RelocationKind::Pointer16_16);
			Assert::AreEqual(std::uint64_t(0), module.relocations[0].offset);
			Assert::AreEqual(std::uint64_t(4), module.relocations[1].offset);
			Assert::AreEqual(std::string("LOCAL"), module.relocations[0].target_symbol);
			Assert::AreEqual(std::string("IMPORTED"), module.relocations[1].target_symbol);
			Assert::AreEqual(std::size_t(8), module.sections[0].bytes.size());

			auto is_rejected = [](std::uint8_t bitness, bool flat_output, std::string_view source)
			{
				DiagnosticEngine invalid_diagnostics;
				Parser invalid_parser({ bitness }, invalid_diagnostics);
				const auto invalid_parsed = invalid_parser.parse(source);
				Assembler invalid_assembler({ bitness, flat_output, !flat_output }, invalid_diagnostics);
				invalid_assembler.assemble(invalid_parsed);
				return !invalid_diagnostics.diagnostics().empty() &&
					invalid_diagnostics.diagnostics().back().code == DiagCode::UnsupportedConstruct;
			};
			Assert::IsTrue(is_rejected(16, true, "FARPTR TARGET\nTARGET:\nDB 0\n"));
			Assert::IsTrue(is_rejected(32, false, "FARPTR TARGET\nTARGET:\nDB 0\n"));
			DiagnosticEngine addend_diagnostics;
			Parser addend_parser({ 16 }, addend_diagnostics);
			const auto addend_parsed = addend_parser.parse("FARPTR TARGET+1\nTARGET:\nDB 0\n");
			Assembler addend_assembler({ 16, false, true }, addend_diagnostics);
			const auto addend_module = addend_assembler.assemble(addend_parsed);
			Assert::IsFalse(addend_diagnostics.has_errors());
			Assert::AreEqual(std::int64_t(1), addend_module.relocations[0].addend);
		}

		TEST_METHOD(OmfEmitterRejectsUnsupportedRelocationsWithoutPartialOutput)
		{
			ObjectModule module;
			module.bitness = 16;
			ObjectSection section;
			section.name = "CODE";
			section.bytes = { 0xE8, 0, 0, 0 };
			section.size = 4;
			module.sections.push_back(section);
			module.relocations.push_back({ 0, 1, RelocationKind::PcRelative32, 4, 4, "TARGET", 0, {} });
			DiagnosticEngine diagnostics;
			std::vector<std::uint8_t> object{ 0xAA };

			Assert::IsFalse(emit_omf(module, object, diagnostics));
			Assert::IsTrue(object == std::vector<std::uint8_t>{ 0xAA });
			Assert::IsTrue(diagnostics.diagnostics().back().code == DiagCode::InvalidOmfRecord);
		}

		TEST_METHOD(OmfEmitterRejectsSectionsLargerThan64KiB)
		{
			ObjectModule module;
			module.bitness = 16;
			ObjectSection section;
			section.name = "DATA";
			section.bytes.resize(0x10001);
			section.size = 0x10001;
			module.sections.push_back(section);
			DiagnosticEngine diagnostics;
			std::vector<std::uint8_t> object;

			Assert::IsFalse(emit_omf(module, object, diagnostics));
			Assert::IsTrue(diagnostics.diagnostics().back().code == DiagCode::OmfSegmentTooLarge);
		}

		TEST_METHOD(LexerRecognizesMaskMemoryExpressionsAndRadixLiterals)
		{
			DiagnosticEngine diagnostics;
			Lexer lexer("mov eax, DWORD PTR fs:[rbx + rcx*8 + 16]\r\nvalue DB 0FFh, 1010b, 77o, 42\n",
				{ "lexer.asm" }, diagnostics);
			const auto tokens = lexer.tokenize();
			Assert::IsFalse(diagnostics.has_errors());
			Assert::AreEqual(std::string("MOV"), tokens[0].canonical);
			Assert::AreEqual(std::string("DWORD"), tokens[3].canonical);
			Assert::AreEqual(std::string("PTR"), tokens[4].canonical);
			Assert::AreEqual(std::string("FS"), tokens[5].canonical);
			Assert::AreEqual(std::string("0FFh"), tokens[19].text);
			Assert::AreEqual(std::uint32_t(2), tokens[19].location.line);
			Assert::AreEqual(std::uint32_t(10), tokens[19].location.column);
		}

		TEST_METHOD(LexerValidatesNumericRadixDigitsAtTheirSourceLocations)
		{
			DiagnosticEngine valid_diagnostics;
			Lexer valid_lexer("0FFh 1010b 77o 42 123d 0xFF", { "valid-numbers.asm" }, valid_diagnostics);
			const auto valid_tokens = valid_lexer.tokenize();
			Assert::IsFalse(valid_diagnostics.has_errors());
			Assert::AreEqual(std::size_t(7), valid_tokens.size());

			DiagnosticEngine invalid_diagnostics;
			Lexer invalid_lexer("102b\n0FGh\n78o\n", { "invalid-numbers.asm" }, invalid_diagnostics);
			invalid_lexer.tokenize();
			Assert::AreEqual(std::size_t(3), invalid_diagnostics.error_count());
			for (std::size_t index = 0; index < invalid_diagnostics.diagnostics().size(); ++index)
			{
				const auto& diagnostic = invalid_diagnostics.diagnostics()[index];
				Assert::IsTrue(diagnostic.code == DiagCode::InvalidExpression);
				Assert::AreEqual(static_cast<std::uint32_t>(index + 1), diagnostic.location.line);
				Assert::AreEqual(std::uint32_t(1), diagnostic.location.column);
				Assert::AreEqual(std::string("invalid-numbers.asm"), diagnostic.location.file);
			}
		}

		TEST_METHOD(LexerTracksCaseInsensitiveIdentifiersAndCrLfLocations)
		{
			DiagnosticEngine diagnostics;
			Lexer lexer("mOv EAX, OFFSET [RBX+16]\r\nnext: db 'ok'", { "case.asm" }, diagnostics);
			const auto tokens = lexer.tokenize();
			Assert::IsFalse(diagnostics.has_errors());
			Assert::AreEqual(std::string("MOV"), tokens[0].canonical);
			Assert::AreEqual(std::string("EAX"), tokens[1].canonical);
			Assert::AreEqual(std::uint32_t(2), tokens[10].location.line);
			Assert::AreEqual(std::uint32_t(1), tokens[10].location.column);
			Assert::AreEqual(std::string("case.asm"), tokens[10].location.file);
		}

		TEST_METHOD(LexerReportsMalformedStringsAndCharactersAtTheirSourceLocations)
		{
			DiagnosticEngine diagnostics;
			Lexer lexer("db 1\nmov eax, 'unterminated\n#", { "bad-lexer.asm" }, diagnostics);
			const auto tokens = lexer.tokenize();
			Assert::IsTrue(tokens.size() > 2);
			Assert::AreEqual(std::size_t(2), diagnostics.error_count());
			Assert::IsTrue(diagnostics.diagnostics()[0].code == DiagCode::UnterminatedConstruct);
			Assert::AreEqual(std::uint32_t(2), diagnostics.diagnostics()[0].location.line);
			Assert::AreEqual(std::uint32_t(10), diagnostics.diagnostics()[0].location.column);
			Assert::IsTrue(diagnostics.diagnostics()[1].code == DiagCode::UnexpectedToken);
			Assert::AreEqual(std::uint32_t(3), diagnostics.diagnostics()[1].location.line);
			Assert::AreEqual(std::uint32_t(1), diagnostics.diagnostics()[1].location.column);
		}

		TEST_METHOD(EncoderCoversStringOperandSizesAcrossModes)
		{
			DiagnosticEngine diagnostics;
			Encoder encoder16({ 16 }, diagnostics);
			Encoder encoder32({ 32 }, diagnostics);
			Encoder encoder64({ 64 }, diagnostics);
			const std::array<std::tuple<std::string_view, std::vector<std::uint8_t>, std::vector<std::uint8_t>, std::vector<std::uint8_t>>, 26> cases{{
				{ "movsb", { 0xa4 }, { 0xa4 }, { 0xa4 } }, { "movsw", { 0xa5 }, { 0x66, 0xa5 }, { 0x66, 0xa5 } },
				{ "movsd", { 0x66, 0xa5 }, { 0xa5 }, { 0xa5 } }, { "movsq", {}, {}, { 0x48, 0xa5 } },
				{ "stosb", { 0xaa }, { 0xaa }, { 0xaa } }, { "stosw", { 0xab }, { 0x66, 0xab }, { 0x66, 0xab } },
				{ "stosd", { 0x66, 0xab }, { 0xab }, { 0xab } }, { "stosq", {}, {}, { 0x48, 0xab } },
				{ "lodsb", { 0xac }, { 0xac }, { 0xac } }, { "lodsw", { 0xad }, { 0x66, 0xad }, { 0x66, 0xad } },
				{ "lodsd", { 0x66, 0xad }, { 0xad }, { 0xad } }, { "lodsq", {}, {}, { 0x48, 0xad } },
				{ "scasb", { 0xae }, { 0xae }, { 0xae } }, { "scasw", { 0xaf }, { 0x66, 0xaf }, { 0x66, 0xaf } },
				{ "scasd", { 0x66, 0xaf }, { 0xaf }, { 0xaf } }, { "scasq", {}, {}, { 0x48, 0xaf } },
				{ "cmpsb", { 0xa6 }, { 0xa6 }, { 0xa6 } }, { "cmpsw", { 0xa7 }, { 0x66, 0xa7 }, { 0x66, 0xa7 } },
				{ "cmpsd", { 0x66, 0xa7 }, { 0xa7 }, { 0xa7 } }, { "cmpsq", {}, {}, { 0x48, 0xa7 } },
				{ "insb", { 0x6c }, { 0x6c }, { 0x6c } }, { "insw", { 0x6d }, { 0x66, 0x6d }, { 0x66, 0x6d } },
				{ "insd", { 0x66, 0x6d }, { 0x6d }, { 0x6d } }, { "outsb", { 0x6e }, { 0x6e }, { 0x6e } },
				{ "outsw", { 0x6f }, { 0x66, 0x6f }, { 0x66, 0x6f } }, { "outsd", { 0x66, 0x6f }, { 0x6f }, { 0x6f } }
			}};
			for (const auto& [mnemonic, bytes16, bytes32, bytes64] : cases)
			{
				AstNode instruction{ AstKind::Instruction, {}, std::string(mnemonic), {} };
				std::vector<std::uint8_t> bytes;
				Assert::AreEqual(!bytes16.empty(), encoder16.encode_instruction(instruction, bytes));
				if (!bytes16.empty()) Assert::IsTrue(bytes == bytes16);
				bytes.clear();
				Assert::AreEqual(!bytes32.empty(), encoder32.encode_instruction(instruction, bytes));
				if (!bytes32.empty()) Assert::IsTrue(bytes == bytes32);
				bytes.clear();
				Assert::IsTrue(encoder64.encode_instruction(instruction, bytes));
				Assert::IsTrue(bytes == bytes64);
			}
		}

		TEST_METHOD(EncoderCoversExplicitMovsMemoryOperands)
		{
			for (const auto& [bitness, operands, expected] : {
				std::tuple<std::uint8_t, std::string_view, std::vector<std::uint8_t>>{ 16, "BYTE PTR [di], BYTE PTR [si]", { 0xa4 } },
				{ 32, "WORD PTR [edi], WORD PTR [esi]", { 0x66, 0xa5 } },
				{ 32, "DWORD PTR [edi], DWORD PTR [esi]", { 0xa5 } },
				{ 64, "DWORD PTR [rdi], DWORD PTR [rsi]", { 0xa5 } },
				{ 64, "QWORD PTR [rdi], QWORD PTR [rsi]", { 0x48, 0xa5 } },
				{ 64, "BYTE PTR [rdi], FS:[rsi]", { 0x64, 0xa4 } },
				{ 64, "BYTE PTR ES:[rdi], DS:[rsi]", { 0x3e, 0xa4 } }
			})
			{
				DiagnosticEngine diagnostics;
				Encoder encoder({ bitness }, diagnostics);
				AstNode instruction{ AstKind::Instruction, {}, "MOVS", std::string(operands) };
				std::vector<std::uint8_t> bytes;
				const std::wstring context(operands.begin(), operands.end());
				Assert::IsTrue(encoder.encode_instruction(instruction, bytes), context.c_str());
				std::wstring actual = context + L" =>";
				for (const auto byte : bytes)
					actual += L" " + std::to_wstring(byte);
				Assert::IsTrue(bytes == expected, actual.c_str());
			}

			{
				DiagnosticEngine diagnostics;
				Encoder encoder({ 64 }, diagnostics);
				AstNode instruction{ AstKind::Instruction, {}, "REP MOVS BYTE PTR [rdi], FS:[rsi]", {} };
				std::vector<std::uint8_t> bytes;
				Assert::IsTrue(encoder.encode_instruction(instruction, bytes));
				Assert::IsTrue((bytes == std::vector<std::uint8_t>{ 0xf3, 0x64, 0xa4 }));
			}

			for (const auto& [bitness, operands] : {
				std::pair<std::uint8_t, std::string_view>{ std::uint8_t{ 32 }, "BYTE PTR [edi], WORD PTR [esi]" },
				{ std::uint8_t{ 32 }, "DS:[edi], BYTE PTR [esi]" },
				{ std::uint8_t{ 32 }, "QWORD PTR [edi], QWORD PTR [esi]" }
			})
			{
				DiagnosticEngine diagnostics;
				Encoder encoder({ bitness }, diagnostics);
				AstNode instruction{ AstKind::Instruction, {}, "MOVS", std::string(operands) };
				std::vector<std::uint8_t> bytes;
				Assert::IsFalse(encoder.encode_instruction(instruction, bytes));
				Assert::IsTrue(bytes.empty());
			}
		}

		TEST_METHOD(EncoderCoversExplicitStosMemoryOperand)
		{
			for (const auto& [bitness, operand, expected] : {
				std::tuple<std::uint8_t, std::string_view, std::vector<std::uint8_t>>{ 16, "BYTE PTR [di]", { 0xaa } },
				{ 16, "WORD PTR [di]", { 0xab } },
				{ 32, "WORD PTR [edi]", { 0x66, 0xab } },
				{ 32, "DWORD PTR [edi]", { 0xab } },
				{ 64, "DWORD PTR [rdi]", { 0xab } },
				{ 64, "QWORD PTR [rdi]", { 0x48, 0xab } },
				{ 64, "DWORD PTR [edi]", { 0x67, 0xab } },
				{ 32, "WORD PTR [di]", { 0x66, 0x67, 0xab } }
			})
			{
				DiagnosticEngine diagnostics;
				Encoder encoder({ bitness }, diagnostics);
				AstNode instruction{ AstKind::Instruction, {}, "STOS", std::string(operand) };
				std::vector<std::uint8_t> bytes;
				Assert::IsTrue(encoder.encode_instruction(instruction, bytes));
				Assert::IsTrue(bytes == expected);
			}
			for (const auto& [bitness, instruction_text, expected] : {
				std::tuple<std::uint8_t, std::string_view, std::vector<std::uint8_t>>{ 64, "REP STOS BYTE PTR [rdi]", { 0xf3, 0xaa } },
				{ 64, "STOS DWORD PTR ES:[rdi]", { 0xab } }
			})
			{
				DiagnosticEngine diagnostics;
				Encoder encoder({ bitness }, diagnostics);
				AstNode instruction{ AstKind::Instruction, {}, std::string(instruction_text), {} };
				std::vector<std::uint8_t> bytes;
				Assert::IsTrue(encoder.encode_instruction(instruction, bytes));
				Assert::IsTrue(bytes == expected);
			}

			for (const auto& [bitness, operand] : {
				std::pair<std::uint8_t, std::string_view>{ std::uint8_t{ 32 }, "[edi]" },
				{ std::uint8_t{ 32 }, "QWORD PTR [edi]" },
				{ std::uint8_t{ 64 }, "QWORD PTR FS:[rdi]" }
			})
			{
				DiagnosticEngine diagnostics;
				Encoder encoder({ bitness }, diagnostics);
				AstNode instruction{ AstKind::Instruction, {}, "STOS", std::string(operand) };
				std::vector<std::uint8_t> bytes;
				Assert::IsFalse(encoder.encode_instruction(instruction, bytes));
				Assert::IsTrue(bytes.empty());
			}
		}

		TEST_METHOD(EncoderCoversExplicitLodsAndScasMemoryOperands)
		{
			for (const auto& [bitness, mnemonic, operand, expected] : {
				std::tuple<std::uint8_t, std::string_view, std::string_view, std::vector<std::uint8_t>>{ 16, "LODS", "BYTE PTR [si]", { 0xac } },
				{ 32, "LODS", "WORD PTR [esi]", { 0x66, 0xad } },
				{ 32, "LODS", "DWORD PTR [esi]", { 0xad } },
				{ 64, "LODS", "DWORD PTR [rsi]", { 0xad } },
				{ 64, "LODS", "QWORD PTR [rsi]", { 0x48, 0xad } },
				{ 64, "LODS", "BYTE PTR FS:[rsi]", { 0x64, 0xac } },
				{ 64, "LODS", "DWORD PTR [esi]", { 0x67, 0xad } },
				{ 16, "SCAS", "BYTE PTR [di]", { 0xae } },
				{ 32, "SCAS", "WORD PTR [edi]", { 0x66, 0xaf } },
				{ 32, "SCAS", "DWORD PTR [edi]", { 0xaf } },
				{ 64, "SCAS", "DWORD PTR [rdi]", { 0xaf } },
				{ 64, "SCAS", "QWORD PTR [rdi]", { 0x48, 0xaf } },
				{ 64, "SCAS", "DWORD PTR [edi]", { 0x67, 0xaf } },
				{ 64, "SCAS", "DWORD PTR ES:[rdi]", { 0xaf } }
			})
			{
				DiagnosticEngine diagnostics;
				Encoder encoder({ bitness }, diagnostics);
				AstNode instruction{ AstKind::Instruction, {}, std::string(mnemonic), std::string(operand) };
				std::vector<std::uint8_t> bytes;
				Assert::IsTrue(encoder.encode_instruction(instruction, bytes));
				Assert::IsTrue(bytes == expected);
			}

			for (const auto& [bitness, instruction_text, expected] : {
				std::tuple<std::uint8_t, std::string_view, std::vector<std::uint8_t>>{ 64, "REP LODS BYTE PTR [rsi]", { 0xf3, 0xac } },
				{ 64, "REPNE SCAS BYTE PTR [rdi]", { 0xf2, 0xae } }
			})
			{
				DiagnosticEngine diagnostics;
				Encoder encoder({ bitness }, diagnostics);
				AstNode instruction{ AstKind::Instruction, {}, std::string(instruction_text), {} };
				std::vector<std::uint8_t> bytes;
				Assert::IsTrue(encoder.encode_instruction(instruction, bytes));
				Assert::IsTrue(bytes == expected);
			}

			for (const auto& [bitness, mnemonic, operand] : {
				std::tuple<std::uint8_t, std::string_view, std::string_view>{ std::uint8_t{ 32 }, "LODS", "[esi]" },
				{ std::uint8_t{ 32 }, "SCAS", "DWORD PTR DS:[edi]" },
				{ std::uint8_t{ 32 }, "SCAS", "QWORD PTR [edi]" },
				{ std::uint8_t{ 64 }, "SCAS", "DWORD PTR FS:[rdi]" },
				{ std::uint8_t{ 32 }, "LODS", "QWORD PTR [esi]" }
			})
			{
				DiagnosticEngine diagnostics;
				Encoder encoder({ bitness }, diagnostics);
				AstNode instruction{ AstKind::Instruction, {}, std::string(mnemonic), std::string(operand) };
				std::vector<std::uint8_t> bytes;
				Assert::IsFalse(encoder.encode_instruction(instruction, bytes));
				Assert::IsTrue(bytes.empty());
			}
		}

		TEST_METHOD(EncoderCoversExplicitCmpsInsAndOutsMemoryOperands)
		{
			for (const auto& [bitness, mnemonic, operands, expected] : {
				std::tuple<std::uint8_t, std::string_view, std::string_view, std::vector<std::uint8_t>>{ 16, "CMPS", "BYTE PTR [di], BYTE PTR [si]", { 0xa6 } },
				{ 32, "CMPS", "WORD PTR [edi], WORD PTR [esi]", { 0x66, 0xa7 } },
				{ 32, "CMPS", "DWORD PTR [edi], DWORD PTR [esi]", { 0xa7 } },
				{ 64, "CMPS", "QWORD PTR FS:[rsi], QWORD PTR [rdi]", { 0x64, 0x48, 0xa7 } },
				{ 64, "CMPS", "DWORD PTR [edi], DWORD PTR [esi]", { 0x67, 0xa7 } },
				{ 16, "INS", "BYTE PTR [di], DX", { 0x6c } },
				{ 32, "INS", "WORD PTR [edi], DX", { 0x66, 0x6d } },
				{ 32, "INS", "DWORD PTR [edi], DX", { 0x6d } },
				{ 64, "INS", "DWORD PTR [edi], DX", { 0x67, 0x6d } },
				{ 16, "OUTS", "DX, BYTE PTR [si]", { 0x6e } },
				{ 32, "OUTS", "DX, WORD PTR [esi]", { 0x66, 0x6f } },
				{ 32, "OUTS", "DX, DWORD PTR [esi]", { 0x6f } },
				{ 64, "OUTS", "DX, DWORD PTR FS:[rsi]", { 0x64, 0x6f } },
				{ 64, "OUTS", "DX, DWORD PTR [esi]", { 0x67, 0x6f } }
			})
			{
				DiagnosticEngine diagnostics;
				Encoder encoder({ bitness }, diagnostics);
				AstNode instruction{ AstKind::Instruction, {}, std::string(mnemonic), std::string(operands) };
				std::vector<std::uint8_t> bytes;
				const std::wstring context = std::wstring(mnemonic.begin(), mnemonic.end()) + L" " +
					std::wstring(operands.begin(), operands.end());
				Assert::IsTrue(encoder.encode_instruction(instruction, bytes), context.c_str());
				Assert::IsTrue(bytes == expected);
			}

			for (const auto& [bitness, mnemonic, operands] : {
				std::tuple<std::uint8_t, std::string_view, std::string_view>{ std::uint8_t{ 32 }, "CMPS", "BYTE PTR [edi], WORD PTR [esi]" },
				{ std::uint8_t{ 64 }, "CMPS", "QWORD PTR [rsi], QWORD PTR DS:[rdi]" },
				{ std::uint8_t{ 32 }, "CMPS", "BYTE PTR [edi], BYTE PTR [si]" },
				{ std::uint8_t{ 32 }, "CMPS", "BYTE PTR [esi], [edi]" },
				{ std::uint8_t{ 32 }, "INS", "BYTE PTR DS:[edi], DX" },
				{ std::uint8_t{ 32 }, "INS", "QWORD PTR [edi], DX" },
				{ std::uint8_t{ 32 }, "OUTS", "DX, [esi]" },
				{ std::uint8_t{ 32 }, "OUTS", "DX, QWORD PTR [esi]" },
				{ std::uint8_t{ 64 }, "OUTS", "DX, QWORD PTR [rsi]" }
			})
			{
				DiagnosticEngine diagnostics;
				Encoder encoder({ bitness }, diagnostics);
				AstNode instruction{ AstKind::Instruction, {}, std::string(mnemonic), std::string(operands) };
				std::vector<std::uint8_t> bytes;
				const std::wstring context = std::wstring(mnemonic.begin(), mnemonic.end()) + L" " +
					std::wstring(operands.begin(), operands.end());
				Assert::IsFalse(encoder.encode_instruction(instruction, bytes), context.c_str());
				Assert::IsTrue(bytes.empty());
			}
		}

		TEST_METHOD(EncoderEmitsCmpsInsAndOutsWidthFormsByExecutionMode)
		{
			const std::array<std::pair<std::uint8_t, std::string_view>, 3> modes{{
				{ 16, "si" }, { 32, "esi" }, { 64, "rsi" }
			}};
			const std::array<std::pair<std::uint8_t, std::uint8_t>, 4> widths{{
				{ 8, 0 }, { 16, 1 }, { 32, 1 }, { 64, 1 }
			}};
			const std::array<std::pair<std::string_view, std::uint8_t>, 3> instructions{{
				{ "CMPS", 0xa6 }, { "INS", 0x6c }, { "OUTS", 0x6e }
			}};

			for (const auto& [bitness, source_index] : modes)
			{
				const auto destination_index = bitness == 16 ? "di" : bitness == 32 ? "edi" : "rdi";
				for (const auto& [mnemonic, byte_opcode] : instructions)
				{
					for (const auto& [width, width_index] : widths)
					{
						if (width == 64 && (bitness != 64 || mnemonic != "CMPS"))
							continue;
						std::vector<std::uint8_t> expected;
						if (width == 64)
							expected.push_back(0x48);
						else if ((width == 16 && bitness != 16) || (width == 32 && bitness == 16))
							expected.push_back(0x66);
						expected.push_back(static_cast<std::uint8_t>(byte_opcode + width_index));
						const auto size = width == 8 ? "BYTE PTR " : width == 16 ? "WORD PTR " :
							width == 32 ? "DWORD PTR " : "QWORD PTR ";
						std::string operands;
						if (mnemonic == "CMPS")
						{
							operands = size;
							operands += "[";
							operands += destination_index;
							operands += "], ";
							operands += size;
							operands += "[";
							operands += source_index;
							operands += "]";
						}
						else if (mnemonic == "INS")
						{
							operands = size;
							operands += "[";
							operands += destination_index;
							operands += "], DX";
						}
						else
						{
							operands = "DX, ";
							operands += size;
							operands += "[";
							operands += source_index;
							operands += "]";
						}
						DiagnosticEngine diagnostics;
						Encoder encoder({ bitness }, diagnostics);
						AstNode instruction{ AstKind::Instruction, {}, std::string(mnemonic), operands };
						std::vector<std::uint8_t> bytes;
						Assert::IsTrue(encoder.encode_instruction(instruction, bytes));
						Assert::IsTrue(bytes == expected);
						Assert::IsFalse(diagnostics.has_errors());
					}
				}
			}

			for (const auto bitness : { 16, 32 })
			{
				for (const auto& [mnemonic, operands] : std::array<std::pair<std::string_view, std::string_view>, 3>{{
					{ "CMPS", "QWORD PTR [di], QWORD PTR [si]" },
					{ "INS", "QWORD PTR [di], DX" },
					{ "OUTS", "DX, QWORD PTR [si]" }
				}})
				{
					DiagnosticEngine diagnostics;
					Encoder encoder({ static_cast<std::uint8_t>(bitness) }, diagnostics);
					AstNode instruction{ AstKind::Instruction, {}, std::string(mnemonic), std::string(operands) };
					std::vector<std::uint8_t> bytes;
					Assert::IsFalse(encoder.encode_instruction(instruction, bytes));
					Assert::IsTrue(bytes.empty());
				}
			}
		}

		TEST_METHOD(EncoderHandlesAllIntelRepeatPrefixClasses)
		{
			for (const auto& [mnemonic, prefix] : {
				std::pair<std::string_view, std::string_view>{ "CMPS", "REP" }, { "CMPS", "REPE" },
				{ "CMPS", "REPZ" }, { "CMPS", "REPNE" }, { "CMPS", "REPNZ" },
				{ "SCAS", "REP" }, { "SCAS", "REPE" }, { "SCAS", "REPZ" },
				{ "SCAS", "REPNE" }, { "SCAS", "REPNZ" },
				{ "INS", "REP" }, { "OUTS", "REP" }, { "LODS", "REP" }, { "STOS", "REP" }, { "MOVS", "REP" }
			})
			{
				DiagnosticEngine diagnostics;
				Encoder encoder({ 64 }, diagnostics);
				AstNode instruction{ AstKind::Instruction, {}, std::string(prefix) + " " + std::string(mnemonic), {} };
				std::vector<std::uint8_t> bytes;
				Assert::IsTrue(encoder.encode_instruction(instruction, bytes));
				Assert::IsTrue(bytes[0] == (prefix == "REPNE" || prefix == "REPNZ" ? 0xf2 : 0xf3));
			}

			for (const auto& [mnemonic, prefix] : {
				std::pair<std::string_view, std::string_view>{ "INS", "REPE" }, { "INS", "REPZ" },
				{ "INS", "REPNE" }, { "INS", "REPNZ" }, { "OUTS", "REPE" }, { "LODS", "REPNE" },
				{ "STOS", "REPZ" }, { "MOVS", "REPNZ" }
			})
			{
				DiagnosticEngine diagnostics;
				Encoder encoder({ 64 }, diagnostics);
				AstNode instruction{ AstKind::Instruction, {}, std::string(prefix) + " " + std::string(mnemonic), {} };
				std::vector<std::uint8_t> bytes;
				Assert::IsFalse(encoder.encode_instruction(instruction, bytes));
				Assert::IsTrue(bytes.empty());
			}
		}

		TEST_METHOD(EncoderCoversStringAddressOverridesAndRepeatAliases)
		{
			for (const auto& [bitness, mnemonic, operands, expected] : {
				std::tuple<std::uint8_t, std::string_view, std::string_view, std::vector<std::uint8_t>>{
					32, "MOVS", "BYTE PTR [di], BYTE PTR [si]", { 0x67, 0xa4 } },
				{ 32, "STOS", "BYTE PTR [di]", { 0x67, 0xaa } },
				{ 32, "LODS", "BYTE PTR [si]", { 0x67, 0xac } },
				{ 32, "SCAS", "BYTE PTR [di]", { 0x67, 0xae } },
				{ 32, "CMPS", "BYTE PTR [di], BYTE PTR [si]", { 0x67, 0xa6 } },
				{ 32, "INS", "BYTE PTR [di], DX", { 0x67, 0x6c } },
				{ 32, "OUTS", "DX, BYTE PTR [si]", { 0x67, 0x6e } },
				{ 64, "MOVS", "BYTE PTR [edi], BYTE PTR [esi]", { 0x67, 0xa4 } },
				{ 64, "STOS", "BYTE PTR [edi]", { 0x67, 0xaa } },
				{ 64, "LODS", "BYTE PTR [esi]", { 0x67, 0xac } },
				{ 64, "SCAS", "BYTE PTR [edi]", { 0x67, 0xae } },
				{ 64, "CMPS", "BYTE PTR [edi], BYTE PTR [esi]", { 0x67, 0xa6 } },
				{ 64, "INS", "BYTE PTR [edi], DX", { 0x67, 0x6c } },
				{ 64, "OUTS", "DX, BYTE PTR [esi]", { 0x67, 0x6e } },
				{ 16, "MOVS", "DWORD PTR [edi], DWORD PTR [esi]", { 0x66, 0x67, 0xa5 } },
				{ 16, "STOS", "DWORD PTR [edi]", { 0x66, 0x67, 0xab } },
				{ 16, "LODS", "DWORD PTR [esi]", { 0x66, 0x67, 0xad } },
				{ 16, "SCAS", "DWORD PTR [edi]", { 0x66, 0x67, 0xaf } },
				{ 16, "CMPS", "DWORD PTR [edi], DWORD PTR [esi]", { 0x66, 0x67, 0xa7 } },
				{ 16, "INS", "DWORD PTR [edi], DX", { 0x66, 0x67, 0x6d } },
				{ 16, "OUTS", "DX, DWORD PTR [esi]", { 0x66, 0x67, 0x6f } }
			})
			{
				DiagnosticEngine diagnostics;
				Encoder encoder({ bitness }, diagnostics);
				AstNode instruction{ AstKind::Instruction, {}, std::string(mnemonic), std::string(operands) };
				std::vector<std::uint8_t> bytes;
				Assert::IsTrue(encoder.encode_instruction(instruction, bytes));
				Assert::IsTrue(bytes == expected);
			}

			for (const auto& [prefix, mnemonic, expected_prefix] : {
				std::tuple<std::string_view, std::string_view, std::uint8_t>{ "REP", "CMPS", std::uint8_t{ 0xf3 } },
				{ "REPE", "CMPS", std::uint8_t{ 0xf3 } }, { "REPZ", "CMPS", std::uint8_t{ 0xf3 } },
				{ "REPNE", "CMPS", std::uint8_t{ 0xf2 } }, { "REPNZ", "CMPS", std::uint8_t{ 0xf2 } },
				{ "REP", "SCAS", std::uint8_t{ 0xf3 } }, { "REPE", "SCAS", std::uint8_t{ 0xf3 } },
				{ "REPZ", "SCAS", std::uint8_t{ 0xf3 } }, { "REPNE", "SCAS", std::uint8_t{ 0xf2 } }, { "REPNZ", "SCAS", std::uint8_t{ 0xf2 } }
			})
			{
				DiagnosticEngine diagnostics;
				Encoder encoder({ 64 }, diagnostics);
				AstNode instruction{ AstKind::Instruction, {}, std::string(prefix) + " " + std::string(mnemonic), {} };
				std::vector<std::uint8_t> bytes;
				Assert::IsTrue(encoder.encode_instruction(instruction, bytes));
				const auto opcode = mnemonic == "CMPS" ? std::uint8_t(0xa7) : std::uint8_t(0xaf);
				Assert::IsTrue(bytes == std::vector<std::uint8_t>{ expected_prefix, opcode });
			}

			for (const auto& [mnemonic, operands, expected] : {
				std::tuple<std::string_view, std::string_view, std::vector<std::uint8_t>>{
					"MOVS", "BYTE PTR [rdi], FS:[rsi]", { 0x64, 0xa4 } },
				{ "STOS", "BYTE PTR ES:[rdi]", { 0xaa } },
				{ "LODS", "BYTE PTR GS:[rsi]", { 0x65, 0xac } },
				{ "SCAS", "BYTE PTR ES:[rdi]", { 0xae } },
				{ "CMPS", "BYTE PTR FS:[rsi], BYTE PTR ES:[rdi]", { 0x64, 0xa6 } },
				{ "INS", "BYTE PTR ES:[rdi], DX", { 0x6c } },
				{ "OUTS", "DX, BYTE PTR FS:[rsi]", { 0x64, 0x6e } }
			})
			{
				DiagnosticEngine diagnostics;
				Encoder encoder({ 64 }, diagnostics);
				AstNode instruction{ AstKind::Instruction, {}, std::string(mnemonic), std::string(operands) };
				std::vector<std::uint8_t> bytes;
				Assert::IsTrue(encoder.encode_instruction(instruction, bytes));
				Assert::IsTrue(bytes == expected);
			}

			for (const auto& [mnemonic, operands] : {
				std::pair<std::string_view, std::string_view>{ "STOS", "BYTE PTR FS:[rdi]" },
				{ "STOS", "BYTE PTR DS:[rdi]" },
				{ "SCAS", "BYTE PTR FS:[rdi]" },
				{ "SCAS", "BYTE PTR DS:[rdi]" },
				{ "MOVS", "BYTE PTR FS:[rdi], BYTE PTR [rsi]" },
				{ "MOVS", "BYTE PTR DS:[rdi], BYTE PTR [rsi]" },
				{ "CMPS", "BYTE PTR [rsi], BYTE PTR DS:[rdi]" },
				{ "CMPS", "BYTE PTR [rsi], BYTE PTR FS:[rdi]" },
				{ "INS", "BYTE PTR FS:[rdi], DX" },
				{ "INS", "BYTE PTR DS:[rdi], DX" }
			})
			{
				DiagnosticEngine diagnostics;
				Encoder encoder({ 64 }, diagnostics);
				AstNode instruction{ AstKind::Instruction, {}, std::string(mnemonic), std::string(operands) };
				std::vector<std::uint8_t> bytes;
				Assert::IsFalse(encoder.encode_instruction(instruction, bytes));
				Assert::IsTrue(bytes.empty());
			}
		}

		TEST_METHOD(EncoderCoversUnsuffixedStringDefaultsAcrossModes)
		{
			DiagnosticEngine diagnostics;
			Encoder encoder16({ 16 }, diagnostics);
			Encoder encoder32({ 32 }, diagnostics);
			Encoder encoder64({ 64 }, diagnostics);
			const std::array<std::pair<std::string_view, std::uint8_t>, 7> cases{{
				{ "movs", std::uint8_t{ 0xa5 } }, { "stos", std::uint8_t{ 0xab } }, { "lods", std::uint8_t{ 0xad } }, { "scas", std::uint8_t{ 0xaf } },
				{ "cmps", std::uint8_t{ 0xa7 } }, { "ins", std::uint8_t{ 0x6d } }, { "outs", std::uint8_t{ 0x6f } }
			}};
			for (const auto& [mnemonic, opcode] : cases)
			{
				AstNode instruction{ AstKind::Instruction, {}, std::string(mnemonic), {} };
				for (auto* encoder : { &encoder16, &encoder32, &encoder64 })
				{
					std::vector<std::uint8_t> bytes;
					Assert::IsTrue(encoder->encode_instruction(instruction, bytes));
					Assert::IsTrue(bytes == std::vector<std::uint8_t>{ opcode });
				}
			}
		}

		TEST_METHOD(EncoderHandlesRepeatPrefixedStringInstructions)
		{
			const std::array<std::pair<std::string_view, std::uint8_t>, 7> forms{{
				{ "movs", std::uint8_t{ 0xa5 } }, { "stos", std::uint8_t{ 0xab } }, { "lods", std::uint8_t{ 0xad } }, { "scas", std::uint8_t{ 0xaf } },
				{ "cmps", std::uint8_t{ 0xa7 } }, { "ins", std::uint8_t{ 0x6d } }, { "outs", std::uint8_t{ 0x6f } }
			}};
			for (const auto& [mnemonic, opcode] : forms)
			{
				const bool conditional = mnemonic == "cmps" || mnemonic == "scas";
				for (const auto prefix : { "REP", "REPE", "REPZ" })
				{
					DiagnosticEngine diagnostics;
					Encoder encoder64({ 64 }, diagnostics);
					AstNode instruction{ AstKind::Instruction, {}, std::string(prefix) + " " + std::string(mnemonic), {} };
					std::vector<std::uint8_t> bytes;
					Assert::AreEqual(prefix == std::string_view("REP") || conditional,
						encoder64.encode_instruction(instruction, bytes));
					if (prefix == std::string_view("REP") || conditional)
						Assert::IsTrue(bytes == std::vector<std::uint8_t>{ 0xf3, opcode });
				}
				for (const auto prefix : { "REPNE", "REPNZ" })
				{
					DiagnosticEngine diagnostics;
					Encoder encoder64({ 64 }, diagnostics);
					AstNode instruction{ AstKind::Instruction, {}, std::string(prefix) + " " + std::string(mnemonic), {} };
					std::vector<std::uint8_t> bytes;
					Assert::AreEqual(conditional, encoder64.encode_instruction(instruction, bytes));
					if (conditional) Assert::IsTrue(bytes == std::vector<std::uint8_t>{ 0xf2, opcode });
				}
			}
		}

		TEST_METHOD(AssemblerRelaxesSymbolBranchesAtRel8Boundaries)
		{
			const auto assemble = [](std::string source)
			{
				DiagnosticEngine diagnostics;
				Parser parser({ 32 }, diagnostics);
				const auto parsed = parser.parse(source, "rel8-boundaries.asm");
				Assembler assembler({ 32 }, diagnostics);
				auto result = assembler.assemble(parsed);
				Assert::IsFalse(diagnostics.has_errors());
				return result;
			};

			std::string source = "jmp target\n";
			for (int i = 0; i < 127; ++i) source += "db 0\n";
			source += "target:\n";
			const auto forward_max = assemble(source);
			Assert::AreEqual(std::uint64_t(129), forward_max.symbols.at("TARGET"));
			Assert::IsTrue(forward_max.bytes[0] == 0xeb && forward_max.bytes[1] == 0x7f);

			source = "jmp target\n";
			for (int i = 0; i < 128; ++i) source += "db 0\n";
			source += "target:\n";
			const auto forward_overflow = assemble(source);
			Assert::AreEqual(std::uint64_t(133), forward_overflow.symbols.at("TARGET"));
			Assert::IsTrue((std::vector<std::uint8_t>(forward_overflow.bytes.begin(), forward_overflow.bytes.begin() + 5) ==
				std::vector<std::uint8_t>{ 0xe9, 0x80, 0x00, 0x00, 0x00 }));

			source = "target:\n";
			for (int i = 0; i < 126; ++i) source += "db 0\n";
			source += "jmp target\n";
			const auto backward_min = assemble(source);
			Assert::AreEqual(std::uint64_t(0), backward_min.symbols.at("TARGET"));
			Assert::IsTrue(backward_min.bytes[126] == 0xeb && backward_min.bytes[127] == 0x80);

			source = "target:\n";
			for (int i = 0; i < 127; ++i) source += "db 0\n";
			source += "jmp target\n";
			const auto backward_overflow = assemble(source);
			Assert::IsTrue((std::vector<std::uint8_t>(backward_overflow.bytes.end() - 5, backward_overflow.bytes.end()) ==
				std::vector<std::uint8_t>{ 0xe9, 0x7c, 0xff, 0xff, 0xff }));
		}

		TEST_METHOD(AssemblerRelaxesCascadedBranchesAndRecomputesAlignment)
		{
			DiagnosticEngine diagnostics;
			Parser parser({ 32 }, diagnostics);
			std::string source = "jmp target\njmp far\n";
			for (int i = 0; i < 123; ++i) source += "db 0\n";
			source += "target:\n";
			for (int i = 0; i < 130; ++i) source += "db 0\n";
			source += "far:\n";
			Assembler assembler({ 32 }, diagnostics);
			const auto result = assembler.assemble(parser.parse(source, "cascade.asm"));
			Assert::IsFalse(diagnostics.has_errors());
			Assert::IsTrue((std::vector<std::uint8_t>(result.bytes.begin(), result.bytes.begin() + 10) ==
				std::vector<std::uint8_t>{ 0xe9, 0x80, 0x00, 0x00, 0x00, 0xe9, 0xfd, 0x00, 0x00, 0x00 }));
			Assert::AreEqual(std::uint64_t(133), result.symbols.at("TARGET"));
			Assert::AreEqual(std::uint64_t(263), result.symbols.at("FAR"));

			diagnostics.clear();
			source = "jmp target\n";
			for (int i = 0; i < 127; ++i) source += "db 0\n";
			source += "ALIGN 16\ntarget:\n";
			const auto aligned = assembler.assemble(parser.parse(source, "branch-align.asm"));
			Assert::IsFalse(diagnostics.has_errors());
			Assert::IsTrue((std::vector<std::uint8_t>(aligned.bytes.begin(), aligned.bytes.begin() + 5) ==
				std::vector<std::uint8_t>{ 0xe9, 0x8b, 0x00, 0x00, 0x00 }));
			Assert::AreEqual(std::uint64_t(144), aligned.symbols.at("TARGET"));
		}

		TEST_METHOD(AssemblerWidensConditionalBranchesForTargetBitness)
		{
			for (const auto bitness : { std::uint8_t{ 16 }, std::uint8_t{ 32 } })
			{
				DiagnosticEngine diagnostics;
				Parser parser({ bitness }, diagnostics);
				std::string source = "jz target\n";
				for (int i = 0; i < 128; ++i) source += "db 0\n";
				source += "target:\n";
				Assembler assembler({ bitness }, diagnostics);
				const auto result = assembler.assemble(parser.parse(source, "conditional-relaxation.asm"));
				Assert::IsFalse(diagnostics.has_errors());
				Assert::AreEqual(std::uint64_t(bitness == 16 ? 132 : 134), result.symbols.at("TARGET"));
				if (bitness == 16)
					Assert::IsTrue((std::vector<std::uint8_t>(result.bytes.begin(), result.bytes.begin() + 4) ==
						std::vector<std::uint8_t>{ 0x0f, 0x84, 0x80, 0x00 }));
				else
					Assert::IsTrue((std::vector<std::uint8_t>(result.bytes.begin(), result.bytes.begin() + 6) ==
						std::vector<std::uint8_t>{ 0x0f, 0x84, 0x80, 0x00, 0x00, 0x00 }));
			}
		}

		TEST_METHOD(AssemblerClassifiesCallAndJumpDuringLayout)
		{
			DiagnosticEngine diagnostics;
			Parser parser({ 32 }, diagnostics);
			Assembler assembler({ 32 }, diagnostics);
			const auto result = assembler.assemble(parser.parse("call target\njmp target\ntarget:\nret\n", "call-jump-layout.asm"));
			Assert::IsFalse(diagnostics.has_errors());
			Assert::IsTrue((result.bytes == std::vector<std::uint8_t>{ 0xe8, 0x02, 0x00, 0x00, 0x00, 0xeb, 0x00, 0xc3 }));
			Assert::AreEqual(std::uint64_t(7), result.symbols.at("TARGET"));
		}

		TEST_METHOD(AssemblerRejectsUnresolvedBranchWithoutPartialLayout)
		{
			DiagnosticEngine diagnostics;
			Parser parser({ 32 }, diagnostics);
			Assembler assembler({ 32 }, diagnostics);
			const auto result = assembler.assemble(parser.parse("db 1\njmp missing\n", "unresolved-branch.asm"));
			Assert::IsTrue(diagnostics.has_errors());
			Assert::IsTrue(result.bytes.empty());
			Assert::IsTrue(result.sections.empty());
			Assert::IsTrue(result.symbols.empty());
			Assert::IsTrue(diagnostics.diagnostics().back().code == DiagCode::UndefinedSymbol);
		}

		TEST_METHOD(AssemblerRelocationsUseSectionRelativeOffsetsAndAllowCrossSectionTargets)
		{
			DiagnosticEngine diagnostics;
			Parser parser({ 32 }, diagnostics);
			AssemblerOptions options{ 32 };
			options.preserve_symbolic_fixups = true;
			Assembler assembler(options, diagnostics);
			const auto result = assembler.assemble(parser.parse(
				"CODE SEGMENT\ndb 1\njmp data_target\nCODE ENDS\nDATA SEGMENT\ndata_target:\nret\nDATA ENDS\n",
				"cross-section-fixup.asm"));
			Assert::IsFalse(diagnostics.has_errors());
			Assert::AreEqual(std::size_t(2), result.sections.size());
			Assert::AreEqual(std::size_t(1), result.relocations.size());
			Assert::AreEqual(std::size_t(0), result.relocations[0].section_index);
			Assert::AreEqual(std::uint64_t(2), result.relocations[0].offset);
			Assert::AreEqual(std::string("DATA_TARGET"), result.relocations[0].target_symbol);
		}

		TEST_METHOD(AssemblerPreservesExternalCallFixupInObjectMode)
		{
			DiagnosticEngine diagnostics;
			Parser parser({ 32 }, diagnostics);
			AssemblerOptions options{ 32 };
			options.preserve_symbolic_fixups = true;
			Assembler assembler(options, diagnostics);
			const auto result = assembler.assemble(parser.parse("call imported\nEXTERN imported:PROC\n", "external-call.asm"));
			Assert::IsFalse(diagnostics.has_errors());
			Assert::AreEqual(std::size_t(1), result.relocations.size());
			Assert::AreEqual(std::uint64_t(1), result.relocations[0].offset);
			Assert::AreEqual(std::string("IMPORTED"), result.relocations[0].target_symbol);
			Assert::IsTrue(result.relocations[0].kind == RelocationKind::PcRelative32);
		}

		TEST_METHOD(AssemblerPreservesRelativeFixupsForLocalAndExternalSymbols)
		{
			DiagnosticEngine diagnostics;
			Parser parser({ 64 }, diagnostics);
			AssemblerOptions options{ 64 };
			options.emit_flat_image = false;
			options.preserve_symbolic_fixups = true;
			Assembler assembler(options, diagnostics);
			const auto result = assembler.assemble(parser.parse(
				"start:\ncall local_target\njmp external_target\nlocal_target:\nret\nEXTERN external_target:PROC\n",
				"object-fixups.asm"));
			Assert::IsFalse(diagnostics.has_errors());
			Assert::AreEqual(std::size_t(2), result.relocations.size());
			Assert::AreEqual(std::size_t(0), result.relocations[0].section_index);
			Assert::AreEqual(std::uint64_t(1), result.relocations[0].offset);
			Assert::IsTrue(result.relocations[0].kind == RelocationKind::PcRelative32);
			Assert::AreEqual(static_cast<std::uint8_t>(4), result.relocations[0].width);
			Assert::AreEqual(static_cast<std::uint8_t>(4), result.relocations[0].pc_bias);
			Assert::AreEqual(std::string("LOCAL_TARGET"), result.relocations[0].target_symbol);
			Assert::AreEqual(std::int64_t(0), result.relocations[0].addend);
			Assert::AreEqual(std::uint64_t(6), result.relocations[1].offset);
			Assert::IsTrue(result.relocations[1].kind == RelocationKind::PcRelative32);
			Assert::AreEqual(std::string("EXTERNAL_TARGET"), result.relocations[1].target_symbol);
			Assert::IsTrue(result.sections[0].bytes[1] == 0 && result.sections[0].bytes[2] == 0 &&
				result.sections[0].bytes[3] == 0 && result.sections[0].bytes[4] == 0);
			Assert::IsTrue(result.symbol_records.size() == 3);
			Assert::IsTrue(result.bitness == 64);
			Assert::IsTrue(result.symbol_table.find("EXTERNAL_TARGET")->binding == SymbolBinding::External);
			Assert::AreEqual(std::uint64_t(11), result.sections[0].size);
		}

		TEST_METHOD(AssemblerRelocationModeRejectsUnknownTargetWithoutPartialModule)
		{
			DiagnosticEngine diagnostics;
			Parser parser({ 32 }, diagnostics);
			AssemblerOptions options{ 32 };
			options.preserve_symbolic_fixups = true;
			Assembler assembler(options, diagnostics);
			const auto result = assembler.assemble(parser.parse("jmp missing\n", "unknown-relocation.asm"));
			Assert::IsTrue(diagnostics.has_errors());
			Assert::IsTrue(result.sections.empty());
			Assert::IsTrue(result.relocations.empty());
			Assert::IsTrue(diagnostics.diagnostics().back().code == DiagCode::UndefinedSymbol);
		}

		TEST_METHOD(AssemblerFlatModeKeepsLocalRelativeBytesWithoutRelocations)
		{
			DiagnosticEngine diagnostics;
			Parser parser({ 32 }, diagnostics);
			Assembler assembler({ 32 }, diagnostics);
			const auto result = assembler.assemble(parser.parse("jmp target\ndb 1\ntarget:\nret\n", "flat-fixups.asm"));
			Assert::IsFalse(diagnostics.has_errors());
			Assert::IsTrue(result.relocations.empty());
			Assert::IsTrue((std::vector<std::uint8_t>(result.bytes.begin(), result.bytes.begin() + 3) ==
				std::vector<std::uint8_t>{ 0xeb, 0x01, 0x01 }));
		}

		TEST_METHOD(AssemblerReturnsNoPartialStateOnLayoutFailureAndConcatenatesSections)
		{
			DiagnosticEngine diagnostics;
			Parser parser({ 32 }, diagnostics);
			Assembler assembler({ 32 }, diagnostics);
			const auto duplicate = assembler.assemble(parser.parse("label:\ndb 1\nlabel:\n", "duplicate-label.asm"));
			Assert::IsTrue(diagnostics.has_errors());
			Assert::IsTrue(duplicate.bytes.empty());
			Assert::IsTrue(duplicate.sections.empty());
			Assert::IsTrue(duplicate.symbols.empty());

			diagnostics.clear();
			const auto multi = parser.parse("A SEGMENT\ndb 1\nA ENDS\nB SEGMENT\ndb 2\nB ENDS\n", "multiple-sections.asm");
			const auto flat = assembler.assemble(multi);
			Assert::IsFalse(diagnostics.has_errors());
			Assert::IsTrue((flat.bytes == std::vector<std::uint8_t>{ 1, 2 }));
			Assert::AreEqual(std::size_t(2), flat.sections.size());

			diagnostics.clear();
			AssemblerOptions section_options{ 32 };
			section_options.emit_flat_image = false;
			Assembler section_assembler(section_options, diagnostics);
			const auto sectioned = section_assembler.assemble(multi);
			Assert::IsFalse(diagnostics.has_errors());
			Assert::IsTrue(sectioned.bytes.empty());
			Assert::AreEqual(std::size_t(2), sectioned.sections.size());
			Assert::IsTrue((sectioned.sections[0].bytes == std::vector<std::uint8_t>{ 1 }));
			Assert::IsTrue((sectioned.sections[1].bytes == std::vector<std::uint8_t>{ 2 }));
		}

		TEST_METHOD(AssemblerResolvesGroupsAndSymbolBindings)
		{
			DiagnosticEngine diagnostics;
			Parser parser({ 32 }, diagnostics);
			const auto parsed = parser.parse(
				"CODESEG SEGMENT\nentry:\ndb 1\nCODESEG ENDS\nDATASEG SEGMENT\nprivate_value:\ndb 2\nDATASEG ENDS\n"
				"IMAGE GROUP CODESEG, DATASEG\nPUBLIC entry\nPRIVATE private_value\nEXTERN imported:DWORD\n",
				"groups-bindings.asm");
			Assembler assembler({ 32 }, diagnostics);
			const auto result = assembler.assemble(parsed);
			Assert::IsFalse(diagnostics.has_errors());
			Assert::AreEqual(std::size_t(1), result.groups.size());
			Assert::AreEqual(std::string("IMAGE"), result.groups[0].name);
			Assert::AreEqual(std::size_t(2), result.groups[0].sections.size());
			Assert::AreEqual(std::string("IMAGE"), result.sections[0].group);
			Assert::AreEqual(std::string("IMAGE"), result.sections[1].group);
			Assert::IsTrue((result.bytes == std::vector<std::uint8_t>{ 1, 2 }));

			const auto* entry = result.symbol_table.find("entry");
			Assert::IsNotNull(entry);
			Assert::IsTrue(entry->binding == SymbolBinding::Public);
			const auto* private_value = result.symbol_table.find("private_value");
			Assert::IsNotNull(private_value);
			Assert::IsTrue(private_value->binding == SymbolBinding::Private);
			const auto* imported = result.symbol_table.find("imported");
			Assert::IsNotNull(imported);
			Assert::IsTrue(imported->kind == SymbolKind::External);
			Assert::IsTrue(imported->binding == SymbolBinding::External);
			Assert::IsFalse(imported->defined);
			Assert::AreEqual(std::string("DWORD"), imported->declared_type);
			Assert::IsTrue(result.symbols.find("IMPORTED") == result.symbols.end());
		}

		TEST_METHOD(AssemblerRejectsInvalidGroupAndSymbolDeclarationsAtomically)
		{
			DiagnosticEngine diagnostics;
			Parser parser({ 32 }, diagnostics);
			Assembler assembler({ 32 }, diagnostics);
			const auto unknown_member = parser.parse("CODESEG SEGMENT\ndb 1\nCODESEG ENDS\nIMAGE GROUP CODESEG, MISSING\n", "bad-group.asm");
			const auto invalid_group = assembler.assemble(unknown_member);
			Assert::IsTrue(diagnostics.has_errors());
			Assert::IsTrue(invalid_group.bytes.empty());
			Assert::IsTrue(invalid_group.groups.empty());
			Assert::IsTrue(invalid_group.sections.empty());

			diagnostics.clear();
			const auto conflict = parser.parse("entry:\ndb 1\nPUBLIC entry\nPRIVATE entry\n", "binding-conflict.asm");
			const auto invalid_binding = assembler.assemble(conflict);
			Assert::IsTrue(diagnostics.has_errors());
			Assert::IsTrue(invalid_binding.bytes.empty());
			Assert::IsTrue(invalid_binding.symbol_table.entries().empty());

			diagnostics.clear();
			const auto unresolved_public = parser.parse("PUBLIC absent\n", "unresolved-public.asm");
			const auto invalid_public = assembler.assemble(unresolved_public);
			Assert::IsTrue(diagnostics.has_errors());
			Assert::IsTrue(invalid_public.bytes.empty());
			Assert::IsTrue(invalid_public.symbol_table.entries().empty());
		}

		TEST_METHOD(AssemblerEvaluatesCheckedIntegerExpressionsAndLabelData)
		{
			DiagnosticEngine diagnostics;
			Parser parser({ 32 }, diagnostics);
			const auto parsed = parser.parse("db (2 + 3) * 4, 1 << 3, 0F0h & 0Fh\nstart:\ndw finish - start\nfinish:\ndb 0\n", "expressions.asm");
			Assembler assembler({ 32 }, diagnostics);
			const auto result = assembler.assemble(parsed);
			Assert::IsFalse(diagnostics.has_errors());
			Assert::IsTrue((result.bytes == std::vector<std::uint8_t>{ 20, 8, 0, 2, 0, 0 }));
			Assert::AreEqual(std::uint64_t(3), result.symbols.at("START"));
			Assert::AreEqual(std::uint64_t(5), result.symbols.at("FINISH"));

			diagnostics.clear();
			const auto aligned_parse = parser.parse("db 1\nALIGN (1 << 3)\nafter:\ndb 2\n", "align-expression.asm");
			const auto aligned = assembler.assemble(aligned_parse);
			Assert::IsFalse(diagnostics.has_errors());
			Assert::IsTrue((aligned.bytes == std::vector<std::uint8_t>{ 1, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 2 }));
			Assert::AreEqual(std::uint64_t(8), aligned.symbols.at("AFTER"));

			diagnostics.clear();
			const auto invalid_parse = parser.parse("db 1 / 0\n", "division-by-zero.asm");
			const auto invalid = assembler.assemble(invalid_parse);
			Assert::IsTrue(invalid.bytes.empty());
			Assert::IsTrue(diagnostics.has_errors());
			Assert::IsTrue(diagnostics.diagnostics().back().code == DiagCode::InvalidExpression);
		}

		TEST_METHOD(AssemblerResolvesTypedSymbolsAndConstantExpressions)
		{
			DiagnosticEngine diagnostics;
			Parser parser({ 32 }, diagnostics);
			const auto parsed = parser.parse(
				"COUNT EQU 2\nWIDTH = COUNT * 2\nstart:\ndb COUNT DUP(WIDTH)\nALIGN WIDTH\nfinish:\ndw finish - start\n",
				"symbol-table.asm");
			Assembler assembler({ 32 }, diagnostics);
			const auto result = assembler.assemble(parsed);
			Assert::IsFalse(diagnostics.has_errors());
			Assert::IsTrue((result.bytes == std::vector<std::uint8_t>{ 4, 4, 0x90, 0x90, 4, 0 }));
			Assert::AreEqual(std::uint64_t(0), result.symbols.at("START"));
			Assert::AreEqual(std::uint64_t(4), result.symbols.at("FINISH"));
			Assert::IsTrue(result.symbols.find("COUNT") == result.symbols.end());

			const auto* count = result.symbol_table.find("count");
			Assert::IsNotNull(count);
			Assert::IsTrue(count->kind == SymbolKind::Constant);
			Assert::AreEqual(std::int64_t(2), count->value);
			const auto* finish = result.symbol_table.find("finish");
			Assert::IsNotNull(finish);
			Assert::IsTrue(finish->kind == SymbolKind::Label);
			Assert::AreEqual(std::string("FLAT"), finish->section);
			Assert::AreEqual(std::uint64_t(4), finish->offset);
			Assert::AreEqual(std::uint32_t(6), finish->location.line);
			Assert::AreEqual(std::int64_t(8), *result.symbol_table.evaluate("WIDTH + (FINISH - START)"));
		}

		TEST_METHOD(AssemblerReportsDuplicateAndUnresolvedConstants)
		{
			DiagnosticEngine diagnostics;
			Parser parser({ 32 }, diagnostics);
			Assembler assembler({ 32 }, diagnostics);
			auto result = assembler.assemble(parser.parse("VALUE EQU 1\nvalue = 2\n", "duplicate-constant.asm"));
			Assert::IsTrue(result.bytes.empty());
			Assert::IsTrue(diagnostics.has_errors());
			Assert::IsTrue(diagnostics.diagnostics().back().code == DiagCode::RedefinedSymbol);

			diagnostics.clear();
			result = assembler.assemble(parser.parse("VALUE EQU MISSING + 1\n", "unresolved-constant.asm"));
			Assert::IsTrue(result.bytes.empty());
			Assert::IsTrue(diagnostics.has_errors());
			Assert::IsTrue(diagnostics.diagnostics().back().code == DiagCode::InvalidExpression);
			Assert::AreEqual(std::uint32_t(1), diagnostics.diagnostics().back().location.line);
		}

		TEST_METHOD(AssemblerExpandsNestedDupAndZeroFillsUninitializedData)
		{
			DiagnosticEngine diagnostics;
			Parser parser({ 32 }, diagnostics);
			const auto parsed = parser.parse("db 2 dup(1, 2 dup(3))\ndw 2 dup(1, 2)\ndd ?\n", "dup.asm");
			Assembler assembler({ 32 }, diagnostics);
			const auto result = assembler.assemble(parsed);
			Assert::IsFalse(diagnostics.has_errors());
			Assert::IsTrue((result.bytes == std::vector<std::uint8_t>{
				1, 3, 3, 1, 3, 3, 1, 0, 2, 0, 1, 0, 2, 0, 0, 0, 0, 0 }));

			diagnostics.clear();
			const auto invalid = assembler.assemble(parser.parse("db -1 dup(2)\n", "invalid-dup.asm"));
			Assert::IsTrue(invalid.bytes.empty());
			Assert::IsTrue(diagnostics.has_errors());
			Assert::IsTrue(diagnostics.diagnostics().back().code == DiagCode::InvalidExpression);
		}

		TEST_METHOD(EncoderRequiresClForVariableShiftCounts)
		{
			DiagnosticEngine diagnostics;
			Encoder encoder({ 32 }, diagnostics);
			const std::array<std::pair<std::string_view, std::uint8_t>, 7> shifts{{
				{ "rol", std::uint8_t{ 0 } }, { "ror", std::uint8_t{ 1 } }, { "rcl", std::uint8_t{ 2 } }, { "rcr", std::uint8_t{ 3 } },
				{ "shl", std::uint8_t{ 4 } }, { "shr", std::uint8_t{ 5 } }, { "sar", std::uint8_t{ 7 } }
			}};
			for (const auto& [mnemonic, extension] : shifts)
			{
				AstNode instruction{ AstKind::Instruction, {}, std::string(mnemonic), "al, cl" };
				std::vector<std::uint8_t> bytes;
				Assert::IsTrue(encoder.encode_instruction(instruction, bytes));
				Assert::AreEqual(std::size_t(2), bytes.size());
				Assert::AreEqual(std::uint8_t(0xd2), bytes[0]);
				Assert::AreEqual(static_cast<std::uint8_t>(0xc0 | (extension << 3)), bytes[1]);

				diagnostics.clear();
				instruction.operands = "al, bl";
				bytes.clear();
				Assert::IsFalse(encoder.encode_instruction(instruction, bytes));
				Assert::IsTrue(diagnostics.has_errors());
				Assert::IsTrue(diagnostics.diagnostics().back().code == DiagCode::NoInstructionForm);
			}
		}

		TEST_METHOD(EncoderCoversVexScalarAndPackedDoubleForms)
		{
			DiagnosticEngine diagnostics;
			Encoder encoder({ 64 }, diagnostics);
			AstNode instruction{ AstKind::Instruction, {}, "vaddss", "xmm0, xmm1, xmm2" };
			std::vector<std::uint8_t> bytes;
			Assert::IsTrue(encoder.encode_instruction(instruction, bytes));
			Assert::IsTrue((bytes == std::vector<std::uint8_t>{ 0xc5, 0xf2, 0x58, 0xc2 }));

			instruction.directive = "vaddsd";
			bytes.clear();
			Assert::IsTrue(encoder.encode_instruction(instruction, bytes));
			Assert::IsTrue((bytes == std::vector<std::uint8_t>{ 0xc5, 0xf3, 0x58, 0xc2 }));

			instruction.directive = "vsubpd";
			bytes.clear();
			Assert::IsTrue(encoder.encode_instruction(instruction, bytes));
			Assert::IsTrue((bytes == std::vector<std::uint8_t>{ 0xc5, 0xf1, 0x5c, 0xc2 }));

			instruction.operands = "ymm0, ymm1, ymm2";
			bytes.clear();
			Assert::IsTrue(encoder.encode_instruction(instruction, bytes));
			Assert::IsTrue((bytes == std::vector<std::uint8_t>{ 0xc5, 0xf5, 0x5c, 0xc2 }));

			instruction.operands = "xmm8, xmm1, xmm2";
			bytes.clear();
			Assert::IsTrue(encoder.encode_instruction(instruction, bytes));
			Assert::IsTrue((bytes == std::vector<std::uint8_t>{ 0xc5, 0x71, 0x5c, 0xc2 }));

			instruction.operands = "xmm0, xmm1, OWORD PTR [rax]";
			bytes.clear();
			Assert::IsTrue(encoder.encode_instruction(instruction, bytes));
			Assert::IsTrue((bytes == std::vector<std::uint8_t>{ 0xc5, 0xf1, 0x5c, 0x00 }));

			instruction.operands = "xmm0, xmm1, OWORD PTR [r8]";
			bytes.clear();
			Assert::IsTrue(encoder.encode_instruction(instruction, bytes));
			Assert::IsTrue((bytes == std::vector<std::uint8_t>{ 0xc4, 0xc1, 0x71, 0x5c, 0x00 }));

			Encoder encoder32({ 32 }, diagnostics);
			instruction.directive = "vaddss";
			instruction.operands = "xmm0, xmm1, DWORD PTR [eax]";
			bytes.clear();
			Assert::IsTrue(encoder32.encode_instruction(instruction, bytes));
			Assert::IsTrue((bytes == std::vector<std::uint8_t>{ 0xc5, 0xf2, 0x58, 0x00 }));

			instruction.operands = "xmm0, xmm1, QWORD PTR [eax]";
			bytes.clear();
			Assert::IsFalse(encoder32.encode_instruction(instruction, bytes));
			Assert::IsTrue(diagnostics.has_errors());

			for (const auto& [mnemonic, operand, expected] : {
				std::tuple<std::string_view, std::string_view, std::vector<std::uint8_t>>{
					"invept", "ecx, OWORD PTR [eax]", { 0x66, 0x0f, 0x38, 0x80, 0x08 } },
				{ "invvpid", "ecx, OWORD PTR [eax]", { 0x66, 0x0f, 0x38, 0x81, 0x08 } }
			})
			{
				instruction.directive = mnemonic;
				instruction.operands = operand;
				bytes.clear();
				Assert::IsTrue(encoder32.encode_instruction(instruction, bytes));
				Assert::IsTrue(bytes == expected);
			}
		}

		TEST_METHOD(EncoderCoversAddedX87MmxAndSseForms)
		{
			DiagnosticEngine diagnostics;
			Encoder encoder({ 32 }, diagnostics);
			AstNode instruction{ AstKind::Instruction, {}, "fild", "WORD PTR [eax]" };
			std::vector<std::uint8_t> bytes;
			Assert::IsTrue(encoder.encode_instruction(instruction, bytes));
			Assert::IsTrue((bytes == std::vector<std::uint8_t>{ 0xdf, 0x00 }));

			instruction.operands = "DWORD PTR [eax]";
			bytes.clear();
			Assert::IsTrue(encoder.encode_instruction(instruction, bytes));
			Assert::IsTrue((bytes == std::vector<std::uint8_t>{ 0xdb, 0x00 }));

			instruction.directive = "paddw";
			instruction.operands = "mm0, mm1";
			bytes.clear();
			Assert::IsTrue(encoder.encode_instruction(instruction, bytes));
			Assert::IsTrue((bytes == std::vector<std::uint8_t>{ 0x0f, 0xfd, 0xc1 }));

			instruction.directive = "psubb";
			instruction.operands = "mm0, QWORD PTR [eax]";
			bytes.clear();
			Assert::IsTrue(encoder.encode_instruction(instruction, bytes));
			Assert::IsTrue((bytes == std::vector<std::uint8_t>{ 0x0f, 0xf8, 0x00 }));

			instruction.directive = "paddw";
			instruction.operands = "xmm0, xmm1";
			bytes.clear();
			Assert::IsTrue(encoder.encode_instruction(instruction, bytes));
			Assert::IsTrue((bytes == std::vector<std::uint8_t>{ 0x66, 0x0f, 0xfd, 0xc1 }));

			instruction.directive = "subss";
			instruction.operands = "xmm0, DWORD PTR [eax]";
			bytes.clear();
			Assert::IsTrue(encoder.encode_instruction(instruction, bytes));
			Assert::IsTrue((bytes == std::vector<std::uint8_t>{ 0xf3, 0x0f, 0x5c, 0x00 }));

			instruction.directive = "subsd";
			instruction.operands = "xmm0, QWORD PTR [eax]";
			bytes.clear();
			Assert::IsTrue(encoder.encode_instruction(instruction, bytes));
			Assert::IsTrue((bytes == std::vector<std::uint8_t>{ 0xf2, 0x0f, 0x5c, 0x00 }));

			instruction.directive = "subss";
			instruction.operands = "xmm0, QWORD PTR [eax]";
			bytes.clear();
			Assert::IsFalse(encoder.encode_instruction(instruction, bytes));
			Assert::IsTrue(diagnostics.has_errors());
		}

		TEST_METHOD(EncoderRejectsAddedFormsWhenFeaturesAreDisabled)
		{
			EncoderOptions options{ 32 };
			options.enabled_features &= ~feature_mask(CpuFeature::Mmx);
			DiagnosticEngine diagnostics;
			Encoder encoder(options, diagnostics);
			AstNode instruction{ AstKind::Instruction, {}, "paddw", "mm0, mm1" };
			std::vector<std::uint8_t> bytes;
			Assert::IsFalse(encoder.encode_instruction(instruction, bytes));
			Assert::IsTrue(diagnostics.has_errors());

			options.enabled_features = EncoderOptions{ 32 }.enabled_features & ~feature_mask(CpuFeature::Sse2);
			DiagnosticEngine sse_diagnostics;
			Encoder sse_encoder(options, sse_diagnostics);
			instruction.directive = "paddw";
			instruction.operands = "xmm0, xmm1";
			bytes.clear();
			Assert::IsFalse(sse_encoder.encode_instruction(instruction, bytes));
			Assert::IsTrue(sse_diagnostics.has_errors());

			options.enabled_features = EncoderOptions{ 32 }.enabled_features & ~feature_mask(CpuFeature::K3D);
			DiagnosticEngine k3d_diagnostics;
			Encoder k3d_encoder(options, k3d_diagnostics);
			instruction.directive = "pfrcp";
			instruction.operands = "mm0, mm1";
			bytes.clear();
			Assert::IsFalse(k3d_encoder.encode_instruction(instruction, bytes));
			Assert::IsTrue(k3d_diagnostics.has_errors());
		}

		TEST_METHOD(EncoderCoversExtendedWordRegistersAndBranchBoundaries)
		{
			DiagnosticEngine diagnostics;
			EncoderOptions options{ 64 };
			Encoder encoder(options, diagnostics);
			AstNode instruction{ AstKind::Instruction, {}, "mov", "r8w, r9w" };
			std::vector<std::uint8_t> bytes;
			Assert::IsTrue(encoder.encode_instruction(instruction, bytes));
			Assert::IsTrue((bytes == std::vector<std::uint8_t>{ 0x66, 0x45, 0x8b, 0xc1 }));

			instruction.directive = "jng";
			instruction.operands = "0x20";
			EncoderOptions branch_options{ 32 };
			branch_options.relative_size = 16;
			Encoder branch_encoder(branch_options, diagnostics);
			bytes.clear();
			Assert::IsTrue(branch_encoder.encode_instruction(instruction, bytes));
			Assert::IsTrue((bytes == std::vector<std::uint8_t>{ 0x0f, 0x8e, 0x1c, 0x00 }));

			instruction.directive = "jmp";
			EncoderOptions short_options{ 32 };
			short_options.relative_size = 8;
			Encoder short_encoder(short_options, diagnostics);
			bytes.clear();
			instruction.operands = "129";
			Assert::IsTrue(short_encoder.encode_instruction(instruction, bytes));
			Assert::IsTrue((bytes == std::vector<std::uint8_t>{ 0xeb, 0x7f }));

			bytes.clear();
			instruction.operands = "-126";
			Assert::IsTrue(short_encoder.encode_instruction(instruction, bytes));
			Assert::IsTrue((bytes == std::vector<std::uint8_t>{ 0xeb, 0x80 }));

			bytes.clear();
			instruction.operands = "130";
			Assert::IsFalse(short_encoder.encode_instruction(instruction, bytes));
			bytes.clear();
			instruction.operands = "-127";
			Assert::IsFalse(short_encoder.encode_instruction(instruction, bytes));
			Assert::IsTrue(diagnostics.has_errors());
		}

		TEST_METHOD(EncoderRejectsDisabledGenerationAndExtendedRegistersOutsideX64)
		{
			EncoderOptions restricted{ 32 };
			restricted.enabled_features &= ~feature_mask(CpuFeature::F686);
			DiagnosticEngine restricted_diagnostics;
			Encoder restricted_encoder(restricted, restricted_diagnostics);
			AstNode instruction{ AstKind::Instruction, {}, "cmovz", "eax, ebx" };
			std::vector<std::uint8_t> bytes;
			Assert::IsFalse(restricted_encoder.encode_instruction(instruction, bytes));
			Assert::IsTrue(restricted_diagnostics.has_errors());
			Assert::AreEqual(static_cast<int>(DiagCode::CpuFeatureDisabled),
				static_cast<int>(restricted_diagnostics.diagnostics().back().code));

			DiagnosticEngine mode_diagnostics;
			Encoder encoder32({ 32 }, mode_diagnostics);
			instruction.directive = "mov";
			instruction.operands = "r8w, r9w";
			bytes.clear();
			Assert::IsFalse(encoder32.encode_instruction(instruction, bytes));
			Assert::IsTrue(mode_diagnostics.has_errors());
		}

		TEST_METHOD(EncoderRestrictsRexOnlyByteRegistersToX64)
		{
			const std::array<std::pair<std::string_view, std::uint8_t>, 4> registers{{
				{ "spl", std::uint8_t{ 0xe0 } }, { "bpl", std::uint8_t{ 0xe8 } },
				{ "sil", std::uint8_t{ 0xf0 } }, { "dil", std::uint8_t{ 0xf8 } }
			}};
			for (const std::uint8_t bitness : { std::uint8_t{ 16 }, std::uint8_t{ 32 } })
			{
				DiagnosticEngine diagnostics;
				Encoder encoder({ bitness }, diagnostics);
				for (const auto& [name, unused_modrm] : registers)
				{
					static_cast<void>(unused_modrm);
					AstNode instruction{ AstKind::Instruction, {}, "mov", std::string(name) + ", al" };
					std::vector<std::uint8_t> bytes;
					Assert::IsFalse(encoder.encode_instruction(instruction, bytes));
					Assert::IsTrue(bytes.empty());
					Assert::IsTrue(diagnostics.diagnostics().back().code == DiagCode::InvalidRegister);
					diagnostics.clear();
				}
			}

			DiagnosticEngine diagnostics;
			Encoder encoder64({ 64 }, diagnostics);
			for (const auto& [name, modrm] : registers)
			{
				AstNode instruction{ AstKind::Instruction, {}, "mov", std::string(name) + ", al" };
				std::vector<std::uint8_t> bytes;
				Assert::IsTrue(encoder64.encode_instruction(instruction, bytes));
				Assert::IsTrue((bytes == std::vector<std::uint8_t>{ 0x40, 0x8a, modrm }));
			}
		}

		TEST_METHOD(EncoderCoversSetccByteFormsAcrossModes)
		{
			const std::array<std::pair<std::string_view, std::uint8_t>, 6> forms{{
				{ "seto", std::uint8_t{ 0x90 } }, { "setb", std::uint8_t{ 0x92 } }, { "setz", std::uint8_t{ 0x94 } },
				{ "setp", std::uint8_t{ 0x9a } }, { "setl", std::uint8_t{ 0x9c } }, { "setg", std::uint8_t{ 0x9f } }
			}};
			for (const auto& [mnemonic, opcode] : forms)
			{
				for (const std::uint8_t bitness : { std::uint8_t{ 16 }, std::uint8_t{ 32 }, std::uint8_t{ 64 } })
				{
					DiagnosticEngine diagnostics;
					Encoder encoder({ bitness }, diagnostics);
					AstNode instruction{ AstKind::Instruction, {}, std::string(mnemonic), "al" };
					std::vector<std::uint8_t> bytes;
					Assert::IsTrue(encoder.encode_instruction(instruction, bytes));
					Assert::IsTrue((bytes == std::vector<std::uint8_t>{ 0x0f, opcode, 0xc0 }));
				}

				DiagnosticEngine memory_diagnostics;
				Encoder memory_encoder({ 32 }, memory_diagnostics);
				AstNode memory_instruction{ AstKind::Instruction, {}, std::string(mnemonic), "BYTE PTR [eax]" };
				std::vector<std::uint8_t> memory_bytes;
				Assert::IsTrue(memory_encoder.encode_instruction(memory_instruction, memory_bytes));
				Assert::IsTrue((memory_bytes == std::vector<std::uint8_t>{ 0x0f, opcode, 0x00 }));
			}
		}

		TEST_METHOD(EncoderCoversCmpxchgAndXaddLegacyAndQwordForms)
		{
			struct Case
			{
				std::string_view mnemonic;
				std::string_view operands;
				std::uint8_t bitness;
				std::vector<std::uint8_t> expected;
			};
			const std::array<Case, 8> cases{{
				{ "cmpxchg", "ax, cx", 16, { 0x0f, 0xb1, 0xc8 } },
				{ "cmpxchg", "eax, ecx", 32, { 0x0f, 0xb1, 0xc8 } },
				{ "cmpxchg", "rax, rcx", 64, { 0x48, 0x0f, 0xb1, 0xc8 } },
				{ "cmpxchg", "al, cl", 64, { 0x0f, 0xb0, 0xc8 } },
				{ "xadd", "ax, cx", 16, { 0x0f, 0xc1, 0xc8 } },
				{ "xadd", "eax, ecx", 32, { 0x0f, 0xc1, 0xc8 } },
				{ "xadd", "rax, rcx", 64, { 0x48, 0x0f, 0xc1, 0xc8 } },
				{ "xadd", "al, cl", 64, { 0x0f, 0xc0, 0xc8 } }
			}};
			for (const auto& test : cases)
			{
				DiagnosticEngine diagnostics;
				Encoder encoder({ test.bitness }, diagnostics);
				AstNode instruction{ AstKind::Instruction, {}, std::string(test.mnemonic), std::string(test.operands) };
				std::vector<std::uint8_t> bytes;
				Assert::IsTrue(encoder.encode_instruction(instruction, bytes));
				Assert::IsTrue(bytes == test.expected);
			}

			for (const auto mnemonic : { "cmpxchg", "xadd" })
			{
				DiagnosticEngine diagnostics;
				Encoder encoder32({ 32 }, diagnostics);
				AstNode instruction{ AstKind::Instruction, {}, mnemonic, "rax, rcx" };
				std::vector<std::uint8_t> bytes;
				Assert::IsFalse(encoder32.encode_instruction(instruction, bytes));
				Assert::IsTrue(bytes.empty());
			}
		}

		TEST_METHOD(EncoderCoversBswapDwordAndQwordForms)
		{
			for (const auto& [bitness, mnemonic, operands, expected] : {
				std::tuple<std::uint8_t, std::string_view, std::string_view, std::vector<std::uint8_t>>{ 32, "bswap", "eax", { 0x0f, 0xc8 } },
				{ 64, "bswap", "eax", { 0x0f, 0xc8 } },
				{ 64, "bswap", "rax", { 0x48, 0x0f, 0xc8 } },
				{ 64, "bswap", "r8d", { 0x41, 0x0f, 0xc8 } },
				{ 64, "bswap", "r8", { 0x49, 0x0f, 0xc8 } }
			})
			{
				DiagnosticEngine diagnostics;
				Encoder encoder({ bitness }, diagnostics);
				AstNode instruction{ AstKind::Instruction, {}, std::string(mnemonic), std::string(operands) };
				std::vector<std::uint8_t> bytes;
				Assert::IsTrue(encoder.encode_instruction(instruction, bytes));
				Assert::IsTrue(bytes == expected);
			}

			for (const auto& [bitness, operands] : {
				std::pair<std::uint8_t, std::string_view>{ std::uint8_t{ 16 }, "ax" },
				{ std::uint8_t{ 32 }, "rax" }
			})
			{
				DiagnosticEngine diagnostics;
				Encoder encoder({ bitness }, diagnostics);
				AstNode instruction{ AstKind::Instruction, {}, "bswap", std::string(operands) };
				std::vector<std::uint8_t> bytes;
				Assert::IsFalse(encoder.encode_instruction(instruction, bytes));
				Assert::IsTrue(bytes.empty());
			}
		}

		TEST_METHOD(EncoderCoversImulWordMultiOperandForms)
		{
			struct Case
			{
				std::string_view operands;
				std::vector<std::uint8_t> expected16;
				std::vector<std::uint8_t> expected32;
				std::vector<std::uint8_t> expected64;
			};
			const std::array<Case, 3> cases{{
				{ "ax, bx", { 0x0f, 0xaf, 0xc3 }, { 0x66, 0x0f, 0xaf, 0xc3 }, { 0x66, 0x0f, 0xaf, 0xc3 } },
				{ "ax, bx, 7", { 0x6b, 0xc3, 0x07 }, { 0x66, 0x6b, 0xc3, 0x07 }, { 0x66, 0x6b, 0xc3, 0x07 } },
				{ "ax, bx, 4660", { 0x69, 0xc3, 0x34, 0x12 }, { 0x66, 0x69, 0xc3, 0x34, 0x12 }, { 0x66, 0x69, 0xc3, 0x34, 0x12 } }
			}};
			for (const auto& test : cases)
			{
				for (const auto& [bitness, expected] : {
					std::pair<std::uint8_t, const std::vector<std::uint8_t>&>{ std::uint8_t{ 16 }, test.expected16 },
					{ std::uint8_t{ 32 }, test.expected32 }, { std::uint8_t{ 64 }, test.expected64 }
				})
				{
					DiagnosticEngine diagnostics;
					Encoder encoder({ bitness }, diagnostics);
					AstNode instruction{ AstKind::Instruction, {}, "imul", std::string(test.operands) };
					std::vector<std::uint8_t> bytes;
					Assert::IsTrue(encoder.encode_instruction(instruction, bytes));
					Assert::IsTrue(bytes == expected);
				}
			}
		}

		TEST_METHOD(EncoderCoversXchgByteAndWidthForms)
		{
			struct Case
			{
				std::uint8_t bitness;
				std::string_view operands;
				std::vector<std::uint8_t> expected;
			};
			const std::array<Case, 8> cases{{
				{ 16, "al, cl", { 0x86, 0xc1 } }, { 32, "al, cl", { 0x86, 0xc1 } },
				{ 64, "al, cl", { 0x86, 0xc1 } }, { 16, "ax, cx", { 0x87, 0xc1 } },
				{ 32, "eax, ecx", { 0x87, 0xc1 } }, { 64, "rax, rcx", { 0x48, 0x87, 0xc1 } },
				{ 32, "BYTE PTR [eax], cl", { 0x86, 0x08 } }, { 64, "cl, BYTE PTR [rax]", { 0x86, 0x08 } }
			}};
			for (const auto& test : cases)
			{
				DiagnosticEngine diagnostics;
				Encoder encoder({ test.bitness }, diagnostics);
				AstNode instruction{ AstKind::Instruction, {}, "xchg", std::string(test.operands) };
				std::vector<std::uint8_t> bytes;
				Assert::IsTrue(encoder.encode_instruction(instruction, bytes));
				Assert::IsTrue(bytes == test.expected);
			}
		}

		TEST_METHOD(EncoderCoversSegmentRegisterMovForms)
		{
			for (const auto& [bitness, operands, expected] : {
				std::tuple<std::uint8_t, std::string_view, std::vector<std::uint8_t>>{ 16, "ax, ds", { 0x8c, 0xd8 } },
				{ 32, "ax, ds", { 0x8c, 0xd8 } },
				{ 64, "ax, ds", { 0x8c, 0xd8 } },
				{ 16, "ds, ax", { 0x8e, 0xd8 } },
				{ 32, "ds, ax", { 0x8e, 0xd8 } },
				{ 64, "ds, ax", { 0x8e, 0xd8 } },
				{ 64, "rax, fs", { 0x48, 0x8c, 0xe0 } },
				{ 64, "fs, rax", { 0x48, 0x8e, 0xe0 } },
				{ 32, "WORD PTR [eax], ds", { 0x8c, 0x18 } },
				{ 32, "ds, WORD PTR [eax]", { 0x8e, 0x18 } },
				{ 64, "QWORD PTR [rax], fs", { 0x48, 0x8c, 0x20 } },
				{ 64, "fs, QWORD PTR [rax]", { 0x48, 0x8e, 0x20 } }
			})
			{
				DiagnosticEngine diagnostics;
				Encoder encoder({ bitness }, diagnostics);
				AstNode instruction{ AstKind::Instruction, {}, "mov", std::string(operands) };
				std::vector<std::uint8_t> bytes;
				Assert::IsTrue(encoder.encode_instruction(instruction, bytes));
				Assert::IsTrue(bytes == expected);
			}

			for (const auto& [bitness, operands] : {
				std::pair<std::uint8_t, std::string_view>{ std::uint8_t{ 16 }, "cs, ax" },
				{ std::uint8_t{ 32 }, "cs, ax" }, { std::uint8_t{ 64 }, "cs, rax" }
			})
			{
				DiagnosticEngine diagnostics;
				Encoder encoder({ bitness }, diagnostics);
				AstNode instruction{ AstKind::Instruction, {}, "mov", std::string(operands) };
				std::vector<std::uint8_t> bytes;
				Assert::IsFalse(encoder.encode_instruction(instruction, bytes));
				Assert::IsTrue(bytes.empty());
			}

			DiagnosticEngine diagnostics;
			EncoderOptions options{ 16 };
			options.enabled_features = assemblerlib::feature_mask(assemblerlib::CpuFeature::F8086);
			Encoder encoder(options, diagnostics);
			AstNode instruction{ AstKind::Instruction, {}, "mov", "ax, fs" };
			std::vector<std::uint8_t> bytes;
			Assert::IsFalse(encoder.encode_instruction(instruction, bytes));
			Assert::IsTrue(bytes.empty());
		}

		TEST_METHOD(AssemblerRelaxesBranchesAlignsAndReportsMissingLabels)
		{
			// Placeholder test hook.
			DiagnosticEngine diagnostics;
			Parser parser({ 32 }, diagnostics);
			std::string source = "jmp target\n";
			for (int i = 0; i < 200; ++i) source += "db 0\n";
			source += "target:\n";
			auto parsed = parser.parse(source, "relax.asm");
			Assembler assembler({ 32 }, diagnostics);
			const auto result = assembler.assemble(parsed);
			Assert::IsFalse(diagnostics.has_errors());
			Assert::AreEqual(std::size_t(205), result.bytes.size());
			Assert::IsTrue((std::vector<std::uint8_t>(result.bytes.begin(), result.bytes.begin() + 5) ==
				std::vector<std::uint8_t>{ 0xe9, 0xc8, 0x00, 0x00, 0x00 }));
			Assert::AreEqual(std::uint64_t(205), result.symbols.at("TARGET"));

			diagnostics.clear();
			source = "jz target\n";
			for (int i = 0; i < 200; ++i) source += "db 0\n";
			source += "target:\n";
			parsed = parser.parse(source, "jcc-relax.asm");
			const auto conditional = assembler.assemble(parsed);
			Assert::IsFalse(diagnostics.has_errors());
			Assert::IsTrue((std::vector<std::uint8_t>(conditional.bytes.begin(), conditional.bytes.begin() + 6) ==
				std::vector<std::uint8_t>{ 0x0f, 0x84, 0xc8, 0x00, 0x00, 0x00 }));
			Assert::AreEqual(std::uint64_t(206), conditional.symbols.at("TARGET"));

			diagnostics.clear();
			Parser parser16({ 16 }, diagnostics);
			source = "jmp target\n";
			for (int i = 0; i < 140; ++i) source += "db 0\n";
			source += "target:\n";
			parsed = parser16.parse(source, "relax16.asm");
			Assembler assembler16({ 16 }, diagnostics);
			const auto near16 = assembler16.assemble(parsed);
			Assert::IsFalse(diagnostics.has_errors());
			Assert::IsTrue((std::vector<std::uint8_t>(near16.bytes.begin(), near16.bytes.begin() + 3) ==
				std::vector<std::uint8_t>{ 0xe9, 0x8c, 0x00 }));
			Assert::AreEqual(std::uint64_t(143), near16.symbols.at("TARGET"));

			diagnostics.clear();
			parsed = parser.parse("top:\njmp top\n", "backward.asm");
			const auto backward = assembler.assemble(parsed);
			Assert::IsFalse(diagnostics.has_errors());
			Assert::IsTrue((backward.bytes == std::vector<std::uint8_t>{ 0xeb, 0xfe }));

			diagnostics.clear();
			parsed = parser.parse("db 1\nALIGN 4\nafter:\ndb 2\n", "align.asm");
			const auto aligned = assembler.assemble(parsed);
			Assert::IsFalse(diagnostics.has_errors());
			Assert::IsTrue((aligned.bytes == std::vector<std::uint8_t>{ 0x01, 0x90, 0x90, 0x90, 0x02 }));
			Assert::AreEqual(std::uint64_t(4), aligned.symbols.at("AFTER"));

			diagnostics.clear();
			parsed = parser.parse("jmp missing\n", "undefined.asm");
			const auto unresolved = assembler.assemble(parsed);
			Assert::IsTrue(unresolved.bytes.empty());
			Assert::IsTrue(diagnostics.has_errors());
			Assert::AreEqual(static_cast<int>(DiagCode::UndefinedSymbol),
				static_cast<int>(diagnostics.diagnostics().back().code));
		}

		TEST_METHOD(EncoderCoversX87StackAndMemoryForms)
		{
			DiagnosticEngine diagnostics;
			Encoder encoder({ 32 }, diagnostics);
			std::vector<std::uint8_t> bytes;
			AstNode instruction{ AstKind::Instruction, {}, "fld", "ST(3)" };
			Assert::IsTrue(encoder.encode_instruction(instruction, bytes));
			Assert::IsTrue((bytes == std::vector<std::uint8_t>{ 0xd9, 0xc3 }));

			instruction = AstNode{ AstKind::Instruction, {}, "fstp", "ST(2)" };
			bytes.clear();
			Assert::IsTrue(encoder.encode_instruction(instruction, bytes));
			Assert::IsTrue((bytes == std::vector<std::uint8_t>{ 0xdd, 0xda }));

			instruction = AstNode{ AstKind::Instruction, {}, "fxch", "ST(4)" };
			bytes.clear();
			Assert::IsTrue(encoder.encode_instruction(instruction, bytes));
			Assert::IsTrue((bytes == std::vector<std::uint8_t>{ 0xd9, 0xcc }));

			instruction = AstNode{ AstKind::Instruction, {}, "fadd", "ST(0), ST(2)" };
			bytes.clear();
			Assert::IsTrue(encoder.encode_instruction(instruction, bytes));
			Assert::IsTrue((bytes == std::vector<std::uint8_t>{ 0xd8, 0xc2 }));

			instruction = AstNode{ AstKind::Instruction, {}, "fadd", "ST(2), ST(0)" };
			bytes.clear();
			Assert::IsTrue(encoder.encode_instruction(instruction, bytes));
			Assert::IsTrue((bytes == std::vector<std::uint8_t>{ 0xdc, 0xc2 }));

			instruction = AstNode{ AstKind::Instruction, {}, "fmul", "ST(0), ST(1)" };
			bytes.clear();
			Assert::IsTrue(encoder.encode_instruction(instruction, bytes));
			Assert::IsTrue((bytes == std::vector<std::uint8_t>{ 0xd8, 0xc9 }));

			instruction = AstNode{ AstKind::Instruction, {}, "fsub", "ST(0), ST(3)" };
			bytes.clear();
			Assert::IsTrue(encoder.encode_instruction(instruction, bytes));
			Assert::IsTrue((bytes == std::vector<std::uint8_t>{ 0xd8, 0xe3 }));

			instruction = AstNode{ AstKind::Instruction, {}, "fdivr", "ST(0), ST(2)" };
			bytes.clear();
			Assert::IsTrue(encoder.encode_instruction(instruction, bytes));
			Assert::IsTrue((bytes == std::vector<std::uint8_t>{ 0xd8, 0xfa }));

			instruction = AstNode{ AstKind::Instruction, {}, "fabs", {} };
			bytes.clear();
			Assert::IsTrue(encoder.encode_instruction(instruction, bytes));
			Assert::IsTrue((bytes == std::vector<std::uint8_t>{ 0xd9, 0xe1 }));

			instruction = AstNode{ AstKind::Instruction, {}, "fld1", {} };
			bytes.clear();
			Assert::IsTrue(encoder.encode_instruction(instruction, bytes));
			Assert::IsTrue((bytes == std::vector<std::uint8_t>{ 0xd9, 0xe8 }));

			instruction = AstNode{ AstKind::Instruction, {}, "fld", "TBYTE PTR [eax]" };
			bytes.clear();
			Assert::IsTrue(encoder.encode_instruction(instruction, bytes));
			Assert::IsTrue((bytes == std::vector<std::uint8_t>{ 0xdb, 0x28 }));

			instruction = AstNode{ AstKind::Instruction, {}, "fstp", "TBYTE PTR [eax]" };
			bytes.clear();
			Assert::IsTrue(encoder.encode_instruction(instruction, bytes));
			Assert::IsTrue((bytes == std::vector<std::uint8_t>{ 0xdb, 0x38 }));
		}

		TEST_METHOD(PreprocessorExpandsMacroWithParametersAndLocalLabels)
		{
			DiagnosticEngine diagnostics;
			Preprocessor preprocessor({}, diagnostics);
			const auto result = preprocessor.process(
				"emit MACRO reg\nLOCAL again\nagain: mov reg, 1\nENDM\nemit eax\nemit ebx\n", "macro.asm");
			Assert::IsFalse(diagnostics.has_errors());
			Assert::IsTrue(result.text.find("MOV EAX, 1") != std::string::npos || result.text.find("mov eax, 1") != std::string::npos);
			const auto first_local = result.text.find("__MLOCAL1_AGAIN");
			const auto second_local = result.text.find("__MLOCAL2_AGAIN");
			Assert::IsTrue(first_local != std::string::npos);
			Assert::IsTrue(second_local != std::string::npos);
			Assert::AreEqual(std::size_t(2), result.line_locations.size());
		}

		TEST_METHOD(PreprocessorSupportsRequiredAndDefaultMacroArguments)
		{
			DiagnosticEngine diagnostics;
			Preprocessor preprocessor({}, diagnostics);
			const auto result = preprocessor.process(
				"emit MACRO value:REQ, count:=<2>\nREPEAT count\ndb value\nENDM\nENDM\n"
				"emit 7\n"
				"emit 8, 1\n", "macro-arguments.asm");
			Assert::IsFalse(diagnostics.has_errors());
			Assert::AreEqual(std::size_t(3), static_cast<std::size_t>(std::count(result.text.begin(), result.text.end(), '\n')));
			Assert::IsTrue(result.text.find("db 7") != std::string::npos);
			Assert::IsTrue(result.text.find("db 8") != std::string::npos);
		}

		TEST_METHOD(PreprocessorRejectsInvalidMacroArgumentCounts)
		{
			for (const auto* invocation : { "emit", "emit 1, 2, 3" })
			{
				DiagnosticEngine diagnostics;
				Preprocessor preprocessor({}, diagnostics);
				preprocessor.process(
					"emit MACRO value:REQ, count:=<2>\ndb value\nENDM\n" + std::string(invocation) + "\n",
					"invalid-macro-arguments.asm");
				Assert::IsTrue(diagnostics.has_errors());
				Assert::IsTrue(diagnostics.diagnostics().back().code == DiagCode::InvalidMacroArguments);
			}
		}

		TEST_METHOD(PreprocessorPreservesQuotedAndNestedMacroArguments)
		{
			DiagnosticEngine diagnostics;
			Preprocessor preprocessor({}, diagnostics);
			const auto result = preprocessor.process(
				"emit MACRO first, second, third\ndb first\ndb second\ndb third\nENDM\n"
				"emit \"a,b\", \"a\"\"b,c\", <1,(2,3)>\n", "macro-quoted-args.asm");
			Assert::IsFalse(diagnostics.has_errors());
			Assert::AreEqual(std::string("db \"a,b\"\ndb \"a\"\"b,c\"\ndb <1,(2,3)>\n"), result.text);
		}

		TEST_METHOD(PreprocessorRecursivelyExpandsNestedMacrosAndPreservesSymbolBoundaries)
		{
			DiagnosticEngine diagnostics;
			Preprocessor preprocessor({}, diagnostics);
			const auto result = preprocessor.process(
				"VALUE EQU 7\n"
				"inner MACRO value\n db value\nENDM\n"
				"outer MACRO value\n inner value\nENDM\n"
				"outer VALUE\n"
				"db VALUE2, 'VALUE'\n", "nested-macros.asm");
			Assert::IsFalse(diagnostics.has_errors());
			Assert::IsTrue(result.text.find("db 7") != std::string::npos);
			Assert::IsTrue(result.text.find("VALUE2") != std::string::npos);
			Assert::IsTrue(result.text.find("'VALUE'") != std::string::npos);
			Assert::AreEqual(std::size_t(2), result.line_locations.size());
			Assert::AreEqual(std::size_t(2), result.line_locations[0].macro_stack.size());
		}

		TEST_METHOD(PreprocessorExpandsChainedEquatesInEmittedSource)
		{
			DiagnosticEngine diagnostics;
			Preprocessor preprocessor({}, diagnostics);
			const auto result = preprocessor.process(
				"BASE EQU 7\nALIAS EQU BASE\nDB ALIAS, ALIAS2, 'ALIAS'\n",
				"chained-equate-output.asm");

			Assert::IsFalse(diagnostics.has_errors());
			Assert::AreEqual(std::string("DB 7, ALIAS2, 'ALIAS'\n"), result.text);
		}

		TEST_METHOD(PreprocessorSupportsMasmConditionalsAndIterationBlocks)
		{
			DiagnosticEngine diagnostics;
			Preprocessor preprocessor({}, diagnostics);
			const auto result = preprocessor.process(
				"FLAG EQU 1\n"
				"IFDEF FLAG\nA\nENDIF\n"
				"IFNDEF MISSING\nB\nENDIF\n"
				"IFB <>\nC\nENDIF\n"
				"IFNB <x>\nD\nENDIF\n"
				"IFIDNI <MiXeD>, <mixed>\nE\nENDIF\n"
				"IFE 0\nF\nENDIF\n"
				"FOR item, <one,two>\ndb item\nENDM\n"
				"FORC ch, <xy>\ndb ch\nENDM\n"
				"REPEAT 2\nG\nENDM\n");
			Assert::IsFalse(diagnostics.has_errors());
			for (const auto* expected : { "A", "B", "C", "D", "E", "F", "db one", "db two", "db x", "db y" })
				Assert::IsTrue(result.text.find(expected) != std::string::npos);
			Assert::AreEqual(std::size_t(2), static_cast<std::size_t>(std::count(result.text.begin(), result.text.end(), 'G')));
		}

		TEST_METHOD(PreprocessorIgnoresCommentsOutsideStringLiterals)
		{
			DiagnosticEngine diagnostics;
			Preprocessor preprocessor({}, diagnostics);
			const auto result = preprocessor.process(
				"IF 1 ; conditional comment\n"
				"db 'left;right' ; trailing comment\n"
				"ELSE ; alternate branch comment\n"
				"bad_branch\n"
				"ENDIF ; closing comment\n",
				"preprocessor-comments.asm");

			Assert::IsFalse(diagnostics.has_errors());
			Assert::AreEqual(std::string("db 'left;right'\n"), result.text);
		}

		TEST_METHOD(PreprocessorEvaluatesDecimalSuffixInConditionals)
		{
			DiagnosticEngine diagnostics;
			Preprocessor preprocessor({}, diagnostics);
			const auto result = preprocessor.process(
				"IF 10D EQ 10\nuppercase_suffix\nENDIF\n"
				"IF 10d EQ 0Ah\nlowercase_suffix\nENDIF\n",
				"decimal-conditionals.asm");

			Assert::IsFalse(diagnostics.has_errors());
			Assert::IsTrue(result.text.find("uppercase_suffix") != std::string::npos);
			Assert::IsTrue(result.text.find("lowercase_suffix") != std::string::npos);
		}

		TEST_METHOD(PreprocessorEvaluatesHexadecimalPrefixInConditionals)
		{
			DiagnosticEngine diagnostics;
			Preprocessor preprocessor({}, diagnostics);
			const auto result = preprocessor.process(
				"IF 0xA EQ 10\nprefixed_hex\nENDIF\n", "hex-prefix-conditional.asm");

			Assert::IsFalse(diagnostics.has_errors());
			Assert::IsTrue(result.text.find("prefixed_hex") != std::string::npos);
		}

		TEST_METHOD(PreprocessorValidatesForAndForcHeaders)
		{
			DiagnosticEngine valid_diagnostics;
			Preprocessor valid_preprocessor({}, valid_diagnostics);
			const auto valid = valid_preprocessor.process(
				"FOR item, <one,two>\ndb item\nENDM\n"
				"FOR item=<three,four>\ndb item\nENDM\n"
				"FORC ch, <xy>\ndb ch\nENDM\n"
				"FOR item, <>\ndb item\nENDM\n", "valid-iteration.asm");
			Assert::IsFalse(valid_diagnostics.has_errors());
			Assert::AreEqual(std::string("db one\ndb two\ndb three\ndb four\ndb x\ndb y\n"), valid.text);

			const std::vector<std::pair<std::string, std::uint32_t>> invalid_headers{
				{ "FOR item\nENDM\n", 1 },
				{ "FOR item, <a>, <b>\nENDM\n", 1 },
				{ "FOR 1item, <a>\nENDM\n", 1 },
				{ "FOR item=\nENDM\n", 1 },
				{ "FORC ch, <x>=<y>\nENDM\n", 1 },
				{ "FORC ch\nENDM\n", 1 }
			};
			for (const auto& [source, expected_line] : invalid_headers)
			{
				DiagnosticEngine diagnostics;
				Preprocessor preprocessor({}, diagnostics);
				preprocessor.process(source, "invalid-iteration.asm");
				Assert::AreEqual(std::size_t(1), diagnostics.error_count());
				Assert::IsTrue(diagnostics.diagnostics().front().code == DiagCode::InvalidMacroArguments);
				Assert::AreEqual(expected_line, diagnostics.diagnostics().front().location.line);
				Assert::AreEqual(std::string("invalid-iteration.asm"), diagnostics.diagnostics().front().location.file);
			}
		}

		TEST_METHOD(PreprocessorIfdefRecognizesDefinedMacros)
		{
			DiagnosticEngine diagnostics;
			Preprocessor preprocessor({}, diagnostics);
			const auto result = preprocessor.process(
				"emit MACRO\ndb 1\nENDM\n"
				"IFDEF emit\nA\nENDIF\n"
				"IFNDEF emit\nB\nENDIF\n"
				"IFNDEF missing_macro\nC\nENDIF\n", "macro-ifdef.asm");
			Assert::IsFalse(diagnostics.has_errors());
			Assert::IsTrue(result.text.find("A") != std::string::npos);
			Assert::IsTrue(result.text.find("B") == std::string::npos);
			Assert::IsTrue(result.text.find("C") != std::string::npos);
		}

		TEST_METHOD(PreprocessorEvaluatesIfbAndIfnbAfterMacroSubstitution)
		{
			DiagnosticEngine diagnostics;
			Preprocessor preprocessor({}, diagnostics);
			const auto result = preprocessor.process(
				"check MACRO value\n"
				"IFB value\nempty_case\nELSE\nnonempty_case\nENDIF\n"
				"IFNB value\nnonempty_case\nELSE\nempty_case\nENDIF\n"
				"ENDM\n"
				"check\n"
				"check <>\n"
				"check <text>\n", "macro-ifb.asm");
			Assert::IsFalse(diagnostics.has_errors());
			Assert::AreEqual(std::string(
				"empty_case\nempty_case\nempty_case\nempty_case\nnonempty_case\nnonempty_case\n"), result.text);
		}

		TEST_METHOD(PreprocessorExpandsTextEquAsWholeIdentifier)
		{
			DiagnosticEngine diagnostics;
			Preprocessor preprocessor({}, diagnostics);
			const auto result = preprocessor.process("TEXTVALUE TEXTEQU <BYTE PTR>\ndb TEXTVALUE, TEXTVALUE2\n", "textequ.asm");
			Assert::IsFalse(diagnostics.has_errors());
			Assert::IsTrue(result.text.find("db BYTE PTR, TEXTVALUE2") != std::string::npos);
		}

		TEST_METHOD(PreprocessorResolvesIncludesAndReportsExpansionDepth)
		{
			const auto root = std::filesystem::temp_directory_path() /
				("assembler-phase3-include-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
			std::filesystem::create_directories(root);
			const auto include_path = root / "values.inc";
			{
				std::ofstream include(include_path);
				include << "FROM_INCLUDE DB 3\n";
			}
			DiagnosticEngine diagnostics;
			Preprocessor preprocessor({}, diagnostics);
			const auto source_path = root / "main.asm";
			const auto result = preprocessor.process("INCLUDE \"values.inc\"\n", source_path.string());
			Assert::IsFalse(diagnostics.has_errors());
			Assert::IsTrue(result.text.find("FROM_INCLUDE") != std::string::npos);
			Assert::AreEqual(include_path.string(), result.line_locations.front().file);
			std::filesystem::remove_all(root);

			DiagnosticEngine depth_diagnostics;
			PreprocessorOptions options;
			options.maximum_expansion_depth = 2;
			Preprocessor bounded(options, depth_diagnostics);
			bounded.process("a MACRO\nb\nENDM\nb MACRO\nc\nENDM\nc MACRO\ndb 1\nENDM\na\n", "depth.asm");
			Assert::IsTrue(depth_diagnostics.has_errors());
			Assert::IsTrue(depth_diagnostics.diagnostics().back().code == DiagCode::UnterminatedConstruct);
		}

		TEST_METHOD(ParserBuildsNestedStructuresAndInvokeArguments)
		{
			DiagnosticEngine diagnostics;
			Parser parser({ 64 }, diagnostics);
			const auto result = parser.parse("Outer STRUCT\ninner STRUCT\nvalue DD ?\ninner ENDS\nOuter ENDS\nfoo PROTO a:DWORD\nINVOKE foo, 1\n");
			Assert::IsFalse(diagnostics.has_errors());
			Assert::AreEqual(std::size_t(3), result.nodes.size());
			Assert::IsTrue(result.nodes[0].kind == AstKind::Structure);
			Assert::IsTrue(result.nodes[0].children[0].kind == AstKind::Structure);
			Assert::IsTrue(result.nodes[1].kind == AstKind::Prototype);
			Assert::IsTrue(result.nodes[2].kind == AstKind::Invoke);
			Assert::AreEqual(std::size_t(2), result.nodes[2].attributes.size());
		}

		TEST_METHOD(ParserPreservesDoubledQuotesAndNestedInvokeArguments)
		{
			DiagnosticEngine diagnostics;
			Parser parser({ 64 }, diagnostics);
			const auto result = parser.parse("INVOKE foo, \"a\"\"b,c\", (x, y), [z, w], <a, b>\n");

			Assert::IsFalse(diagnostics.has_errors());
			Assert::AreEqual(std::size_t(1), result.nodes.size());
			Assert::AreEqual(std::size_t(5), result.nodes.front().attributes.size());
			Assert::AreEqual(std::string("foo"), result.nodes.front().attributes[0]);
			Assert::AreEqual(std::string("\"a\"\"b,c\""), result.nodes.front().attributes[1]);
			Assert::AreEqual(std::string("(x, y)"), result.nodes.front().attributes[2]);
			Assert::AreEqual(std::string("[z, w]"), result.nodes.front().attributes[3]);
			Assert::AreEqual(std::string("<a, b>"), result.nodes.front().attributes[4]);
		}

		TEST_METHOD(ParserIgnoresCommentsOutsideStringLiterals)
		{
			DiagnosticEngine diagnostics;
			Parser parser({ 64 }, diagnostics);
			const auto result = parser.parse(
				"; full-line comment\n"
				"message DB 'left;right' ; trailing comment\n",
				"comments.asm");

			Assert::IsFalse(diagnostics.has_errors());
			Assert::AreEqual(std::size_t(1), result.nodes.size());
			Assert::IsTrue(result.nodes.front().kind == AstKind::Data);
			Assert::AreEqual(std::string("'left;right'"), result.nodes.front().operands);
		}

		TEST_METHOD(ParserClassifiesMasmV8DeclarationsDataAndControlFlow)
		{
			DiagnosticEngine diagnostics;
			Parser parser({ 64 }, diagnostics);
			const auto result = parser.parse(
				".MODEL flat\n.DATA\nbytes DB 1, 2 DUP(0)\nwide TBYTE ?\nvector OWORD ?\nlarge YWORD ?\n"
				"ALIGN 16\nEVEN\n.CODE\nCODESEG SEGMENT USE64\nCODESEG ENDS\nDGROUP GROUP CODESEG\n"
				"Flags RECORD low:1, high:2\nDWORDPTR TYPEDEF PTR DWORD\n"
				"Outer STRUCT\nChoice UNION\nword DW ?\nChoice ENDS\nOuter ENDS\n"
				"entry PROC PRIVATE\nLOCAL temp:DWORD\nfoo PROTO arg:DWORD\nINVOKE foo, 1\n"
				".IF eax == 0\nNOP\n.ELSEIF eax == 1\nNOP\n.ELSE\nNOP\n.ENDIF\n"
				".WHILE eax != 0\nNOP\n.ENDW\n.REPEAT\nNOP\n.UNTIL eax == 0\nentry ENDP\n");
			Assert::IsFalse(diagnostics.has_errors());
			Assert::AreEqual(std::size_t(15), result.nodes.size());
			Assert::IsTrue(result.nodes[0].kind == AstKind::Directive);
			Assert::IsTrue(result.nodes[2].kind == AstKind::Data);
			Assert::IsTrue(result.nodes[6].kind == AstKind::Alignment);
			Assert::IsTrue(result.nodes[10].kind == AstKind::Group);
			Assert::IsTrue(result.nodes[11].kind == AstKind::Record);
			Assert::IsTrue(result.nodes[12].kind == AstKind::Typedef);
			Assert::IsTrue(result.nodes[13].kind == AstKind::Structure);
			Assert::IsTrue(result.nodes[13].children[0].kind == AstKind::Union);
			Assert::IsTrue(result.nodes[14].kind == AstKind::Procedure);
			Assert::IsTrue(result.nodes[14].children[0].kind == AstKind::Declaration);
			Assert::IsTrue(result.nodes[14].children[1].kind == AstKind::Prototype);
			Assert::IsTrue(result.nodes[14].children[2].kind == AstKind::Invoke);
			Assert::IsTrue(result.nodes[14].children[3].kind == AstKind::Conditional);
			Assert::IsTrue(result.nodes[14].children[4].kind == AstKind::Loop);
			Assert::IsTrue(result.nodes[14].children[5].kind == AstKind::Loop);
			const auto& if_body = result.nodes[14].children[3].children;
			Assert::AreEqual(std::size_t(5), if_body.size());
			Assert::AreEqual(std::string(".ELSEIF"), if_body[1].directive);
			Assert::AreEqual(std::string(".ELSE"), if_body[3].directive);
		}

		TEST_METHOD(ParserPreservesMasmModelAndSectionDirectiveOperands)
		{
			DiagnosticEngine diagnostics;
			Parser parser({ 64 }, diagnostics);
			const auto result = parser.parse(
				".MODEL flat, C\n"
				".DATA\n"
				".DATA?\n"
				".CONST\n"
				".CODE entry\n"
				"ASSUME CS:CODE, DS:DATA\n"
				"OPTION CASEMAP:NONE\n",
				"model-sections.asm");

			Assert::IsFalse(diagnostics.has_errors());
			Assert::AreEqual(std::size_t(7), result.nodes.size());
			const std::vector<std::pair<std::string, std::string>> expected{
				{ ".MODEL", "flat, C" }, { ".DATA", "" }, { ".DATA?", "" },
				{ ".CONST", "" }, { ".CODE", "entry" },
				{ "ASSUME", "CS:CODE, DS:DATA" }, { "OPTION", "CASEMAP:NONE" }
			};
			for (std::size_t index = 0; index < expected.size(); ++index)
			{
				Assert::IsTrue(result.nodes[index].kind == AstKind::Directive);
				Assert::AreEqual(expected[index].first, result.nodes[index].directive);
				Assert::AreEqual(expected[index].second, result.nodes[index].operands);
				Assert::AreEqual(std::string("model-sections.asm"), result.nodes[index].location.file);
				Assert::AreEqual(static_cast<std::uint32_t>(index + 1), result.nodes[index].location.line);
			}
		}

		TEST_METHOD(ParserPreservesProcedureAttributesAndSymbolDeclarations)
		{
			DiagnosticEngine diagnostics;
			Parser parser({ 64 }, diagnostics);
			const auto result = parser.parse(
				"entry PROC PRIVATE USES rbx r12 FRAME\n"
				"entry ENDP\n"
				"PUBLIC entry, helper\n"
				"EXTERN imported:DWORD\n"
				"EXTRN legacy:WORD\n",
				"declarations.asm");

			Assert::IsFalse(diagnostics.has_errors());
			Assert::AreEqual(std::size_t(4), result.nodes.size());
			const auto& procedure = result.nodes.front();
			Assert::IsTrue(procedure.kind == AstKind::Procedure);
			Assert::AreEqual(std::string("entry"), procedure.name);
			Assert::AreEqual(std::size_t(5), procedure.attributes.size());
			Assert::AreEqual(std::string("PRIVATE"), procedure.attributes[0]);
			Assert::AreEqual(std::string("USES"), procedure.attributes[1]);
			Assert::AreEqual(std::string("RBX"), procedure.attributes[2]);
			Assert::AreEqual(std::string("R12"), procedure.attributes[3]);
			Assert::AreEqual(std::string("FRAME"), procedure.attributes[4]);
			const std::vector<std::pair<std::string, std::string>> declarations{
				{ "PUBLIC", "entry, helper" }, { "EXTERN", "imported:DWORD" }, { "EXTRN", "legacy:WORD" }
			};
			for (std::size_t index = 0; index < declarations.size(); ++index)
			{
				const auto& node = result.nodes[index + 1];
				Assert::IsTrue(node.kind == AstKind::Declaration);
				Assert::AreEqual(declarations[index].first, node.directive);
				Assert::AreEqual(declarations[index].second, node.operands);
				Assert::AreEqual(std::string("declarations.asm"), node.location.file);
			}
		}

		TEST_METHOD(ParserRecognizesEveryRequestedCpuDirective)
		{
			DiagnosticEngine diagnostics;
			Parser parser({ 32 }, diagnostics);
			const auto result = parser.parse(
				".8086\n.186\n.286\n.286P\n.386\n.386P\n.486\n.486P\n"
				".586\n.586P\n.686\n.686P\n.MMX\n.K3D\n.XMM\n", "cpu.asm");
			Assert::IsFalse(diagnostics.has_errors());
			Assert::AreEqual(std::size_t(15), result.nodes.size());
			for (const auto& node : result.nodes)
			{
				Assert::IsTrue(node.kind == AstKind::Directive);
				Assert::AreEqual(std::string("cpu.asm"), node.location.file);
			}
		}

		TEST_METHOD(ParserClassifiesEquAndAssignmentConstants)
		{
			DiagnosticEngine diagnostics;
			Parser parser({ 32 }, diagnostics);
			const auto result = parser.parse("COUNT EQU 3\nDOUBLE = COUNT * 2\n", "constants.asm");
			Assert::IsFalse(diagnostics.has_errors());
			Assert::AreEqual(std::size_t(2), result.nodes.size());
			Assert::IsTrue(result.nodes[0].kind == AstKind::Constant);
			Assert::AreEqual(std::string("COUNT"), result.nodes[0].name);
			Assert::AreEqual(std::string("EQU"), result.nodes[0].directive);
			Assert::AreEqual(std::string("3"), result.nodes[0].operands);
			Assert::IsTrue(result.nodes[1].kind == AstKind::Constant);
			Assert::AreEqual(std::string("DOUBLE"), result.nodes[1].name);
			Assert::AreEqual(std::string("="), result.nodes[1].directive);
			Assert::AreEqual(std::string("COUNT * 2"), result.nodes[1].operands);
		}

		TEST_METHOD(ParserRejectsMismatchedClosersAndRecoversAtTheMatchingCloser)
		{
			DiagnosticEngine diagnostics;
			Parser parser({ 64 }, diagnostics);
			const auto result = parser.parse(
				"Outer STRUCT\nstart PROC\nstart ENDS\nstart ENDP\nOuter ENDS\n", "mismatched-blocks.asm");

			Assert::AreEqual(std::size_t(1), diagnostics.error_count());
			const auto& diagnostic = diagnostics.diagnostics().front();
			Assert::IsTrue(diagnostic.code == DiagCode::InvalidDirective);
			Assert::AreEqual(std::uint32_t(3), diagnostic.location.line);
			Assert::AreEqual(std::string("mismatched-blocks.asm"), diagnostic.location.file);
			Assert::IsTrue(diagnostic.message.find("expected ENDP") != std::string::npos);
			Assert::AreEqual(std::size_t(1), result.nodes.size());
			Assert::AreEqual(std::size_t(1), result.nodes.front().children.size());
			Assert::IsTrue(result.nodes.front().children.front().kind == AstKind::Procedure);
		}

		TEST_METHOD(ParserRejectsMismatchedNamedBlockClosersAndRecovers)
		{
			for (const auto& test_case : std::vector<std::tuple<std::string, std::uint32_t, std::string>>{
				{ "CODESEG SEGMENT\nOTHER ENDS\nCODESEG ENDS\n", 2, "closing directive name OTHER does not match CODESEG" },
				{ "Item STRUCT\nOther ENDS\nItem ENDS\n", 2, "closing directive name OTHER does not match Item" },
				{ "start PROC\nother ENDP\nstart ENDP\n", 2, "closing directive name OTHER does not match start" }
			})
			{
				DiagnosticEngine diagnostics;
				Parser parser({ 64 }, diagnostics);
				const auto result = parser.parse(std::get<0>(test_case), "named-closers.asm");
				Assert::AreEqual(std::size_t(1), diagnostics.error_count());
				const auto& diagnostic = diagnostics.diagnostics().front();
				Assert::IsTrue(diagnostic.code == DiagCode::InvalidDirective);
				Assert::AreEqual(std::get<1>(test_case), diagnostic.location.line);
				Assert::AreEqual(std::get<2>(test_case), diagnostic.message);
				Assert::AreEqual(std::string("named-closers.asm"), diagnostic.location.file);
				Assert::AreEqual(std::size_t(1), result.nodes.size());
			}

			DiagnosticEngine valid_diagnostics;
			Parser valid_parser({ 64 }, valid_diagnostics);
			const auto valid = valid_parser.parse(
				"CodeSeg SEGMENT\nCodeSeg ENDS\n"
				"Item STRUCT\nvalue DD ?\nENDS\n"
				"start PROC\nENDP\n", "valid-closers.asm");
			Assert::IsFalse(valid_diagnostics.has_errors());
			Assert::AreEqual(std::size_t(3), valid.nodes.size());
		}

		TEST_METHOD(ParserRejectsInvalidElseIfChains)
		{
			const auto verify = [](std::string_view source, std::uint32_t expected_line, std::string_view expected_message)
			{
				DiagnosticEngine diagnostics;
				Parser parser({ 64 }, diagnostics);
				parser.parse(source, "invalid-elseif.asm");
				Assert::AreEqual(std::size_t(1), diagnostics.error_count());
				const auto& diagnostic = diagnostics.diagnostics().front();
				Assert::IsTrue(diagnostic.code == DiagCode::InvalidDirective);
				Assert::AreEqual(expected_line, diagnostic.location.line);
				Assert::AreEqual(std::string(expected_message), diagnostic.message);
			};

			verify(".ELSEIF 1\n", 1, ".ELSEIF without matching .IF");
			verify(".IF 1\n.ELSE\n.ELSE\n.ENDIF\n", 3, "duplicate .ELSE in .IF block");
			verify(".IF 1\n.ELSE\n.ELSEIF 1\n.ENDIF\n", 3, ".ELSEIF after .ELSE in .IF block");

			DiagnosticEngine valid_diagnostics;
			Parser valid_parser({ 64 }, valid_diagnostics);
			valid_parser.parse(".IF 1\n.IF 0\nNOP\n.ELSEIF 1\nNOP\n.ELSE\nNOP\n.ENDIF\n.ELSEIF 0\nNOP\n.ENDIF\n");
			Assert::IsFalse(valid_diagnostics.has_errors());
		}

		TEST_METHOD(ParserReportsEveryUnclosedNestedBlockAtEndOfInput)
		{
			DiagnosticEngine diagnostics;
			Parser parser({ 64 }, diagnostics);
			parser.parse("Outer STRUCT\ninner PROC\n.IF 1\n", "unclosed-blocks.asm");

			Assert::AreEqual(std::size_t(3), diagnostics.error_count());
			for (std::size_t index = 0; index < diagnostics.diagnostics().size(); ++index)
			{
				const auto& diagnostic = diagnostics.diagnostics()[index];
				Assert::IsTrue(diagnostic.code == DiagCode::UnterminatedConstruct);
				Assert::AreEqual(std::string("unclosed-blocks.asm"), diagnostic.location.file);
				Assert::AreEqual(std::uint32_t(3 - index), diagnostic.location.line);
			}
		}

		TEST_METHOD(ParserRecognizesMasmSegmentsProceduresAndCpuDirectives)
		{
			DiagnosticEngine diagnostics;
			Parser parser({ 64 }, diagnostics);
			const auto result = parser.parse(".MODEL flat\n.DATA?\nitem DD ?\n.CODE\nstart PROC PUBLIC USES rbx FRAME\n.IF eax == 0\n.REPEAT\n.UNTIL eax != 0\n.ENDIF\nstart ENDP\n");
			Assert::IsFalse(diagnostics.has_errors());
			Assert::AreEqual(std::size_t(5), result.nodes.size());
			Assert::IsTrue(result.nodes[0].kind == AstKind::Directive);
			Assert::IsTrue(result.nodes[1].kind == AstKind::Directive);
			Assert::IsTrue(result.nodes[2].kind == AstKind::Data);
			Assert::IsTrue(result.nodes[3].kind == AstKind::Directive);
			Assert::IsTrue(result.nodes[4].kind == AstKind::Procedure);
			Assert::AreEqual(std::size_t(2), result.nodes[4].children.size());
		}

		TEST_METHOD(PreprocessorHandlesEquatesAndConditionals)
		{
			DiagnosticEngine diagnostics;
			Preprocessor preprocessor({}, diagnostics);
			const auto result = preprocessor.process("COUNT EQU 2\nIF COUNT\n.DATA\nELSE\n.CODE\nENDIF\n");
			Assert::IsFalse(diagnostics.has_errors());
			Assert::IsTrue(result.text.find(".DATA") != std::string::npos);
			Assert::IsTrue(result.text.find(".CODE") == std::string::npos);

			const auto nested = preprocessor.process("IF 1\nIF 0\nA\nELSE\nB\nENDIF\nELSE\nC\nENDIF\n");
			Assert::IsFalse(diagnostics.has_errors());
			Assert::IsTrue(nested.text.find("B") != std::string::npos);
			Assert::IsTrue(nested.text.find("A") == std::string::npos);
			Assert::IsTrue(nested.text.find("C") == std::string::npos);
		}

		TEST_METHOD(PreprocessorReportsMalformedConditionalLocations)
		{
			const auto verify = [](std::string_view source, std::uint32_t expected_line, std::string_view message)
			{
				DiagnosticEngine diagnostics;
				Preprocessor preprocessor({}, diagnostics);
				preprocessor.process(source, "conditional.asm");
				Assert::AreEqual(std::size_t(1), diagnostics.error_count());
				const auto& diagnostic = diagnostics.diagnostics().front();
				Assert::IsTrue(diagnostic.code == DiagCode::InvalidConditional);
				Assert::AreEqual(expected_line, diagnostic.location.line);
				Assert::AreEqual(std::string(message), diagnostic.message);
			};

			verify("ELSE\n", 1, "ELSE without matching conditional");
			verify("ENDIF\n", 1, "ENDIF without matching conditional");
			verify("IF 1\nELSE\nELSE\nENDIF\n", 3, "duplicate ELSE in conditional block");
			verify("IF 0\n.DATA\n", 1, "conditional block is missing ENDIF");
		}

		TEST_METHOD(PreprocessorEvaluatesElseIfChainsOnceAndInOrder)
		{
			DiagnosticEngine diagnostics;
			Preprocessor preprocessor({}, diagnostics);
			const auto result = preprocessor.process(
				"IF 0\nfirst\nELSEIF 1\nsecond\nELSEIF 1\nthird\nELSE\nlast\nENDIF\n"
				"IF 1\nchosen\nELSEIF not_a_number\nnot_evaluated\nELSE\nalso_not_chosen\nENDIF\n"
				"IF 0\nouter_false\nIF 1\nnested_false\nELSEIF 1\nnested_also_false\nENDIF\nELSEIF 1\nouter_true\nENDIF\n",
				"elseif.asm");
			Assert::IsFalse(diagnostics.has_errors());
			Assert::AreEqual(std::string("second\nchosen\nouter_true\n"), result.text);
		}

		TEST_METHOD(PreprocessorSupportsMasmWordComparisonOperators)
		{
			DiagnosticEngine diagnostics;
			Preprocessor preprocessor({}, diagnostics);
			const auto result = preprocessor.process(
				"VALUE EQU 2\n"
				"DELTA EQU 1\n"
				"IF VALUE EQ 2\nEQ_OK\nENDIF\n"
				"IF 2 NE 3\nNE_OK\nENDIF\n"
				"IF 1 LT 2\nLT_OK\nENDIF\n"
				"IF 2 LE 2\nLE_OK\nENDIF\n"
				"IF 3 GT 2\nGT_OK\nENDIF\n"
				"IF 3 GE 4\nBAD_GE\nELSE\nGE_OK\nENDIF\n"
				"IF 1 lT 2\nCASE_OK\nENDIF\n"
				"IF DELTA EQ 2\nBAD_IDENTIFIER\nELSE\nIDENTIFIER_OK\nENDIF\n",
				"word-conditions.asm");
			Assert::IsFalse(diagnostics.has_errors());
			Assert::AreEqual(std::string("EQ_OK\nNE_OK\nLT_OK\nLE_OK\nGT_OK\nGE_OK\nCASE_OK\nIDENTIFIER_OK\n"), result.text);
		}

		TEST_METHOD(PreprocessorResolvesChainedEquatesInConditions)
		{
			DiagnosticEngine diagnostics;
			Preprocessor preprocessor({}, diagnostics);
			const auto result = preprocessor.process(
				"BASE EQU 7\nALIAS EQU BASE\n"
				"IF ALIAS EQ 7\nchained_equate\nENDIF\n",
				"chained-equates.asm");

			Assert::IsFalse(diagnostics.has_errors());
			Assert::IsTrue(result.text.find("chained_equate") != std::string::npos);
		}

		TEST_METHOD(PreprocessorReportsInvalidMasmWordComparisonOperands)
		{
			DiagnosticEngine diagnostics;
			Preprocessor preprocessor({}, diagnostics);
			preprocessor.process("IF 1 LT nope\nBAD\nENDIF\n", "bad-word-condition.asm");
			Assert::AreEqual(std::size_t(1), diagnostics.error_count());
			Assert::IsTrue(diagnostics.diagnostics().front().code == DiagCode::InvalidConditional);
			Assert::AreEqual(std::uint32_t(1), diagnostics.diagnostics().front().location.line);
		}

		TEST_METHOD(PreprocessorRejectsElseIfOutsideOrAfterElse)
		{
			const auto verify = [](std::string_view source, std::uint32_t expected_line, std::string_view message)
			{
				DiagnosticEngine diagnostics;
				Preprocessor preprocessor({}, diagnostics);
				preprocessor.process(source, "bad-elseif.asm");
				Assert::AreEqual(std::size_t(1), diagnostics.error_count());
				const auto& diagnostic = diagnostics.diagnostics().front();
				Assert::IsTrue(diagnostic.code == DiagCode::InvalidConditional);
				Assert::AreEqual(expected_line, diagnostic.location.line);
				Assert::AreEqual(std::string(message), diagnostic.message);
			};

			verify("ELSEIF 1\n", 1, "ELSEIF without matching conditional");
			verify("IF 0\nELSE\nELSEIF 1\nENDIF\n", 3, "ELSEIF after ELSE in conditional block");
		}

		TEST_METHOD(EncoderEmitsSixteenBitAddressing)
		{
			DiagnosticEngine diagnostics;
			Encoder encoder({ 16 }, diagnostics);
			AstNode instruction{ AstKind::Instruction, {}, "add", "WORD PTR [bp+di+8], ax" };
			std::vector<std::uint8_t> bytes;
			Assert::IsTrue(encoder.encode_instruction(instruction, bytes));
			Assert::IsTrue((bytes == std::vector<std::uint8_t>{ 0x01, 0x43, 0x08 }));

			diagnostics.clear();
			instruction.operands = "WORD PTR [1234h], ax";
			bytes.clear();
			Assert::IsTrue(encoder.encode_instruction(instruction, bytes));
			Assert::IsTrue((bytes == std::vector<std::uint8_t>{ 0x01, 0x06, 0x34, 0x12 }));
		}

		TEST_METHOD(EncoderEmitsNopInAllExecutionModes)
		{
			for (const std::uint8_t bitness : { std::uint8_t{ 16 }, std::uint8_t{ 32 }, std::uint8_t{ 64 } })
			{
				DiagnosticEngine diagnostics;
				Encoder encoder({ bitness }, diagnostics);
				AstNode instruction{ AstKind::Instruction, {}, "nop", {} };
				std::vector<std::uint8_t> bytes;
				Assert::IsTrue(encoder.encode_instruction(instruction, bytes));
				Assert::IsTrue((bytes == std::vector<std::uint8_t>{ 0x90 }));
				Assert::IsFalse(diagnostics.has_errors());
			}
		}

		TEST_METHOD(EncoderEmitsPauseHintInAllExecutionModes)
		{
			for (const std::uint8_t bitness : { std::uint8_t{ 16 }, std::uint8_t{ 32 }, std::uint8_t{ 64 } })
			{
				DiagnosticEngine diagnostics;
				Encoder encoder({ bitness }, diagnostics);
				AstNode instruction{ AstKind::Instruction, {}, "pause", {} };
				std::vector<std::uint8_t> bytes;
				Assert::IsTrue(encoder.encode_instruction(instruction, bytes));
				Assert::IsTrue((bytes == std::vector<std::uint8_t>{ 0xf3, 0x90 }));
				Assert::IsFalse(diagnostics.has_errors());
			}
		}

		TEST_METHOD(EncoderEmitsWbinvdInAllExecutionModes)
		{
			for (const std::uint8_t bitness : { std::uint8_t{ 16 }, std::uint8_t{ 32 }, std::uint8_t{ 64 } })
			{
				DiagnosticEngine diagnostics;
				Encoder encoder({ bitness }, diagnostics);
				AstNode instruction{ AstKind::Instruction, {}, "wbinvd", {} };
				std::vector<std::uint8_t> bytes;
				Assert::IsTrue(encoder.encode_instruction(instruction, bytes));
				Assert::IsTrue((bytes == std::vector<std::uint8_t>{ 0x0f, 0x09 }));
				Assert::IsFalse(diagnostics.has_errors());
			}
		}

		TEST_METHOD(EncoderEmitsInvdInAllExecutionModes)
		{
			for (const std::uint8_t bitness : { std::uint8_t{ 16 }, std::uint8_t{ 32 }, std::uint8_t{ 64 } })
			{
				DiagnosticEngine diagnostics;
				Encoder encoder({ bitness }, diagnostics);
				AstNode instruction{ AstKind::Instruction, {}, "invd", {} };
				std::vector<std::uint8_t> bytes;
				Assert::IsTrue(encoder.encode_instruction(instruction, bytes));
				Assert::IsTrue((bytes == std::vector<std::uint8_t>{ 0x0f, 0x08 }));
				Assert::IsFalse(diagnostics.has_errors());
			}
		}

		TEST_METHOD(EncoderEmitsHltInAllExecutionModes)
		{
			for (const std::uint8_t bitness : { std::uint8_t{ 16 }, std::uint8_t{ 32 }, std::uint8_t{ 64 } })
			{
				DiagnosticEngine diagnostics;
				Encoder encoder({ bitness }, diagnostics);
				AstNode instruction{ AstKind::Instruction, {}, "hlt", {} };
				std::vector<std::uint8_t> bytes;
				Assert::IsTrue(encoder.encode_instruction(instruction, bytes));
				Assert::IsTrue((bytes == std::vector<std::uint8_t>{ 0xf4 }));
				Assert::IsFalse(diagnostics.has_errors());
			}
		}

		TEST_METHOD(EncoderEmitsAadAndAamOnlyOutside64BitMode)
		{
			const std::array<std::pair<std::string_view, std::vector<std::uint8_t>>, 2> cases{{
				{ "aad", { 0xd5, 0x0a } }, { "aam", { 0xd4, 0x0a } }
			}};
			for (const std::uint8_t bitness : { std::uint8_t{ 16 }, std::uint8_t{ 32 } })
			{
				DiagnosticEngine diagnostics;
				Encoder encoder({ bitness }, diagnostics);
				for (const auto& [mnemonic, expected] : cases)
				{
					AstNode instruction{ AstKind::Instruction, {}, std::string(mnemonic), {} };
					std::vector<std::uint8_t> bytes;
					Assert::IsTrue(encoder.encode_instruction(instruction, bytes));
				const std::wstring context(mnemonic.begin(), mnemonic.end());
				Assert::IsTrue(bytes == expected, context.c_str());
				}
				Assert::IsFalse(diagnostics.has_errors());
			}

			for (const auto& [mnemonic, expected] : cases)
			{
				DiagnosticEngine diagnostics;
				Encoder encoder({ 64 }, diagnostics);
				AstNode instruction{ AstKind::Instruction, {}, std::string(mnemonic), {} };
				std::vector<std::uint8_t> bytes;
				Assert::IsFalse(encoder.encode_instruction(instruction, bytes));
				Assert::IsTrue(bytes.empty());
				Assert::IsTrue(diagnostics.diagnostics().back().code == DiagCode::CpuFeatureDisabled);
			}
		}

		TEST_METHOD(EncoderEmitsFld1FldzAndFsqrtInAllExecutionModes)
		{
			const std::array<std::pair<std::string_view, std::vector<std::uint8_t>>, 3> cases{{
				{ "fld1", { 0xd9, 0xe8 } }, { "fldz", { 0xd9, 0xee } }, { "fsqrt", { 0xd9, 0xfa } }
			}};
			for (const std::uint8_t bitness : { std::uint8_t{ 16 }, std::uint8_t{ 32 }, std::uint8_t{ 64 } })
			{
				DiagnosticEngine diagnostics;
				Encoder encoder({ bitness }, diagnostics);
				for (const auto& [mnemonic, expected] : cases)
				{
					AstNode instruction{ AstKind::Instruction, {}, std::string(mnemonic), {} };
					std::vector<std::uint8_t> bytes;
					Assert::IsTrue(encoder.encode_instruction(instruction, bytes));
				const std::wstring context(std::get<0>(std::tie(mnemonic, bitness, expected)).begin(),
					std::get<0>(std::tie(mnemonic, bitness, expected)).end());
				Assert::IsTrue(bytes == expected, context.c_str());
				}
				Assert::IsFalse(diagnostics.has_errors());
			}
		}

		TEST_METHOD(EncoderEmitsMovdqaRegisterAndMemoryFormsInAllExecutionModes)
		{
			for (const std::uint8_t bitness : { std::uint8_t{ 16 }, std::uint8_t{ 32 }, std::uint8_t{ 64 } })
			{
				DiagnosticEngine diagnostics;
				Encoder encoder({ bitness }, diagnostics);
				const auto memory_operand = bitness == 16 ? "xmm0, OWORD PTR [bx]" :
					bitness == 32 ? "xmm0, OWORD PTR [eax]" : "xmm0, OWORD PTR [rax]";
				const std::vector<std::uint8_t> memory_encoding = bitness == 16 ?
					std::vector<std::uint8_t>{ 0x66, 0x0f, 0x6f, 0x07 } :
					std::vector<std::uint8_t>{ 0x66, 0x0f, 0x6f, 0x00 };
				for (const auto& [operands, expected] : std::array<std::pair<std::string_view, std::vector<std::uint8_t>>, 2>{{
					{ "xmm0, xmm1", { 0x66, 0x0f, 0x6f, 0xc1 } },
					{ memory_operand, memory_encoding }
				}})
				{
					AstNode instruction{ AstKind::Instruction, {}, "movdqa", std::string(operands) };
					std::vector<std::uint8_t> bytes;
					Assert::IsTrue(encoder.encode_instruction(instruction, bytes));
					Assert::IsTrue(bytes == expected);
				}
				Assert::IsFalse(diagnostics.has_errors());
			}
		}

		TEST_METHOD(EncoderEmitsAndpsRegisterAndMemoryFormsInAllExecutionModes)
		{
			for (const std::uint8_t bitness : { std::uint8_t{ 16 }, std::uint8_t{ 32 }, std::uint8_t{ 64 } })
			{
				DiagnosticEngine diagnostics;
				Encoder encoder({ bitness }, diagnostics);
				const auto memory_operand = bitness == 16 ? "xmm0, OWORD PTR [bx]" :
					bitness == 32 ? "xmm0, OWORD PTR [eax]" : "xmm0, OWORD PTR [rax]";
				const auto memory_encoding = bitness == 16 ?
					std::vector<std::uint8_t>{ 0x0f, 0x54, 0x07 } : std::vector<std::uint8_t>{ 0x0f, 0x54, 0x00 };
				for (const auto& [operands, expected] : std::array<std::pair<std::string_view, std::vector<std::uint8_t>>, 2>{{
					{ "xmm0, xmm1", { 0x0f, 0x54, 0xc1 } }, { memory_operand, memory_encoding }
				}})
				{
					AstNode instruction{ AstKind::Instruction, {}, "andps", std::string(operands) };
					std::vector<std::uint8_t> bytes;
					Assert::IsTrue(encoder.encode_instruction(instruction, bytes));
					Assert::IsTrue(bytes == expected);
				}
				Assert::IsFalse(diagnostics.has_errors());
			}
		}

		TEST_METHOD(EncoderEmitsXorpsRegisterAndMemoryFormsInAllExecutionModes)
		{
			for (const std::uint8_t bitness : { std::uint8_t{ 16 }, std::uint8_t{ 32 }, std::uint8_t{ 64 } })
			{
				DiagnosticEngine diagnostics;
				Encoder encoder({ bitness }, diagnostics);
				const auto memory_operand = bitness == 16 ? "xmm0, OWORD PTR [bx]" :
					bitness == 32 ? "xmm0, OWORD PTR [eax]" : "xmm0, OWORD PTR [rax]";
				const auto memory_encoding = bitness == 16 ?
					std::vector<std::uint8_t>{ 0x0f, 0x57, 0x07 } : std::vector<std::uint8_t>{ 0x0f, 0x57, 0x00 };
				for (const auto& [operands, expected] : std::array<std::pair<std::string_view, std::vector<std::uint8_t>>, 2>{{
					{ "xmm0, xmm1", { 0x0f, 0x57, 0xc1 } }, { memory_operand, memory_encoding }
				}})
				{
					AstNode instruction{ AstKind::Instruction, {}, "xorps", std::string(operands) };
					std::vector<std::uint8_t> bytes;
					Assert::IsTrue(encoder.encode_instruction(instruction, bytes));
					Assert::IsTrue(bytes == expected);
				}
				Assert::IsFalse(diagnostics.has_errors());
			}
		}

		TEST_METHOD(EncoderEmitsOrpsRegisterAndMemoryFormsInAllExecutionModes)
		{
			for (const std::uint8_t bitness : { std::uint8_t{ 16 }, std::uint8_t{ 32 }, std::uint8_t{ 64 } })
			{
				DiagnosticEngine diagnostics;
				Encoder encoder({ bitness }, diagnostics);
				const auto memory_operand = bitness == 16 ? "xmm0, OWORD PTR [bx]" :
					bitness == 32 ? "xmm0, OWORD PTR [eax]" : "xmm0, OWORD PTR [rax]";
				const auto memory_encoding = bitness == 16 ?
					std::vector<std::uint8_t>{ 0x0f, 0x56, 0x07 } : std::vector<std::uint8_t>{ 0x0f, 0x56, 0x00 };
				for (const auto& [operands, expected] : std::array<std::pair<std::string_view, std::vector<std::uint8_t>>, 2>{{
					{ "xmm0, xmm1", { 0x0f, 0x56, 0xc1 } }, { memory_operand, memory_encoding }
				}})
				{
					AstNode instruction{ AstKind::Instruction, {}, "orps", std::string(operands) };
					std::vector<std::uint8_t> bytes;
					Assert::IsTrue(encoder.encode_instruction(instruction, bytes));
					Assert::IsTrue(bytes == expected);
				}
				Assert::IsFalse(diagnostics.has_errors());
			}
		}

		TEST_METHOD(EncoderEmitsMaxpsRegisterAndMemoryFormsInAllExecutionModes)
		{
			for (const std::uint8_t bitness : { std::uint8_t{ 16 }, std::uint8_t{ 32 }, std::uint8_t{ 64 } })
			{
				DiagnosticEngine diagnostics;
				Encoder encoder({ bitness }, diagnostics);
				const auto memory_operand = bitness == 16 ? "xmm0, OWORD PTR [bx]" :
					bitness == 32 ? "xmm0, OWORD PTR [eax]" : "xmm0, OWORD PTR [rax]";
				const auto memory_encoding = bitness == 16 ?
					std::vector<std::uint8_t>{ 0x0f, 0x5f, 0x07 } : std::vector<std::uint8_t>{ 0x0f, 0x5f, 0x00 };
				for (const auto& [operands, expected] : std::array<std::pair<std::string_view, std::vector<std::uint8_t>>, 2>{{
					{ "xmm0, xmm1", { 0x0f, 0x5f, 0xc1 } }, { memory_operand, memory_encoding }
				}})
				{
					AstNode instruction{ AstKind::Instruction, {}, "maxps", std::string(operands) };
					std::vector<std::uint8_t> bytes;
					Assert::IsTrue(encoder.encode_instruction(instruction, bytes));
					Assert::IsTrue(bytes == expected);
				}
				Assert::IsFalse(diagnostics.has_errors());
			}
		}

		TEST_METHOD(EncoderEmitsMinpsRegisterAndMemoryFormsInAllExecutionModes)
		{
			for (const std::uint8_t bitness : { std::uint8_t{ 16 }, std::uint8_t{ 32 }, std::uint8_t{ 64 } })
			{
				DiagnosticEngine diagnostics;
				Encoder encoder({ bitness }, diagnostics);
				const auto memory_operand = bitness == 16 ? "xmm0, OWORD PTR [bx]" :
					bitness == 32 ? "xmm0, OWORD PTR [eax]" : "xmm0, OWORD PTR [rax]";
				const auto memory_encoding = bitness == 16 ?
					std::vector<std::uint8_t>{ 0x0f, 0x5d, 0x07 } : std::vector<std::uint8_t>{ 0x0f, 0x5d, 0x00 };
				for (const auto& [operands, expected] : std::array<std::pair<std::string_view, std::vector<std::uint8_t>>, 2>{{
					{ "xmm0, xmm1", { 0x0f, 0x5d, 0xc1 } }, { memory_operand, memory_encoding }
				}})
				{
					AstNode instruction{ AstKind::Instruction, {}, "minps", std::string(operands) };
					std::vector<std::uint8_t> bytes;
					Assert::IsTrue(encoder.encode_instruction(instruction, bytes));
					Assert::IsTrue(bytes == expected);
				}
				Assert::IsFalse(diagnostics.has_errors());
			}
		}

		TEST_METHOD(EncoderEmitsAddpsRegisterAndMemoryFormsInAllExecutionModes)
		{
			for (const std::uint8_t bitness : { std::uint8_t{ 16 }, std::uint8_t{ 32 }, std::uint8_t{ 64 } })
			{
				DiagnosticEngine diagnostics;
				Encoder encoder({ bitness }, diagnostics);
				const auto memory_operand = bitness == 16 ? "xmm0, OWORD PTR [bx]" :
					bitness == 32 ? "xmm0, OWORD PTR [eax]" : "xmm0, OWORD PTR [rax]";
				const auto memory_encoding = bitness == 16 ?
					std::vector<std::uint8_t>{ 0x0f, 0x58, 0x07 } : std::vector<std::uint8_t>{ 0x0f, 0x58, 0x00 };
				for (const auto& [operands, expected] : std::array<std::pair<std::string_view, std::vector<std::uint8_t>>, 2>{{
					{ "xmm0, xmm1", { 0x0f, 0x58, 0xc1 } }, { memory_operand, memory_encoding }
				}})
				{
					AstNode instruction{ AstKind::Instruction, {}, "addps", std::string(operands) };
					std::vector<std::uint8_t> bytes;
					Assert::IsTrue(encoder.encode_instruction(instruction, bytes));
					Assert::IsTrue(bytes == expected);
				}
				Assert::IsFalse(diagnostics.has_errors());
			}
		}

		TEST_METHOD(EncoderEmitsMulpsRegisterAndMemoryFormsInAllExecutionModes)
		{
			for (const std::uint8_t bitness : { std::uint8_t{ 16 }, std::uint8_t{ 32 }, std::uint8_t{ 64 } })
			{
				DiagnosticEngine diagnostics;
				Encoder encoder({ bitness }, diagnostics);
				const auto memory_operand = bitness == 16 ? "xmm0, OWORD PTR [bx]" :
					bitness == 32 ? "xmm0, OWORD PTR [eax]" : "xmm0, OWORD PTR [rax]";
				const auto memory_encoding = bitness == 16 ?
					std::vector<std::uint8_t>{ 0x0f, 0x59, 0x07 } : std::vector<std::uint8_t>{ 0x0f, 0x59, 0x00 };
				for (const auto& [operands, expected] : std::array<std::pair<std::string_view, std::vector<std::uint8_t>>, 2>{{
					{ "xmm0, xmm1", { 0x0f, 0x59, 0xc1 } }, { memory_operand, memory_encoding }
				}})
				{
					AstNode instruction{ AstKind::Instruction, {}, "mulps", std::string(operands) };
					std::vector<std::uint8_t> bytes;
					Assert::IsTrue(encoder.encode_instruction(instruction, bytes));
					Assert::IsTrue(bytes == expected);
				}
				Assert::IsFalse(diagnostics.has_errors());
			}
		}

		TEST_METHOD(EncoderEmitsAddpdRegisterAndMemoryFormsInAllExecutionModes)
		{
			for (const std::uint8_t bitness : { std::uint8_t{ 16 }, std::uint8_t{ 32 }, std::uint8_t{ 64 } })
			{
				DiagnosticEngine diagnostics;
				Encoder encoder({ bitness }, diagnostics);
				const auto memory_operand = bitness == 16 ? "xmm0, OWORD PTR [bx]" :
					bitness == 32 ? "xmm0, OWORD PTR [eax]" : "xmm0, OWORD PTR [rax]";
				const auto memory_encoding = bitness == 16 ?
					std::vector<std::uint8_t>{ 0x66, 0x0f, 0x58, 0x07 } : std::vector<std::uint8_t>{ 0x66, 0x0f, 0x58, 0x00 };
				for (const auto& [operands, expected] : std::array<std::pair<std::string_view, std::vector<std::uint8_t>>, 2>{{
					{ "xmm0, xmm1", { 0x66, 0x0f, 0x58, 0xc1 } }, { memory_operand, memory_encoding }
				}})
				{
					AstNode instruction{ AstKind::Instruction, {}, "addpd", std::string(operands) };
					std::vector<std::uint8_t> bytes;
					Assert::IsTrue(encoder.encode_instruction(instruction, bytes));
					Assert::IsTrue(bytes == expected);
				}
				Assert::IsFalse(diagnostics.has_errors());
			}
		}

		TEST_METHOD(EncoderEmitsMovupsLoadAndStoreFormsInAllExecutionModes)
		{
			for (const std::uint8_t bitness : { std::uint8_t{ 16 }, std::uint8_t{ 32 }, std::uint8_t{ 64 } })
			{
				DiagnosticEngine diagnostics;
				Encoder encoder({ bitness }, diagnostics);
				const auto source_memory = bitness == 16 ? "xmm0, OWORD PTR [bx]" :
					bitness == 32 ? "xmm0, OWORD PTR [eax]" : "xmm0, OWORD PTR [rax]";
				const auto destination_memory = bitness == 16 ? "OWORD PTR [bx], xmm0" :
					bitness == 32 ? "OWORD PTR [eax], xmm0" : "OWORD PTR [rax], xmm0";
				const std::vector<std::uint8_t> load_memory = bitness == 16 ?
					std::vector<std::uint8_t>{ 0x0f, 0x10, 0x07 } : std::vector<std::uint8_t>{ 0x0f, 0x10, 0x00 };
				const std::vector<std::uint8_t> store_memory = bitness == 16 ?
					std::vector<std::uint8_t>{ 0x0f, 0x11, 0x07 } : std::vector<std::uint8_t>{ 0x0f, 0x11, 0x00 };
				const std::array<std::pair<std::string_view, bool>, 2> forms{{
					{ source_memory, false },
					{ destination_memory, true }
				}};
				for (std::size_t i = 0; i < forms.size(); ++i)
				{
					const bool store = forms[i].second;
					AstNode instruction{ AstKind::Instruction, {}, "movups", std::string(forms[i].first) };
					std::vector<std::uint8_t> bytes;
					Assert::IsTrue(encoder.encode_instruction(instruction, bytes));
					const auto& expected = store ? store_memory : load_memory;
					Assert::AreEqual(expected.size(), bytes.size());
					for (std::size_t byte = 0; byte < expected.size(); ++byte)
						Assert::AreEqual(expected[byte], bytes[byte]);
				}
				Assert::IsFalse(diagnostics.has_errors());
			}
		}

		TEST_METHOD(EncoderEmitsPshufbRegisterAndMemoryFormsInAllExecutionModes)
		{
			for (const std::uint8_t bitness : { std::uint8_t{ 16 }, std::uint8_t{ 32 }, std::uint8_t{ 64 } })
			{
				DiagnosticEngine diagnostics;
				Encoder encoder({ bitness }, diagnostics);
				const auto memory_operand = bitness == 16 ? "xmm0, OWORD PTR [bx]" :
					bitness == 32 ? "xmm0, OWORD PTR [eax]" : "xmm0, OWORD PTR [rax]";
				const std::vector<std::uint8_t> memory_encoding = bitness == 16 ?
					std::vector<std::uint8_t>{ 0x66, 0x0f, 0x38, 0x00, 0x07 } :
					std::vector<std::uint8_t>{ 0x66, 0x0f, 0x38, 0x00, 0x00 };
				for (const auto& [operands, expected] : std::array<std::pair<std::string_view, std::vector<std::uint8_t>>, 2>{{
					{ "xmm0, xmm1", { 0x66, 0x0f, 0x38, 0x00, 0xc1 } },
					{ memory_operand, memory_encoding }
				}})
				{
					AstNode instruction{ AstKind::Instruction, {}, "pshufb", std::string(operands) };
					std::vector<std::uint8_t> bytes;
					Assert::IsTrue(encoder.encode_instruction(instruction, bytes));
					Assert::IsTrue(bytes == expected);
				}
				Assert::IsFalse(diagnostics.has_errors());
			}

			EncoderOptions options{ 32 };
			options.enabled_features &= ~feature_mask(CpuFeature::Ssse3);
			DiagnosticEngine diagnostics;
			Encoder encoder(options, diagnostics);
			AstNode instruction{ AstKind::Instruction, {}, "pshufb", "xmm0, xmm1" };
			std::vector<std::uint8_t> bytes;
			Assert::IsFalse(encoder.encode_instruction(instruction, bytes));
			Assert::IsTrue(bytes.empty());
			Assert::IsTrue(diagnostics.has_errors());
		}

		TEST_METHOD(EncoderEmitsSsse3XmmLegacyFormsInAllExecutionModes)
		{
			const std::array<std::pair<std::string_view, std::uint8_t>, 9> forms{{
				{ "pabsb", 0x1c }, { "pabsd", 0x1e }, { "pabsw", 0x1d },
				{ "phaddd", 0x02 }, { "phaddw", 0x01 }, { "pmaddubsw", 0x04 },
				{ "psignb", 0x08 }, { "psignd", 0x0a }, { "psignw", 0x09 }
			}};
			for (const std::uint8_t bitness : { std::uint8_t{ 16 }, std::uint8_t{ 32 }, std::uint8_t{ 64 } })
			{
				DiagnosticEngine diagnostics;
				Encoder encoder({ bitness }, diagnostics);
				const auto memory_operand = bitness == 16 ? "xmm0, OWORD PTR [bx]" :
					bitness == 32 ? "xmm0, OWORD PTR [eax]" : "xmm0, OWORD PTR [rax]";
				const auto memory_modrm = bitness == 16 ? std::uint8_t{ 0x07 } : std::uint8_t{ 0x00 };
				for (const auto& [mnemonic, opcode] : forms)
				{
					for (const auto& [operands, modrm] : std::array<std::pair<std::string_view, std::uint8_t>, 2>{{
						{ "xmm0, xmm1", 0xc1 }, { memory_operand, memory_modrm }
					}})
					{
						AstNode instruction{ AstKind::Instruction, {}, std::string(mnemonic), std::string(operands) };
						std::vector<std::uint8_t> bytes;
						Assert::IsTrue(encoder.encode_instruction(instruction, bytes));
						Assert::IsTrue((bytes == std::vector<std::uint8_t>{ 0x66, 0x0f, 0x38, opcode, modrm }));
					}
				}
				Assert::IsFalse(diagnostics.has_errors());
			}
		}

		TEST_METHOD(EncoderEmitsLahfAndSahfInAllExecutionModes)
		{
			for (const std::uint8_t bitness : { std::uint8_t{ 16 }, std::uint8_t{ 32 }, std::uint8_t{ 64 } })
			{
				DiagnosticEngine diagnostics;
				Encoder encoder({ bitness }, diagnostics);
				for (const auto& [mnemonic, opcode] : std::array<std::pair<std::string_view, std::uint8_t>, 2>{{
					{ "lahf", std::uint8_t{ 0x9f } }, { "sahf", std::uint8_t{ 0x9e } }
				}})
				{
					AstNode instruction{ AstKind::Instruction, {}, std::string(mnemonic), {} };
					std::vector<std::uint8_t> bytes;
					Assert::IsTrue(encoder.encode_instruction(instruction, bytes));
					Assert::IsTrue(bytes == std::vector<std::uint8_t>{ opcode });
				}
				Assert::IsFalse(diagnostics.has_errors());
			}
		}

		TEST_METHOD(EncoderEmitsFlagControlOpcodesInAllExecutionModes)
		{
			const std::array<std::pair<std::string_view, std::uint8_t>, 7> cases{{
				{ "cli", std::uint8_t{ 0xfa } }, { "clc", std::uint8_t{ 0xf8 } },
				{ "cld", std::uint8_t{ 0xfc } }, { "cmc", std::uint8_t{ 0xf5 } },
				{ "sti", std::uint8_t{ 0xfb } }, { "stc", std::uint8_t{ 0xf9 } },
				{ "std", std::uint8_t{ 0xfd } }
			}};
			for (const std::uint8_t bitness : { std::uint8_t{ 16 }, std::uint8_t{ 32 }, std::uint8_t{ 64 } })
			{
				DiagnosticEngine diagnostics;
				Encoder encoder({ bitness }, diagnostics);
				for (const auto& [mnemonic, opcode] : cases)
				{
					AstNode instruction{ AstKind::Instruction, {}, std::string(mnemonic), {} };
					std::vector<std::uint8_t> bytes;
					Assert::IsTrue(encoder.encode_instruction(instruction, bytes));
					Assert::IsTrue(bytes == std::vector<std::uint8_t>{ opcode });
				}
				Assert::IsFalse(diagnostics.has_errors());
			}
		}

		TEST_METHOD(EncoderReportsModelRestrictedMultiByteNopFormsAsUnsupported)
		{
			const std::array<std::pair<std::uint8_t, std::string_view>, 3> cases{{
				{ std::uint8_t{ 16 }, "WORD PTR [bx+si]" },
				{ std::uint8_t{ 32 }, "DWORD PTR [eax]" },
				{ std::uint8_t{ 64 }, "DWORD PTR [rax]" }
			}};
			for (const auto& [bitness, operands] : cases)
			{
				DiagnosticEngine diagnostics;
				Encoder encoder({ bitness }, diagnostics);
				AstNode instruction{ AstKind::Instruction, {}, "nop", std::string(operands) };
				std::vector<std::uint8_t> bytes;
				Assert::IsFalse(encoder.encode_instruction(instruction, bytes));
				Assert::IsTrue(bytes.empty());
				Assert::IsTrue(diagnostics.diagnostics().back().code == DiagCode::NoInstructionForm);
			}
		}

		TEST_METHOD(EncoderEmitsAddressOverridesAndSib)
		{
			DiagnosticEngine diagnostics;
			Encoder encoder32({ 32 }, diagnostics);
			AstNode instruction{ AstKind::Instruction, {}, "add", "DWORD PTR [eax+ecx*4+8], eax" };
			std::vector<std::uint8_t> bytes;
			Assert::IsTrue(encoder32.encode_instruction(instruction, bytes));
			Assert::IsTrue((bytes == std::vector<std::uint8_t>{ 0x01, 0x44, 0x88, 0x08 }));

			instruction.operands = "DWORD PTR fs:[eax], eax";
			bytes.clear();
			Assert::IsTrue(encoder32.encode_instruction(instruction, bytes));
			Assert::IsTrue((bytes == std::vector<std::uint8_t>{ 0x64, 0x01, 0x00 }));

			instruction.operands = "LOCK DWORD PTR [eax], eax";
			bytes.clear();
			Assert::IsTrue(encoder32.encode_instruction(instruction, bytes));
			Assert::IsTrue((bytes == std::vector<std::uint8_t>{ 0xf0, 0x01, 0x00 }));

			Encoder encoder64({ 64 }, diagnostics);
			instruction.operands = "DWORD PTR [eax], eax";
			bytes.clear();
			Assert::IsTrue(encoder64.encode_instruction(instruction, bytes));
			Assert::IsTrue((bytes == std::vector<std::uint8_t>{ 0x67, 0x01, 0x00 }));
		}

		TEST_METHOD(EncoderEmitsRexAndRipRelativeDisplacements)
		{
			DiagnosticEngine diagnostics;
			EncoderOptions options{ 64 };
			Encoder encoder(options, diagnostics);
			AstNode instruction{ AstKind::Instruction, {}, "mov", "r8, r9" };
			std::vector<std::uint8_t> bytes;
			Assert::IsTrue(encoder.encode_instruction(instruction, bytes));
			Assert::IsTrue((bytes == std::vector<std::uint8_t>{ 0x4d, 0x8b, 0xc1 }));

			options.symbols.emplace("TARGET", 0x1100);
			options.instruction_address = 0x1000;
			Encoder rip_encoder(options, diagnostics);
			instruction.directive = "add";
			instruction.operands = "DWORD PTR [rel target], eax";
			bytes.clear();
			Assert::IsTrue(rip_encoder.encode_instruction(instruction, bytes));
			Assert::IsTrue((bytes == std::vector<std::uint8_t>{ 0x01, 0x05, 0xfa, 0x00, 0x00, 0x00 }));

			instruction.operands = "DWORD PTR [target], eax";
			bytes.clear();
			Assert::IsTrue(rip_encoder.encode_instruction(instruction, bytes));
			Assert::IsTrue((bytes == std::vector<std::uint8_t>{ 0x01, 0x05, 0xfa, 0x00, 0x00, 0x00 }));
		}

		TEST_METHOD(EncoderEmitsVexAndRejectsDisabledFeatures)
		{
			DiagnosticEngine diagnostics;
			Encoder encoder({ 64 }, diagnostics);
			AstNode instruction{ AstKind::Instruction, {}, "vaddps", "xmm0, xmm1, xmm2" };
			std::vector<std::uint8_t> bytes;
			Assert::IsTrue(encoder.encode_instruction(instruction, bytes));
			Assert::IsTrue((bytes == std::vector<std::uint8_t>{ 0xc5, 0xf0, 0x58, 0xc2 }));

			instruction.operands = "xmm8, xmm1, xmm2";
			bytes.clear();
			Assert::IsTrue(encoder.encode_instruction(instruction, bytes));
			Assert::IsTrue((bytes == std::vector<std::uint8_t>{ 0xc5, 0x70, 0x58, 0xc2 }));

			instruction.operands = "xmm0, xmm1, xmm8";
			bytes.clear();
			Assert::IsTrue(encoder.encode_instruction(instruction, bytes));
			Assert::IsTrue((bytes == std::vector<std::uint8_t>{ 0xc4, 0xc1, 0x70, 0x58, 0xc0 }));

			instruction.directive = "vpermd";
			instruction.operands = "ymm0, ymm1, ymm2";
			bytes.clear();
			Assert::IsTrue(encoder.encode_instruction(instruction, bytes));
			Assert::IsTrue((bytes == std::vector<std::uint8_t>{ 0xc4, 0xe2, 0x75, 0x36, 0xc2 }));

			EncoderOptions restricted{ 64 };
			restricted.enabled_features &= ~feature_mask(CpuFeature::Avx);
			DiagnosticEngine restricted_diagnostics;
			Encoder restricted_encoder(restricted, restricted_diagnostics);
			bytes.clear();
			instruction.directive = "vaddps";
			instruction.operands = "xmm0, xmm1, xmm2";
			Assert::IsFalse(restricted_encoder.encode_instruction(instruction, bytes));
			Assert::IsTrue(restricted_diagnostics.has_errors());
		}

		TEST_METHOD(EncoderRejectsHighByteRegistersWhenRexIsRequired)
		{
			DiagnosticEngine diagnostics;
			Encoder encoder({ 64 }, diagnostics);
			AstNode instruction{ AstKind::Instruction, {}, "add", "ah, spl" };
			std::vector<std::uint8_t> bytes;
			Assert::IsFalse(encoder.encode_instruction(instruction, bytes));
			Assert::IsTrue(diagnostics.has_errors());
			Assert::AreEqual(static_cast<int>(DiagCode::HighByteWithRex), static_cast<int>(diagnostics.diagnostics().back().code));
		}

		TEST_METHOD(EncoderCoversQwordStringOperationsOnlyInX64)
		{
			DiagnosticEngine diagnostics;
			Encoder encoder64({ 64 }, diagnostics);
			Encoder encoder32({ 32 }, diagnostics);
			const std::vector<std::pair<std::string, std::vector<std::uint8_t>>> cases{
				{ "cmpsq", { 0x48, 0xa7 } },
				{ "lodsq", { 0x48, 0xad } },
				{ "movsq", { 0x48, 0xa5 } },
				{ "scasq", { 0x48, 0xaf } },
				{ "stosq", { 0x48, 0xab } }
			};

			for (const auto& [mnemonic, expected] : cases)
			{
				AstNode instruction{ AstKind::Instruction, {}, mnemonic, {} };
				std::vector<std::uint8_t> bytes;
				Assert::IsTrue(encoder64.encode_instruction(instruction, bytes));
				Assert::IsTrue(bytes == expected);

				bytes.clear();
				Assert::IsFalse(encoder32.encode_instruction(instruction, bytes));
			}
		}

		TEST_METHOD(EncoderEmitsSignExtensionFormsInApplicableModes)
		{
			for (const auto& [mnemonic, bitness, expected] : std::array<std::tuple<std::string_view, std::uint8_t, std::vector<std::uint8_t>>, 4>{{
				{ "cbw", 16, { 0x98 } }, { "cdqe", 64, { 0x48, 0x98 } },
				{ "cwd", 16, { 0x99 } }, { "cqo", 64, { 0x48, 0x99 } }
			}})
			{
				DiagnosticEngine diagnostics;
				Encoder encoder({ bitness }, diagnostics);
				AstNode instruction{ AstKind::Instruction, {}, std::string(mnemonic), {} };
				std::vector<std::uint8_t> bytes;
				Assert::IsTrue(encoder.encode_instruction(instruction, bytes));
				const std::wstring context(mnemonic.begin(), mnemonic.end());
				Assert::IsTrue(bytes == expected, context.c_str());
			}

			for (const auto& [mnemonic, bitness] : std::array<std::pair<std::string_view, std::uint8_t>, 3>{{
				{ "cdqe", 32 }, { "cdqe", 16 }, { "cqo", 16 }
			}})
			{
				DiagnosticEngine diagnostics;
				Encoder encoder({ bitness }, diagnostics);
				AstNode instruction{ AstKind::Instruction, {}, std::string(mnemonic), {} };
				std::vector<std::uint8_t> bytes;
				Assert::IsFalse(encoder.encode_instruction(instruction, bytes));
				Assert::IsTrue(bytes.empty());
			}
		}

		TEST_METHOD(EncoderCoversPushaPopaModesAndOperandSizes)
		{
			DiagnosticEngine diagnostics;
			Encoder encoder16({ 16 }, diagnostics);
			Encoder encoder32({ 32 }, diagnostics);
			Encoder encoder64({ 64 }, diagnostics);
			const std::array<std::tuple<std::string_view, std::vector<std::uint8_t>, std::vector<std::uint8_t>>, 4> cases{{
				{ "pusha", { 0x60 }, { 0x66, 0x60 } }, { "pushad", { 0x66, 0x60 }, { 0x60 } },
				{ "popa", { 0x61 }, { 0x66, 0x61 } }, { "popad", { 0x66, 0x61 }, { 0x61 } }
			}};

			for (const auto& [mnemonic, expected16, expected32] : cases)
			{
				AstNode instruction{ AstKind::Instruction, {}, std::string(mnemonic), {} };
				std::vector<std::uint8_t> bytes;
				auto& valid_encoder = mnemonic == "pusha" || mnemonic == "popa" ? encoder16 : encoder32;
				Assert::IsTrue(valid_encoder.encode_instruction(instruction, bytes));
				Assert::IsTrue(bytes == (mnemonic == "pusha" || mnemonic == "popa" ? expected16 : expected32));

				bytes.clear();
				auto& alternate_encoder = mnemonic == "pusha" || mnemonic == "popa" ? encoder32 : encoder16;
				Assert::IsTrue(alternate_encoder.encode_instruction(instruction, bytes));
				Assert::IsTrue(bytes == (mnemonic == "pusha" || mnemonic == "popa" ? expected32 : expected16));

				bytes.clear();
				Assert::IsFalse(encoder64.encode_instruction(instruction, bytes));
			}
		}

		TEST_METHOD(EncoderCoversAccumulatorImmediateOpcodesAndModes)
		{
			DiagnosticEngine diagnostics;
			Encoder encoder16({ 16 }, diagnostics);
			Encoder encoder32({ 32 }, diagnostics);
			Encoder encoder64({ 64 }, diagnostics);
			const std::array<std::pair<std::string_view, int>, 8> cases{{
				{ "add", 0x04 }, { "or", 0x0c }, { "adc", 0x14 }, { "sbb", 0x1c },
				{ "and", 0x24 }, { "sub", 0x2c }, { "xor", 0x34 }, { "cmp", 0x3c }
			}};
			for (const auto& [mnemonic, opcode] : cases)
			{
				AstNode instruction{ AstKind::Instruction, {}, std::string(mnemonic), "al, 0x12" };
				std::vector<std::uint8_t> bytes;
				Assert::IsTrue(encoder16.encode_instruction(instruction, bytes));
				Assert::IsTrue((bytes == std::vector<std::uint8_t>{ static_cast<std::uint8_t>(opcode), 0x12 }));

				instruction.operands = "ax, 0x1234";
				bytes.clear();
				Assert::IsTrue(encoder16.encode_instruction(instruction, bytes));
				Assert::IsTrue((bytes == std::vector<std::uint8_t>{ static_cast<std::uint8_t>(opcode + 1), 0x34, 0x12 }));

				instruction.operands = "eax, 0x12345678";
				bytes.clear();
				Assert::IsTrue(encoder32.encode_instruction(instruction, bytes));
				Assert::IsTrue((bytes == std::vector<std::uint8_t>{ static_cast<std::uint8_t>(opcode + 1), 0x78, 0x56, 0x34, 0x12 }));

				instruction.operands = "rax, 0x12345678";
				bytes.clear();
				Assert::IsTrue(encoder64.encode_instruction(instruction, bytes));
				Assert::IsTrue((bytes == std::vector<std::uint8_t>{ 0x48, static_cast<std::uint8_t>(opcode + 1), 0x78, 0x56, 0x34, 0x12 }));
				Assert::IsTrue(diagnostics.diagnostics().empty());

				instruction.operands = "ecx, 1";
				bytes.clear();
				Assert::IsTrue(encoder32.encode_instruction(instruction, bytes));
				Assert::IsFalse(bytes.size() == 5 && bytes[0] == static_cast<std::uint8_t>(opcode + 1));
			}
			AstNode dword_in_16{ AstKind::Instruction, {}, "add", "eax, 0x12345678" };
			std::vector<std::uint8_t> bytes;
			Assert::IsTrue(encoder16.encode_instruction(dword_in_16, bytes));
			Assert::IsTrue((bytes == std::vector<std::uint8_t>{ 0x66, 0x05, 0x78, 0x56, 0x34, 0x12 }));
		}

		TEST_METHOD(EncoderCoversLegacyAndX64InstructionFamilies)
		{
			DiagnosticEngine diagnostics;
			Encoder encoder16({ 16 }, diagnostics);
			std::vector<std::uint8_t> bytes;
			AstNode instruction{ AstKind::Instruction, {}, "adc", "al, cl" };
			Assert::IsTrue(encoder16.encode_instruction(instruction, bytes));
			Assert::IsTrue((bytes == std::vector<std::uint8_t>{ 0x12, 0xc1 }));

			instruction.directive = "push";
			instruction.operands = "ax";
			bytes.clear();
			Assert::IsTrue(encoder16.encode_instruction(instruction, bytes));
			Assert::IsTrue((bytes == std::vector<std::uint8_t>{ 0x50 }));

			instruction.directive = "aaa";
			instruction.operands.clear();
			bytes.clear();
			Assert::IsTrue(encoder16.encode_instruction(instruction, bytes));
			Assert::IsTrue((bytes == std::vector<std::uint8_t>{ 0x37 }));

			instruction.directive = "enter";
			instruction.operands = "16, 2";
			bytes.clear();
			Assert::IsTrue(encoder16.encode_instruction(instruction, bytes));
			Assert::IsTrue((bytes == std::vector<std::uint8_t>{ 0xc8, 0x10, 0x00, 0x02 }));

			instruction.directive = "verr";
			instruction.operands = "ax";
			bytes.clear();
			Assert::IsTrue(encoder16.encode_instruction(instruction, bytes));
			Assert::IsTrue((bytes == std::vector<std::uint8_t>{ 0x0f, 0x00, 0xe0 }));

			Encoder encoder32({ 32 }, diagnostics);
			instruction.directive = "cpuid";
			instruction.operands.clear();
			bytes.clear();
			Assert::IsTrue(encoder32.encode_instruction(instruction, bytes));
			Assert::IsTrue((bytes == std::vector<std::uint8_t>{ 0x0f, 0xa2 }));

			instruction.directive = "inc";
			instruction.operands = "eax";
			bytes.clear();
			Assert::IsTrue(encoder32.encode_instruction(instruction, bytes));
			Assert::IsTrue((bytes == std::vector<std::uint8_t>{ 0x40 }));

			Encoder encoder64({ 64 }, diagnostics);
			instruction.directive = "inc";
			instruction.operands = "eax";
			bytes.clear();
			Assert::IsTrue(encoder64.encode_instruction(instruction, bytes));
			Assert::IsTrue((bytes == std::vector<std::uint8_t>{ 0xff, 0xc0 }));

			instruction.operands = "rax";
			bytes.clear();
			Assert::IsTrue(encoder64.encode_instruction(instruction, bytes));
			Assert::IsTrue((bytes == std::vector<std::uint8_t>{ 0x48, 0xff, 0xc0 }));

			instruction.directive = "movsxd";
			instruction.operands = "rax, ebx";
			bytes.clear();
			Assert::IsTrue(encoder64.encode_instruction(instruction, bytes));
			Assert::IsTrue((bytes == std::vector<std::uint8_t>{ 0x48, 0x63, 0xc3 }));

			instruction.directive = "movsx";
			instruction.operands = "r9, byte ptr [rax]";
			bytes.clear();
			Assert::IsTrue(encoder64.encode_instruction(instruction, bytes));
			Assert::IsTrue((bytes == std::vector<std::uint8_t>{ 0x4c, 0x0f, 0xbe, 0x08 }));

			instruction.directive = "movzx";
			instruction.operands = "r10, word ptr [r11]";
			bytes.clear();
			Assert::IsTrue(encoder64.encode_instruction(instruction, bytes));
			Assert::IsTrue((bytes == std::vector<std::uint8_t>{ 0x4d, 0x0f, 0xb7, 0x13 }));

			instruction.directive = "movsx";
			instruction.operands = "ax, bl";
			bytes.clear();
			Assert::IsTrue(encoder16.encode_instruction(instruction, bytes));
			Assert::IsTrue((bytes == std::vector<std::uint8_t>{ 0x0f, 0xbe, 0xc3 }));

			instruction.directive = "syscall";
			instruction.operands.clear();
			bytes.clear();
			Assert::IsTrue(encoder64.encode_instruction(instruction, bytes));
			Assert::IsTrue((bytes == std::vector<std::uint8_t>{ 0x0f, 0x05 }));

			instruction.directive = "cmovc";
			instruction.operands = "r8, r9";
			bytes.clear();
			Assert::IsTrue(encoder64.encode_instruction(instruction, bytes));
			Assert::IsTrue((bytes == std::vector<std::uint8_t>{ 0x4d, 0x0f, 0x42, 0xc1 }));

			instruction.directive = "cmovo";
			instruction.operands = "r8d, r9d";
			bytes.clear();
			Assert::IsTrue(encoder64.encode_instruction(instruction, bytes));
			Assert::IsTrue((bytes == std::vector<std::uint8_t>{ 0x45, 0x0f, 0x40, 0xc1 }));

			instruction.directive = "jnbe";
			instruction.operands = "0x20";
			bytes.clear();
			Assert::IsTrue(encoder64.encode_instruction(instruction, bytes));
			Assert::IsTrue((bytes == std::vector<std::uint8_t>{ 0x77, 0x1e }));

			instruction.directive = "setnz";
			instruction.operands = "r10b";
			bytes.clear();
			Assert::IsTrue(encoder64.encode_instruction(instruction, bytes));
			Assert::IsTrue((bytes == std::vector<std::uint8_t>{ 0x41, 0x0f, 0x95, 0xc2 }));

			instruction.directive = "bt";
			instruction.operands = "eax, 5";
			bytes.clear();
			Assert::IsTrue(encoder64.encode_instruction(instruction, bytes));
			Assert::IsTrue((bytes == std::vector<std::uint8_t>{ 0x0f, 0xba, 0xe0, 0x05 }));

			instruction.directive = "bts";
			instruction.operands = "rax, 3";
			bytes.clear();
			Assert::IsTrue(encoder64.encode_instruction(instruction, bytes));
			Assert::IsTrue((bytes == std::vector<std::uint8_t>{ 0x48, 0x0f, 0xba, 0xe8, 0x03 }));

			instruction.directive = "shrd";
			instruction.operands = "r9, r10, 4";
			bytes.clear();
			Assert::IsTrue(encoder64.encode_instruction(instruction, bytes));
			Assert::IsTrue((bytes == std::vector<std::uint8_t>{ 0x4d, 0x0f, 0xac, 0xd1, 0x04 }));

			instruction.directive = "adc";
			instruction.operands = "r8, r9";
			bytes.clear();
			Assert::IsTrue(encoder64.encode_instruction(instruction, bytes));
			Assert::IsTrue((bytes == std::vector<std::uint8_t>{ 0x4d, 0x13, 0xc1 }));

			instruction.directive = "sbb";
			instruction.operands = "rax, 1";
			bytes.clear();
			Assert::IsTrue(encoder64.encode_instruction(instruction, bytes));
			Assert::IsTrue((bytes == std::vector<std::uint8_t>{ 0x48, 0x83, 0xd8, 0x01 }));

			instruction.directive = "jnae";
			instruction.operands = "0x10";
			bytes.clear();
			Assert::IsTrue(encoder64.encode_instruction(instruction, bytes));
			Assert::IsTrue((bytes == std::vector<std::uint8_t>{ 0x72, 0x0e }));

			instruction.directive = "neg";
			instruction.operands = "rax";
			bytes.clear();
			Assert::IsTrue(encoder64.encode_instruction(instruction, bytes));
			Assert::IsTrue((bytes == std::vector<std::uint8_t>{ 0x48, 0xf7, 0xd8 }));

			instruction.directive = "mul";
			instruction.operands = "r9";
			bytes.clear();
			Assert::IsTrue(encoder64.encode_instruction(instruction, bytes));
			Assert::IsTrue((bytes == std::vector<std::uint8_t>{ 0x49, 0xf7, 0xe1 }));

			instruction.directive = "div";
			instruction.operands = "r8";
			bytes.clear();
			Assert::IsTrue(encoder64.encode_instruction(instruction, bytes));
			Assert::IsTrue((bytes == std::vector<std::uint8_t>{ 0x49, 0xf7, 0xf0 }));

			instruction.directive = "imul";
			instruction.operands = "r10, r11, 5";
			bytes.clear();
			Assert::IsTrue(encoder64.encode_instruction(instruction, bytes));
			Assert::IsTrue((bytes == std::vector<std::uint8_t>{ 0x4d, 0x6b, 0xd3, 0x05 }));

			instruction.directive = "shl";
			instruction.operands = "eax, 3";
			bytes.clear();
			Assert::IsTrue(encoder64.encode_instruction(instruction, bytes));
			Assert::IsTrue((bytes == std::vector<std::uint8_t>{ 0xc1, 0xe0, 0x03 }));

			instruction.directive = "sar";
			instruction.operands = "rax, 1";
			bytes.clear();
			Assert::IsTrue(encoder64.encode_instruction(instruction, bytes));
			Assert::IsTrue((bytes == std::vector<std::uint8_t>{ 0x48, 0xc1, 0xf8, 0x01 }));

			instruction.directive = "rol";
			instruction.operands = "al, cl";
			bytes.clear();
			Assert::IsTrue(encoder64.encode_instruction(instruction, bytes));
			Assert::IsTrue((bytes == std::vector<std::uint8_t>{ 0xd2, 0xc0 }));

			instruction.directive = "shl";
			instruction.operands = "eax, cl";
			bytes.clear();
			Assert::IsTrue(encoder64.encode_instruction(instruction, bytes));
			Assert::IsTrue((bytes == std::vector<std::uint8_t>{ 0xd3, 0xe0 }));

			instruction.directive = "rcr";
			instruction.operands = "r9, cl";
			bytes.clear();
			Assert::IsTrue(encoder64.encode_instruction(instruction, bytes));
			Assert::IsTrue((bytes == std::vector<std::uint8_t>{ 0x49, 0xd3, 0xd9 }));

			instruction.directive = "xor";
			instruction.operands = "eax, 0x12345678";
			bytes.clear();
			Assert::IsTrue(encoder64.encode_instruction(instruction, bytes));
			Assert::IsTrue((bytes == std::vector<std::uint8_t>{ 0x35, 0x78, 0x56, 0x34, 0x12 }));

			instruction.directive = "xor";
			instruction.operands = "rax, 1";
			bytes.clear();
			Assert::IsTrue(encoder64.encode_instruction(instruction, bytes));
			Assert::IsTrue((bytes == std::vector<std::uint8_t>{ 0x48, 0x83, 0xf0, 0x01 }));

			instruction.directive = "and";
			instruction.operands = "eax, 300";
			bytes.clear();
			Assert::IsTrue(encoder64.encode_instruction(instruction, bytes));
			Assert::IsTrue((bytes == std::vector<std::uint8_t>{ 0x25, 0x2c, 0x01, 0x00, 0x00 }));

			instruction.directive = "xor";
			instruction.operands = "eax, 255";
			bytes.clear();
			Assert::IsTrue(encoder64.encode_instruction(instruction, bytes));
			Assert::IsTrue((bytes == std::vector<std::uint8_t>{ 0x35, 0xff, 0x00, 0x00, 0x00 }));
		}

		TEST_METHOD(EncoderCoversAllCmovccAliasesAndSizes)
		{
			const std::array<std::pair<std::string_view, std::uint8_t>, 23> forms{{
				{ "cmovo", std::uint8_t{ 0x40 } }, { "cmovno", std::uint8_t{ 0x41 } },
				{ "cmovb", std::uint8_t{ 0x42 } }, { "cmovc", std::uint8_t{ 0x42 } }, { "cmovnae", std::uint8_t{ 0x42 } },
				{ "cmovae", std::uint8_t{ 0x43 } }, { "cmovnb", std::uint8_t{ 0x43 } }, { "cmovnc", std::uint8_t{ 0x43 } },
				{ "cmove", std::uint8_t{ 0x44 } }, { "cmovz", std::uint8_t{ 0x44 } }, { "cmovne", std::uint8_t{ 0x45 } }, { "cmovnz", std::uint8_t{ 0x45 } },
				{ "cmovbe", std::uint8_t{ 0x46 } }, { "cmovna", std::uint8_t{ 0x46 } }, { "cmova", std::uint8_t{ 0x47 } }, { "cmovnbe", std::uint8_t{ 0x47 } },
				{ "cmovs", std::uint8_t{ 0x48 } }, { "cmovns", std::uint8_t{ 0x49 } }, { "cmovp", std::uint8_t{ 0x4a } }, { "cmovpe", std::uint8_t{ 0x4a } },
				{ "cmovnp", std::uint8_t{ 0x4b } }, { "cmovpo", std::uint8_t{ 0x4b } }, { "cmovl", std::uint8_t{ 0x4c } }
			}};
			const std::array<std::pair<std::string_view, std::uint8_t>, 6> final_forms{{
				{ "cmovnge", std::uint8_t{ 0x4c } }, { "cmovge", std::uint8_t{ 0x4d } }, { "cmovnl", std::uint8_t{ 0x4d } },
				{ "cmovle", std::uint8_t{ 0x4e } }, { "cmovng", std::uint8_t{ 0x4e } }, { "cmovg", std::uint8_t{ 0x4f } }
			}};
			DiagnosticEngine diagnostics;
			Encoder encoder16({ 16 }, diagnostics);
			Encoder encoder32({ 32 }, diagnostics);
			Encoder encoder64({ 64 }, diagnostics);
			std::vector<std::uint8_t> bytes;
			const auto check_form = [&](std::string_view mnemonic, std::uint8_t opcode)
			{
				AstNode instruction{ AstKind::Instruction, {}, std::string(mnemonic), "ax, cx" };
				bytes.clear();
				Assert::IsTrue(encoder16.encode_instruction(instruction, bytes));
				Assert::IsTrue(bytes == std::vector<std::uint8_t>{ 0x0f, opcode, 0xc1 });

				instruction.operands = "eax, ecx";
				bytes.clear();
				Assert::IsTrue(encoder32.encode_instruction(instruction, bytes));
				Assert::IsTrue(bytes == std::vector<std::uint8_t>{ 0x0f, opcode, 0xc1 });

				instruction.operands = "rax, rcx";
				bytes.clear();
				Assert::IsTrue(encoder64.encode_instruction(instruction, bytes));
				Assert::IsTrue(bytes == std::vector<std::uint8_t>{ 0x48, 0x0f, opcode, 0xc1 });
			};
			for (const auto& [mnemonic, opcode] : forms) check_form(mnemonic, opcode);
			for (const auto& [mnemonic, opcode] : final_forms) check_form(mnemonic, opcode);

			EncoderOptions options{ 64 };
			Encoder encoder64_options(options, diagnostics);
			AstNode cmpxchg16b{ AstKind::Instruction, {}, "cmpxchg16b", "OWORD PTR [rax]" };
			bytes.clear();
			Assert::IsTrue(encoder64_options.encode_instruction(cmpxchg16b, bytes));
			Assert::IsTrue((bytes == std::vector<std::uint8_t>{ 0x48, 0x0f, 0xc7, 0x08 }));

			options.enabled_features &= ~feature_mask(CpuFeature::Cx16);
			DiagnosticEngine disabled_diagnostics;
			Encoder disabled_encoder(options, disabled_diagnostics);
			bytes.clear();
			Assert::IsFalse(disabled_encoder.encode_instruction(cmpxchg16b, bytes));
			Assert::IsTrue(bytes.empty());
		}

		TEST_METHOD(EncoderCoversSimdAndThreeDNowEncoding)
		{
			DiagnosticEngine diagnostics;
			Encoder encoder({ 32 }, diagnostics);
			std::vector<std::uint8_t> bytes;
			AstNode instruction{ AstKind::Instruction, {}, "movdqa", "xmm0, xmm1" };
			Assert::IsTrue(encoder.encode_instruction(instruction, bytes));
			Assert::IsTrue((bytes == std::vector<std::uint8_t>{ 0x66, 0x0f, 0x6f, 0xc1 }));

			instruction.directive = "pfadd";
			instruction.operands = "mm0, mm1";
			bytes.clear();
			Assert::IsTrue(encoder.encode_instruction(instruction, bytes));
			// 3DNow! encodings keep the operation selector as the trailing opcode byte.
			Assert::IsTrue((bytes == std::vector<std::uint8_t>{ 0x0f, 0x0f, 0xc1, 0x9e }));
		}

		TEST_METHOD(EncoderCoversThreeDNowInstructionVectors)
		{
			DiagnosticEngine diagnostics;
			Encoder encoder({ 32 }, diagnostics);
			std::vector<std::uint8_t> bytes;
			for (const auto& [mnemonic, suffix] : {
				std::pair<std::string_view, std::uint8_t>{ "pfadd", std::uint8_t{ 0x9e } },
				{ "pfrcp", std::uint8_t{ 0x96 } },
				{ "pfrcpit1", std::uint8_t{ 0xa6 } },
				{ "pfrcpit2", std::uint8_t{ 0xb6 } },
				{ "pfrsqrt", std::uint8_t{ 0x97 } },
				{ "pfrsqit1", std::uint8_t{ 0xa7 } },
				{ "pfrsqit2", std::uint8_t{ 0xb7 } },
				{ "pfsub", std::uint8_t{ 0x9a } }, { "pfsubr", std::uint8_t{ 0xaa } }, { "pfmul", std::uint8_t{ 0xb4 } },
				{ "pfmin", std::uint8_t{ 0x94 } }, { "pfmax", std::uint8_t{ 0xa4 } }, { "pfcmpge", std::uint8_t{ 0x90 } },
				{ "pfcmpgt", std::uint8_t{ 0xa0 } }, { "pfcmpeq", std::uint8_t{ 0xb0 } }, { "pf2id", std::uint8_t{ 0x1d } },
				{ "pf2iw", std::uint8_t{ 0x1c } }, { "pfnacc", std::uint8_t{ 0x8a } }, { "pfacc", std::uint8_t{ 0xae } },
				{ "pswapd", std::uint8_t{ 0xbb } }, { "pavgusb", std::uint8_t{ 0xbf } }
			})
			{
				AstNode instruction{ AstKind::Instruction, {}, std::string(mnemonic), "mm0, mm1" };
				bytes.clear();
				Assert::IsTrue(encoder.encode_instruction(instruction, bytes));
				Assert::IsTrue((bytes == std::vector<std::uint8_t>{ 0x0f, 0x0f, 0xc1, suffix }));

				instruction.operands = "mm0, QWORD PTR [eax]";
				bytes.clear();
				Assert::IsTrue(encoder.encode_instruction(instruction, bytes));
				Assert::IsTrue((bytes == std::vector<std::uint8_t>{ 0x0f, 0x0f, 0x00, suffix }));
			}
		}

		TEST_METHOD(EncoderCoversVmxInstructionEncodings)
		{
			DiagnosticEngine diagnostics;
			Encoder encoder({ 64 }, diagnostics);
			std::vector<std::uint8_t> bytes;
			AstNode instruction{ AstKind::Instruction, {}, "vmcall", {} };
			Assert::IsTrue(encoder.encode_instruction(instruction, bytes));
			Assert::IsTrue((bytes == std::vector<std::uint8_t>{ 0x0f, 0x01, 0xc1 }));

			instruction.directive = "vmxoff";
			bytes.clear();
			Assert::IsTrue(encoder.encode_instruction(instruction, bytes));
			Assert::IsTrue((bytes == std::vector<std::uint8_t>{ 0x0f, 0x01, 0xe0 }));

			for (const auto& [mnemonic, expected] : {
				std::pair<std::string_view, std::vector<std::uint8_t>>{ "vmlaunch", { 0x0f, 0x01, 0xc2 } },
				{ "vmresume", { 0x0f, 0x01, 0xc3 } }
			})
			{
				instruction.directive = mnemonic;
				instruction.operands.clear();
				bytes.clear();
				Assert::IsTrue(encoder.encode_instruction(instruction, bytes));
				Assert::IsTrue(bytes == expected);
			}

			for (const auto& [mnemonic, operand, expected] : {
				std::tuple<std::string_view, std::string_view, std::vector<std::uint8_t>>{
					"vmptrld", "QWORD PTR [rax]", { 0x0f, 0xc7, 0x30 } },
				{ "vmptrst", "QWORD PTR [rax]", { 0x0f, 0xc7, 0x38 } },
				{ "vmclear", "QWORD PTR [rax]", { 0x66, 0x0f, 0xc7, 0x30 } }
			})
			{
				instruction.directive = mnemonic;
				instruction.operands = operand;
				bytes.clear();
				Assert::IsTrue(encoder.encode_instruction(instruction, bytes));
				Assert::IsTrue(bytes == expected);
			}
			Encoder encoder32({ 32 }, diagnostics);
			for (const auto& [mnemonic, operand, expected] : {
				std::tuple<std::string_view, std::string_view, std::vector<std::uint8_t>>{
					"vmptrld", "DWORD PTR [eax]", { 0x0f, 0xc7, 0x30 } },
				{ "vmptrst", "DWORD PTR [eax]", { 0x0f, 0xc7, 0x38 } },
				{ "vmclear", "DWORD PTR [eax]", { 0x66, 0x0f, 0xc7, 0x30 } }
			})
			{
				instruction.directive = mnemonic;
				instruction.operands = operand;
				bytes.clear();
				Assert::IsTrue(encoder32.encode_instruction(instruction, bytes));
				Assert::IsTrue(bytes == expected);
			}

			for (const auto& [mnemonic, operand, expected] : {
				std::tuple<std::string_view, std::string_view, std::vector<std::uint8_t>>{
					"invept", "ecx, OWORD PTR [rax]", { 0x66, 0x0f, 0x38, 0x80, 0x08 } },
				{ "invept", "rcx, OWORD PTR [rax]", { 0x66, 0x48, 0x0f, 0x38, 0x80, 0x08 } },
				{ "invvpid", "ecx, OWORD PTR [rax]", { 0x66, 0x0f, 0x38, 0x81, 0x08 } },
				{ "invvpid", "rcx, OWORD PTR [rax]", { 0x66, 0x48, 0x0f, 0x38, 0x81, 0x08 } }
			})
			{
				instruction.directive = mnemonic;
				instruction.operands = operand;
				bytes.clear();
				Assert::IsTrue(encoder.encode_instruction(instruction, bytes));
				Assert::IsTrue(bytes == expected);
			}

			instruction.directive = "vmxon";
			instruction.operands = "QWORD PTR [rax]";
			bytes.clear();
			Assert::IsTrue(encoder.encode_instruction(instruction, bytes));
			Assert::IsTrue((bytes == std::vector<std::uint8_t>{ 0xf3, 0x0f, 0xc7, 0x30 }));

			instruction.directive = "vmread";
			instruction.operands = "eax, ecx";
			bytes.clear();
			Assert::IsTrue(encoder.encode_instruction(instruction, bytes));
			Assert::IsTrue((bytes == std::vector<std::uint8_t>{ 0x0f, 0x78, 0xc1 }));

			instruction.operands = "eax, DWORD PTR [rbx]";
			bytes.clear();
			Assert::IsTrue(encoder.encode_instruction(instruction, bytes));
			Assert::IsTrue((bytes == std::vector<std::uint8_t>{ 0x0f, 0x78, 0x03 }));

			instruction.operands = "rax, rcx";
			bytes.clear();
			Assert::IsTrue(encoder.encode_instruction(instruction, bytes));
			Assert::IsTrue((bytes == std::vector<std::uint8_t>{ 0x48, 0x0f, 0x78, 0xc1 }));

			instruction.directive = "vmwrite";
			instruction.operands = "ecx, eax";
			bytes.clear();
			Assert::IsTrue(encoder.encode_instruction(instruction, bytes));
			Assert::IsTrue((bytes == std::vector<std::uint8_t>{ 0x0f, 0x79, 0xc1 }));

			instruction.operands = "DWORD PTR [rbx], eax";
			bytes.clear();
			Assert::IsTrue(encoder.encode_instruction(instruction, bytes));
			Assert::IsTrue((bytes == std::vector<std::uint8_t>{ 0x0f, 0x79, 0x03 }));

			instruction.operands = "rcx, rax";
			bytes.clear();
			Assert::IsTrue(encoder.encode_instruction(instruction, bytes));
			Assert::IsTrue((bytes == std::vector<std::uint8_t>{ 0x48, 0x0f, 0x79, 0xc1 }));

			instruction.directive = "vmread";
			instruction.operands = "eax, ecx";
			bytes.clear();
			Assert::IsTrue(encoder32.encode_instruction(instruction, bytes));
			Assert::IsTrue((bytes == std::vector<std::uint8_t>{ 0x0f, 0x78, 0xc1 }));

			instruction.directive = "vmxon";
			instruction.operands = "DWORD PTR [eax]";
			bytes.clear();
			Assert::IsTrue(encoder32.encode_instruction(instruction, bytes));
			Assert::IsTrue((bytes == std::vector<std::uint8_t>{ 0xf3, 0x0f, 0xc7, 0x30 }));

			instruction.operands = "QWORD PTR [eax]";
			bytes.clear();
			Assert::IsFalse(encoder32.encode_instruction(instruction, bytes));
			Assert::IsTrue(diagnostics.has_errors());

			instruction.directive = "invept";
			instruction.operands = "ecx, OWORD PTR [eax]";
			bytes.clear();
			Assert::IsTrue(encoder32.encode_instruction(instruction, bytes));
			Assert::IsTrue((bytes == std::vector<std::uint8_t>{ 0x66, 0x0f, 0x38, 0x80, 0x08 }));

			instruction.directive = "invvpid";
			instruction.operands = "ecx, OWORD PTR [eax]";
			bytes.clear();
			Assert::IsTrue(encoder32.encode_instruction(instruction, bytes));
			Assert::IsTrue((bytes == std::vector<std::uint8_t>{ 0x66, 0x0f, 0x38, 0x81, 0x08 }));
		}

		TEST_METHOD(EncoderRejectsDisabledVmxFeature)
		{
			EncoderOptions options{ 64 };
			options.enabled_features &= ~feature_mask(CpuFeature::Vmx);
			DiagnosticEngine diagnostics;
			Encoder encoder(options, diagnostics);
			AstNode instruction{ AstKind::Instruction, {}, "vmcall", {} };
			std::vector<std::uint8_t> bytes;
			Assert::IsFalse(encoder.encode_instruction(instruction, bytes));
			Assert::IsTrue(diagnostics.has_errors());

			options.enabled_features = EncoderOptions{ 64 }.enabled_features & ~feature_mask(CpuFeature::Priv);
			DiagnosticEngine privilege_diagnostics;
			Encoder privilege_restricted(options, privilege_diagnostics);
			bytes.clear();
			Assert::IsFalse(privilege_restricted.encode_instruction(instruction, bytes));
			Assert::IsTrue(bytes.empty());
		}
	};
}
