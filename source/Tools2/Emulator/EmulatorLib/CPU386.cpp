#include "pch.h"
#include "CPU386.h"

#include <stdexcept>

namespace emulatorlib
{
	namespace
	{
		std::uint8_t readByte(std::span<const std::uint8_t> bytes, std::size_t offset)
		{
			if (offset >= bytes.size())
			{
				throw std::out_of_range("Instruction bytes ended during ModR/M decoding.");
			}
			return bytes[offset];
		}

		std::uint16_t readWord(std::span<const std::uint8_t> bytes, std::size_t offset)
		{
			return static_cast<std::uint16_t>(
				static_cast<std::uint16_t>(readByte(bytes, offset)) |
				(static_cast<std::uint16_t>(readByte(bytes, offset + 1)) << 8));
		}

		std::uint32_t readDword(std::span<const std::uint8_t> bytes, std::size_t offset)
		{
			return static_cast<std::uint32_t>(readByte(bytes, offset)) |
				(static_cast<std::uint32_t>(readByte(bytes, offset + 1)) << 8) |
				(static_cast<std::uint32_t>(readByte(bytes, offset + 2)) << 16) |
				(static_cast<std::uint32_t>(readByte(bytes, offset + 3)) << 24);
		}

		std::int32_t signedByte(std::uint8_t value)
		{
			return (value & 0x80u) != 0 ? static_cast<std::int32_t>(value) - 0x100 : static_cast<std::int32_t>(value);
		}

		std::int32_t signedWord(std::uint16_t value)
		{
			return (value & 0x8000u) != 0 ? static_cast<std::int32_t>(value) - 0x10000 : static_cast<std::int32_t>(value);
		}

		std::int64_t signedDword(std::uint32_t value)
		{
			return (value & 0x80000000u) != 0 ? static_cast<std::int64_t>(value) - 0x100000000LL : static_cast<std::int64_t>(value);
		}

		bool isPrefix(std::uint8_t value)
		{
			switch (value)
			{
			case 0x26:
			case 0x2E:
			case 0x36:
			case 0x3E:
			case 0x64:
			case 0x65:
			case 0x66:
			case 0x67:
			case 0xF0:
			case 0xF2:
			case 0xF3:
				return true;
			default:
				return false;
			}
		}
	}

	CPU386::CPU386() noexcept = default;

	std::uint32_t CPU386::read32(Gpr32 index) const
	{
		return registers_.at(static_cast<std::size_t>(index)).dword;
	}

	std::uint16_t CPU386::read16(Gpr32 index) const
	{
		return static_cast<std::uint16_t>(read32(index) & 0xFFFFu);
	}

	std::uint8_t CPU386::read8(Gpr8 index) const
	{
		const std::uint8_t encoded = static_cast<std::uint8_t>(index);
		const std::size_t registerIndex = static_cast<std::size_t>(encoded & 0x03u);
		const std::uint32_t value = registers_.at(registerIndex).dword;
		const std::uint32_t shift = encoded < 4 ? 0u : 8u;
		return static_cast<std::uint8_t>((value >> shift) & 0xFFu);
	}

	void CPU386::write32(Gpr32 index, std::uint32_t value)
	{
		registers_.at(static_cast<std::size_t>(index)).dword = value;
	}

	void CPU386::write16(Gpr32 index, std::uint16_t value)
	{
		std::uint32_t& destination = registers_.at(static_cast<std::size_t>(index)).dword;
		destination = (destination & 0xFFFF0000u) | value;
	}

	void CPU386::write8(Gpr8 index, std::uint8_t value)
	{
		const std::uint8_t encoded = static_cast<std::uint8_t>(index);
		const std::size_t registerIndex = static_cast<std::size_t>(encoded & 0x03u);
		std::uint32_t& destination = registers_.at(registerIndex).dword;
		const std::uint32_t shift = encoded < 4 ? 0u : 8u;
		const std::uint32_t mask = 0xFFu << shift;
		destination = (destination & ~mask) | (static_cast<std::uint32_t>(value) << shift);
	}

	std::uint32_t CPU386::eip() const noexcept
	{
		return eip_;
	}

	void CPU386::setEip(std::uint32_t value) noexcept
	{
		eip_ = value;
	}

	std::uint32_t CPU386::eflags() const noexcept
	{
		return eflags_;
	}

	void CPU386::setEflags(std::uint32_t value) noexcept
	{
		eflags_ = value;
	}

	std::uint32_t CPU386::controlRegister(std::uint8_t index) const
	{
		return controlRegisters_.at(index);
	}

	void CPU386::setControlRegister(std::uint8_t index, std::uint32_t value)
	{
		controlRegisters_.at(index) = value;
	}

	const DescriptorTableRegister& CPU386::gdtr() const noexcept
	{
		return gdtr_;
	}

	void CPU386::setGdtr(DescriptorTableRegister value) noexcept
	{
		gdtr_ = value;
	}

	const DescriptorTableRegister& CPU386::idtr() const noexcept
	{
		return idtr_;
	}

	void CPU386::setIdtr(DescriptorTableRegister value) noexcept
	{
		idtr_ = value;
	}

	SegmentRegister& CPU386::segment(SegmentRegisterId id)
	{
		return segments_.at(static_cast<std::size_t>(id));
	}

	const SegmentRegister& CPU386::segment(SegmentRegisterId id) const
	{
		return segments_.at(static_cast<std::size_t>(id));
	}

	InstructionSizes CPU386::decodePrefixes(std::span<const std::uint8_t> instruction, bool defaultOperand32, bool defaultAddress32) const
	{
		bool operandOverride = false;
		bool addressOverride = false;
		std::size_t offset = 0;

		while (offset < instruction.size() && isPrefix(instruction[offset]))
		{
			if (instruction[offset] == 0x66)
			{
				operandOverride = true;
			}
			else if (instruction[offset] == 0x67)
			{
				addressOverride = true;
			}
			++offset;
		}

		if (offset == instruction.size())
		{
			throw std::out_of_range("Instruction contains prefixes but no opcode.");
		}

		return { defaultOperand32 != operandOverride, defaultAddress32 != addressOverride, offset };
	}

	ModRMDecode CPU386::decodeModRM(std::span<const std::uint8_t> encoded, bool address32) const
	{
		const std::uint8_t modRM = readByte(encoded, 0);
		const std::uint8_t mod = static_cast<std::uint8_t>(modRM >> 6);
		const std::uint8_t reg = static_cast<std::uint8_t>((modRM >> 3) & 0x07u);
		const std::uint8_t rm = static_cast<std::uint8_t>(modRM & 0x07u);
		ModRMDecode result{ mod, reg, rm, mod == 3, 0, SegmentRegisterId::Ds, 1 };

		if (mod == 3)
		{
			return result;
		}

		std::size_t offset = 1;
		if (!address32)
		{
			std::uint32_t base = 0;
			std::uint32_t index = 0;
			bool usesStackSegment = false;
			bool hasBase = true;

			switch (rm)
			{
			case 0:
				base = read16(Gpr32::Ebx);
				index = read16(Gpr32::Esi);
				break;
			case 1:
				base = read16(Gpr32::Ebx);
				index = read16(Gpr32::Edi);
				break;
			case 2:
				base = read16(Gpr32::Ebp);
				index = read16(Gpr32::Esi);
				usesStackSegment = true;
				break;
			case 3:
				base = read16(Gpr32::Ebp);
				index = read16(Gpr32::Edi);
				usesStackSegment = true;
				break;
			case 4:
				base = read16(Gpr32::Esi);
				break;
			case 5:
				base = read16(Gpr32::Edi);
				break;
			case 6:
				if (mod == 0)
				{
					result.effectiveOffset = readWord(encoded, offset);
					offset += 2;
					hasBase = false;
				}
				else
				{
					base = read16(Gpr32::Ebp);
					usesStackSegment = true;
				}
				break;
			case 7:
				base = read16(Gpr32::Ebx);
				break;
			default:
				throw std::out_of_range("Invalid 16-bit ModR/M register field.");
			}

			std::int32_t displacement = 0;
			if (hasBase && mod == 1)
			{
				displacement = signedByte(readByte(encoded, offset));
				++offset;
			}
			else if (hasBase && mod == 2)
			{
				displacement = signedWord(readWord(encoded, offset));
				offset += 2;
			}

			if (hasBase)
			{
				const std::uint32_t sum = base + index + static_cast<std::uint32_t>(displacement);
				result.effectiveOffset = static_cast<std::uint16_t>(sum);
			}
			result.defaultSegment = usesStackSegment ? SegmentRegisterId::Ss : SegmentRegisterId::Ds;
		}
		else
		{
			std::uint32_t base = 0;
			std::uint32_t index = 0;
			std::uint32_t scale = 1;
			std::uint8_t baseCode = rm;
			bool hasBase = true;

			if (rm == 4)
			{
				const std::uint8_t sib = readByte(encoded, offset++);
				scale = std::uint32_t{1} << (sib >> 6);
				const std::uint8_t indexCode = static_cast<std::uint8_t>((sib >> 3) & 0x07u);
				baseCode = static_cast<std::uint8_t>(sib & 0x07u);
				if (indexCode != 4)
				{
					index = read32(static_cast<Gpr32>(indexCode));
				}
				if (mod == 0 && baseCode == 5)
				{
					hasBase = false;
				}
				else
				{
					base = read32(static_cast<Gpr32>(baseCode));
				}
			}
			else if (mod == 0 && rm == 5)
			{
				hasBase = false;
			}
			else
			{
				base = read32(static_cast<Gpr32>(rm));
			}

			std::int64_t displacement = 0;
			if (!hasBase)
			{
				displacement = static_cast<std::int64_t>(readDword(encoded, offset));
				offset += 4;
			}
			else if (mod == 1)
			{
				displacement = signedByte(readByte(encoded, offset));
				++offset;
			}
			else if (mod == 2)
			{
				displacement = signedDword(readDword(encoded, offset));
				offset += 4;
			}

			result.effectiveOffset = base + index * scale + static_cast<std::uint32_t>(displacement);
			result.defaultSegment = hasBase && (baseCode == 4 || baseCode == 5) ? SegmentRegisterId::Ss : SegmentRegisterId::Ds;
		}

		result.bytesConsumed = offset;
		return result;
	}
}
