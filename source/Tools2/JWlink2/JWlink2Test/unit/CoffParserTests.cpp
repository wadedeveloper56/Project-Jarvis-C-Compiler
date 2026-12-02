#include "pch.h"
#include <CppUnitTest.h>
#include <jwlink2/parse/CoffArchive.h>
#include <jwlink2/parse/CoffObject.h>
#include <jwlink2/driver/Options.h>
#include <jwlink2/emit/FlatEmitter.h>
#include <jwlink2/emit/MzEmitter.h>
#include <jwlink2/emit/NeEmitter.h>
#include <jwlink2/emit/ImportLibraries.h>
#include <jwlink2/parse/OmfLibrary.h>
#include <jwlink2/layout/SegmentedLayout.h>
#include <jwlink2/resolve/EntryPoint.h>
#include <jwlink2/resolve/SymbolResolver.h>
#include <jwlink2/emit/CoffImportLibrary.h>

#include "../testkit/ObjectBuilders.h"

#include <array>
#include <algorithm>
#include <cstddef>
#include <vector>

using namespace Microsoft::VisualStudio::CppUnitTestFramework;
using namespace jwlink2::parse;

namespace jwlink2::tests
{
	template <typename Expected, typename Actual>
	void assert_equal(const Expected& expected, const Actual& actual)
	{
		Assert::IsTrue(expected == actual);
	}

	TEST_CLASS(CoffParserTests)
	{
	public:
		TEST_METHOD(ParsesX86ObjectAndSectionSymbols)
		{
			const auto bytes = make_coff_object();
			DiagnosticEngine diagnostics;
			const auto module = parse_coff_object(bytes, "input.obj", diagnostics);

			Assert::IsTrue(module.has_value());
			assert_equal(TargetMachine::X86, module->machine);
			assert_equal(std::size_t{1}, module->sections.size());
			assert_equal(std::string(".text"), module->sections[0].name);
			assert_equal(std::uint8_t{0x44}, std::to_integer<std::uint8_t>(module->sections[0].data[0]));
			assert_equal(std::string("entry"), module->symbols[0].name);
			assert_equal(SymbolBinding::Global, module->symbols[0].binding);
			assert_equal(std::size_t{0}, diagnostics.error_count());
		}

		TEST_METHOD(ParsesX64ObjectAndRelocation)
		{
			const auto bytes = make_coff_object(true, true);
			DiagnosticEngine diagnostics;
			const auto module = parse_coff_object(bytes, "input64.obj", diagnostics);

			Assert::IsTrue(module.has_value());
			assert_equal(TargetMachine::X64, module->machine);
			assert_equal(std::size_t{1}, module->sections[0].relocations.size());
			assert_equal(std::uint8_t{4}, module->sections[0].relocations[0].width);
			assert_equal(RelocationEncoding::PcRelative, module->sections[0].relocations[0].encoding);
			assert_equal(std::uint16_t{4}, std::get<CoffRelocationData>(module->sections[0].relocations[0].details).type);
		}

		TEST_METHOD(ResolvesLongSectionAndSymbolNames)
		{
			const auto bytes = make_coff_object(false, false, false, true);
			DiagnosticEngine diagnostics;
			const auto module = parse_coff_object(bytes, "long.obj", diagnostics);

			Assert::IsTrue(module.has_value());
			assert_equal(std::string("longsection"), module->sections[0].name);
			assert_equal(std::string("longsymbol"), module->symbols[0].name);
		}

		TEST_METHOD(ReportsTruncatedHeaderWithJwl2002)
		{
			const std::array<std::byte, 3> bytes{};
			DiagnosticEngine diagnostics;
			Assert::IsFalse(parse_coff_object(bytes, "short.obj", diagnostics).has_value());
			assert_equal(DiagCode::JWL2002, diagnostics.records()[0].code);
		}

		TEST_METHOD(ReportsUnsupportedMachineWithJwl2004)
		{
			auto bytes = make_coff_object();
			bytes[0] = std::byte{0xAA};
			bytes[1] = std::byte{0xAA};
			DiagnosticEngine diagnostics;
			Assert::IsFalse(parse_coff_object(bytes, "unknown.obj", diagnostics).has_value());
			assert_equal(DiagCode::JWL2004, diagnostics.records()[0].code);
		}

		TEST_METHOD(ReportsUnsupportedRelocationWithJwl2006)
		{
			const auto bytes = make_coff_object(true, true, true);
			DiagnosticEngine diagnostics;
			Assert::IsFalse(parse_coff_object(bytes, "bad-reloc.obj", diagnostics).has_value());
			assert_equal(DiagCode::JWL2006, diagnostics.records()[0].code);
		}

		TEST_METHOD(ParsesShortImportMember)
		{
			const auto bytes = make_coff_archive_short_import();
			DiagnosticEngine diagnostics;
			const auto archive = parse_coff_archive(bytes, "imports.lib", diagnostics);

			Assert::IsTrue(archive.has_value());
			assert_equal(std::size_t{1}, archive->members.size());
			assert_equal(CoffArchiveMemberKind::ShortImport, archive->members[0].kind);
			assert_equal(std::string("CreateFileA"), archive->members[0].short_import->import_name);
			assert_equal(std::string("KERNEL32.dll"), archive->members[0].short_import->dll_name);
			assert_equal(CoffImportNameType::Name, archive->members[0].short_import->name_type);
		}

		TEST_METHOD(ResolvesArchiveLongNames)
		{
			const auto bytes = make_coff_archive_long_name();
			DiagnosticEngine diagnostics;
			const auto archive = parse_coff_archive(bytes, "names.lib", diagnostics);

			Assert::IsTrue(archive.has_value());
			assert_equal(std::string("lib.obj"), archive->members[1].name);
			assert_equal(CoffArchiveMemberKind::Object, archive->members[1].kind);
		}

		TEST_METHOD(ReportsTruncatedArchiveMemberWithJwl2002)
		{
			auto bytes = make_coff_archive_short_import();
			bytes.pop_back();
			DiagnosticEngine diagnostics;
			Assert::IsFalse(parse_coff_archive(bytes, "truncated.lib", diagnostics).has_value());
			assert_equal(DiagCode::JWL2002, diagnostics.records()[0].code);
		}

		TEST_METHOD(ReportsUnresolvedAndDuplicateSymbols)
		{
			LinkerContext unresolved;
			unresolved.options.entry_symbol = "entry";
			InputModule first;
			first.module_name = "first.obj";
			first.sections.emplace_back();
			Symbol entry;
			entry.name = "entry";
			entry.binding = SymbolBinding::Global;
			entry.section = 0;
			first.symbols.push_back(entry);
			Symbol external;
			external.name = "missing";
			external.binding = SymbolBinding::Undefined;
			first.symbols.push_back(external);
			unresolved.modules.push_back(first);
			Assert::IsFalse(resolve_symbols(unresolved).has_value());
			assert_equal(DiagCode::JWL3001, unresolved.diagnostics.records()[0].code);

			LinkerContext duplicate;
			duplicate.options.entry_symbol = "entry";
			first.symbols.resize(1);
			duplicate.modules.push_back(first);
			duplicate.modules.push_back(first);
			Assert::IsFalse(resolve_symbols(duplicate).has_value());
			assert_equal(DiagCode::JWL3002, duplicate.diagnostics.records()[0].code);
		}

		TEST_METHOD(ReportsMachineMismatchWithJwl3007)
		{
			LinkerContext context;
			context.options.machine = TargetMachine::X64;
			context.options.entry_symbol = "entry";
			InputModule module;
			module.module_name = "x86-input.obj";
			module.machine = TargetMachine::X86;
			module.sections.emplace_back();
			Symbol entry;
			entry.name = "entry";
			entry.binding = SymbolBinding::Global;
			entry.section = 0;
			module.symbols.push_back(std::move(entry));
			context.modules.push_back(std::move(module));

			resolve_symbols(context);

			assert_equal(std::size_t{1}, context.diagnostics.records().size());
			const auto& diagnostic = context.diagnostics.records()[0];
			assert_equal(Severity::Error, diagnostic.severity);
			assert_equal(DiagCode::JWL3007, diagnostic.code);
			assert_equal(std::string("input object machine does not match target"), diagnostic.message);
			Assert::IsTrue(diagnostic.module_name.has_value());
			assert_equal(std::string("x86-input.obj"), *diagnostic.module_name);
			assert_equal(std::string("jwlink2 : error JWL3007: input object machine does not match target [in x86-input.obj]"), format_diagnostic(diagnostic));
		}

		TEST_METHOD(InfersEntryAndParsesCliWarnings)
		{
			LinkOptions options;
			options.subsystem = SubsystemMode::Gui;
			assert_equal(std::string("WinMain"), *infer_entry_point(options, TargetMachine::X64));
			options.subsystem = SubsystemMode::Console;
			assert_equal(std::string("main"), *infer_entry_point(options, TargetMachine::X64));

			const std::array<std::string_view, 4> arguments{ "input.obj", "/WX", "/NOWARN:JWL2006", "/FLAT32" };
			DiagnosticEngine diagnostics;
			Assert::IsTrue(parse_options(arguments, options, diagnostics));
			Assert::IsTrue(diagnostics.warnings_as_errors());
			Assert::IsTrue(options.suppressed_warnings.size() == 1);

			LinkOptions output_options;
			const std::array<std::string_view, 3> output_arguments{ "input.obj", "/DEF:module.def", "/IMPLIB:module.lib" };
			DiagnosticEngine output_diagnostics;
			Assert::IsTrue(parse_options(output_arguments, output_options, output_diagnostics));
			Assert::IsTrue(output_options.definition_file.has_value());
			Assert::IsTrue(output_options.import_library_path.has_value());

			DiagnosticEngine promoted;
			promoted.set_warnings_as_errors(true);
			promoted.report({Severity::Warning, DiagCode::JWL2006, "unsupported relocation", std::nullopt, std::nullopt, std::nullopt});
			assert_equal(std::size_t{1}, promoted.error_count());
			assert_equal(Severity::Error, promoted.records()[0].severity);

			DiagnosticEngine suppressed;
			suppressed.suppress_warning(DiagCode::JWL2006);
			suppressed.report({Severity::Warning, DiagCode::JWL2006, "unsupported relocation", std::nullopt, std::nullopt, std::nullopt});
			assert_equal(std::size_t{0}, suppressed.records().size());
		}

		TEST_METHOD(ResolvesDocumentedEntryPointCandidates)
		{
			struct EntryCase
			{
				OutputKind output_kind;
				SubsystemMode subsystem;
				std::string_view candidate;
			};
			const std::array<EntryCase, 7> cases{{
				{OutputKind::Executable, SubsystemMode::Console, "mainCRTStartup"},
				{OutputKind::Executable, SubsystemMode::Console, "wmainCRTStartup"},
				{OutputKind::Executable, SubsystemMode::Console, "wmain"},
				{OutputKind::Executable, SubsystemMode::Gui, "WinMainCRTStartup"},
				{OutputKind::Executable, SubsystemMode::Gui, "wWinMainCRTStartup"},
				{OutputKind::Executable, SubsystemMode::Gui, "wWinMain"},
				{OutputKind::Driver, SubsystemMode::Native, "GsDriverEntry"}
			}};

			for (const auto& entry_case : cases)
			{
				LinkerContext context;
				context.options.machine = TargetMachine::X64;
				context.options.output_kind = entry_case.output_kind;
				context.options.subsystem = entry_case.subsystem;
				InputModule module;
				module.module_name = "entry.obj";
				module.machine = TargetMachine::X64;
				module.sections.emplace_back();
				Symbol entry;
				entry.name = entry_case.candidate;
				entry.binding = SymbolBinding::Global;
				entry.section = 0;
				module.symbols.push_back(std::move(entry));
				context.modules.push_back(std::move(module));

				const auto resolution = resolve_symbols(context);
				Assert::IsTrue(resolution.has_value());
				Assert::IsTrue(resolution->entry_symbol.has_value());
				assert_equal(SymbolId{0}, *resolution->entry_symbol);
			}

			LinkOptions driver_options;
			driver_options.output_kind = OutputKind::Driver;
			const auto driver_candidates = infer_entry_point_candidates(driver_options, TargetMachine::X64);
			assert_equal(std::string("GsDriverEntry"), driver_candidates.front());
		}

		TEST_METHOD(ReportsConflictingTargetAndSubsystemOptionsWithJwl1007)
		{
			const std::vector<std::vector<std::string_view>> conflicting_arguments{
				{"input.obj", "/PE32", "/MACHINE:X64"},
				{"input.obj", "/MACHINE:X64", "/PE32"},
				{"input.obj", "/DRIVER", "/SUBSYSTEM:CONSOLE"},
				{"input.obj", "/SUBSYSTEM:CONSOLE", "/DRIVER"},
				{"input.obj", "/SUBSYSTEM:WINDOWS", "/SUBSYSTEM:CONSOLE"},
				{"input.obj", "/MACHINE:DOS", "/MACHINE:NE16"},
				{"input.obj", "/DLL", "/DRIVER"},
				{"input.obj", "/PE32", "/FLAT32"},
				{"input.obj", "/MACHINE:X64", "/FLAT32"}
			};

			for (const auto& arguments : conflicting_arguments)
			{
				LinkOptions options;
				DiagnosticEngine diagnostics;
				Assert::IsFalse(parse_options(arguments, options, diagnostics));
				Assert::IsFalse(diagnostics.records().empty());
				assert_equal(DiagCode::JWL1007, diagnostics.records().back().code);
			}
		}

		TEST_METHOD(AllowsCompatibleTargetAndSubsystemOptions)
		{
			const std::vector<std::vector<std::string_view>> compatible_arguments{
				{"input.obj", "/MACHINE:X86", "/PE32", "/SUBSYSTEM:CONSOLE", "/SUBSYSTEM:CONSOLE"},
				{"input.obj", "/MACHINE:X86", "/FLAT32"},
				{"input.obj", "/FLAT32", "/MACHINE:X86"},
				{"input.obj", "/MACHINE:I86", "/FLAT16"},
				{"input.obj", "/SUBSYSTEM:NATIVE", "/DRIVER:WDM", "/MACHINE:X64"}
			};

			for (const auto& arguments : compatible_arguments)
			{
				LinkOptions options;
				DiagnosticEngine diagnostics;
				Assert::IsTrue(parse_options(arguments, options, diagnostics));
				assert_equal(std::size_t{0}, diagnostics.error_count());
			}
		}

		TEST_METHOD(ReportsFlatEmitterImportAndOverflowDiagnostics)
		{
			LinkerContext imported;
			InputModule import_module;
			import_module.module_name = "imports.obj";
			Symbol imported_symbol;
			imported_symbol.name = "CreateFileA";
			imported_symbol.binding = SymbolBinding::Import;
			import_module.symbols.push_back(imported_symbol);
			imported.modules.push_back(std::move(import_module));
			Assert::IsFalse(emit::emit_flat_binary(imported, {}, BinaryFormat::Flat32).has_value());
			assert_equal(DiagCode::JWL3006, imported.diagnostics.records().back().code);

			LinkerContext overflow;
			InputModule overflow_module;
			overflow_module.module_name = "overflow.obj";
			overflow_module.sections.emplace_back();
			overflow_module.sections[0].data.resize(1);
			overflow_module.sections[0].relocations.push_back({0, RelocationEncoding::Absolute, 1, 0, 0, CoffRelocationData{}});
			Symbol large_absolute;
			large_absolute.name = "large";
			large_absolute.binding = SymbolBinding::Absolute;
			large_absolute.value = 256;
			overflow_module.symbols.push_back(large_absolute);
			overflow.modules.push_back(std::move(overflow_module));
			Assert::IsFalse(emit::emit_flat_binary(overflow, {}, BinaryFormat::Flat32).has_value());
			assert_equal(DiagCode::JWL4003, overflow.diagnostics.records().back().code);
		}

		TEST_METHOD(AppliesFlatImageBaseAndFlat16DefaultOrigin)
		{
			auto make_context = []()
			{
				LinkerContext context;
				InputModule module;
				module.module_name = "flat.obj";
				module.sections.emplace_back();
				module.sections[0].data.resize(2);
				module.sections[0].relocations.push_back({0, RelocationEncoding::Absolute, 2, 0, 0, CoffRelocationData{}});
				Symbol target;
				target.name = "target";
				target.binding = SymbolBinding::Global;
				target.section = 0;
				target.value = 4;
				module.symbols.push_back(target);
				context.modules.push_back(std::move(module));
				return context;
			};

			auto based = make_context();
			based.options.image_base = 0x1000;
			const auto based_output = emit::emit_flat_binary(based, {}, BinaryFormat::Flat32);
			Assert::IsTrue(based_output.has_value());
			assert_equal(std::size_t{2}, based_output->size());
			assert_equal(std::uint8_t{0x04}, std::to_integer<std::uint8_t>((*based_output)[0]));
			assert_equal(std::uint8_t{0x10}, std::to_integer<std::uint8_t>((*based_output)[1]));

			auto flat16 = make_context();
			const auto flat16_output = emit::emit_flat_binary(flat16, {}, BinaryFormat::Flat16);
			Assert::IsTrue(flat16_output.has_value());
			assert_equal(std::size_t{2}, flat16_output->size());
			assert_equal(std::uint8_t{0x04}, std::to_integer<std::uint8_t>((*flat16_output)[0]));
			assert_equal(std::uint8_t{0x01}, std::to_integer<std::uint8_t>((*flat16_output)[1]));
		}

		TEST_METHOD(ReportsComOutputSizeWithJwl4005)
		{
			LinkerContext context;
			context.options.output_path = "large.com";
			InputModule module;
			module.module_name = "large.obj";
			module.sections.emplace_back();
			module.sections[0].data.resize(0xFF01);
			context.modules.push_back(std::move(module));
			Assert::IsFalse(emit::emit_flat_binary(context, {}, BinaryFormat::Flat16).has_value());
			assert_equal(DiagCode::JWL4005, context.diagnostics.records().back().code);
		}

		TEST_METHOD(BuildsParagraphAlignedDgroupAndReportsSegmentOverflows)
		{
			LinkerContext context;
			InputModule module;
			module.module_name = "layout.obj";
			Section first;
			first.name = "DATA1";
			first.group = "DGROUP";
			first.data.resize(3);
			first.virtual_size = 3;
			Section second;
			second.name = "DATA2";
			second.group = "DGROUP";
			second.data.resize(2);
			second.virtual_size = 2;
			second.characteristics = SectionMovable | SectionSingleData;
			module.sections = { first, second };
			context.modules.push_back(module);
			const auto layout = layout::build_segmented_layout(context, {});
			Assert::IsTrue(layout.has_value());
			assert_equal(std::size_t{1}, layout->segments.size());
			assert_equal(std::uint32_t{16}, layout->segments[0].sections[1].offset);
			Assert::IsFalse(layout->segments[0].fixed);
			Assert::IsTrue(layout->segments[0].single_data);

			LinkerContext overflow;
			InputModule too_large;
			too_large.module_name = "large.obj";
			Section code;
			code.name = "CODE";
			code.virtual_size = 0x10001;
			too_large.sections.push_back(code);
			overflow.modules.push_back(too_large);
			Assert::IsFalse(layout::build_segmented_layout(overflow, {}).has_value());
			assert_equal(DiagCode::JWL4001, overflow.diagnostics.records().back().code);

			LinkerContext dgroup_overflow;
			InputModule data;
			data.module_name = "data.obj";
			Section dgroup;
			dgroup.name = "DATA";
			dgroup.group = "DGROUP";
			dgroup.virtual_size = 0x10001;
			data.sections.push_back(dgroup);
			dgroup_overflow.modules.push_back(data);
			Assert::IsFalse(layout::build_segmented_layout(dgroup_overflow, {}).has_value());
			assert_equal(DiagCode::JWL4002, dgroup_overflow.diagnostics.records().back().code);
		}

		TEST_METHOD(EmitsMzHeaderEntryAndSegmentRelocation)
		{
			LinkerContext context;
			context.options.entry_symbol = "entry";
			InputModule module;
			module.module_name = "mz.obj";
			Section section;
			section.name = "CODE";
			section.data.resize(4);
			section.virtual_size = 4;
			section.relocations.push_back({0, RelocationEncoding::Segment, 2, 1, 0, OmfFixupData{}});
			module.sections.push_back(section);
			Section target_section;
			target_section.name = "DATA";
			target_section.data.resize(1);
			target_section.virtual_size = 1;
			module.sections.push_back(target_section);
			Symbol entry;
			entry.name = "entry";
			entry.binding = SymbolBinding::Global;
			entry.section = 0;
			entry.value = 2;
			Symbol target;
			target.name = "target";
			target.binding = SymbolBinding::Global;
			target.section = 1;
			target.value = 0;
			module.symbols = { entry, target };
			context.modules.push_back(module);

			ResolutionResult resolution;
			resolution.live_sections = { { true } };
			const auto output = emit::emit_mz_binary(context, resolution);
			Assert::IsTrue(output.has_value());
			assert_equal(std::uint8_t{'M'}, std::to_integer<std::uint8_t>((*output)[0]));
			assert_equal(std::uint8_t{'Z'}, std::to_integer<std::uint8_t>((*output)[1]));
			assert_equal(std::uint8_t{1}, std::to_integer<std::uint8_t>((*output)[6]));
			assert_equal(std::uint8_t{0}, std::to_integer<std::uint8_t>((*output)[64]));
			assert_equal(std::uint8_t{0}, std::to_integer<std::uint8_t>((*output)[65]));
			assert_equal(std::uint8_t{0}, std::to_integer<std::uint8_t>((*output)[66]));
			assert_equal(std::uint8_t{0}, std::to_integer<std::uint8_t>((*output)[67]));
			assert_equal(std::uint8_t{1}, std::to_integer<std::uint8_t>((*output)[80]));
		}

		TEST_METHOD(EmitsNeGuiConsoleAndDllFlags)
		{
			LinkerContext gui;
			gui.options.subsystem = SubsystemMode::Gui;
			gui.options.entry_symbol = "start";
			InputModule gui_module;
			gui_module.module_name = "gui.obj";
			gui_module.sections.emplace_back();
			gui_module.sections[0].name = "CODE";
			gui_module.sections[0].data.resize(1);
			Symbol start;
			start.name = "start";
			start.binding = SymbolBinding::Global;
			start.section = 0;
			gui_module.symbols.push_back(start);
			gui.modules.push_back(gui_module);
			ResolutionResult resolution;
			resolution.live_sections = { { true } };
			auto image = emit::emit_ne_binary(gui, resolution);
			Assert::IsTrue(image.has_value());
			const std::size_t header = static_cast<std::size_t>(std::to_integer<std::uint8_t>((*image)[60])) |
				(static_cast<std::size_t>(std::to_integer<std::uint8_t>((*image)[61])) << 8) |
				(static_cast<std::size_t>(std::to_integer<std::uint8_t>((*image)[62])) << 16) |
				(static_cast<std::size_t>(std::to_integer<std::uint8_t>((*image)[63])) << 24);
			assert_equal(std::uint8_t{'N'}, std::to_integer<std::uint8_t>((*image)[header]));
			assert_equal(std::uint8_t{'E'}, std::to_integer<std::uint8_t>((*image)[header + 1]));
			assert_equal(std::uint8_t{0x00}, std::to_integer<std::uint8_t>((*image)[header + 12]));
			assert_equal(std::uint8_t{0x03}, std::to_integer<std::uint8_t>((*image)[header + 13]));

			gui.options.subsystem = SubsystemMode::Console;
			image = emit::emit_ne_binary(gui, resolution);
			Assert::IsTrue(image.has_value());
			assert_equal(std::uint8_t{0x00}, std::to_integer<std::uint8_t>((*image)[header + 12]));
			assert_equal(std::uint8_t{0x02}, std::to_integer<std::uint8_t>((*image)[header + 13]));

			gui.options.output_kind = OutputKind::Dll;
			image = emit::emit_ne_binary(gui, resolution);
			Assert::IsTrue(image.has_value());
			assert_equal(std::uint8_t{0x00}, std::to_integer<std::uint8_t>((*image)[header + 12]));
			assert_equal(std::uint8_t{0x82}, std::to_integer<std::uint8_t>((*image)[header + 13]));
		}

		TEST_METHOD(RequiresDriverProcAndWepForNeDriver)
		{
			LinkerContext driver;
			driver.options.output_kind = OutputKind::Driver;
			InputModule module;
			module.module_name = "driver.obj";
			module.sections.emplace_back();
			module.sections[0].data.resize(1);
			for (const auto* name : { "DriverProc" })
			{
				Symbol symbol;
				symbol.name = name;
				symbol.binding = SymbolBinding::Global;
				symbol.section = 0;
				module.symbols.push_back(symbol);
			}
			driver.modules.push_back(module);
			ResolutionResult resolution;
			resolution.live_sections = { { true } };
			Assert::IsFalse(emit::emit_ne_binary(driver, resolution).has_value());
			assert_equal(DiagCode::JWL5004, driver.diagnostics.records().back().code);
		}

		TEST_METHOD(EmitsNeDriverLibraryAndPreloadFlags)
		{
			LinkerContext driver;
			driver.options.output_kind = OutputKind::Driver;
			InputModule module;
			module.module_name = "driver.obj";
			module.sections.emplace_back();
			module.sections[0].name = "CODE";
			module.sections[0].data.resize(1);
			for (const auto* name : { "DriverProc", "WEP" })
			{
				Symbol symbol;
				symbol.name = name;
				symbol.binding = SymbolBinding::Global;
				symbol.section = 0;
				module.symbols.push_back(symbol);
			}
			driver.modules.push_back(module);
			ResolutionResult resolution;
			resolution.live_sections = { { true } };
			const auto image = emit::emit_ne_binary(driver, resolution);
			Assert::IsTrue(image.has_value());
			const auto ne = static_cast<std::size_t>(std::to_integer<std::uint8_t>((*image)[60])) |
				(static_cast<std::size_t>(std::to_integer<std::uint8_t>((*image)[61])) << 8) |
				(static_cast<std::size_t>(std::to_integer<std::uint8_t>((*image)[62])) << 16) |
				(static_cast<std::size_t>(std::to_integer<std::uint8_t>((*image)[63])) << 24);
			assert_equal(std::uint8_t{0x08}, std::to_integer<std::uint8_t>((*image)[ne + 12]));
			assert_equal(std::uint8_t{0x82}, std::to_integer<std::uint8_t>((*image)[ne + 13]));
			const auto segment_table = static_cast<std::size_t>(std::to_integer<std::uint8_t>((*image)[ne + 34])) |
				(static_cast<std::size_t>(std::to_integer<std::uint8_t>((*image)[ne + 35])) << 8);
			const auto segment_flags = static_cast<std::uint16_t>(std::to_integer<std::uint8_t>((*image)[ne + segment_table + 4])) |
				static_cast<std::uint16_t>(std::to_integer<std::uint8_t>((*image)[ne + segment_table + 5]) << 8);
			Assert::IsTrue((segment_flags & 0x0040U) != 0);
			Assert::IsTrue((segment_flags & 0x0010U) == 0);
		}

		TEST_METHOD(ReportsNeSegmentCountAndEntryOrdinalOverflow)
		{
			LinkerContext too_many;
			for (std::size_t i = 0; i < 255; ++i)
			{
				InputModule module;
				module.module_name = "segment" + std::to_string(i);
				module.sections.emplace_back();
				module.sections[0].name = "CODE";
				too_many.modules.push_back(std::move(module));
			}
			Assert::IsFalse(emit::emit_ne_binary(too_many, {}).has_value());
			assert_equal(DiagCode::JWL5001, too_many.diagnostics.records().back().code);

			LinkerContext ordinal_context;
			ordinal_context.options.output_kind = OutputKind::Dll;
			InputModule module;
			module.module_name = "exports.obj";
			module.sections.emplace_back();
			module.sections[0].data.resize(1);
			Symbol exported;
			exported.name = "Exported";
			exported.binding = SymbolBinding::Global;
			exported.section = 0;
			module.symbols.push_back(exported);
			ordinal_context.modules.push_back(module);
			parse::DefFile definition;
			parse::DefExport def_export;
			def_export.name = "Exported";
			def_export.ordinal = 65535;
			definition.exports.push_back(def_export);
			Assert::IsFalse(emit::emit_ne_binary(ordinal_context, {}, definition).has_value());
			assert_equal(DiagCode::JWL5002, ordinal_context.diagnostics.records().back().code);
		}

		TEST_METHOD(GeneratesOmfImportLibraryAndResolvesItsImports)
		{
			const std::array<emit::OmfImport, 1> requested{ emit::OmfImport{ "ImportedApi", "NEAPP" } };
			const auto bytes = emit::generate_omf_import_library(requested);
			Assert::IsTrue(bytes.has_value());
			DiagnosticEngine diagnostics;
			const auto library = parse::parse_omf_library(*bytes, "generated.lib", diagnostics);
			Assert::IsTrue(library.has_value());
			assert_equal(std::size_t{1}, library->members.size());
			assert_equal(std::string("ImportedApi"), library->members[0].import_definitions[0].import_name);
			assert_equal(std::string("NEAPP"), library->members[0].import_definitions[0].imported_module);

			LinkerContext context;
			context.options.machine = TargetMachine::I86;
			InputModule application;
			application.module_name = "app.obj";
			application.machine = TargetMachine::I86;
			application.sections.emplace_back();
			Symbol entry;
			entry.name = "start";
			entry.binding = SymbolBinding::Global;
			entry.section = 0;
			application.symbols.push_back(entry);
			Symbol external;
			external.name = "ImportedApi";
			external.binding = SymbolBinding::Undefined;
			application.symbols.push_back(external);
			context.modules.push_back(application);
			parse::CoffArchive archive;
			for (const auto& member : library->members)
			{
				parse::CoffArchiveMember archive_member;
				archive_member.name = member.module_name;
				archive_member.kind = parse::CoffArchiveMemberKind::Object;
				for (const auto& definition : member.import_definitions) archive_member.omf_imports.push_back(definition.import_name);
				archive.members.push_back(std::move(archive_member));
			}
			context.options.entry_symbol = "start";
			const std::vector<parse::CoffArchive> archives{ archive };
			const auto resolution = resolve_symbols(context, archives);
			Assert::IsTrue(resolution.has_value());
			Assert::IsTrue(std::any_of(context.modules.back().symbols.begin(), context.modules.back().symbols.end(), [](const Symbol& symbol)
				{ return symbol.name == "ImportedApi" && symbol.binding == SymbolBinding::Import; }));
			const auto linked = emit::emit_ne_binary(context, *resolution);
			Assert::IsTrue(linked.has_value());
			assert_equal(std::uint8_t{'N'}, std::to_integer<std::uint8_t>((*linked)[64]));
			assert_equal(std::uint8_t{'E'}, std::to_integer<std::uint8_t>((*linked)[65]));
		}

		TEST_METHOD(GeneratesCoffImportLibrariesForX86AndX64)
		{
			for (const auto machine : { std::uint16_t{0x014C}, std::uint16_t{0x8664} })
			{
				const std::array<emit::CoffImport, 1> requested{
					emit::CoffImport{ "ImportedApi", "sample.dll", machine }
				};
				const auto bytes = emit::generate_coff_import_library(requested);
				Assert::IsTrue(bytes.has_value());

				DiagnosticEngine diagnostics;
				const auto library = parse::parse_coff_archive(*bytes, "generated.lib", diagnostics);
				Assert::IsTrue(library.has_value());
				assert_equal(std::size_t{4}, library->symbols.size());
				assert_equal(std::size_t{1}, std::count_if(library->members.begin(), library->members.end(),
					[](const parse::CoffArchiveMember& member) { return member.kind == parse::CoffArchiveMemberKind::ShortImport; }));
				const auto imported = std::find_if(library->members.begin(), library->members.end(),
					[](const parse::CoffArchiveMember& member) { return member.kind == parse::CoffArchiveMemberKind::ShortImport; });
				Assert::IsTrue(imported != library->members.end());
				assert_equal(std::string("ImportedApi"), imported->short_import->import_name);
				assert_equal(machine, imported->short_import->machine);
				assert_equal(std::size_t{0}, diagnostics.error_count());
			}
		}
	};
}
