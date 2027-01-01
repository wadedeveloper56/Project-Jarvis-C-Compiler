#include "pch.h"
#include "CppUnitTest.h"

#include "encoder.hpp"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;
using namespace assemblerlib;

namespace JWasm2Test
{
	TEST_CLASS(Sse2PackedIntegerTests)
	{
	public:
		TEST_METHOD(EncoderEmitsPackedIntegerXmmFormsInAllExecutionModes)
		{
			const std::array<std::pair<std::string_view, std::uint8_t>, 6> forms{{
				{ "paddd", 0xfe }, { "paddw", 0xfd }, { "pcmpeqd", 0x76 },
				{ "pcmpgtd", 0x66 }, { "pmuludq", 0xf4 }, { "psubd", 0xfa }
			}};
			for (const std::uint8_t bitness : { std::uint8_t{ 16 }, std::uint8_t{ 32 }, std::uint8_t{ 64 } })
			{
				DiagnosticEngine diagnostics;
				Encoder encoder({ bitness }, diagnostics);
				const auto memory_operand = bitness == 16 ? "xmm0, OWORD PTR [bx]" :
					bitness == 32 ? "xmm0, OWORD PTR [eax]" : "xmm0, OWORD PTR [rax]";
				const auto memory_modrm = bitness == 16 ? std::uint8_t{ 0x07 } : std::uint8_t{ 0x00 };
				for (const auto& [mnemonic, opcode] : forms)
				{
					for (const auto& [operands, modrm] : std::array<std::pair<std::string_view, std::uint8_t>, 2>{{
						{ "xmm0, xmm1", 0xc1 }, { memory_operand, memory_modrm }
					}})
					{
						AstNode instruction{ AstKind::Instruction, {}, std::string(mnemonic), std::string(operands) };
						std::vector<std::uint8_t> bytes;
						Assert::IsTrue(encoder.encode_instruction(instruction, bytes));
						Assert::IsTrue((bytes == std::vector<std::uint8_t>{ 0x66, 0x0f, opcode, modrm }));
					}
				}
				Assert::IsFalse(diagnostics.has_errors());
			}
		}
	};
}
