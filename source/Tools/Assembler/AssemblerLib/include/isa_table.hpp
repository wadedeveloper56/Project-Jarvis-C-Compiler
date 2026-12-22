#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>

namespace assemblerlib
{
	struct MnemonicId
	{
		std::uint16_t value{};
		constexpr bool operator==(const MnemonicId&) const noexcept = default;
	};
	enum class CpuGeneration : std::uint8_t { Unspecified, I8086, I186, I286, I386, I486, Pentium, PentiumPro, X64 };

	enum class OperandKind : std::uint8_t { None, Reg, Acc, Rm, Imm, Rel, Mem, Xmm, Ymm, Mm, Sreg, Cr, Dr, St, St0, Cl };
	enum class OperandSize : std::uint8_t { None, Bits8, Bits16, Bits32, Bits48, Bits64, Bits80, Bits128, Bits256 };

	struct OperandPattern
	{
		OperandKind kind{ OperandKind::None };
		OperandSize size{ OperandSize::None };
		constexpr bool operator==(const OperandPattern&) const noexcept = default;
	};

	enum class CpuFeature : std::uint32_t
	{
		F8086 = 1u << 0, F186 = 1u << 1, F286 = 1u << 2, F386 = 1u << 3,
		F486 = 1u << 4, F586 = 1u << 5, F686 = 1u << 6, X64 = 1u << 7,
		Priv = 1u << 8, Mmx = 1u << 9, K3D = 1u << 10, Sse = 1u << 11,
		Sse2 = 1u << 12, Sse3 = 1u << 13, Ssse3 = 1u << 14,
		Sse4_1 = 1u << 15, Sse4_2 = 1u << 16, Avx = 1u << 17, Vmx = 1u << 18,
		Cx16 = 1u << 19
	};

	using CpuFeatureMask = std::uint32_t;
	constexpr CpuFeatureMask feature_mask(CpuFeature feature) noexcept
	{
		return static_cast<CpuFeatureMask>(feature);
	}

	enum class OpcodeMap : std::uint8_t { OneByte, Map0F, Map0F38, Map0F3A, Map0F0F };
	enum class ExecutionModeMask : std::uint8_t { Unspecified = 0, Mode16 = 1u << 0, Mode32 = 1u << 1, Mode64 = 1u << 2, All = 7 };
	enum class ModRmKind : std::uint8_t { None, RegRm, OpcodeExtension };
	enum class MandatoryPrefix : std::uint8_t { None, P66, PF2, PF3 };
	enum class VexLength : std::uint8_t { L128, L256, None = 0xff };
	enum class VexPp : std::uint8_t { None, P66, PF3, PF2 };
	enum class VexMap : std::uint8_t { None, Map0F, Map0F38, Map0F3A };

	struct VexAttributes
	{
		VexLength length{ VexLength::None };
		VexPp pp{ VexPp::None };
		VexMap mmmmm{ VexMap::None };
		std::uint8_t w{};
		std::uint8_t vvvv_operand{ 0xff };
		constexpr bool operator==(const VexAttributes&) const noexcept = default;
	};

enum class EncodingFlag : std::uint8_t { RexW = 1u << 0, HasVex = 1u << 1, OpcodeRegister = 1u << 2, FixedModRm = 1u << 3 };

	struct MnemonicRecord
	{
		MnemonicId id;
		std::string_view name;
	};

	struct InstructionDef
	{
		MnemonicId mnemonic;
		CpuFeatureMask cpu_features{};
		std::array<OperandPattern, 3> operands{};
		std::uint8_t operand_count{};
		OpcodeMap opcode_map{ OpcodeMap::OneByte };
		std::uint8_t opcode_primary{};
		std::uint8_t opcode_secondary{};
		ModRmKind modrm_kind{ ModRmKind::None };
		std::uint8_t modrm_reg_extension{ 0xff };
		MandatoryPrefix mandatory_prefix{ MandatoryPrefix::None };
		std::uint8_t encoding_flags{};
		VexAttributes vex{};
		ExecutionModeMask modes{ ExecutionModeMask::Unspecified };
		CpuGeneration generation{ CpuGeneration::Unspecified };
		std::uint8_t operand_size{};
	};

	inline constexpr std::uint8_t NoOperand = 0xff;

	constexpr bool has_flag(const InstructionDef& definition, EncodingFlag flag) noexcept
	{
		return (definition.encoding_flags & static_cast<std::uint8_t>(flag)) != 0;
	}

	constexpr std::uint16_t operand_size_bits(OperandSize size) noexcept
	{
		switch (size)
		{
		case OperandSize::Bits8: return 8;
		case OperandSize::Bits16: return 16;
		case OperandSize::Bits32: return 32;
		case OperandSize::Bits48: return 48;
		case OperandSize::Bits64: return 64;
		case OperandSize::Bits80: return 80;
		case OperandSize::Bits128: return 128;
		case OperandSize::Bits256: return 256;
		default: return 0;
		}
	}

	constexpr bool instruction_less(const InstructionDef& left, const InstructionDef& right) noexcept
	{
		if (left.mnemonic.value != right.mnemonic.value) return left.mnemonic.value < right.mnemonic.value;
		if (left.operand_count != right.operand_count) return left.operand_count < right.operand_count;
		for (std::size_t i = 0; i < left.operands.size(); ++i)
		{
			if (left.operands[i].kind != right.operands[i].kind) return left.operands[i].kind < right.operands[i].kind;
			if (left.operands[i].size != right.operands[i].size) return left.operands[i].size < right.operands[i].size;
		}
		if (left.cpu_features != right.cpu_features) return left.cpu_features < right.cpu_features;
		if (left.opcode_map != right.opcode_map) return left.opcode_map < right.opcode_map;
		if (left.opcode_primary != right.opcode_primary) return left.opcode_primary < right.opcode_primary;
		return left.opcode_secondary < right.opcode_secondary;
	}

	#include "../src/generated_isa.inc"

	constexpr int compare_mnemonic_name(std::string_view left, std::string_view right) noexcept
	{
		const auto count = left.size() < right.size() ? left.size() : right.size();
		for (std::size_t i = 0; i < count; ++i)
		{
			auto lhs = left[i];
			auto rhs = right[i];
			if (lhs >= 'A' && lhs <= 'Z') lhs = static_cast<char>(lhs - 'A' + 'a');
			if (rhs >= 'A' && rhs <= 'Z') rhs = static_cast<char>(rhs - 'A' + 'a');
			if (lhs != rhs) return lhs < rhs ? -1 : 1;
		}
		if (left.size() == right.size()) return 0;
		return left.size() < right.size() ? -1 : 1;
	}

	constexpr bool instruction_table_is_sorted() noexcept
	{
		for (std::size_t i = 1; i < kInstructionTable.size(); ++i)
			if (instruction_less(kInstructionTable[i], kInstructionTable[i - 1])) return false;
		return true;
	}

	constexpr bool mnemonic_table_is_sorted() noexcept
	{
		for (std::size_t i = 1; i < kMnemonicRecords.size(); ++i)
			if (kMnemonicRecords[i - 1].name >= kMnemonicRecords[i].name) return false;
		return true;
	}

	static_assert(instruction_table_is_sorted());
	static_assert(mnemonic_table_is_sorted());

	constexpr std::optional<MnemonicId> find_mnemonic(std::string_view name) noexcept
	{
		std::size_t first = 0;
		std::size_t count = kMnemonicRecords.size();
		while (count != 0)
		{
			const auto step = count / 2;
			const auto middle = first + step;
			if (compare_mnemonic_name(kMnemonicRecords[middle].name, name) < 0)
			{
				first = middle + 1;
				count -= step + 1;
			}
			else count = step;
		}
		if (first < kMnemonicRecords.size() && compare_mnemonic_name(kMnemonicRecords[first].name, name) == 0)
			return kMnemonicRecords[first].id;
		return std::nullopt;
	}

	constexpr std::span<const InstructionDef> find_instructions(MnemonicId mnemonic) noexcept
	{
		std::size_t first = 0;
		std::size_t count = kInstructionTable.size();
		while (count != 0)
		{
			const auto step = count / 2;
			const auto middle = first + step;
			if (kInstructionTable[middle].mnemonic.value < mnemonic.value)
			{
				first = middle + 1;
				count -= step + 1;
			}
			else count = step;
		}
		if (first == kInstructionTable.size() || kInstructionTable[first].mnemonic != mnemonic) return {};
		auto last = first + 1;
		while (last < kInstructionTable.size() && kInstructionTable[last].mnemonic == mnemonic) ++last;
		return { kInstructionTable.data() + first, last - first };
	}

	constexpr std::span<const InstructionDef> find_instructions(std::string_view name) noexcept
	{
		const auto mnemonic = find_mnemonic(name);
		return mnemonic ? find_instructions(*mnemonic) : std::span<const InstructionDef>{};
	}
}
