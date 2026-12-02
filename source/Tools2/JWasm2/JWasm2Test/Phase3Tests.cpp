#include "pch.h"
#include "CppUnitTest.h"

#include "lexer.hpp"
#include "parser.hpp"
#include "preprocessor.hpp"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;
using namespace jwasm2lib;

namespace JWasm2Test
{
	TEST_CLASS(Phase3Tests)
	{
	public:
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
			Assert::AreEqual(std::size_t(1), result.nodes[4].children.size());
		}

		TEST_METHOD(PreprocessorHandlesEquatesAndConditionals)
		{
			DiagnosticEngine diagnostics;
			Preprocessor preprocessor({}, diagnostics);
			const auto result = preprocessor.process("COUNT EQU 2\nIF COUNT\n.DATA\nELSE\n.CODE\nENDIF\n");
			Assert::IsFalse(diagnostics.has_errors());
			Assert::IsTrue(result.text.find(".DATA") != std::string::npos);
			Assert::IsTrue(result.text.find(".CODE") == std::string::npos);
		}
	};
}
