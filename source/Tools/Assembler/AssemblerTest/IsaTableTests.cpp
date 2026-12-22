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
			Assert::IsTrue(assemblerlib::mnemonic_table_is_sorted());
			Assert::IsTrue(assemblerlib::instruction_table_is_sorted());
			for (std::size_t i = 1; i < assemblerlib::kInstructionTable.size(); ++i)
			{
				Assert::IsFalse(assemblerlib::instruction_less(
					assemblerlib::kInstructionTable[i], assemblerlib::kInstructionTable[i - 1]));
			}
		}

		TEST_METHOD(GenerationAndModeMetadataAreExplicit)
		{
			const auto find = [](std::string_view mnemonic, assemblerlib::OperandSize size)
			{
				for (const auto& instruction : assemblerlib::kInstructionTable)
				{
					const auto id = assemblerlib::find_mnemonic(mnemonic);
					if (id && instruction.mnemonic == *id && instruction.operand_count != 0 && instruction.operands[0].size == size)
						return &instruction;
				}
				return static_cast<const assemblerlib::InstructionDef*>(nullptr);
			};
			const auto add16 = find("add", assemblerlib::OperandSize::Bits16);
			const auto add32 = find("add", assemblerlib::OperandSize::Bits32);
			const auto movsq = assemblerlib::find_instructions("movsq");
			Assert::IsNotNull(add16);
			Assert::IsNotNull(add32);
			Assert::AreEqual(static_cast<int>(assemblerlib::CpuGeneration::I8086), static_cast<int>(add16->generation));
			Assert::AreEqual(static_cast<int>(assemblerlib::CpuGeneration::I386), static_cast<int>(add32->generation));
			Assert::AreEqual(static_cast<int>(assemblerlib::ExecutionModeMask::Unspecified), static_cast<int>(add16->modes));
			const auto pusha = assemblerlib::find_instructions("pusha");
			Assert::IsTrue(!pusha.empty());
			Assert::AreEqual(static_cast<int>(assemblerlib::CpuGeneration::I186), static_cast<int>(pusha.front().generation));
			Assert::AreEqual(16, static_cast<int>(pusha.front().operand_size));
			Assert::AreEqual(static_cast<int>(assemblerlib::ExecutionModeMask::Mode16) |
				static_cast<int>(assemblerlib::ExecutionModeMask::Mode32), static_cast<int>(pusha.front().modes));
			Assert::IsTrue(!movsq.empty());
			Assert::AreEqual(static_cast<int>(assemblerlib::CpuGeneration::X64), static_cast<int>(movsq.front().generation));
			Assert::AreEqual(static_cast<int>(assemblerlib::ExecutionModeMask::Mode64), static_cast<int>(movsq.front().modes));
		}

		TEST_METHOD(AccumulatorImmediateFormsCarryGenerationAndModeMetadata)
		{
			const auto add_forms = assemblerlib::find_instructions("add");
			const auto find = [&add_forms](assemblerlib::OperandSize acc_size)
			{
				for (const auto& instruction : add_forms)
					if (instruction.operand_count == 2 && instruction.operands[0].kind == assemblerlib::OperandKind::Acc &&
						instruction.operands[0].size == acc_size)
						return &instruction;
				return static_cast<const assemblerlib::InstructionDef*>(nullptr);
			};
			const auto add8 = find(assemblerlib::OperandSize::Bits8);
			const auto add64 = find(assemblerlib::OperandSize::Bits64);
			Assert::IsNotNull(add8);
			Assert::IsNotNull(add64);
			Assert::AreEqual(static_cast<int>(assemblerlib::CpuGeneration::I8086), static_cast<int>(add8->generation));
			Assert::AreEqual(static_cast<int>(assemblerlib::ExecutionModeMask::All), static_cast<int>(add8->modes));
			Assert::AreEqual(static_cast<int>(assemblerlib::CpuGeneration::X64), static_cast<int>(add64->generation));
			Assert::AreEqual(static_cast<int>(assemblerlib::ExecutionModeMask::Mode64), static_cast<int>(add64->modes));
		}

		TEST_METHOD(ExplicitMovsMemoryFormsCarryGenerationAndModeMetadata)
		{
			const auto forms = assemblerlib::find_instructions("movs");
			for (const auto& [size, generation, modes] : {
				std::tuple<assemblerlib::OperandSize, assemblerlib::CpuGeneration, assemblerlib::ExecutionModeMask>{
					assemblerlib::OperandSize::Bits8, assemblerlib::CpuGeneration::I8086, assemblerlib::ExecutionModeMask::All },
				{ assemblerlib::OperandSize::Bits16, assemblerlib::CpuGeneration::I8086, assemblerlib::ExecutionModeMask::All },
				{ assemblerlib::OperandSize::Bits32, assemblerlib::CpuGeneration::I386, assemblerlib::ExecutionModeMask::All },
				{ assemblerlib::OperandSize::Bits64, assemblerlib::CpuGeneration::X64, assemblerlib::ExecutionModeMask::Mode64 }
			})
			{
				bool found = false;
				for (const auto& form : forms)
					if (form.operand_count == 2 && form.operands[0].kind == assemblerlib::OperandKind::Mem &&
						form.operands[0].size == size && form.operands[1].size == size &&
						form.generation == generation && form.modes == modes)
						found = true;
				Assert::IsTrue(found);
			}
		}

		TEST_METHOD(ExplicitStosMemoryFormsCarryGenerationAndModeMetadata)
		{
			const auto forms = assemblerlib::find_instructions("stos");
			for (const auto& [size, generation, modes] : {
				std::tuple<assemblerlib::OperandSize, assemblerlib::CpuGeneration, assemblerlib::ExecutionModeMask>{
					assemblerlib::OperandSize::Bits8, assemblerlib::CpuGeneration::I8086, assemblerlib::ExecutionModeMask::All },
				{ assemblerlib::OperandSize::Bits16, assemblerlib::CpuGeneration::I8086, assemblerlib::ExecutionModeMask::All },
				{ assemblerlib::OperandSize::Bits32, assemblerlib::CpuGeneration::I386, assemblerlib::ExecutionModeMask::All },
				{ assemblerlib::OperandSize::Bits64, assemblerlib::CpuGeneration::X64, assemblerlib::ExecutionModeMask::Mode64 }
			})
			{
				bool found = false;
				for (const auto& form : forms)
					if (form.operand_count == 1 && form.operands[0].kind == assemblerlib::OperandKind::Mem &&
						form.operands[0].size == size && form.generation == generation && form.modes == modes)
						found = true;
				Assert::IsTrue(found);
			}
		}

		TEST_METHOD(ExplicitLodsAndScasMemoryFormsCarryGenerationAndModeMetadata)
		{
			for (const auto mnemonic : { "lods", "scas" })
			{
				const auto forms = assemblerlib::find_instructions(mnemonic);
				for (const auto& [size, generation, modes] : {
					std::tuple<assemblerlib::OperandSize, assemblerlib::CpuGeneration, assemblerlib::ExecutionModeMask>{
						assemblerlib::OperandSize::Bits8, assemblerlib::CpuGeneration::I8086, assemblerlib::ExecutionModeMask::All },
					{ assemblerlib::OperandSize::Bits16, assemblerlib::CpuGeneration::I8086, assemblerlib::ExecutionModeMask::All },
					{ assemblerlib::OperandSize::Bits32, assemblerlib::CpuGeneration::I386, assemblerlib::ExecutionModeMask::All },
					{ assemblerlib::OperandSize::Bits64, assemblerlib::CpuGeneration::X64, assemblerlib::ExecutionModeMask::Mode64 }
				})
				{
					bool found = false;
					for (const auto& form : forms)
						if (form.operand_count == 1 && form.operands[0].kind == assemblerlib::OperandKind::Mem &&
							form.operands[0].size == size && form.generation == generation && form.modes == modes)
							found = true;
					Assert::IsTrue(found);
				}
			}
		}

		TEST_METHOD(ExplicitCmpsInsAndOutsFormsCarryGenerationAndModeMetadata)
		{
			for (const auto& [mnemonic, generation8, generation32] : {
				std::tuple<std::string_view, assemblerlib::CpuGeneration, assemblerlib::CpuGeneration>{ "cmps", assemblerlib::CpuGeneration::I8086, assemblerlib::CpuGeneration::I386 },
				{ "ins", assemblerlib::CpuGeneration::I186, assemblerlib::CpuGeneration::I386 },
				{ "outs", assemblerlib::CpuGeneration::I186, assemblerlib::CpuGeneration::I386 }
			})
			{
				const auto forms = assemblerlib::find_instructions(mnemonic);
				for (const auto& [size, generation, modes] : {
					std::tuple<assemblerlib::OperandSize, assemblerlib::CpuGeneration, assemblerlib::ExecutionModeMask>{
						assemblerlib::OperandSize::Bits8, generation8, assemblerlib::ExecutionModeMask::All },
					{ assemblerlib::OperandSize::Bits16, generation8, assemblerlib::ExecutionModeMask::All },
					{ assemblerlib::OperandSize::Bits32, generation32, assemblerlib::ExecutionModeMask::All }
				})
				{
					bool found = false;
					for (const auto& form : forms)
						if (form.operand_count != 0 && form.generation == generation && form.modes == modes &&
							((form.operands[0].kind == assemblerlib::OperandKind::Mem && form.operands[0].size == size) ||
							(form.operand_count > 1 && form.operands[1].kind == assemblerlib::OperandKind::Mem && form.operands[1].size == size)))
							found = true;
					Assert::IsTrue(found);
				}
			}
		}

		TEST_METHOD(StringInstructionGenerationAndModeMetadataAreExplicit)
		{
			const auto check = [](std::string_view mnemonic, assemblerlib::CpuGeneration generation,
				assemblerlib::ExecutionModeMask modes, std::uint8_t operand_size)
			{
				const auto forms = assemblerlib::find_instructions(mnemonic);
				Assert::IsTrue(!forms.empty());
				Assert::AreEqual(static_cast<int>(generation), static_cast<int>(forms.front().generation));
				Assert::AreEqual(static_cast<int>(modes), static_cast<int>(forms.front().modes));
				Assert::AreEqual(static_cast<int>(operand_size), static_cast<int>(forms.front().operand_size));
			};
			check("movsb", assemblerlib::CpuGeneration::I8086, assemblerlib::ExecutionModeMask::All, 0);
			check("movsd", assemblerlib::CpuGeneration::I386, assemblerlib::ExecutionModeMask::All, 32);
			check("movsq", assemblerlib::CpuGeneration::X64, assemblerlib::ExecutionModeMask::Mode64, 0);
			check("insb", assemblerlib::CpuGeneration::I186, assemblerlib::ExecutionModeMask::All, 0);
			check("outsd", assemblerlib::CpuGeneration::I386, assemblerlib::ExecutionModeMask::All, 32);
		}

		TEST_METHOD(UnsuffixedStringFormsMatchModeSpecificOperandDefaults)
		{
			const auto check = [](std::string_view mnemonic, assemblerlib::CpuGeneration generation,
				assemblerlib::ExecutionModeMask modes, std::uint8_t operand_size)
			{
				const auto forms = assemblerlib::find_instructions(mnemonic);
				Assert::IsTrue(!forms.empty());
				bool found = false;
				for (const auto& form : forms)
					if (form.generation == generation && form.modes == modes && form.operand_size == operand_size)
						found = true;
				Assert::IsTrue(found);
			};
			check("movs", assemblerlib::CpuGeneration::I8086, assemblerlib::ExecutionModeMask::Mode16, 16);
			check("movs", assemblerlib::CpuGeneration::I386, assemblerlib::ExecutionModeMask::Mode32, 32);
			check("movs", assemblerlib::CpuGeneration::I386, assemblerlib::ExecutionModeMask::Mode64, 32);
			check("ins", assemblerlib::CpuGeneration::I186, assemblerlib::ExecutionModeMask::Mode16, 16);
			check("outs", assemblerlib::CpuGeneration::I386, assemblerlib::ExecutionModeMask::Mode64, 32);
		}

		TEST_METHOD(SetccAliasesCarryI386GenerationAndAllModeMetadata)
		{
			for (const auto mnemonic : { "seto", "setno", "setb", "setae", "setz", "setnz", "setbe", "seta",
				"sets", "setns", "setp", "setnp", "setl", "setge", "setle", "setg", "setc", "setnae", "setnb",
				"setnc", "sete", "setne", "setna", "setnbe", "setpe", "setpo", "setnge", "setnl", "setng", "setnle" })
			{
				const auto forms = assemblerlib::find_instructions(mnemonic);
				Assert::AreEqual(std::size_t{ 1 }, forms.size());
				Assert::AreEqual(static_cast<int>(assemblerlib::CpuGeneration::I386), static_cast<int>(forms.front().generation));
				Assert::AreEqual(static_cast<int>(assemblerlib::ExecutionModeMask::All), static_cast<int>(forms.front().modes));
			}
		}

		TEST_METHOD(CmpxchgAndXaddFormsCarryGenerationAndModeMetadata)
		{
			for (const auto mnemonic : { "cmpxchg", "xadd" })
			{
				const auto forms = assemblerlib::find_instructions(mnemonic);
				for (const auto size : { assemblerlib::OperandSize::Bits8, assemblerlib::OperandSize::Bits16,
					assemblerlib::OperandSize::Bits32 })
				{
					bool found = false;
					for (const auto& form : forms)
						if (form.operands[0].size == size && form.generation == assemblerlib::CpuGeneration::I486 &&
							form.modes == assemblerlib::ExecutionModeMask::All)
							found = true;
					Assert::IsTrue(found);
				}
				bool qword_found = false;
				for (const auto& form : forms)
					if (form.operands[0].size == assemblerlib::OperandSize::Bits64 &&
						form.generation == assemblerlib::CpuGeneration::X64 &&
						form.modes == assemblerlib::ExecutionModeMask::Mode64)
						qword_found = true;
				Assert::IsTrue(qword_found);
			}
		}

		TEST_METHOD(BswapFormsCarryI486AndX64Metadata)
		{
			const auto forms = assemblerlib::find_instructions("bswap");
			Assert::AreEqual(std::size_t{ 2 }, forms.size());
			Assert::AreEqual(static_cast<int>(assemblerlib::CpuGeneration::I486), static_cast<int>(forms[0].generation));
			Assert::AreEqual(static_cast<int>(assemblerlib::ExecutionModeMask::Mode32) |
				static_cast<int>(assemblerlib::ExecutionModeMask::Mode64), static_cast<int>(forms[0].modes));
			Assert::AreEqual(static_cast<int>(assemblerlib::CpuGeneration::X64), static_cast<int>(forms[1].generation));
			Assert::AreEqual(static_cast<int>(assemblerlib::ExecutionModeMask::Mode64), static_cast<int>(forms[1].modes));
		}

		TEST_METHOD(ImulWordMultiOperandFormsCarryI386Metadata)
		{
			const auto forms = assemblerlib::find_instructions("imul");
			for (const auto operand_count : { std::uint8_t{ 2 }, std::uint8_t{ 3 } })
			{
				bool found = false;
				for (const auto& form : forms)
					if (form.operand_count == operand_count && form.operands[0].size == assemblerlib::OperandSize::Bits16 &&
						form.generation == assemblerlib::CpuGeneration::I386 &&
						form.modes == assemblerlib::ExecutionModeMask::All)
						found = true;
				Assert::IsTrue(found);
			}
		}

		TEST_METHOD(XchgByteAndWidthFormsCarryGenerationAndModeMetadata)
		{
			const auto forms = assemblerlib::find_instructions("xchg");
			const auto verify = [&forms](assemblerlib::OperandSize size, assemblerlib::CpuGeneration generation,
				assemblerlib::ExecutionModeMask modes)
			{
				bool found = false;
				for (const auto& form : forms)
					if (form.operand_count == 2 && form.operands[0].size == size && form.generation == generation && form.modes == modes)
						found = true;
				Assert::IsTrue(found);
			};
			verify(assemblerlib::OperandSize::Bits8, assemblerlib::CpuGeneration::I8086, assemblerlib::ExecutionModeMask::All);
			verify(assemblerlib::OperandSize::Bits16, assemblerlib::CpuGeneration::I8086, assemblerlib::ExecutionModeMask::All);
			verify(assemblerlib::OperandSize::Bits32, assemblerlib::CpuGeneration::I386, assemblerlib::ExecutionModeMask::All);
			verify(assemblerlib::OperandSize::Bits64, assemblerlib::CpuGeneration::X64, assemblerlib::ExecutionModeMask::Mode64);
		}

		TEST_METHOD(SegmentRegisterMovFormsCarryI8086AndX64Metadata)
		{
			const auto forms = assemblerlib::find_instructions("mov");
			for (const auto& [first_kind, first_size, second_kind, second_size, generation, modes] : {
				std::tuple<assemblerlib::OperandKind, assemblerlib::OperandSize, assemblerlib::OperandKind, assemblerlib::OperandSize,
					assemblerlib::CpuGeneration, assemblerlib::ExecutionModeMask>{ assemblerlib::OperandKind::Rm, assemblerlib::OperandSize::Bits16,
					assemblerlib::OperandKind::Sreg, assemblerlib::OperandSize::Bits16, assemblerlib::CpuGeneration::I8086, assemblerlib::ExecutionModeMask::All },
				{ assemblerlib::OperandKind::Sreg, assemblerlib::OperandSize::Bits16, assemblerlib::OperandKind::Rm, assemblerlib::OperandSize::Bits16,
					assemblerlib::CpuGeneration::I8086, assemblerlib::ExecutionModeMask::All },
				{ assemblerlib::OperandKind::Rm, assemblerlib::OperandSize::Bits64, assemblerlib::OperandKind::Sreg, assemblerlib::OperandSize::Bits16,
					assemblerlib::CpuGeneration::X64, assemblerlib::ExecutionModeMask::Mode64 },
				{ assemblerlib::OperandKind::Sreg, assemblerlib::OperandSize::Bits16, assemblerlib::OperandKind::Rm, assemblerlib::OperandSize::Bits64,
					assemblerlib::CpuGeneration::X64, assemblerlib::ExecutionModeMask::Mode64 }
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
			const auto add_id = assemblerlib::find_mnemonic("ADD");
			Assert::IsTrue(add_id.has_value());
			const auto add_forms = assemblerlib::find_instructions(*add_id);
			Assert::IsTrue(add_forms.size() >= 6);
			Assert::IsTrue(assemblerlib::find_instructions("vaddps").size() == 2);
			for (const auto mnemonic : { "aaa", "enter", "verr", "cpuid", "movsxd", "cdqe", "cqo", "cmpxchg16b", "neg", "shl", "sar",
				"swapgs", "syscall", "pfadd", "addpd", "haddps", "pmaddubsw", "pcmpestri", "vpxor", "vmxon", "invept", "invvpid",
				"adc", "sbb", "jnae", "jnbe", "jpe", "jpo", "mul", "imul", "div", "idiv", "rol", "ror", "rcl", "rcr",
				"movsx", "movzx", "xor", "and", "or", "sub", "cmp", "cmovo", "cmovno", "cmovae", "cmovnbe",
				"jo", "jno", "jb", "jae", "jz", "jnz", "jbe", "ja", "js", "jns", "jp", "jnp", "jl", "jge", "jle", "jg",
				"jnge", "jnl", "jng", "jnle", "cmovnae", "cmovnb", "cmovna", "cmovpe", "cmovpo", "cmovnge", "cmovnl", "cmovng", "cmovnle",
				"seto", "setno", "setb", "setae", "setz", "setnz", "setbe", "seta", "sets", "setns", "setp", "setnp", "setl", "setge", "setle", "setg",
				"setc", "setnae", "setnb", "setnc", "sete", "setne", "setna", "setnbe", "setpe", "setpo", "setnge", "setnl", "setng", "setnle",
				"bsf", "bsr", "bt", "bts", "btr", "btc", "shld", "shrd", "fld", "fst", "fstp", "fadd", "fmul", "fsub", "fsubr", "fdiv", "fdivr", "fxch", "fabs", "fchs", "fsqrt", "fld1", "fldz" })
				Assert::IsTrue(!assemblerlib::find_instructions(mnemonic).empty());
			Assert::IsTrue(!assemblerlib::find_mnemonic("not_an_instruction").has_value());
			Assert::IsTrue(assemblerlib::find_instructions(assemblerlib::MnemonicId{ 0xffff }).empty());
		}

		TEST_METHOD(SeedMetadataIsInternallyValid)
		{
			constexpr std::uint32_t known_features = (1u << 20) - 1;
			std::uint32_t seen_features = 0;
			std::uint32_t seen_kinds = 0;
			std::uint32_t seen_sizes = 0;
			std::uint32_t seen_maps = 0;
			std::uint32_t seen_prefixes = 0;

			for (const auto& instruction : assemblerlib::kInstructionTable)
			{
				Assert::IsTrue(instruction.operand_count <= instruction.operands.size());
				Assert::IsTrue(instruction.cpu_features != 0);
				Assert::IsTrue((instruction.cpu_features & ~known_features) == 0);
				Assert::IsTrue(static_cast<std::uint8_t>(instruction.opcode_map) <=
					static_cast<std::uint8_t>(assemblerlib::OpcodeMap::Map0F0F));
				Assert::IsTrue(static_cast<std::uint8_t>(instruction.mandatory_prefix) <=
					static_cast<std::uint8_t>(assemblerlib::MandatoryPrefix::PF3));
				seen_features |= instruction.cpu_features;
				seen_maps |= 1u << static_cast<std::uint8_t>(instruction.opcode_map);
				seen_prefixes |= 1u << static_cast<std::uint8_t>(instruction.mandatory_prefix);

				if (instruction.modrm_kind == assemblerlib::ModRmKind::OpcodeExtension)
				{
					Assert::IsTrue(instruction.modrm_reg_extension <= 7);
				}
				else
				{
					Assert::IsTrue(instruction.modrm_reg_extension == assemblerlib::NoOperand);
				}

				for (std::size_t i = 0; i < instruction.operand_count; ++i)
				{
					const auto& operand = instruction.operands[i];
					Assert::IsTrue(operand.kind != assemblerlib::OperandKind::None);
					Assert::IsTrue(assemblerlib::operand_size_bits(operand.size) != 0);
					seen_kinds |= 1u << static_cast<std::uint8_t>(operand.kind);
					seen_sizes |= 1u << static_cast<std::uint8_t>(operand.size);
				}

				const bool has_vex = assemblerlib::has_flag(instruction, assemblerlib::EncodingFlag::HasVex);
				Assert::IsTrue(has_vex == (instruction.vex.length != assemblerlib::VexLength::None));
				if (has_vex)
				{
					Assert::IsTrue((instruction.cpu_features & assemblerlib::feature_mask(assemblerlib::CpuFeature::Avx)) != 0);
					Assert::IsTrue(instruction.vex.w <= 1);
					Assert::IsTrue(instruction.vex.vvvv_operand < instruction.operand_count);
					Assert::IsTrue(instruction.vex.mmmmm != assemblerlib::VexMap::None);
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
