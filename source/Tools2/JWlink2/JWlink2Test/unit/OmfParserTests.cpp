#include "pch.h"
#include <CppUnitTest.h>
#include <jwlink2/parse/OmfLibrary.h>
#include <jwlink2/parse/OmfObject.h>
#include <jwlink2/parse/DefFile.h>

#include "../testkit/ObjectBuilders.h"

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

	TEST_CLASS(OmfParserTests)
	{
	public:
		TEST_METHOD(ParsesOmfObjectRecordsAndSymbols)
		{
			const auto bytes = make_omf_object();
			DiagnosticEngine diagnostics;
			const auto module = parse_omf_object(bytes, "input.obj", diagnostics);

			Assert::IsTrue(module.has_value());
			assert_equal(std::string("TESTMOD"), module->module_name);
			assert_equal(TargetMachine::I86, module->machine);
			assert_equal(std::size_t{1}, module->sections.size());
			assert_equal(std::string("CODE"), module->sections[0].name);
			assert_equal(std::string("CODECLASS"), module->sections[0].class_name);
			assert_equal(std::string("DGROUP"), module->sections[0].group);
			assert_equal(std::uint64_t{4}, module->sections[0].virtual_size);
			assert_equal(std::string("entry"), module->symbols[0].name);
			assert_equal(std::string("external"), module->symbols[1].name);
			assert_equal(std::size_t{0}, diagnostics.error_count());
		}

		TEST_METHOD(ExpandsOmfLidata)
		{
			const auto bytes = make_omf_object(false, true);
			DiagnosticEngine diagnostics;
			const auto module = parse_omf_object(bytes, "iterated.obj", diagnostics);

			Assert::IsTrue(module.has_value());
			assert_equal(std::size_t{3}, module->sections[0].data.size());
			assert_equal(std::uint8_t{'A'}, std::to_integer<std::uint8_t>(module->sections[0].data[0]));
			assert_equal(std::uint8_t{'C'}, std::to_integer<std::uint8_t>(module->sections[0].data[2]));
		}

		TEST_METHOD(PreservesFixuppRecords)
		{
			const auto bytes = make_omf_object();
			DiagnosticEngine diagnostics;
			const auto module = parse_omf_object(bytes, "fixup.obj", diagnostics);

			Assert::IsTrue(module.has_value());
			assert_equal(std::size_t{1}, module->omf_fixup_records.size());
			assert_equal(std::uint32_t{0}, module->omf_fixup_records[0].section_index);
			Assert::IsFalse(module->omf_fixup_records[0].is_32_bit);
		}

		TEST_METHOD(ReportsBadRecordChecksumWithJwl2003)
		{
			const auto bytes = make_omf_object(true);
			DiagnosticEngine diagnostics;
			Assert::IsFalse(parse_omf_object(bytes, "checksum.obj", diagnostics).has_value());
			assert_equal(DiagCode::JWL2003, diagnostics.records()[0].code);
		}

		TEST_METHOD(ReportsTruncatedRecordWithJwl2002)
		{
			auto bytes = make_omf_object();
			bytes.pop_back();
			DiagnosticEngine diagnostics;
			Assert::IsFalse(parse_omf_object(bytes, "truncated.obj", diagnostics).has_value());
			assert_equal(DiagCode::JWL2002, diagnostics.records()[0].code);
		}

		TEST_METHOD(ParsesOmfLibraryPagesImpdefAndDictionary)
		{
			const auto bytes = make_omf_library();
			DiagnosticEngine diagnostics;
			const auto library = parse_omf_library(bytes, "imports.lib", diagnostics);

			Assert::IsTrue(library.has_value());
			assert_equal(std::uint32_t{512}, library->page_size);
			assert_equal(std::uint32_t{1024}, library->dictionary_offset);
			assert_equal(std::uint16_t{1}, library->dictionary_block_count);
			assert_equal(std::size_t{512}, library->dictionary.size());
			assert_equal(std::size_t{1}, library->members.size());
			assert_equal(std::string("LIBMOD"), library->members[0].module_name);
			assert_equal(std::size_t{1}, library->members[0].import_definitions.size());
			assert_equal(std::size_t{0}, diagnostics.error_count());
		}

		TEST_METHOD(ReportsInvalidOmfLibraryDictionaryWithJwl2005)
		{
			const auto bytes = make_omf_library(true);
			DiagnosticEngine diagnostics;
			Assert::IsFalse(parse_omf_library(bytes, "bad.lib", diagnostics).has_value());
			assert_equal(DiagCode::JWL2005, diagnostics.records()[0].code);
		}

		TEST_METHOD(ParsesDefExportsAndReportsInvalidSyntax)
		{
			constexpr std::string_view valid = "LIBRARY demo\nEXPORTS\n api=internal @7 NONAME\n";
			DiagnosticEngine diagnostics;
			const auto definition = parse_def_file(std::as_bytes(std::span(valid.data(), valid.size())), "demo.def", diagnostics);
			Assert::IsTrue(definition.has_value());
			Assert::AreEqual(std::size_t{1}, definition->exports.size());
			Assert::IsTrue(definition->exports[0].ordinal.has_value());
			Assert::AreEqual(std::uint16_t{7}, definition->exports[0].ordinal.value_or(0));
			Assert::IsTrue(definition->exports[0].noname);

			constexpr std::string_view invalid = "UNKNOWN value\n";
			Assert::IsFalse(parse_def_file(std::as_bytes(std::span(invalid.data(), invalid.size())), "bad.def", diagnostics).has_value());
			assert_equal(DiagCode::JWL1006, diagnostics.records().back().code);
		}
	};
}
