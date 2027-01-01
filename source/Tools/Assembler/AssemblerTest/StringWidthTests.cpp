#include "pch.h"
#include "CppUnitTest.h"

#include "encoder.hpp"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;
using namespace assemblerlib;

namespace JWasm2Test
{
	TEST_CLASS(StringWidthTests)
	{
	public:
		TEST_METHOD(EncoderEmitsMovsLodsAndScasWidthFormsByExecutionMode)
		{
			const std::array<std::pair<std::uint8_t, std::string_view>, 3> modes{{
				{ 16, "si" }, { 32, "esi" }, { 64, "rsi" }
			}};
			const std::array<std::pair<std::uint8_t, std::uint8_t>, 4> widths{{
				{ 8, 0 }, { 16, 1 }, { 32, 1 }, { 64, 1 }
			}};
			const std::array<std::pair<std::string_view, std::uint8_t>, 3> instructions{{
				{ "movs", 0xa4 }, { "lods", 0xac }, { "scas", 0xae }
			}};

			for (const auto& [bitness, index_register] : modes)
			{
				for (const auto& [width, width_index] : widths)
				{
					if (width == 64 && bitness != 64)
						continue;
					std::vector<std::uint8_t> prefix;
					if (width == 64)
						prefix = { 0x48 };
					else if ((width == 16 && bitness != 16) || (width == 32 && bitness == 16))
						prefix = { 0x66 };
					const auto size = width == 8 ? "BYTE PTR " : width == 16 ? "WORD PTR " :
						width == 32 ? "DWORD PTR " : "QWORD PTR ";
					const std::string source = "[" + std::string(index_register) + "]";
					const std::string destination = "[" + std::string(bitness == 16 ? "di" : bitness == 32 ? "edi" : "rdi") + "]";
					for (const auto& [mnemonic, byte_opcode] : instructions)
					{
						const std::string operands = mnemonic == "movs" ?
							std::string(size) + destination + ", " + size + source :
							std::string(size) + (mnemonic == "lods" ? source : destination);
						const auto opcode = static_cast<std::uint8_t>(byte_opcode + width_index);
						std::vector<std::uint8_t> expected = prefix;
						expected.push_back(opcode);
						DiagnosticEngine diagnostics;
						Encoder encoder({ bitness }, diagnostics);
						AstNode instruction{ AstKind::Instruction, {}, std::string(mnemonic), operands };
						std::vector<std::uint8_t> bytes;
						Assert::IsTrue(encoder.encode_instruction(instruction, bytes));
						Assert::IsTrue(bytes == expected);
						Assert::IsFalse(diagnostics.has_errors());
					}
				}
			}
		}

		TEST_METHOD(EncoderRejectsQwordStringFormsOutside64BitMode)
		{
			for (const auto bitness : { 16, 32 })
			{
				const auto index_register = bitness == 16 ? "si" : "esi";
				const auto destination_register = bitness == 16 ? "di" : "edi";
				for (const auto& [mnemonic, operands] : std::array<std::pair<std::string_view, std::string_view>, 3>{{
					{ "movs", "QWORD PTR [di], QWORD PTR [si]" },
					{ "lods", "QWORD PTR [si]" },
					{ "scas", "QWORD PTR [di]" }
				}})
				{
					DiagnosticEngine diagnostics;
					Encoder encoder({ static_cast<std::uint8_t>(bitness) }, diagnostics);
					std::string mode_operands(operands);
					const auto replace_register = [&mode_operands](std::string_view old_register, std::string_view new_register)
					{
						const auto position = mode_operands.find(old_register);
						if (position != std::string::npos)
							mode_operands.replace(position, old_register.size(), new_register);
					};
					replace_register("[di]", "[" + std::string(destination_register) + "]");
					replace_register("[si]", "[" + std::string(index_register) + "]");
					AstNode instruction{ AstKind::Instruction, {}, std::string(mnemonic), std::move(mode_operands) };
					std::vector<std::uint8_t> bytes;
					Assert::IsFalse(encoder.encode_instruction(instruction, bytes));
					Assert::IsTrue(diagnostics.has_errors());
				}
			}
		}
	};
}
