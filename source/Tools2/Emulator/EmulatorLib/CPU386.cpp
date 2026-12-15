#include "pch.h"
#include "CPU386.h"

#include "MemoryBus.h"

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

	CPU386::CPU386() noexcept
	{
		ldtDescriptors_.resize(1);
	}

	void CPU386::reset() noexcept
	{
		registers_ = {};
		eip_ = 0;
		eflags_ = 0x202;
		controlRegisters_ = {};
		gdtr_ = {};
		idtr_ = {};
		ldtDescriptors_.clear();
		ldtDescriptors_.resize(1);
		for (SegmentRegister& segmentRegister : segments_)
		{
			segmentRegister.loadRealMode(0);
		}
		segments_[static_cast<std::size_t>(SegmentRegisterId::Cs)].loadDescriptor(0, 0, 0xFFFF, false, 0x9B);
		halted_ = false;
	}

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

	void CPU386::setControlRegister(MemoryBus& memory, std::uint8_t index, std::uint32_t value)
	{
		static_cast<void>(memory);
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

	void CPU386::loadSegmentSelector(MemoryBus& memory, SegmentRegisterId id, std::uint16_t selector)
	{
		const std::uint32_t tableOffset = selector & 0xFFF8u;
		if ((selector & 0x04u) != 0)
		{
			const std::size_t index = tableOffset / 8u;
			if (index >= ldtDescriptors_.size() || !ldtDescriptors_[index].has_value())
			{
				throw std::runtime_error("LDT selector does not identify an allocated descriptor.");
			}
			const SegmentDescriptor& descriptor = *ldtDescriptors_[index];
			const bool codeSegment = (descriptor.access & 0x08u) != 0;
			const std::uint8_t selectorPrivilege = static_cast<std::uint8_t>(selector & 0x03u);
			const std::uint8_t descriptorPrivilege = static_cast<std::uint8_t>((descriptor.access >> 5) & 0x03u);
			if ((descriptor.access & 0x80u) == 0 || (descriptor.access & 0x10u) == 0 ||
				(id != SegmentRegisterId::Cs && selectorPrivilege < descriptorPrivilege) ||
				(id == SegmentRegisterId::Cs && !codeSegment) ||
				(id == SegmentRegisterId::Ss && (codeSegment || (descriptor.access & 0x02u) == 0)))
			{
				throw std::runtime_error("LDT descriptor is not valid for the target segment register.");
			}
			if (id == SegmentRegisterId::Cs)
			{
				const std::uint8_t currentPrivilege = static_cast<std::uint8_t>(segment(SegmentRegisterId::Cs).selector() & 0x03u);
				if (descriptorPrivilege != currentPrivilege || selectorPrivilege != currentPrivilege)
				{
					throw std::runtime_error("Privilege-changing far control transfers are unsupported.");
				}
			}
			std::uint32_t limit = descriptor.limit;
			if ((descriptor.flags & 0x08u) != 0) limit = (limit << 12) | 0xFFFu;
			segment(id).loadDescriptor(selector, descriptor.base, limit, (descriptor.flags & 0x04u) != 0, descriptor.access);
			return;
		}

		const DescriptorTableRegister& table = gdtr_;
		if (tableOffset + 7u > table.limit)
		{
			throw std::out_of_range("Segment selector exceeds descriptor table limit.");
		}
		const std::uint64_t descriptorAddress64 = static_cast<std::uint64_t>(table.base) + tableOffset;
		if (descriptorAddress64 + 7u > std::numeric_limits<std::uint32_t>::max())
		{
			throw std::out_of_range("Segment descriptor address exceeds linear address range.");
		}
		const std::uint32_t descriptorAddress = static_cast<std::uint32_t>(descriptorAddress64);
		const std::uint64_t descriptorEnd = static_cast<std::uint64_t>(descriptorAddress) + 7u;
		if (descriptorEnd > std::numeric_limits<std::uint32_t>::max())
		{
			throw std::out_of_range("Segment descriptor address exceeds linear address range.");
		}

		const std::uint64_t raw = memory.read32(descriptorAddress) |
			(static_cast<std::uint64_t>(memory.read32(descriptorAddress + 4u)) << 32);
		std::uint32_t limit = static_cast<std::uint32_t>((raw & 0xFFFFu) | (((raw >> 48) & 0x0Fu) << 16));
		const std::uint32_t base = static_cast<std::uint32_t>(((raw >> 16) & 0xFFFFu) | (((raw >> 32) & 0xFFu) << 16) | (((raw >> 56) & 0xFFu) << 24));
		const std::uint8_t access = static_cast<std::uint8_t>((raw >> 40) & 0xFFu);
		const std::uint8_t flags = static_cast<std::uint8_t>((raw >> 52) & 0x0Fu);
		const std::uint8_t selectorPrivilege = static_cast<std::uint8_t>(selector & 0x03u);
		const std::uint8_t descriptorPrivilege = static_cast<std::uint8_t>((access >> 5) & 0x03u);
		if ((access & 0x10u) == 0 || (access & 0x80u) == 0)
		{
			throw std::runtime_error("Segment descriptor is not a present code/data descriptor.");
		}
		if (id != SegmentRegisterId::Cs && selectorPrivilege < descriptorPrivilege)
		{
			throw std::runtime_error("Selector privilege is insufficient for the descriptor DPL.");
		}
		const bool codeSegment = (access & 0x08u) != 0;
		if (id == SegmentRegisterId::Cs)
		{
			const std::uint8_t currentPrivilege = static_cast<std::uint8_t>(segment(SegmentRegisterId::Cs).selector() & 0x03u);
			if (descriptorPrivilege != currentPrivilege || selectorPrivilege != currentPrivilege)
			{
				throw std::runtime_error("Privilege-changing far control transfers are unsupported.");
			}
		}
		if (id == SegmentRegisterId::Cs && !codeSegment)
		{
			throw std::runtime_error("CS requires a code-segment descriptor.");
		}
		if (id == SegmentRegisterId::Ss && (codeSegment || (access & 0x02u) == 0))
		{
			throw std::runtime_error("SS requires a writable data-segment descriptor.");
		}
		if ((flags & 0x08u) != 0)
		{
			limit = (limit << 12) | 0xFFFu;
		}
		segment(id).loadDescriptor(selector, base, limit, (flags & 0x04u) != 0, access);
	}

	std::uint16_t CPU386::allocateLdtDescriptor()
	{
		return allocateLdtDescriptors(1);
	}

	std::uint16_t CPU386::allocateLdtDescriptors(std::uint16_t count)
	{
		if (count == 0) throw std::invalid_argument("LDT descriptor allocation count must be non-zero.");
		for (std::size_t start = 1; start + count <= ldtDescriptors_.size(); ++start)
		{
			bool available = true;
			for (std::size_t offset = 0; offset < count; ++offset)
			{
				if (ldtDescriptors_[start + offset].has_value()) available = false;
			}
			if (available)
			{
				for (std::size_t offset = 0; offset < count; ++offset) ldtDescriptors_[start + offset] = SegmentDescriptor{};
				return static_cast<std::uint16_t>((start << 3) | 0x07u);
			}
		}
		if (ldtDescriptors_.size() + count > 8192) throw std::runtime_error("LDT descriptor table is full.");
		const std::size_t start = ldtDescriptors_.size();
		ldtDescriptors_.resize(start + count);
		for (std::size_t offset = 0; offset < count; ++offset) ldtDescriptors_[start + offset] = SegmentDescriptor{};
		return static_cast<std::uint16_t>((start << 3) | 0x07u);
	}

	void CPU386::freeLdtDescriptor(std::uint16_t selector)
	{
		if ((selector & 0x07u) != 0x07u) throw std::invalid_argument("Selector is not an allocated ring-3 LDT descriptor.");
		const std::size_t index = (selector & 0xFFF8u) / 8u;
		if (index == 0 || index >= ldtDescriptors_.size() || !ldtDescriptors_[index].has_value()) throw std::out_of_range("LDT descriptor is not allocated.");
		ldtDescriptors_[index].reset();
	}

	SegmentDescriptor CPU386::ldtDescriptor(std::uint16_t selector) const
	{
		if ((selector & 0x04u) == 0) throw std::invalid_argument("Selector does not reference the LDT.");
		const std::size_t index = (selector & 0xFFF8u) / 8u;
		if (index >= ldtDescriptors_.size() || !ldtDescriptors_[index].has_value()) throw std::out_of_range("LDT descriptor is not allocated.");
		return *ldtDescriptors_[index];
	}

	void CPU386::setLdtDescriptor(std::uint16_t selector, SegmentDescriptor descriptor)
	{
		if ((selector & 0x04u) == 0) throw std::invalid_argument("Selector does not reference the LDT.");
		const std::size_t index = (selector & 0xFFF8u) / 8u;
		if (index >= ldtDescriptors_.size() || !ldtDescriptors_[index].has_value()) throw std::out_of_range("LDT descriptor is not allocated.");
		ldtDescriptors_[index] = descriptor;
	}

	void CPU386::setLdtDescriptorBase(std::uint16_t selector, std::uint32_t base)
	{
		SegmentDescriptor descriptor = ldtDescriptor(selector);
		descriptor.base = base;
		setLdtDescriptor(selector, descriptor);
	}

	void CPU386::setLdtDescriptorLimit(std::uint16_t selector, std::uint32_t limit)
	{
		SegmentDescriptor descriptor = ldtDescriptor(selector);
		descriptor.limit = limit;
		setLdtDescriptor(selector, descriptor);
	}

	void CPU386::setLdtDescriptorAccess(std::uint16_t selector, std::uint8_t access, std::uint8_t flags)
	{
		SegmentDescriptor descriptor = ldtDescriptor(selector);
		descriptor.access = access;
		descriptor.flags = static_cast<std::uint8_t>(flags & 0x0Fu);
		setLdtDescriptor(selector, descriptor);
	}

	void CPU386::farJump(MemoryBus& memory, std::uint16_t selector, std::uint32_t offset)
	{
		loadSegmentSelector(memory, SegmentRegisterId::Cs, selector);
		static_cast<void>(segment(SegmentRegisterId::Cs).translate(offset, 1, SegmentOperation::Execute));
		eip_ = segment(SegmentRegisterId::Cs).is_32bit() ? offset : static_cast<std::uint16_t>(offset);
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
