#include "pch.h"
#include "CppUnitTest.h"
#include "JWrc2Lib.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace JWrc2Test
{
	TEST_CLASS(JWrc2Test)
	{
	public:
		TEST_METHOD(RunAcceptsRcCompatibleOptions)
		{
			const std::array<std::string_view, 13> args{
				"/fo", "output.res", "/i", "include", "/d", "DEBUG=1", "/r", "/v",
				"--target", "pe64", "--bind", "program.exe", "input.rc"
			};

			Assert::AreEqual(0, jwrc2::run(args));
		}

		TEST_METHOD(ParserStoresOptionsAndDefaultsOutputExtension)
		{
			const std::array<std::string_view, 6> args{
				"input.rc", "--target=pe32", "/isdk", "/dTRACE", "/v", "/r"
			};
			const jwrc2::ParseResult result = jwrc2::parse_arguments(args);

			Assert::IsTrue(static_cast<bool>(result));
			Assert::AreEqual(0, result.options->input_file.compare("input.rc"));
			Assert::AreEqual(0, result.options->output_file->compare("input.res"));
			Assert::AreEqual(0, result.options->include_paths.at(0).compare("sdk"));
			Assert::AreEqual(0, result.options->definitions.at("TRACE").compare("1"));
			Assert::AreEqual(static_cast<int>(jwrc2::Target::pe32), static_cast<int>(*result.options->target));
			Assert::IsTrue(result.options->resource_only);
			Assert::IsTrue(result.options->verbose);
		}

		TEST_METHOD(ParserRequiresInputAndTarget)
		{
			const std::array<std::string_view, 1> args{ "input.rc" };
			const jwrc2::ParseResult result = jwrc2::parse_arguments(args);

			Assert::IsFalse(static_cast<bool>(result));
			Assert::IsFalse(result.error.empty());
			Assert::AreEqual(2, jwrc2::run(args));
		}
	};
}
