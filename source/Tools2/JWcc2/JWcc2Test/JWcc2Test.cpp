#include "jwcc2/Lexer.h"
#include "jwcc2/Preprocessor.h"
#include "CppUnitTest.h"

#include <array>
#include <filesystem>
#include <iostream>
#include <string>
#include <string_view>
#include <utility>

using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace
{
	bool TestC99Tokens()
	{
		jwcc2::SourceManager sources;
		const auto file = sources.addSource("lexer.c", "inline int f(void) { return _Bool; }\n");
		const auto mapped = sources.makeMappedSource(file);
		jwcc2::DiagnosticEngine diagnostics(sources);
		jwcc2::Lexer lexer(mapped, diagnostics);
		const auto tokens = lexer.lex();
		return tokens.size() == 12 &&
			tokens[0].kind == jwcc2::TokenKind::KwInline &&
			tokens[1].kind == jwcc2::TokenKind::KwInt &&
			tokens[2].kind == jwcc2::TokenKind::Identifier &&
			tokens[7].kind == jwcc2::TokenKind::KwReturn &&
			tokens[8].kind == jwcc2::TokenKind::KwBool &&
			tokens.back().kind == jwcc2::TokenKind::EndOfFile &&
			!diagnostics.hasErrors();
	}

	bool TestLexerLocationsAndErrors()
	{
		jwcc2::SourceManager sources;
		const auto file = sources.addSource("bad.c", "int x = @;\n/* open");
		const auto mapped = sources.makeMappedSource(file);
		jwcc2::DiagnosticEngine diagnostics(sources);
		jwcc2::Lexer lexer(mapped, diagnostics);
		static_cast<void>(lexer.lex());
		const auto reported = diagnostics.diagnostics();
		return reported.size() == 2 &&
			reported[0].id == jwcc2::DiagId::InvalidCharacter &&
			sources.position(reported[0].location).line == 1 &&
			reported[1].id == jwcc2::DiagId::UnterminatedComment &&
			sources.position(reported[1].location).line == 2;
	}

	bool TestMacroExpansionAndConditionals()
	{
		jwcc2::SourceManager sources;
		const auto file = sources.addSource("macros.c",
			"#define VALUE 3\n"
			"#define ADD(a, b) ((a) + (b))\n"
			"#define TEXT(x) #x\n"
			"#define CAT(a, b) a ## b\n"
			"#define LOG(fmt, ...) call(fmt, __VA_ARGS__)\n"
			"#if defined(__STDC_VERSION__) && __STDC_VERSION__ >= 199901L && defined(__JWCC2_M64__)\n"
			"int CAT(ans, wer) = ADD(VALUE, 4);\n"
			"const char *text = TEXT(one + two);\n"
			"LOG(\"%d\", answer);\n"
			"#else\n#error wrong target\n#endif\n");
		jwcc2::CompilerOptions options;
		options.target = jwcc2::TargetArch::Masm64;
		jwcc2::DiagnosticEngine diagnostics(sources);
		jwcc2::Preprocessor preprocessor(sources, diagnostics, options);
		const auto result = preprocessor.preprocess(file);
		return !diagnostics.hasErrors() &&
			result.text.find("int answer = ((3) + (4));") != std::string::npos &&
			result.text.find("\"one + two\"") != std::string::npos &&
			result.text.find("call(\"%d\", answer)") != std::string::npos;
	}

	bool TestTargetPredefinedMacros()
	{
		constexpr std::array targets{
			std::pair{ jwcc2::TargetArch::Masm16, std::string_view("target16") },
			std::pair{ jwcc2::TargetArch::Masm32, std::string_view("target32") },
			std::pair{ jwcc2::TargetArch::Masm64, std::string_view("target64") }
		};
		constexpr std::string_view input =
			"#if defined(__JWCC2_M16__) && defined(__MSDOS__)\nint target16;\n"
			"#elif defined(__JWCC2_M32__) && defined(__i386__)\nint target32;\n"
			"#elif defined(__JWCC2_M64__) && defined(_WIN64)\nint target64;\n"
			"#else\n#error target macros missing\n#endif\n";
		for (const auto& [target, expected] : targets)
		{
			jwcc2::SourceManager sources;
			const auto file = sources.addSource("target.c", input);
			jwcc2::CompilerOptions options;
			options.target = target;
			jwcc2::DiagnosticEngine diagnostics(sources);
			jwcc2::Preprocessor preprocessor(sources, diagnostics, options);
			const auto result = preprocessor.preprocess(file);
			if (diagnostics.hasErrors() || result.text.find(expected) == std::string::npos)
			{
				return false;
			}
		}
		return true;
	}

	bool TestIncludeAndCommandLineDefines()
	{
		jwcc2::SourceManager sources;
		const auto testDirectory = std::filesystem::path(__FILE__).parent_path();
		const auto file = sources.addSource(testDirectory / "root.c",
			"#include \"fixtures/defs.h\"\nint value = HEADER_VALUE + EXTRA;\n");
		jwcc2::CompilerOptions options;
		options.defines.emplace_back("EXTRA=5");
		jwcc2::DiagnosticEngine diagnostics(sources);
		jwcc2::Preprocessor preprocessor(sources, diagnostics, options);
		const auto result = preprocessor.preprocess(file);
		return !diagnostics.hasErrors() &&
			result.text.find("int value = 7 + 5;") != std::string::npos;
	}

	bool TestPreprocessorRecoveryAndLocationMapping()
	{
		jwcc2::SourceManager sources;
		const auto file = sources.addSource("mapped.c", "#define BAD @\nBAD\n#endif\n");
		jwcc2::CompilerOptions options;
		jwcc2::DiagnosticEngine diagnostics(sources);
		jwcc2::Preprocessor preprocessor(sources, diagnostics, options);
		const auto preprocessed = preprocessor.preprocess(file);
		jwcc2::Lexer lexer(preprocessed, diagnostics);
		static_cast<void>(lexer.lex());

		bool mappedError = false;
		bool unmatchedConditional = false;
		for (const auto& diagnostic : diagnostics.diagnostics())
		{
			mappedError = mappedError || (diagnostic.id == jwcc2::DiagId::InvalidCharacter &&
				sources.position(diagnostic.location).line == 2);
			unmatchedConditional = unmatchedConditional ||
				diagnostic.id == jwcc2::DiagId::ConditionalDirectiveMismatch;
		}
		return mappedError && unmatchedConditional;
	}
}

namespace JWcc2Test
{
	TEST_CLASS(JWcc2Test)
	{
	public:
		TEST_METHOD(C99Tokenization)
		{
			Assert::IsTrue(TestC99Tokens());
		}

		TEST_METHOD(LexerLocationsAndErrors)
		{
			Assert::IsTrue(TestLexerLocationsAndErrors());
		}

		TEST_METHOD(MacroExpansionAndConditionals)
		{
			Assert::IsTrue(TestMacroExpansionAndConditionals());
		}

		TEST_METHOD(TargetPredefinedMacros)
		{
			Assert::IsTrue(TestTargetPredefinedMacros());
		}

		TEST_METHOD(IncludeAndCommandLineDefines)
		{
			Assert::IsTrue(TestIncludeAndCommandLineDefines());
		}

		TEST_METHOD(PreprocessorRecoveryAndLocationMapping)
		{
			Assert::IsTrue(TestPreprocessorRecoveryAndLocationMapping());
		}
	};
}
