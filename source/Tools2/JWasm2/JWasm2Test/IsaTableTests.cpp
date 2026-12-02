#include "pch.h"
#include "CppUnitTest.h"

#include "isa_table.hpp"

#include <cstdint>

using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace JWasm2Test
{
	TEST_CLASS(IsaTableTests)
	{
	public:
		TEST_METHOD(GeneratedTablesAreSorted)
		{
			Assert::IsTrue(jwasm2lib::mnemonic_table_is_sorted());
			Assert::IsTrue(jwasm2lib::instruction_table_is_sorted());
			for (std::size_t i = 1; i < jwasm2lib::kInstructionTable.size(); ++i)
			{
				Assert::IsFalse(jwasm2lib::instruction_less(
					jwasm2lib::kInstructionTable[i], jwasm2lib::kInstructionTable[i - 1]));
			}
		}

		TEST_METHOD(BinaryLookupFindsMnemonicAndAllForms)
		{
			const auto add_id = jwasm2lib::find_mnemonic("ADD");
			Assert::IsTrue(add_id.has_value());
			const auto add_forms = jwasm2lib::find_instructions(*add_id);
			Assert::IsTrue(add_forms.size() == 5);
			Assert::IsTrue(jwasm2lib::find_instructions("vaddps").size() == 2);
			Assert::IsTrue(!jwasm2lib::find_mnemonic("not_an_instruction").has_value());
			Assert::IsTrue(jwasm2lib::find_instructions(jwasm2lib::MnemonicId{ 0xffff }).empty());
		}

		TEST_METHOD(SeedMetadataIsInternallyValid)
		{
			constexpr std::uint32_t known_features = (1u << 19) - 1;
			std::uint32_t seen_features = 0;
			std::uint32_t seen_kinds = 0;
			std::uint32_t seen_sizes = 0;
			std::uint32_t seen_maps = 0;
			std::uint32_t seen_prefixes = 0;

			for (const auto& instruction : jwasm2lib::kInstructionTable)
			{
				Assert::IsTrue(instruction.operand_count <= instruction.operands.size());
				Assert::IsTrue(instruction.cpu_features != 0);
				Assert::IsTrue((instruction.cpu_features & ~known_features) == 0);
				Assert::IsTrue(static_cast<std::uint8_t>(instruction.opcode_map) <=
					static_cast<std::uint8_t>(jwasm2lib::OpcodeMap::Map0F0F));
				Assert::IsTrue(static_cast<std::uint8_t>(instruction.mandatory_prefix) <=
					static_cast<std::uint8_t>(jwasm2lib::MandatoryPrefix::PF3));
				seen_features |= instruction.cpu_features;
				seen_maps |= 1u << static_cast<std::uint8_t>(instruction.opcode_map);
				seen_prefixes |= 1u << static_cast<std::uint8_t>(instruction.mandatory_prefix);

				if (instruction.modrm_kind == jwasm2lib::ModRmKind::OpcodeExtension)
				{
					Assert::IsTrue(instruction.modrm_reg_extension <= 7);
				}
				else
				{
					Assert::IsTrue(instruction.modrm_reg_extension == jwasm2lib::NoOperand);
				}

				for (std::size_t i = 0; i < instruction.operand_count; ++i)
				{
					const auto& operand = instruction.operands[i];
					Assert::IsTrue(operand.kind != jwasm2lib::OperandKind::None);
					Assert::IsTrue(jwasm2lib::operand_size_bits(operand.size) != 0);
					seen_kinds |= 1u << static_cast<std::uint8_t>(operand.kind);
					seen_sizes |= 1u << static_cast<std::uint8_t>(operand.size);
				}

				const bool has_vex = jwasm2lib::has_flag(instruction, jwasm2lib::EncodingFlag::HasVex);
				Assert::IsTrue(has_vex == (instruction.vex.length != jwasm2lib::VexLength::None));
				if (has_vex)
				{
					Assert::IsTrue((instruction.cpu_features & jwasm2lib::feature_mask(jwasm2lib::CpuFeature::Avx)) != 0);
					Assert::IsTrue(instruction.vex.w <= 1);
					Assert::IsTrue(instruction.vex.vvvv_operand < instruction.operand_count);
					Assert::IsTrue(instruction.vex.mmmmm != jwasm2lib::VexMap::None);
				}
			}

			Assert::IsTrue(seen_features == known_features);
			Assert::IsTrue((seen_kinds & 0x0ffeu) == 0x0ffeu);
			Assert::IsTrue(seen_sizes == 0x00feu);
			Assert::IsTrue(seen_maps == 0x001fu);
			Assert::IsTrue(seen_prefixes == 0x000fu);
		}
	};
}
