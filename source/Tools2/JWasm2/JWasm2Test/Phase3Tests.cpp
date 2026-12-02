#include "pch.h"
#include "CppUnitTest.h"

#include "lexer.hpp"
#include "encoder.hpp"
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
			Assert::IsTrue((bytes == std::vector<std::uint8_t>{ 0x4d, 0x89, 0xc8 }));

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
	};
}
