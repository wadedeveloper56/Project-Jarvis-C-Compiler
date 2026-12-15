#pragma once

#include "SegmentRegister.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <optional>
#include <vector>

namespace emulatorlib
{
	class MemoryBus;
	class RealModeServices;

	enum class Gpr32 : std::uint8_t
	{
		Eax = 0,
		Ecx = 1,
		Edx = 2,
		Ebx = 3,
		Esp = 4,
		Ebp = 5,
		Esi = 6,
		Edi = 7
	};

	struct SegmentDescriptor
	{
		std::uint32_t base = 0;
		std::uint32_t limit = 0xFFFF;
		std::uint8_t access = 0x92;
		std::uint8_t flags = 0;
	};

	enum class Gpr8 : std::uint8_t
	{
		Al = 0,
		Cl = 1,
		Dl = 2,
		Bl = 3,
		Ah = 4,
		Ch = 5,
		Dh = 6,
		Bh = 7
	};

	enum class SegmentRegisterId : std::uint8_t
	{
		Es = 0,
		Cs = 1,
		Ss = 2,
		Ds = 3,
		Fs = 4,
		Gs = 5
	};

	union Register32
	{
		std::uint32_t dword;
		std::uint16_t words[2];
		std::uint8_t bytes[4];

		constexpr Register32() noexcept
			: dword(0)
		{
		}
	};

	struct InstructionSizes
	{
		bool operand32;
		bool address32;
		std::size_t opcodeOffset;
	};

	struct ModRMDecode
	{
		std::uint8_t mod;
		std::uint8_t reg;
		std::uint8_t rm;
		bool registerOperand;
		std::uint32_t effectiveOffset;
		SegmentRegisterId defaultSegment;
		std::size_t bytesConsumed;
	};

	struct DescriptorTableRegister
	{
		std::uint16_t limit = 0;
		std::uint32_t base = 0;
	};

	class CPU386
	{
	public:
		CPU386() noexcept;
		void reset() noexcept;

		std::uint32_t read32(Gpr32 index) const;
		std::uint16_t read16(Gpr32 index) const;
		std::uint8_t read8(Gpr8 index) const;
		void write32(Gpr32 index, std::uint32_t value);
		void write16(Gpr32 index, std::uint16_t value);
		void write8(Gpr8 index, std::uint8_t value);

		std::uint32_t eip() const noexcept;
		void setEip(std::uint32_t value) noexcept;
		std::uint32_t eflags() const noexcept;
		void setEflags(std::uint32_t value) noexcept;

		std::uint32_t controlRegister(std::uint8_t index) const;
		void setControlRegister(std::uint8_t index, std::uint32_t value);
		void setControlRegister(MemoryBus& memory, std::uint8_t index, std::uint32_t value);
		const DescriptorTableRegister& gdtr() const noexcept;
		void setGdtr(DescriptorTableRegister value) noexcept;
		const DescriptorTableRegister& idtr() const noexcept;
		void setIdtr(DescriptorTableRegister value) noexcept;
		void loadSegmentSelector(MemoryBus& memory, SegmentRegisterId id, std::uint16_t selector);
		void farJump(MemoryBus& memory, std::uint16_t selector, std::uint32_t offset);
		std::uint16_t allocateLdtDescriptor();
		std::uint16_t allocateLdtDescriptors(std::uint16_t count);
		void freeLdtDescriptor(std::uint16_t selector);
		SegmentDescriptor ldtDescriptor(std::uint16_t selector) const;
		void setLdtDescriptor(std::uint16_t selector, SegmentDescriptor descriptor);
		void setLdtDescriptorBase(std::uint16_t selector, std::uint32_t base);
		void setLdtDescriptorLimit(std::uint16_t selector, std::uint32_t limit);
		void setLdtDescriptorAccess(std::uint16_t selector, std::uint8_t access, std::uint8_t flags);

		SegmentRegister& segment(SegmentRegisterId id);
		const SegmentRegister& segment(SegmentRegisterId id) const;

		InstructionSizes decodePrefixes(std::span<const std::uint8_t> instruction, bool defaultOperand32, bool defaultAddress32) const;
		ModRMDecode decodeModRM(std::span<const std::uint8_t> encoded, bool address32) const;

		bool halted() const noexcept;
		void resetExecutionState() noexcept;
		void step(MemoryBus& memory, RealModeServices& services);
		std::size_t run(MemoryBus& memory, RealModeServices& services, std::size_t instructionLimit = 1000000);

	private:
		std::array<Register32, 8> registers_{};
		std::uint32_t eip_ = 0;
		std::uint32_t eflags_ = 0x2;
		std::array<std::uint32_t, 4> controlRegisters_{};
		DescriptorTableRegister gdtr_{};
		DescriptorTableRegister idtr_{};
		std::array<SegmentRegister, 6> segments_{};
		std::vector<std::optional<SegmentDescriptor>> ldtDescriptors_;
		bool halted_ = false;
	};
}
