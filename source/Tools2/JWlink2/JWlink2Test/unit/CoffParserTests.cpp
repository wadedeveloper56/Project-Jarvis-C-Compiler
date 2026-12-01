#include <CppUnitTest.h>
#include <jwlink2/parse/CoffArchive.h>
#include <jwlink2/parse/CoffObject.h>
#include <jwlink2/driver/Options.h>
#include <jwlink2/emit/FlatEmitter.h>
#include <jwlink2/resolve/EntryPoint.h>
#include <jwlink2/resolve/SymbolResolver.h>

#include "../testkit/ObjectBuilders.h"

#include <array>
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
	};
}
