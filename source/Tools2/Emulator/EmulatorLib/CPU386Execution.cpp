#include "pch.h"
#include "CPU386.h"

#include "MemoryBus.h"
#include "RealModeServices.h"

#include <bit>
#include <optional>
#include <stdexcept>
#include <vector>

namespace emulatorlib
{
	namespace
	{
		constexpr std::uint32_t CarryFlag = 1u << 0;
		constexpr std::uint32_t ParityFlag = 1u << 2;
		constexpr std::uint32_t AuxiliaryCarryFlag = 1u << 4;
		constexpr std::uint32_t ZeroFlag = 1u << 6;
		constexpr std::uint32_t SignFlag = 1u << 7;
		constexpr std::uint32_t TrapFlag = 1u << 8;
		constexpr std::uint32_t InterruptFlag = 1u << 9;
		constexpr std::uint32_t DirectionFlag = 1u << 10;
		constexpr std::uint32_t OverflowFlag = 1u << 11;

		enum class AluOperation : std::uint8_t
		{
			Add,
			Or,
			Adc,
			Sbb,
			And,
			Sub,
			Xor,
			Compare
		};

		std::uint32_t widthMask(std::uint32_t width)
		{
			switch (width)
			{
			case 1: return 0xFFu;
			case 2: return 0xFFFFu;
			case 4: return 0xFFFFFFFFu;
			default: throw std::invalid_argument("Unsupported operand width.");
			}
		}

		std::int32_t signExtend8(std::uint8_t value)
		{
			return (value & 0x80u) != 0 ? static_cast<std::int32_t>(value) - 0x100 : static_cast<std::int32_t>(value);
		}

		std::int32_t signExtend16(std::uint16_t value)
		{
			return (value & 0x8000u) != 0 ? static_cast<std::int32_t>(value) - 0x10000 : static_cast<std::int32_t>(value);
		}

		std::int64_t signExtend32(std::uint32_t value)
		{
			return (value & 0x80000000u) != 0 ? static_cast<std::int64_t>(value) - 0x100000000LL : static_cast<std::int64_t>(value);
		}

		SegmentRegisterId segmentFromPrefix(std::uint8_t prefix)
		{
			switch (prefix)
			{
			case 0x26: return SegmentRegisterId::Es;
			case 0x2E: return SegmentRegisterId::Cs;
			case 0x36: return SegmentRegisterId::Ss;
			case 0x3E: return SegmentRegisterId::Ds;
			case 0x64: return SegmentRegisterId::Fs;
			case 0x65: return SegmentRegisterId::Gs;
			default: throw std::invalid_argument("Invalid segment override prefix.");
			}
		}
	}

	bool CPU386::halted() const noexcept
	{
		return halted_;
	}

	void CPU386::resetExecutionState() noexcept
	{
		halted_ = false;
	}

	std::size_t CPU386::run(MemoryBus& memory, RealModeServices& services, std::size_t instructionLimit)
	{
		std::size_t executed = 0;
		while (executed < instructionLimit && !halted_ && !services.terminated())
		{
			step(memory, services);
			++executed;
		}

		if (executed == instructionLimit && !halted_ && !services.terminated())
		{
			throw std::runtime_error("Real-mode instruction limit reached without termination or HLT.");
		}
		return executed;
	}

	void CPU386::step(MemoryBus& memory, RealModeServices& services)
	{
		if (halted_ || services.terminated())
		{
			return;
		}

		const bool code32 = segment(SegmentRegisterId::Cs).is_32bit();
		auto advanceEip = [this, code32](std::uint32_t amount)
		{
			eip_ = code32 ? eip_ + amount : static_cast<std::uint16_t>(eip_ + amount);
		};
		auto fetch8 = [this, &memory, &advanceEip]()
		{
			const std::uint32_t offset = segment(SegmentRegisterId::Cs).is_32bit() ? eip_ : static_cast<std::uint16_t>(eip_);
			const std::uint32_t address = segment(SegmentRegisterId::Cs).translate(offset, 1, SegmentOperation::Execute);
			const std::uint8_t value = memory.read8(address);
			advanceEip(1);
			return value;
		};
		auto fetch16 = [&fetch8]()
		{
			const std::uint16_t low = fetch8();
			return static_cast<std::uint16_t>(low | (static_cast<std::uint16_t>(fetch8()) << 8));
		};
		auto fetch32 = [&fetch8]()
		{
			const std::uint32_t b0 = fetch8();
			const std::uint32_t b1 = fetch8();
			const std::uint32_t b2 = fetch8();
			const std::uint32_t b3 = fetch8();
			return b0 | (b1 << 8) | (b2 << 16) | (b3 << 24);
		};

		std::vector<std::uint8_t> prefixAndOpcode;
		std::optional<SegmentRegisterId> segmentOverride;
		std::uint8_t opcode = 0;
		for (;;)
		{
			opcode = fetch8();
			prefixAndOpcode.push_back(opcode);
			if (opcode == 0x26 || opcode == 0x2E || opcode == 0x36 || opcode == 0x3E || opcode == 0x64 || opcode == 0x65)
			{
				segmentOverride = segmentFromPrefix(opcode);
			}
			else if (opcode == 0x66 || opcode == 0x67 || opcode == 0xF0 || opcode == 0xF2 || opcode == 0xF3)
			{
			}
			else
			{
				break;
			}
		}

		const InstructionSizes sizes = decodePrefixes(std::span<const std::uint8_t>(prefixAndOpcode), code32, code32);
		const std::uint32_t operandWidth = sizes.operand32 ? 4u : 2u;
		const std::uint32_t accumulator = 0;

		auto readRegister = [this](std::uint8_t index, std::uint32_t width)
		{
			if (width == 1)
			{
				return static_cast<std::uint32_t>(read8(static_cast<Gpr8>(index)));
			}
			const Gpr32 reg = static_cast<Gpr32>(index);
			return width == 2 ? static_cast<std::uint32_t>(read16(reg)) : read32(reg);
		};
		auto writeRegister = [this](std::uint8_t index, std::uint32_t width, std::uint32_t value)
		{
			if (width == 1)
			{
				write8(static_cast<Gpr8>(index), static_cast<std::uint8_t>(value));
			}
			else if (width == 2)
			{
				write16(static_cast<Gpr32>(index), static_cast<std::uint16_t>(value));
			}
			else
			{
				write32(static_cast<Gpr32>(index), value);
			}
		};
		auto readMemory = [this, &memory](SegmentRegisterId segmentId, std::uint32_t offset, std::uint32_t width)
		{
			const std::uint32_t address = segment(segmentId).translate(offset, width, SegmentOperation::Read);
			if (width == 1) return static_cast<std::uint32_t>(memory.read8(address));
			if (width == 2) return static_cast<std::uint32_t>(memory.read16(address));
			return memory.read32(address);
		};
		auto writeMemory = [this, &memory](SegmentRegisterId segmentId, std::uint32_t offset, std::uint32_t width, std::uint32_t value)
		{
			const std::uint32_t address = segment(segmentId).translate(offset, width, SegmentOperation::Write);
			if (width == 1) memory.write8(address, static_cast<std::uint8_t>(value));
			else if (width == 2) memory.write16(address, static_cast<std::uint16_t>(value));
			else memory.write32(address, value);
		};
		auto decodeStreamModRM = [this, &fetch8, &sizes]()
		{
			std::vector<std::uint8_t> encoded{fetch8()};
			const std::uint8_t mod = static_cast<std::uint8_t>(encoded[0] >> 6);
			const std::uint8_t rm = static_cast<std::uint8_t>(encoded[0] & 0x07u);
			std::size_t displacementBytes = 0;
			if (mod != 3)
			{
				if (sizes.address32)
				{
					std::uint8_t baseCode = rm;
					if (rm == 4)
					{
						encoded.push_back(fetch8());
						baseCode = static_cast<std::uint8_t>(encoded.back() & 0x07u);
					}
					if (mod == 0 && ((rm == 5) || (rm == 4 && baseCode == 5))) displacementBytes = 4;
					else if (mod == 1) displacementBytes = 1;
					else if (mod == 2) displacementBytes = 4;
				}
				else
				{
					if (mod == 0 && rm == 6) displacementBytes = 2;
					else if (mod == 1) displacementBytes = 1;
					else if (mod == 2) displacementBytes = 2;
				}
			}
			while (displacementBytes-- != 0)
			{
				encoded.push_back(fetch8());
			}
			return decodeModRM(std::span<const std::uint8_t>(encoded), sizes.address32);
		};
		auto readRm = [&readRegister, &readMemory, &segmentOverride](const ModRMDecode& decoded, std::uint32_t width)
		{
			if (decoded.registerOperand) return readRegister(decoded.rm, width);
			return readMemory(segmentOverride.value_or(decoded.defaultSegment), decoded.effectiveOffset, width);
		};
		auto writeRm = [&writeRegister, &writeMemory, &segmentOverride](const ModRMDecode& decoded, std::uint32_t width, std::uint32_t value)
		{
			if (decoded.registerOperand) writeRegister(decoded.rm, width, value);
			else writeMemory(segmentOverride.value_or(decoded.defaultSegment), decoded.effectiveOffset, width, value);
		};
		auto setFlag = [this](std::uint32_t mask, bool value)
		{
			const std::uint32_t flags = eflags_;
			eflags_ = (value ? flags | mask : flags & ~mask) | 0x2u;
		};
		auto flag = [this](std::uint32_t mask)
		{
			return (eflags_ & mask) != 0;
		};
		auto updateSignZeroParity = [&setFlag](std::uint32_t value, std::uint32_t width)
		{
			const std::uint32_t mask = widthMask(width);
			const std::uint32_t result = value & mask;
			const std::uint32_t signBit = 1u << (width * 8u - 1u);
			const bool evenParity = (std::popcount(static_cast<unsigned int>(result & 0xFFu)) & 1) == 0;
			setFlag(SignFlag, (result & signBit) != 0);
			setFlag(ZeroFlag, result == 0);
			setFlag(ParityFlag, evenParity);
		};
		auto executeAlu = [&setFlag, &updateSignZeroParity, &flag](AluOperation operation, std::uint32_t destination, std::uint32_t source, std::uint32_t width)
		{
			const std::uint32_t mask = widthMask(width);
			const std::uint32_t signBit = 1u << (width * 8u - 1u);
			destination &= mask;
			source &= mask;
			std::uint32_t result = 0;

			if (operation == AluOperation::Add || operation == AluOperation::Adc)
			{
				const std::uint32_t carryIn = operation == AluOperation::Adc && flag(CarryFlag) ? 1u : 0u;
				const std::uint64_t total = static_cast<std::uint64_t>(destination) + source + carryIn;
				result = static_cast<std::uint32_t>(total) & mask;
				setFlag(CarryFlag, total > mask);
				setFlag(AuxiliaryCarryFlag, ((destination ^ source ^ result) & 0x10u) != 0);
				setFlag(OverflowFlag, ((~(destination ^ source) & (destination ^ result)) & signBit) != 0);
			}
			else if (operation == AluOperation::Sub || operation == AluOperation::Sbb || operation == AluOperation::Compare)
			{
				const std::uint32_t borrow = operation == AluOperation::Sbb && flag(CarryFlag) ? 1u : 0u;
				const std::uint64_t subtrahend = static_cast<std::uint64_t>(source) + borrow;
				result = (destination - source - borrow) & mask;
				setFlag(CarryFlag, static_cast<std::uint64_t>(destination) < subtrahend);
				setFlag(AuxiliaryCarryFlag, ((destination ^ source ^ result) & 0x10u) != 0);
				setFlag(OverflowFlag, (((destination ^ source) & (destination ^ result)) & signBit) != 0);
			}
			else
			{
				switch (operation)
				{
				case AluOperation::Or: result = destination | source; break;
				case AluOperation::And: result = destination & source; break;
				case AluOperation::Xor: result = destination ^ source; break;
				default: throw std::invalid_argument("Invalid ALU operation.");
				}
				setFlag(CarryFlag, false);
				setFlag(AuxiliaryCarryFlag, false);
				setFlag(OverflowFlag, false);
			}

			updateSignZeroParity(result, width);
			return result & mask;
		};
		auto readImmediate = [&fetch8, &fetch16, &fetch32](std::uint32_t width)
		{
			if (width == 1) return static_cast<std::uint32_t>(fetch8());
			if (width == 2) return static_cast<std::uint32_t>(fetch16());
			return fetch32();
		};
		auto readRmWithWidth = [&decodeStreamModRM, &readRm](std::uint32_t width, ModRMDecode& decoded)
		{
			decoded = decodeStreamModRM();
			return readRm(decoded, width);
		};
		auto setRelative = [this](std::int64_t displacement, bool use32)
		{
			const std::uint32_t target = eip_ + static_cast<std::uint32_t>(displacement);
			eip_ = use32 ? target : static_cast<std::uint16_t>(target);
		};
		auto stackOffset = [this]()
		{
			return segment(SegmentRegisterId::Ss).is_32bit() ? read32(Gpr32::Esp) : static_cast<std::uint32_t>(read16(Gpr32::Esp));
		};
		auto setStackOffset = [this](std::uint32_t value)
		{
			if (segment(SegmentRegisterId::Ss).is_32bit()) write32(Gpr32::Esp, value);
			else write16(Gpr32::Esp, static_cast<std::uint16_t>(value));
		};
		auto push = [this, &stackOffset, &setStackOffset, &writeMemory](std::uint32_t value, std::uint32_t width)
		{
			const std::uint32_t next = stackOffset() - width;
			setStackOffset(next);
			writeMemory(SegmentRegisterId::Ss, next, width, value);
		};
		auto pop = [&stackOffset, &setStackOffset, &readMemory](std::uint32_t width)
		{
			const std::uint32_t current = stackOffset();
			const std::uint32_t value = readMemory(SegmentRegisterId::Ss, current, width);
			setStackOffset(current + width);
			return value;
		};
		auto loadRealModeSegment = [this](SegmentRegisterId id, std::uint16_t selector)
		{
			if (id == SegmentRegisterId::Cs)
			{
				segment(id).loadDescriptor(selector, static_cast<std::uint32_t>(selector) << 4, 0xFFFF, false, 0x9B);
			}
			else
			{
				segment(id).loadRealMode(selector);
			}
		};
		auto condition = [&flag](std::uint8_t code)
		{
			const bool carry = flag(CarryFlag);
			const bool parity = flag(ParityFlag);
			const bool zero = flag(ZeroFlag);
			const bool sign = flag(SignFlag);
			const bool overflow = flag(OverflowFlag);
			switch (code & 0x0Fu)
			{
			case 0x0: return overflow;
			case 0x1: return !overflow;
			case 0x2: return carry;
			case 0x3: return !carry;
			case 0x4: return zero;
			case 0x5: return !zero;
			case 0x6: return carry || zero;
			case 0x7: return !carry && !zero;
			case 0x8: return sign;
			case 0x9: return !sign;
			case 0xA: return parity;
			case 0xB: return !parity;
			case 0xC: return sign != overflow;
			case 0xD: return sign == overflow;
			case 0xE: return zero || (sign != overflow);
			default: return !zero && (sign == overflow);
			}
		};

		if (opcode <= 0x3D && (opcode & 0x07u) <= 5u)
		{
			const AluOperation operation = static_cast<AluOperation>((opcode >> 3) & 0x07u);
			const std::uint8_t form = static_cast<std::uint8_t>(opcode & 0x07u);
			const std::uint32_t width = form == 0 || form == 2 || form == 4 ? 1u : operandWidth;
			if (form <= 3)
			{
				ModRMDecode decoded{};
				const std::uint32_t rmValue = readRmWithWidth(width, decoded);
				const std::uint32_t regValue = readRegister(decoded.reg, width);
				if (form <= 1)
				{
					const std::uint32_t result = executeAlu(operation, rmValue, regValue, width);
					if (operation != AluOperation::Compare) writeRm(decoded, width, result);
				}
				else
				{
					const std::uint32_t result = executeAlu(operation, regValue, rmValue, width);
					if (operation != AluOperation::Compare) writeRegister(decoded.reg, width, result);
				}
			}
			else
			{
				const std::uint32_t immediate = readImmediate(width);
				const std::uint32_t result = executeAlu(operation, readRegister(static_cast<std::uint8_t>(accumulator), width), immediate, width);
				if (operation != AluOperation::Compare) writeRegister(static_cast<std::uint8_t>(accumulator), width, result);
			}
			return;
		}

		if (opcode == 0x0F)
		{
			const std::uint8_t second = fetch8();
			if (second >= 0x80 && second <= 0x8F)
			{
				const std::int64_t displacement = sizes.operand32 ? signExtend32(fetch32()) : signExtend16(fetch16());
				if (condition(static_cast<std::uint8_t>(second & 0x0Fu))) setRelative(displacement, sizes.operand32);
				return;
			}
			if (second == 0x01)
			{
				ModRMDecode decoded = decodeStreamModRM();
				if (decoded.registerOperand) throw std::runtime_error("System table instruction requires a memory operand.");
				const SegmentRegisterId dataSegment = segmentOverride.value_or(decoded.defaultSegment);
				if (decoded.reg == 2 || decoded.reg == 3)
				{
					const std::uint32_t address = segment(dataSegment).translate(decoded.effectiveOffset, 6, SegmentOperation::Read);
					const DescriptorTableRegister table{ memory.read16(address), memory.read32(address + 2u) };
					if (decoded.reg == 2) setGdtr(table);
					else setIdtr(table);
					return;
				}
				if (decoded.reg == 0 || decoded.reg == 1)
				{
					const DescriptorTableRegister& table = decoded.reg == 0 ? gdtr_ : idtr_;
					const std::uint32_t address = segment(dataSegment).translate(decoded.effectiveOffset, 6, SegmentOperation::Write);
					memory.write16(address, table.limit);
					memory.write32(address + 2u, table.base);
					return;
				}
				throw std::runtime_error("Unsupported 0F 01 system-table operation.");
			}
			if (second == 0x20 || second == 0x22)
			{
				ModRMDecode decoded = decodeStreamModRM();
				if (!decoded.registerOperand || decoded.reg > 3) throw std::runtime_error("MOV CR requires a GPR and CR0-CR3.");
				if (second == 0x20)
				{
					writeRegister(decoded.rm, 4, controlRegister(decoded.reg));
				}
				else
				{
					setControlRegister(memory, decoded.reg, readRegister(decoded.rm, 4));
				}
				return;
			}
			throw std::runtime_error("Unsupported two-byte protected-mode opcode.");
		}

		if (opcode == 0x80 || opcode == 0x81 || opcode == 0x83)
		{
			ModRMDecode decoded = decodeStreamModRM();
			const std::uint32_t width = opcode == 0x80 ? 1u : operandWidth;
			std::uint32_t immediate = 0;
			if (opcode == 0x83)
			{
				immediate = static_cast<std::uint32_t>(signExtend8(fetch8()));
			}
			else
			{
				immediate = readImmediate(opcode == 0x80 ? 1u : operandWidth);
			}
			const AluOperation operation = static_cast<AluOperation>(decoded.reg);
			const std::uint32_t result = executeAlu(operation, readRm(decoded, width), immediate, width);
			if (operation != AluOperation::Compare) writeRm(decoded, width, result);
			return;
		}

		if (opcode >= 0xB0 && opcode <= 0xB7)
		{
			writeRegister(static_cast<std::uint8_t>(opcode - 0xB0), 1, fetch8());
			return;
		}
		if (opcode >= 0xB8 && opcode <= 0xBF)
		{
			writeRegister(static_cast<std::uint8_t>(opcode - 0xB8), operandWidth, readImmediate(operandWidth));
			return;
		}

		if (opcode >= 0x40 && opcode <= 0x4F)
		{
			const bool decrement = opcode >= 0x48;
			const std::uint8_t reg = static_cast<std::uint8_t>(opcode & 0x07u);
			const std::uint32_t carry = flag(CarryFlag) ? 1u : 0u;
			const std::uint32_t value = readRegister(reg, operandWidth);
			const std::uint32_t result = executeAlu(decrement ? AluOperation::Sub : AluOperation::Add, value, 1, operandWidth);
			setFlag(CarryFlag, carry != 0);
			writeRegister(reg, operandWidth, result);
			return;
		}

		if (opcode >= 0x50 && opcode <= 0x57)
		{
			push(readRegister(static_cast<std::uint8_t>(opcode & 0x07u), operandWidth), operandWidth);
			return;
		}
		if (opcode >= 0x58 && opcode <= 0x5F)
		{
			writeRegister(static_cast<std::uint8_t>(opcode & 0x07u), operandWidth, pop(operandWidth));
			return;
		}

		if (opcode >= 0x70 && opcode <= 0x7F)
		{
			const std::int32_t displacement = signExtend8(fetch8());
			if (condition(static_cast<std::uint8_t>(opcode & 0x0Fu))) setRelative(displacement, code32);
			return;
		}

		if (opcode >= 0x91 && opcode <= 0x97)
		{
			const std::uint8_t reg = static_cast<std::uint8_t>(opcode & 0x07u);
			const std::uint32_t accumulatorValue = readRegister(0, operandWidth);
			const std::uint32_t registerValue = readRegister(reg, operandWidth);
			writeRegister(0, operandWidth, registerValue);
			writeRegister(reg, operandWidth, accumulatorValue);
			return;
		}

		if (opcode == 0x88 || opcode == 0x89 || opcode == 0x8A || opcode == 0x8B)
		{
			const std::uint32_t width = (opcode == 0x88 || opcode == 0x8A) ? 1u : operandWidth;
			ModRMDecode decoded = decodeStreamModRM();
			if (opcode == 0x88 || opcode == 0x89) writeRm(decoded, width, readRegister(decoded.reg, width));
			else writeRegister(decoded.reg, width, readRm(decoded, width));
			return;
		}

		if (opcode == 0x8C || opcode == 0x8E)
		{
			ModRMDecode decoded = decodeStreamModRM();
			if (decoded.reg > 5) throw std::runtime_error("Invalid segment register in MOV instruction.");
			const SegmentRegisterId id = static_cast<SegmentRegisterId>(decoded.reg);
			if (opcode == 0x8C)
			{
				writeRm(decoded, 2, segment(id).selector());
			}
			else
			{
				if (id == SegmentRegisterId::Cs) throw std::runtime_error("MOV cannot load CS.");
				const std::uint16_t selector = static_cast<std::uint16_t>(readRm(decoded, 2));
				if ((controlRegister(0) & 1u) != 0) loadSegmentSelector(memory, id, selector);
				else loadRealModeSegment(id, selector);
			}
			return;
		}

		if (opcode == 0x8D)
		{
			ModRMDecode decoded = decodeStreamModRM();
			if (decoded.registerOperand) throw std::runtime_error("LEA requires a memory addressing form.");
			writeRegister(decoded.reg, operandWidth, decoded.effectiveOffset);
			return;
		}
		if (opcode == 0x9A)
		{
			const std::uint32_t offset = operandWidth == 2 ? fetch16() : fetch32();
			const std::uint16_t selector = fetch16();
			push(segment(SegmentRegisterId::Cs).selector(), operandWidth);
			push(eip_, operandWidth);
			if ((controlRegister(0) & 1u) != 0) farJump(memory, selector, offset);
			else
			{
				loadRealModeSegment(SegmentRegisterId::Cs, selector);
				eip_ = static_cast<std::uint16_t>(offset);
			}
			return;
		}
		if (opcode == 0xCB || opcode == 0xCA)
		{
			const std::uint16_t stackAdjust = opcode == 0xCA ? fetch16() : 0;
			const std::uint32_t offset = pop(operandWidth);
			const std::uint16_t selector = static_cast<std::uint16_t>(pop(operandWidth));
			if ((controlRegister(0) & 1u) != 0) farJump(memory, selector, offset);
			else
			{
				loadRealModeSegment(SegmentRegisterId::Cs, selector);
				eip_ = static_cast<std::uint16_t>(offset);
			}
			if (stackAdjust != 0) setStackOffset(stackOffset() + stackAdjust);
			return;
		}
		if (opcode == 0xEA)
		{
			const std::uint32_t offset = operandWidth == 2 ? fetch16() : fetch32();
			const std::uint16_t selector = fetch16();
			if ((controlRegister(0) & 1u) != 0) farJump(memory, selector, offset);
			else
			{
				loadRealModeSegment(SegmentRegisterId::Cs, selector);
				eip_ = static_cast<std::uint16_t>(offset);
			}
			return;
		}

		if (opcode == 0x86 || opcode == 0x87)
		{
			const std::uint32_t width = opcode == 0x86 ? 1u : operandWidth;
			ModRMDecode decoded = decodeStreamModRM();
			const std::uint32_t rmValue = readRm(decoded, width);
			const std::uint32_t regValue = readRegister(decoded.reg, width);
			writeRm(decoded, width, regValue);
			writeRegister(decoded.reg, width, rmValue);
			return;
		}

		if (opcode == 0x84 || opcode == 0x85)
		{
			const std::uint32_t width = opcode == 0x84 ? 1u : operandWidth;
			ModRMDecode decoded = decodeStreamModRM();
			static_cast<void>(executeAlu(AluOperation::And, readRm(decoded, width), readRegister(decoded.reg, width), width));
			return;
		}

		if (opcode == 0xC6 || opcode == 0xC7)
		{
			const std::uint32_t width = opcode == 0xC6 ? 1u : operandWidth;
			ModRMDecode decoded = decodeStreamModRM();
			if (decoded.reg != 0) throw std::runtime_error("Invalid MOV immediate group operation.");
			writeRm(decoded, width, readImmediate(width));
			return;
		}

		if (opcode == 0xA0 || opcode == 0xA1 || opcode == 0xA2 || opcode == 0xA3)
		{
			const std::uint32_t offset = sizes.address32 ? fetch32() : fetch16();
			const std::uint32_t width = (opcode == 0xA0 || opcode == 0xA2) ? 1u : operandWidth;
			const SegmentRegisterId dataSegment = segmentOverride.value_or(SegmentRegisterId::Ds);
			if (opcode == 0xA0 || opcode == 0xA1) writeRegister(0, width, readMemory(dataSegment, offset, width));
			else writeMemory(dataSegment, offset, width, readRegister(0, width));
			return;
		}

		if (opcode == 0xA8 || opcode == 0xA9)
		{
			const std::uint32_t width = opcode == 0xA8 ? 1u : operandWidth;
			static_cast<void>(executeAlu(AluOperation::And, readRegister(0, width), readImmediate(width), width));
			return;
		}

		if (opcode == 0x68 || opcode == 0x6A)
		{
			const std::uint32_t immediate = opcode == 0x68 ? readImmediate(operandWidth) : static_cast<std::uint32_t>(signExtend8(fetch8()));
			push(immediate, operandWidth);
			return;
		}

		if (opcode == 0x8F)
		{
			ModRMDecode decoded = decodeStreamModRM();
			if (decoded.reg != 0) throw std::runtime_error("Invalid POP r/m group operation.");
			writeRm(decoded, operandWidth, pop(operandWidth));
			return;
		}

		if (opcode == 0xFE || opcode == 0xFF)
		{
			const std::uint32_t width = opcode == 0xFE ? 1u : operandWidth;
			ModRMDecode decoded = decodeStreamModRM();
			const std::uint32_t value = readRm(decoded, width);
			if (decoded.reg == 0 || decoded.reg == 1)
			{
				const std::uint32_t carry = flag(CarryFlag) ? 1u : 0u;
				const std::uint32_t result = executeAlu(decoded.reg == 0 ? AluOperation::Add : AluOperation::Sub, value, 1, width);
				setFlag(CarryFlag, carry != 0);
				writeRm(decoded, width, result);
				return;
			}
			if (opcode == 0xFF && decoded.reg == 2)
			{
				push(eip_, operandWidth);
				eip_ = operandWidth == 2 ? static_cast<std::uint16_t>(value) : value;
				return;
			}
			if (opcode == 0xFF && decoded.reg == 4)
			{
				eip_ = operandWidth == 2 ? static_cast<std::uint16_t>(value) : value;
				return;
			}
			if (opcode == 0xFF && decoded.reg == 6)
			{
				push(value, operandWidth);
				return;
			}
			throw std::runtime_error("Unsupported FE/FF group operation.");
		}

		if (opcode == 0xF6 || opcode == 0xF7)
		{
			const std::uint32_t width = opcode == 0xF6 ? 1u : operandWidth;
			ModRMDecode decoded = decodeStreamModRM();
			const std::uint32_t value = readRm(decoded, width);
			if (decoded.reg == 0)
			{
				static_cast<void>(executeAlu(AluOperation::And, value, readImmediate(width), width));
				return;
			}
			if (decoded.reg == 2)
			{
				writeRm(decoded, width, (~value) & widthMask(width));
				return;
			}
			if (decoded.reg == 3)
			{
				writeRm(decoded, width, executeAlu(AluOperation::Sub, 0, value, width));
				return;
			}
			throw std::runtime_error("Unsupported F6/F7 group operation.");
		}

		if (opcode == 0xE8 || opcode == 0xE9)
		{
			const std::int64_t displacement = operandWidth == 2 ? signExtend16(fetch16()) : signExtend32(fetch32());
			if (opcode == 0xE8) push(eip_, operandWidth);
			setRelative(displacement, operandWidth == 4);
			return;
		}
		if (opcode == 0xEB)
		{
			setRelative(signExtend8(fetch8()), code32);
			return;
		}
		if (opcode >= 0xE0 && opcode <= 0xE3)
		{
			const std::int32_t displacement = signExtend8(fetch8());
			const bool count32 = sizes.address32;
			std::uint32_t count = count32 ? read32(Gpr32::Ecx) : read16(Gpr32::Ecx);
			bool take = false;
			if (opcode == 0xE3)
			{
				take = count == 0;
			}
			else
			{
				count = (count - 1) & (count32 ? 0xFFFFFFFFu : 0xFFFFu);
				if (count32) write32(Gpr32::Ecx, count);
				else write16(Gpr32::Ecx, static_cast<std::uint16_t>(count));
				take = count != 0;
				if (opcode == 0xE0) take = take && !flag(ZeroFlag);
				if (opcode == 0xE1) take = take && flag(ZeroFlag);
			}
			if (take) setRelative(displacement, code32);
			return;
		}

		if (opcode == 0xC3 || opcode == 0xC2)
		{
			const std::uint16_t stackAdjust = opcode == 0xC2 ? fetch16() : 0;
			eip_ = operandWidth == 2 ? static_cast<std::uint16_t>(pop(operandWidth)) : pop(operandWidth);
			if (stackAdjust != 0) setStackOffset(stackOffset() + stackAdjust);
			return;
		}

		if (opcode == 0xC9)
		{
			setStackOffset(readRegister(static_cast<std::uint8_t>(Gpr32::Ebp), operandWidth));
			writeRegister(static_cast<std::uint8_t>(Gpr32::Ebp), operandWidth, pop(operandWidth));
			return;
		}

		if (opcode == 0x9C)
		{
			push(eflags_, operandWidth);
			return;
		}
		if (opcode == 0x9D)
		{
			const std::uint32_t flags = pop(operandWidth);
			if (operandWidth == 2) eflags_ = (eflags_ & 0xFFFF0000u) | (flags & 0xFFFFu) | 0x2u;
			else eflags_ = flags | 0x2u;
			return;
		}

		if (opcode == 0x06 || opcode == 0x0E || opcode == 0x16 || opcode == 0x1E)
		{
			const SegmentRegisterId id = opcode == 0x06 ? SegmentRegisterId::Es : opcode == 0x0E ? SegmentRegisterId::Cs : opcode == 0x16 ? SegmentRegisterId::Ss : SegmentRegisterId::Ds;
			push(segment(id).selector(), 2);
			return;
		}
		if (opcode == 0x07 || opcode == 0x17 || opcode == 0x1F)
		{
			const SegmentRegisterId id = opcode == 0x07 ? SegmentRegisterId::Es : opcode == 0x17 ? SegmentRegisterId::Ss : SegmentRegisterId::Ds;
			loadRealModeSegment(id, static_cast<std::uint16_t>(pop(2)));
			return;
		}

		if (opcode == 0x98)
		{
			if (operandWidth == 2)
			{
				const std::int32_t value = signExtend8(read8(Gpr8::Al));
				write16(Gpr32::Eax, static_cast<std::uint16_t>(value));
			}
			else
			{
				const std::int32_t value = signExtend16(read16(Gpr32::Eax));
				write32(Gpr32::Eax, static_cast<std::uint32_t>(value));
			}
			return;
		}
		if (opcode == 0x99)
		{
			const std::uint32_t sign = operandWidth == 2 ? 0x8000u : 0x80000000u;
			const std::uint32_t value = readRegister(0, operandWidth);
			const std::uint32_t extension = (value & sign) != 0 ? widthMask(operandWidth) : 0;
			writeRegister(2, operandWidth, extension);
			return;
		}

		if (opcode == 0xF8 || opcode == 0xF9 || opcode == 0xF5 || opcode == 0xFA || opcode == 0xFB || opcode == 0xFC || opcode == 0xFD)
		{
			if (opcode == 0xF8) setFlag(CarryFlag, false);
			else if (opcode == 0xF9) setFlag(CarryFlag, true);
			else if (opcode == 0xF5) setFlag(CarryFlag, !flag(CarryFlag));
			else if (opcode == 0xFA) setFlag(InterruptFlag, false);
			else if (opcode == 0xFB) setFlag(InterruptFlag, true);
			else if (opcode == 0xFC) setFlag(DirectionFlag, false);
			else setFlag(DirectionFlag, true);
			return;
		}

		if (opcode == 0xCD)
		{
			services.handleInterrupt(fetch8(), *this, memory);
			return;
		}
		if (opcode == 0xCF)
		{
			const std::uint32_t newIp = pop(2);
			const std::uint16_t newCs = static_cast<std::uint16_t>(pop(2));
			const std::uint32_t newFlags = pop(2);
			loadRealModeSegment(SegmentRegisterId::Cs, newCs);
			eip_ = static_cast<std::uint16_t>(newIp);
			eflags_ = (eflags_ & 0xFFFF0000u) | (newFlags & 0xFFFFu) | 0x2u;
			return;
		}
		if (opcode == 0xF4)
		{
			halted_ = true;
			return;
		}
		if (opcode == 0x90)
		{
			return;
		}

		throw std::runtime_error("Unsupported real-mode instruction opcode.");
	}
}
