#include "jwcc2/DiagnosticEngine.h"
#include "jwcc2/SourceManager.h"

#include <array>
#include <iostream>
#include <string_view>
#include <utility>

namespace
{
	bool testDiagnosticFormatting()
	{
		jwcc2::SourceManager sources;
		const auto file = sources.addSource("sample.c", "first\n  value;\n");
		jwcc2::DiagnosticEngine diagnostics(sources);
		const bool emitted = diagnostics.report(jwcc2::DiagId::ExpectedToken, { file, 8 }, ";", "identifier");
		const auto position = sources.position({ file, 8 });
		return emitted && position.line == 2 && position.column == 3 && diagnostics.diagnostics().size() == 1 &&
			diagnostics.render(diagnostics.diagnostics().front()) ==
				"sample.c:2:3: error E2201: expected ';', found 'identifier'\n  value;\n  ^";
	}

	bool testWarningSuppression()
	{
		jwcc2::SourceManager sources;
		const auto file = sources.addSource("warning.c", "unused\n");
		jwcc2::DiagnosticEngine diagnostics(sources);
		constexpr std::array<std::string_view, 1> options{ "-Wno-unused-variable" };
		diagnostics.configureWarningOptions(options);
		const bool emitted = diagnostics.report(jwcc2::DiagId::UnusedVariable, { file, 0 }, "local");
		return !emitted && diagnostics.diagnostics().empty() && diagnostics.errorCount() == 0;
	}

	bool testWerrorPromotion()
	{
		jwcc2::SourceManager sources;
		const auto file = sources.addSource("warning.c", "unused\n");
		jwcc2::DiagnosticEngine diagnostics(sources);
		constexpr std::array<std::string_view, 1> options{ "-Werror" };
		diagnostics.configureWarningOptions(options);
		const bool emitted = diagnostics.report(jwcc2::DiagId::UnusedVariable, { file, 0 }, "local");
		return emitted && diagnostics.diagnostics().size() == 1 &&
			diagnostics.diagnostics().front().severity == jwcc2::Severity::Error && diagnostics.errorCount() == 1;
	}

	bool testMultipleErrors()
	{
		jwcc2::SourceManager sources;
		const auto file = sources.addSource("errors.c", "??\n");
		jwcc2::DiagnosticEngine diagnostics(sources);
		const bool first = diagnostics.report(jwcc2::DiagId::ExpectedToken, { file, 0 }, ";", "}");
		const bool second = diagnostics.report(jwcc2::DiagId::InvalidCharacter, { file, 1 }, "?");
		return first && second && diagnostics.diagnostics().size() == 2 && diagnostics.errorCount() == 2 &&
			!diagnostics.shouldHalt();
	}

	bool testFatalHalts()
	{
		jwcc2::SourceManager sources;
		const auto file = sources.addSource("fatal.c", "bad\n");
		jwcc2::DiagnosticEngine diagnostics(sources);
		const bool fatal = diagnostics.report(jwcc2::DiagId::FatalDiagnostic, { file, 0 }, "cannot continue");
		const bool following = diagnostics.report(jwcc2::DiagId::InvalidCharacter, { file, 0 }, "b");
		return fatal && !following && diagnostics.hasFatalError() && diagnostics.shouldHalt() &&
			diagnostics.diagnostics().size() == 1;
	}
}

int main()
{
	const std::array tests{
		std::pair{ "diagnostic formatting", testDiagnosticFormatting },
		std::pair{ "warning suppression", testWarningSuppression },
		std::pair{ "Werror promotion", testWerrorPromotion },
		std::pair{ "multiple errors", testMultipleErrors },
		std::pair{ "fatal halting", testFatalHalts }
	};

	int failures = 0;
	for (const auto& [name, test] : tests)
	{
		if (!test())
		{
			std::cerr << "FAIL: " << name << '\n';
			++failures;
		}
		else
		{
			std::cout << "PASS: " << name << '\n';
		}
	}
	return failures == 0 ? 0 : 1;
}
