#include "pch.h"
#include "CppUnitTest.h"

#include "encoder.hpp"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;
using namespace assemblerlib;

namespace JWasm2Test
{
	TEST_CLASS(StosWidthTests)
	{
	public:
		TEST_METHOD(EncoderEmitsStosWidthFormsByExecutionMode)
		{
			const std::array<std::tuple<std::uint8_t, std::string_view, std::vector<std::uint8_t>>, 9> forms{{
				{ 16, "BYTE PTR [di]", { 0x67, 0xaa } },
				{ 32, "BYTE PTR [di]", { 0x67, 0xaa } },
				{ 64, "BYTE PTR [rdi]", { 0xaa } },
				{ 16, "WORD PTR [di]", { 0x67, 0xab } },
				{ 32, "WORD PTR [edi]", { 0x66, 0x67, 0xab } },
				{ 64, "WORD PTR [rdi]", { 0x66, 0xab } },
				{ 16, "DWORD PTR [edi]", { 0x66, 0x67, 0xab } },
				{ 32, "DWORD PTR [edi]", { 0xab } },
				{ 64, "DWORD PTR [edi]", { 0x67, 0xab } }
			}};
			for (const auto& [bitness, operand, expected] : forms)
			{
				DiagnosticEngine diagnostics;
				Encoder encoder({ bitness }, diagnostics);
				AstNode instruction{ AstKind::Instruction, {}, "stos", std::string(operand) };
				std::vector<std::uint8_t> bytes;
				Assert::IsTrue(encoder.encode_instruction(instruction, bytes));
				Assert::IsTrue(bytes == expected);
				Assert::IsFalse(diagnostics.has_errors());
			}

			DiagnosticEngine diagnostics64;
			Encoder encoder64({ 64 }, diagnostics64);
			AstNode qword{ AstKind::Instruction, {}, "stos", "QWORD PTR [rdi]" };
			std::vector<std::uint8_t> qword_bytes;
			Assert::IsTrue(encoder64.encode_instruction(qword, qword_bytes));
			Assert::IsTrue((qword_bytes == std::vector<std::uint8_t>{ 0x48, 0xab }));

			for (const auto bitness : { std::uint8_t{ 16 }, std::uint8_t{ 32 } })
			{
				DiagnosticEngine mode_diagnostics;
				Encoder mode_encoder({ bitness }, mode_diagnostics);
				AstNode unsupported{ AstKind::Instruction, {}, "stos", "QWORD PTR [rdi]" };
				std::vector<std::uint8_t> bytes;
				Assert::IsFalse(mode_encoder.encode_instruction(unsupported, bytes));
				Assert::IsTrue(bytes.empty());
				Assert::IsTrue(mode_diagnostics.has_errors());
			}
		}
	};
}
