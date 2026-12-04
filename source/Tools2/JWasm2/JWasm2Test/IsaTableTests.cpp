#include "pch.h"
#include "CppUnitTest.h"

#include "isa_table.hpp"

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

		TEST_METHOD(GenerationAndModeMetadataAreExplicit)
		{
			const auto find = [](std::string_view mnemonic, jwasm2lib::OperandSize size)
			{
				for (const auto& instruction : jwasm2lib::kInstructionTable)
				{
					const auto id = jwasm2lib::find_mnemonic(mnemonic);
					if (id && instruction.mnemonic == *id && instruction.operand_count != 0 && instruction.operands[0].size == size)
						return &instruction;
				}
				return static_cast<const jwasm2lib::InstructionDef*>(nullptr);
			};
			const auto add16 = find("add", jwasm2lib::OperandSize::Bits16);
			const auto add32 = find("add", jwasm2lib::OperandSize::Bits32);
			const auto movsq = jwasm2lib::find_instructions("movsq");
			Assert::IsNotNull(add16);
			Assert::IsNotNull(add32);
			Assert::AreEqual(static_cast<int>(jwasm2lib::CpuGeneration::I8086), static_cast<int>(add16->generation));
			Assert::AreEqual(static_cast<int>(jwasm2lib::CpuGeneration::I386), static_cast<int>(add32->generation));
			Assert::AreEqual(static_cast<int>(jwasm2lib::ExecutionModeMask::Unspecified), static_cast<int>(add16->modes));
			const auto pusha = jwasm2lib::find_instructions("pusha");
			Assert::IsTrue(!pusha.empty());
			Assert::AreEqual(static_cast<int>(jwasm2lib::CpuGeneration::I186), static_cast<int>(pusha.front().generation));
			Assert::AreEqual(16, static_cast<int>(pusha.front().operand_size));
			Assert::AreEqual(static_cast<int>(jwasm2lib::ExecutionModeMask::Mode16) |
				static_cast<int>(jwasm2lib::ExecutionModeMask::Mode32), static_cast<int>(pusha.front().modes));
			Assert::IsTrue(!movsq.empty());
			Assert::AreEqual(static_cast<int>(jwasm2lib::CpuGeneration::X64), static_cast<int>(movsq.front().generation));
			Assert::AreEqual(static_cast<int>(jwasm2lib::ExecutionModeMask::Mode64), static_cast<int>(movsq.front().modes));
		}

		TEST_METHOD(AccumulatorImmediateFormsCarryGenerationAndModeMetadata)
		{
			const auto add_forms = jwasm2lib::find_instructions("add");
			const auto find = [&add_forms](jwasm2lib::OperandSize acc_size)
			{
				for (const auto& instruction : add_forms)
					if (instruction.operand_count == 2 && instruction.operands[0].kind == jwasm2lib::OperandKind::Acc &&
						instruction.operands[0].size == acc_size)
						return &instruction;
				return static_cast<const jwasm2lib::InstructionDef*>(nullptr);
			};
			const auto add8 = find(jwasm2lib::OperandSize::Bits8);
			const auto add64 = find(jwasm2lib::OperandSize::Bits64);
			Assert::IsNotNull(add8);
			Assert::IsNotNull(add64);
			Assert::AreEqual(static_cast<int>(jwasm2lib::CpuGeneration::I8086), static_cast<int>(add8->generation));
			Assert::AreEqual(static_cast<int>(jwasm2lib::ExecutionModeMask::All), static_cast<int>(add8->modes));
			Assert::AreEqual(static_cast<int>(jwasm2lib::CpuGeneration::X64), static_cast<int>(add64->generation));
			Assert::AreEqual(static_cast<int>(jwasm2lib::ExecutionModeMask::Mode64), static_cast<int>(add64->modes));
		}

		TEST_METHOD(ExplicitMovsMemoryFormsCarryGenerationAndModeMetadata)
		{
			const auto forms = jwasm2lib::find_instructions("movs");
			for (const auto& [size, generation, modes] : {
				std::tuple<jwasm2lib::OperandSize, jwasm2lib::CpuGeneration, jwasm2lib::ExecutionModeMask>{
					jwasm2lib::OperandSize::Bits8, jwasm2lib::CpuGeneration::I8086, jwasm2lib::ExecutionModeMask::All },
				{ jwasm2lib::OperandSize::Bits16, jwasm2lib::CpuGeneration::I8086, jwasm2lib::ExecutionModeMask::All },
				{ jwasm2lib::OperandSize::Bits32, jwasm2lib::CpuGeneration::I386, jwasm2lib::ExecutionModeMask::All },
				{ jwasm2lib::OperandSize::Bits64, jwasm2lib::CpuGeneration::X64, jwasm2lib::ExecutionModeMask::Mode64 }
			})
			{
				bool found = false;
				for (const auto& form : forms)
					if (form.operand_count == 2 && form.operands[0].kind == jwasm2lib::OperandKind::Mem &&
						form.operands[0].size == size && form.operands[1].size == size &&
						form.generation == generation && form.modes == modes)
						found = true;
				Assert::IsTrue(found);
			}
		}

		TEST_METHOD(ExplicitStosMemoryFormsCarryGenerationAndModeMetadata)
		{
			const auto forms = jwasm2lib::find_instructions("stos");
			for (const auto& [size, generation, modes] : {
				std::tuple<jwasm2lib::OperandSize, jwasm2lib::CpuGeneration, jwasm2lib::ExecutionModeMask>{
					jwasm2lib::OperandSize::Bits8, jwasm2lib::CpuGeneration::I8086, jwasm2lib::ExecutionModeMask::All },
				{ jwasm2lib::OperandSize::Bits16, jwasm2lib::CpuGeneration::I8086, jwasm2lib::ExecutionModeMask::All },
				{ jwasm2lib::OperandSize::Bits32, jwasm2lib::CpuGeneration::I386, jwasm2lib::ExecutionModeMask::All },
				{ jwasm2lib::OperandSize::Bits64, jwasm2lib::CpuGeneration::X64, jwasm2lib::ExecutionModeMask::Mode64 }
			})
			{
				bool found = false;
				for (const auto& form : forms)
					if (form.operand_count == 1 && form.operands[0].kind == jwasm2lib::OperandKind::Mem &&
						form.operands[0].size == size && form.generation == generation && form.modes == modes)
						found = true;
				Assert::IsTrue(found);
			}
		}

		TEST_METHOD(ExplicitLodsAndScasMemoryFormsCarryGenerationAndModeMetadata)
		{
			for (const auto mnemonic : { "lods", "scas" })
			{
				const auto forms = jwasm2lib::find_instructions(mnemonic);
				for (const auto& [size, generation, modes] : {
					std::tuple<jwasm2lib::OperandSize, jwasm2lib::CpuGeneration, jwasm2lib::ExecutionModeMask>{
						jwasm2lib::OperandSize::Bits8, jwasm2lib::CpuGeneration::I8086, jwasm2lib::ExecutionModeMask::All },
					{ jwasm2lib::OperandSize::Bits16, jwasm2lib::CpuGeneration::I8086, jwasm2lib::ExecutionModeMask::All },
					{ jwasm2lib::OperandSize::Bits32, jwasm2lib::CpuGeneration::I386, jwasm2lib::ExecutionModeMask::All },
					{ jwasm2lib::OperandSize::Bits64, jwasm2lib::CpuGeneration::X64, jwasm2lib::ExecutionModeMask::Mode64 }
				})
				{
					bool found = false;
					for (const auto& form : forms)
						if (form.operand_count == 1 && form.operands[0].kind == jwasm2lib::OperandKind::Mem &&
							form.operands[0].size == size && form.generation == generation && form.modes == modes)
							found = true;
					Assert::IsTrue(found);
				}
			}
		}

		TEST_METHOD(ExplicitCmpsInsAndOutsFormsCarryGenerationAndModeMetadata)
		{
			for (const auto& [mnemonic, generation8, generation32] : {
				std::tuple<std::string_view, jwasm2lib::CpuGeneration, jwasm2lib::CpuGeneration>{ "cmps", jwasm2lib::CpuGeneration::I8086, jwasm2lib::CpuGeneration::I386 },
				{ "ins", jwasm2lib::CpuGeneration::I186, jwasm2lib::CpuGeneration::I386 },
				{ "outs", jwasm2lib::CpuGeneration::I186, jwasm2lib::CpuGeneration::I386 }
			})
			{
				const auto forms = jwasm2lib::find_instructions(mnemonic);
				for (const auto& [size, generation, modes] : {
					std::tuple<jwasm2lib::OperandSize, jwasm2lib::CpuGeneration, jwasm2lib::ExecutionModeMask>{
						jwasm2lib::OperandSize::Bits8, generation8, jwasm2lib::ExecutionModeMask::All },
					{ jwasm2lib::OperandSize::Bits16, generation8, jwasm2lib::ExecutionModeMask::All },
					{ jwasm2lib::OperandSize::Bits32, generation32, jwasm2lib::ExecutionModeMask::All }
				})
				{
					bool found = false;
					for (const auto& form : forms)
						if (form.operand_count != 0 && form.generation == generation && form.modes == modes &&
							((form.operands[0].kind == jwasm2lib::OperandKind::Mem && form.operands[0].size == size) ||
							(form.operand_count > 1 && form.operands[1].kind == jwasm2lib::OperandKind::Mem && form.operands[1].size == size)))
							found = true;
					Assert::IsTrue(found);
				}
			}
		}

		TEST_METHOD(StringInstructionGenerationAndModeMetadataAreExplicit)
		{
			const auto check = [](std::string_view mnemonic, jwasm2lib::CpuGeneration generation,
				jwasm2lib::ExecutionModeMask modes, std::uint8_t operand_size)
			{
				const auto forms = jwasm2lib::find_instructions(mnemonic);
				Assert::IsTrue(!forms.empty());
				Assert::AreEqual(static_cast<int>(generation), static_cast<int>(forms.front().generation));
				Assert::AreEqual(static_cast<int>(modes), static_cast<int>(forms.front().modes));
				Assert::AreEqual(static_cast<int>(operand_size), static_cast<int>(forms.front().operand_size));
			};
			check("movsb", jwasm2lib::CpuGeneration::I8086, jwasm2lib::ExecutionModeMask::All, 0);
			check("movsd", jwasm2lib::CpuGeneration::I386, jwasm2lib::ExecutionModeMask::All, 32);
			check("movsq", jwasm2lib::CpuGeneration::X64, jwasm2lib::ExecutionModeMask::Mode64, 0);
			check("insb", jwasm2lib::CpuGeneration::I186, jwasm2lib::ExecutionModeMask::All, 0);
			check("outsd", jwasm2lib::CpuGeneration::I386, jwasm2lib::ExecutionModeMask::All, 32);
		}

		TEST_METHOD(UnsuffixedStringFormsMatchModeSpecificOperandDefaults)
		{
			const auto check = [](std::string_view mnemonic, jwasm2lib::CpuGeneration generation,
				jwasm2lib::ExecutionModeMask modes, std::uint8_t operand_size)
			{
				const auto forms = jwasm2lib::find_instructions(mnemonic);
				Assert::IsTrue(!forms.empty());
				bool found = false;
				for (const auto& form : forms)
					if (form.generation == generation && form.modes == modes && form.operand_size == operand_size)
						found = true;
				Assert::IsTrue(found);
			};
			check("movs", jwasm2lib::CpuGeneration::I8086, jwasm2lib::ExecutionModeMask::Mode16, 16);
			check("movs", jwasm2lib::CpuGeneration::I386, jwasm2lib::ExecutionModeMask::Mode32, 32);
			check("movs", jwasm2lib::CpuGeneration::I386, jwasm2lib::ExecutionModeMask::Mode64, 32);
			check("ins", jwasm2lib::CpuGeneration::I186, jwasm2lib::ExecutionModeMask::Mode16, 16);
			check("outs", jwasm2lib::CpuGeneration::I386, jwasm2lib::ExecutionModeMask::Mode64, 32);
		}

		TEST_METHOD(SetccAliasesCarryI386GenerationAndAllModeMetadata)
		{
			for (const auto mnemonic : { "seto", "setno", "setb", "setae", "setz", "setnz", "setbe", "seta",
				"sets", "setns", "setp", "setnp", "setl", "setge", "setle", "setg", "setc", "setnae", "setnb",
				"setnc", "sete", "setne", "setna", "setnbe", "setpe", "setpo", "setnge", "setnl", "setng", "setnle" })
			{
				const auto forms = jwasm2lib::find_instructions(mnemonic);
				Assert::AreEqual(std::size_t{ 1 }, forms.size());
				Assert::AreEqual(static_cast<int>(jwasm2lib::CpuGeneration::I386), static_cast<int>(forms.front().generation));
				Assert::AreEqual(static_cast<int>(jwasm2lib::ExecutionModeMask::All), static_cast<int>(forms.front().modes));
			}
		}

		TEST_METHOD(CmpxchgAndXaddFormsCarryGenerationAndModeMetadata)
		{
			for (const auto mnemonic : { "cmpxchg", "xadd" })
			{
				const auto forms = jwasm2lib::find_instructions(mnemonic);
				for (const auto size : { jwasm2lib::OperandSize::Bits8, jwasm2lib::OperandSize::Bits16,
					jwasm2lib::OperandSize::Bits32 })
				{
					bool found = false;
					for (const auto& form : forms)
						if (form.operands[0].size == size && form.generation == jwasm2lib::CpuGeneration::I486 &&
							form.modes == jwasm2lib::ExecutionModeMask::All)
							found = true;
					Assert::IsTrue(found);
				}
				bool qword_found = false;
				for (const auto& form : forms)
					if (form.operands[0].size == jwasm2lib::OperandSize::Bits64 &&
						form.generation == jwasm2lib::CpuGeneration::X64 &&
						form.modes == jwasm2lib::ExecutionModeMask::Mode64)
						qword_found = true;
				Assert::IsTrue(qword_found);
			}
		}

		TEST_METHOD(BswapFormsCarryI486AndX64Metadata)
		{
			const auto forms = jwasm2lib::find_instructions("bswap");
			Assert::AreEqual(std::size_t{ 2 }, forms.size());
			Assert::AreEqual(static_cast<int>(jwasm2lib::CpuGeneration::I486), static_cast<int>(forms[0].generation));
			Assert::AreEqual(static_cast<int>(jwasm2lib::ExecutionModeMask::Mode32) |
				static_cast<int>(jwasm2lib::ExecutionModeMask::Mode64), static_cast<int>(forms[0].modes));
			Assert::AreEqual(static_cast<int>(jwasm2lib::CpuGeneration::X64), static_cast<int>(forms[1].generation));
			Assert::AreEqual(static_cast<int>(jwasm2lib::ExecutionModeMask::Mode64), static_cast<int>(forms[1].modes));
		}

		TEST_METHOD(ImulWordMultiOperandFormsCarryI386Metadata)
		{
			const auto forms = jwasm2lib::find_instructions("imul");
			for (const auto operand_count : { std::uint8_t{ 2 }, std::uint8_t{ 3 } })
			{
				bool found = false;
				for (const auto& form : forms)
					if (form.operand_count == operand_count && form.operands[0].size == jwasm2lib::OperandSize::Bits16 &&
						form.generation == jwasm2lib::CpuGeneration::I386 &&
						form.modes == jwasm2lib::ExecutionModeMask::All)
						found = true;
				Assert::IsTrue(found);
			}
		}

		TEST_METHOD(XchgByteAndWidthFormsCarryGenerationAndModeMetadata)
		{
			const auto forms = jwasm2lib::find_instructions("xchg");
			const auto verify = [&forms](jwasm2lib::OperandSize size, jwasm2lib::CpuGeneration generation,
				jwasm2lib::ExecutionModeMask modes)
			{
				bool found = false;
				for (const auto& form : forms)
					if (form.operand_count == 2 && form.operands[0].size == size && form.generation == generation && form.modes == modes)
						found = true;
				Assert::IsTrue(found);
			};
			verify(jwasm2lib::OperandSize::Bits8, jwasm2lib::CpuGeneration::I8086, jwasm2lib::ExecutionModeMask::All);
			verify(jwasm2lib::OperandSize::Bits16, jwasm2lib::CpuGeneration::I8086, jwasm2lib::ExecutionModeMask::All);
			verify(jwasm2lib::OperandSize::Bits32, jwasm2lib::CpuGeneration::I386, jwasm2lib::ExecutionModeMask::All);
			verify(jwasm2lib::OperandSize::Bits64, jwasm2lib::CpuGeneration::X64, jwasm2lib::ExecutionModeMask::Mode64);
		}

		TEST_METHOD(SegmentRegisterMovFormsCarryI8086AndX64Metadata)
		{
			const auto forms = jwasm2lib::find_instructions("mov");
			for (const auto& [first_kind, first_size, second_kind, second_size, generation, modes] : {
				std::tuple<jwasm2lib::OperandKind, jwasm2lib::OperandSize, jwasm2lib::OperandKind, jwasm2lib::OperandSize,
					jwasm2lib::CpuGeneration, jwasm2lib::ExecutionModeMask>{ jwasm2lib::OperandKind::Rm, jwasm2lib::OperandSize::Bits16,
					jwasm2lib::OperandKind::Sreg, jwasm2lib::OperandSize::Bits16, jwasm2lib::CpuGeneration::I8086, jwasm2lib::ExecutionModeMask::All },
				{ jwasm2lib::OperandKind::Sreg, jwasm2lib::OperandSize::Bits16, jwasm2lib::OperandKind::Rm, jwasm2lib::OperandSize::Bits16,
					jwasm2lib::CpuGeneration::I8086, jwasm2lib::ExecutionModeMask::All },
				{ jwasm2lib::OperandKind::Rm, jwasm2lib::OperandSize::Bits64, jwasm2lib::OperandKind::Sreg, jwasm2lib::OperandSize::Bits16,
					jwasm2lib::CpuGeneration::X64, jwasm2lib::ExecutionModeMask::Mode64 },
				{ jwasm2lib::OperandKind::Sreg, jwasm2lib::OperandSize::Bits16, jwasm2lib::OperandKind::Rm, jwasm2lib::OperandSize::Bits64,
					jwasm2lib::CpuGeneration::X64, jwasm2lib::ExecutionModeMask::Mode64 }
			})
			{
				bool found = false;
				for (const auto& form : forms)
					if (form.operand_count == 2 && form.operands[0].kind == first_kind && form.operands[0].size == first_size &&
						form.operands[1].kind == second_kind && form.operands[1].size == second_size &&
						form.generation == generation && form.modes == modes)
						found = true;
				Assert::IsTrue(found);
			}
		}

		TEST_METHOD(BinaryLookupFindsMnemonicAndAllForms)
		{
			const auto add_id = jwasm2lib::find_mnemonic("ADD");
			Assert::IsTrue(add_id.has_value());
			const auto add_forms = jwasm2lib::find_instructions(*add_id);
			Assert::IsTrue(add_forms.size() >= 6);
			Assert::IsTrue(jwasm2lib::find_instructions("vaddps").size() == 2);
			for (const auto mnemonic : { "aaa", "enter", "verr", "cpuid", "movsxd", "cdqe", "cqo", "cmpxchg16b", "neg", "shl", "sar",
				"swapgs", "syscall", "pfadd", "addpd", "haddps", "pmaddubsw", "pcmpestri", "vpxor", "vmxon", "invept", "invvpid",
				"adc", "sbb", "jnae", "jnbe", "jpe", "jpo", "mul", "imul", "div", "idiv", "rol", "ror", "rcl", "rcr",
				"movsx", "movzx", "xor", "and", "or", "sub", "cmp", "cmovo", "cmovno", "cmovae", "cmovnbe",
				"jo", "jno", "jb", "jae", "jz", "jnz", "jbe", "ja", "js", "jns", "jp", "jnp", "jl", "jge", "jle", "jg",
				"jnge", "jnl", "jng", "jnle", "cmovnae", "cmovnb", "cmovna", "cmovpe", "cmovpo", "cmovnge", "cmovnl", "cmovng", "cmovnle",
				"seto", "setno", "setb", "setae", "setz", "setnz", "setbe", "seta", "sets", "setns", "setp", "setnp", "setl", "setge", "setle", "setg",
				"setc", "setnae", "setnb", "setnc", "sete", "setne", "setna", "setnbe", "setpe", "setpo", "setnge", "setnl", "setng", "setnle",
				"bsf", "bsr", "bt", "bts", "btr", "btc", "shld", "shrd", "fld", "fst", "fstp", "fadd", "fmul", "fsub", "fsubr", "fdiv", "fdivr", "fxch", "fabs", "fchs", "fsqrt", "fld1", "fldz" })
				Assert::IsTrue(!jwasm2lib::find_instructions(mnemonic).empty());
			Assert::IsTrue(!jwasm2lib::find_mnemonic("not_an_instruction").has_value());
			Assert::IsTrue(jwasm2lib::find_instructions(jwasm2lib::MnemonicId{ 0xffff }).empty());
		}

		TEST_METHOD(SeedMetadataIsInternallyValid)
		{
			constexpr std::uint32_t known_features = (1u << 20) - 1;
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
			Assert::IsTrue((seen_kinds & 0x7ffeu) == 0x7ffeu);
			Assert::IsTrue(seen_sizes == 0x01feu);
			Assert::IsTrue(seen_maps == 0x001fu);
			Assert::IsTrue(seen_prefixes == 0x000fu);
		}
	};
}
