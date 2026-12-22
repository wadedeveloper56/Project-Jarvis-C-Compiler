#include <CppUnitTest.h>
#include <jwlink2/diag/DiagnosticEngine.h>

using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace jwlink2::tests
{
	TEST_CLASS(DiagnosticTests)
	{
	public:
		TEST_METHOD(CatalogNamesAndDescriptionsAreStable)
		{
			Assert::AreEqual(std::string("JWL2003"), std::string(diag_code_name(DiagCode::JWL2003)));
			Assert::AreEqual(std::string("invalid OMF record checksum"), std::string(diag_code_description(DiagCode::JWL2003)));
			Assert::AreEqual(std::string("JWL5005"), std::string(diag_code_name(DiagCode::JWL5005)));
		}

		TEST_METHOD(SuppressedWarningIsNotCapturedOrCounted)
		{
			DiagnosticEngine engine;
			engine.suppress_warning(DiagCode::JWL2003);
			engine.report({Severity::Warning, DiagCode::JWL2003, "bad checksum", "input.obj", "module", "symbol"});

			Assert::AreEqual(std::size_t{0}, engine.warning_count());
			Assert::AreEqual(std::size_t{0}, engine.error_count());
			Assert::AreEqual(std::size_t{0}, engine.records().size());
		}

		TEST_METHOD(WxPromotesWarningsAndCapturesContext)
		{
			DiagnosticEngine engine;
			engine.set_warnings_as_errors(true);
			engine.report({Severity::Warning, DiagCode::JWL2006, "unknown relocation", "input.obj", "module", "symbol"});

			Assert::AreEqual(std::size_t{1}, engine.error_count());
			Assert::AreEqual(std::size_t{0}, engine.warning_count());
			Assert::AreEqual(std::size_t{1}, engine.records().size());
			Assert::IsTrue(engine.has_errors());
			Assert::AreEqual(std::string("jwlink2 : error JWL2006: unknown relocation [in module] [symbol symbol]"),
				format_diagnostic(engine.records().front()));
			Assert::AreEqual(std::string("input.obj"), engine.records().front().source_file.value());
		}

		TEST_METHOD(FatalDiagnosticCountsAsErrorAndIsTracked)
		{
			DiagnosticEngine engine;
			engine.report({Severity::Fatal, DiagCode::JWL2002, "truncated record", {}, "module", {}});

			Assert::AreEqual(std::size_t{1}, engine.error_count());
			Assert::IsTrue(engine.has_fatal());
			Assert::AreEqual(std::string("jwlink2 : fatal error JWL2002: truncated record [in module]"),
				format_diagnostic(engine.records().front()));
		}

		TEST_METHOD(ClearRetainsPoliciesButResetsCapturedState)
		{
			DiagnosticEngine engine;
			engine.set_warnings_as_errors(true);
			engine.suppress_warning(DiagCode::JWL2003);
			engine.report({Severity::Fatal, DiagCode::JWL2002, "bad input", {}, {}, {}});
			engine.clear();
			engine.report({Severity::Warning, DiagCode::JWL2003, "ignored", {}, {}, {}});

			Assert::AreEqual(std::size_t{0}, engine.error_count());
			Assert::AreEqual(std::size_t{0}, engine.warning_count());
			Assert::AreEqual(std::size_t{0}, engine.records().size());
			Assert::IsFalse(engine.has_fatal());
		}
	};
}
