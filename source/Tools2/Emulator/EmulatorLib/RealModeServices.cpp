#include "pch.h"
#include "RealModeServices.h"

#include "CPU386.h"
#include "MemoryBus.h"

#include <algorithm>
#include <stdexcept>

namespace emulatorlib
{
	namespace
	{
		constexpr std::uint32_t ZeroFlag = 1u << 6;

		std::uint16_t ax(const CPU386& cpu)
		{
			return cpu.read16(Gpr32::Eax);
		}

		std::uint16_t dx(const CPU386& cpu)
		{
			return cpu.read16(Gpr32::Edx);
		}

		std::uint8_t ah(const CPU386& cpu)
		{
			return cpu.read8(Gpr8::Ah);
		}

		std::uint8_t al(const CPU386& cpu)
		{
			return cpu.read8(Gpr8::Al);
		}

		void setAx(CPU386& cpu, std::uint16_t value)
		{
			cpu.write16(Gpr32::Eax, value);
		}

		void setAl(CPU386& cpu, std::uint8_t value)
		{
			cpu.write8(Gpr8::Al, value);
		}
	}

	void RealModeServices::queueKey(std::uint8_t ascii, std::uint8_t scanCode)
	{
		if (!tryQueueKey(ascii, scanCode)) throw std::runtime_error("Real-mode keyboard queue is full.");
	}

	bool RealModeServices::tryQueueKey(std::uint8_t ascii, std::uint8_t scanCode) noexcept
	{
		if (keyboardCount_ == keyboard_.size()) return false;
		const std::size_t tail = (keyboardHead_ + keyboardCount_) % keyboard_.size();
		keyboard_[tail] = {ascii, scanCode};
		++keyboardCount_;
		return true;
	}

	bool RealModeServices::tryDequeueKey(KeyStroke& key) noexcept
	{
		if (keyboardCount_ == 0) return false;
		key = keyboard_[keyboardHead_];
		keyboardHead_ = (keyboardHead_ + 1) % keyboard_.size();
		--keyboardCount_;
		return true;
	}

	void RealModeServices::handleInterrupt(std::uint8_t vector, CPU386& cpu, MemoryBus& memory)
	{
		if (vector == 0x31)
		{
			handleDpmiInterrupt(cpu, memory);
			return;
		}
		if (vector == 0x10)
		{
			switch (ah(cpu))
			{
			case 0x00:
				videoMode_ = al(cpu);
				return;
			case 0x0E:
				writeConsole(al(cpu));
				return;
			case 0x0F:
				cpu.write8(Gpr8::Ah, 80);
				setAl(cpu, videoMode_);
				cpu.write8(Gpr8::Bh, 0);
				return;
			default:
				throw std::runtime_error("Unsupported INT 10h video service.");
			}

		}

		if (vector == 0x16)
		{
			switch (ah(cpu))
			{
			case 0x00:
			{
				const KeyStroke key = readKey();
				setAx(cpu, static_cast<std::uint16_t>((static_cast<std::uint16_t>(key.scanCode) << 8) | key.ascii));
				setZeroFlag(cpu, false);
				return;
			}
			case 0x01:
				if (keyboardCount_ == 0)
				{
					setZeroFlag(cpu, true);
				}
				else
				{
					const KeyStroke& key = keyboard_[keyboardHead_];
					setAx(cpu, static_cast<std::uint16_t>((static_cast<std::uint16_t>(key.scanCode) << 8) | key.ascii));
					setZeroFlag(cpu, false);
				}
				return;
			default:
				throw std::runtime_error("Unsupported INT 16h keyboard service.");
			}
		}

		if (vector == 0x20)
		{
			terminated_ = true;
			exitCode_ = 0;
			return;
		}

		if (vector == 0x21)
		{
			switch (ah(cpu))
			{
			case 0x00:
				terminated_ = true;
				exitCode_ = 0;
				return;
			case 0x01:
			case 0x08:
			{
				const KeyStroke key = readKey();
				setAl(cpu, key.ascii);
				if (ah(cpu) == 0x01)
				{
					writeConsole(key.ascii);
				}
				return;
			}
			case 0x02:
				writeConsole(cpu.read8(Gpr8::Dl));
				setAl(cpu, cpu.read8(Gpr8::Dl));
				return;
			case 0x09:
			{
				std::uint16_t offset = dx(cpu);
				for (std::uint32_t count = 0; count <= 0xFFFFu; ++count)
				{
					const std::uint32_t address = cpu.segment(SegmentRegisterId::Ds).translate(offset, 1, SegmentOperation::Read);
					const std::uint8_t value = memory.read8(address);
					if (value == '$')
					{
						setAl(cpu, '$');
						return;
					}
					writeConsole(value);
					offset = static_cast<std::uint16_t>(offset + 1);
				}
				throw std::runtime_error("INT 21h/AH=09 string has no '$' terminator within a segment.");
			}
			case 0x4C:
				terminated_ = true;
				exitCode_ = al(cpu);
				return;
			default:
				throw std::runtime_error("Unsupported INT 21h DOS service.");
			}
		}

		throw std::runtime_error("Unsupported real-mode interrupt vector.");
	}

	const std::string& RealModeServices::consoleOutput() const noexcept
	{
		return consoleOutput_;
	}

	void RealModeServices::clearConsoleOutput() noexcept
	{
		consoleOutput_.clear();
	}

	bool RealModeServices::terminated() const noexcept
	{
		return terminated_;
	}

	std::uint8_t RealModeServices::exitCode() const noexcept
	{
		return exitCode_;
	}

	std::uint8_t RealModeServices::videoMode() const noexcept
	{
		return videoMode_;
	}

	std::size_t RealModeServices::activeDpmiAllocationCount() const noexcept
	{
		return dpmiAllocations_.size();
	}

	KeyStroke RealModeServices::readKey()
	{
		if (keyboardCount_ == 0)
		{
			throw KeyboardInputUnavailable();
		}

		const KeyStroke key = keyboard_[keyboardHead_];
		keyboardHead_ = (keyboardHead_ + 1) % keyboard_.size();
		--keyboardCount_;
		return key;
	}

	void RealModeServices::writeConsole(std::uint8_t value)
	{
		consoleOutput_.push_back(static_cast<char>(value));
	}

	void RealModeServices::setZeroFlag(CPU386& cpu, bool enabled) const noexcept
	{
		const std::uint32_t flags = cpu.eflags();
		cpu.setEflags(enabled ? flags | ZeroFlag : flags & ~ZeroFlag);
	}

	void RealModeServices::setCarryFlag(CPU386& cpu, bool enabled) const noexcept
	{
		constexpr std::uint32_t CarryFlag = 1u;
		const std::uint32_t flags = cpu.eflags();
		cpu.setEflags(enabled ? flags | CarryFlag : flags & ~CarryFlag);
	}

	void RealModeServices::handleDpmiInterrupt(CPU386& cpu, MemoryBus& memory)
	{
		const std::uint16_t function = cpu.read16(Gpr32::Eax);
		if ((function >= 0x0000 && function <= 0x0002) || (function >= 0x0007 && function <= 0x0009))
		{
			handleDpmiSelectorServices(cpu);
			return;
		}
		if (function == 0x0100)
		{
			const std::uint32_t paragraphs = cpu.read16(Gpr32::Ebx);
			const std::uint32_t bytes = paragraphs * 16u;
			const std::uint32_t base = static_cast<std::uint32_t>(nextDosSegment_) << 4;
			if (bytes == 0 || static_cast<std::uint64_t>(base) + bytes > memory.size() || static_cast<std::uint32_t>(nextDosSegment_) + paragraphs > 0xA000u)
			{
				cpu.write16(Gpr32::Eax, 0x0008);
				setCarryFlag(cpu, true);
				return;
			}
			const std::uint16_t segment = nextDosSegment_;
			const std::uint32_t nextSegment = static_cast<std::uint32_t>(nextDosSegment_) + paragraphs;
			nextDosSegment_ = static_cast<std::uint16_t>(nextSegment);
			const std::uint16_t selector = cpu.allocateLdtDescriptor();
			cpu.setLdtDescriptor({selector}, {base, bytes - 1u, 0x92, 0});
			dpmiAllocations_.push_back({selector, base, bytes, true});
			cpu.write16(Gpr32::Eax, selector);
			cpu.write16(Gpr32::Edx, segment);
			setCarryFlag(cpu, false);
			return;
		}

		if (function == 0x0101)
		{
			const std::uint16_t selector = cpu.read16(Gpr32::Edx);
			const auto allocation = std::find_if(dpmiAllocations_.begin(), dpmiAllocations_.end(), [selector](const DpmiAllocation& item)
			{
				return item.dosBlock && item.handle == selector;
			});
			if (allocation == dpmiAllocations_.end())
			{
				cpu.write16(Gpr32::Eax, 0x8022);
				setCarryFlag(cpu, true);
				return;
			}
			dpmiAllocations_.erase(allocation);
			cpu.freeLdtDescriptor(selector);
			setCarryFlag(cpu, false);
			return;
		}
		if (function == 0x0102)
		{
			const std::uint16_t segment = cpu.read16(Gpr32::Edx);
			const std::uint16_t paragraphs = cpu.read16(Gpr32::Ecx);
			const auto allocation = std::find_if(dpmiAllocations_.begin(), dpmiAllocations_.end(), [segment](const DpmiAllocation& item)
			{
				return item.dosBlock && (item.address >> 4) == segment;
			});
			const std::uint32_t requestedSize = static_cast<std::uint32_t>(paragraphs) * 16u;
			const std::uint32_t requestedBase = static_cast<std::uint32_t>(segment) << 4;
			if (allocation == dpmiAllocations_.end() || requestedSize == 0 ||
				static_cast<std::uint64_t>(requestedBase) + requestedSize > memory.size())
			{
				cpu.write16(Gpr32::Eax, 0x0008);
				setCarryFlag(cpu, true);
				return;
			}
			allocation->address = requestedBase;
			allocation->size = requestedSize;
			cpu.setLdtDescriptorBase(allocation->handle, requestedBase);
			cpu.setLdtDescriptorLimit(allocation->handle, requestedSize - 1u);
			cpu.write16(Gpr32::Eax, 0);
			setCarryFlag(cpu, false);
			return;
		}

		if (function == 0x0501)
		{
			const std::uint32_t bytes = (static_cast<std::uint32_t>(cpu.read16(Gpr32::Ebx)) << 16) | cpu.read16(Gpr32::Ecx);
			const std::uint32_t base = nextLinearAddress_;
			if (bytes == 0 || static_cast<std::uint64_t>(base) + bytes > memory.size())
			{
				cpu.write16(Gpr32::Eax, 0x8012);
				setCarryFlag(cpu, true);
				return;
			}
			const std::uint16_t handle = nextAllocationHandle_++;
			dpmiAllocations_.push_back({handle, base, bytes, false});
			nextLinearAddress_ = (base + bytes + 0xFFFu) & ~0xFFFu;
			cpu.write16(Gpr32::Ebx, static_cast<std::uint16_t>(base >> 16));
			cpu.write16(Gpr32::Ecx, static_cast<std::uint16_t>(base));
			cpu.write16(Gpr32::Esi, 0);
			cpu.write16(Gpr32::Edi, handle);
			setCarryFlag(cpu, false);
			return;
		}

		if (function == 0x0502)
		{
			const std::uint16_t handle = static_cast<std::uint16_t>((cpu.read16(Gpr32::Esi) << 0) | cpu.read16(Gpr32::Edi));
			const auto allocation = std::find_if(dpmiAllocations_.begin(), dpmiAllocations_.end(), [handle](const DpmiAllocation& item)
			{
				return !item.dosBlock && item.handle == handle;
			});
			if (allocation == dpmiAllocations_.end())
			{
				cpu.write16(Gpr32::Eax, 0x8023);
				setCarryFlag(cpu, true);
				return;
			}
			dpmiAllocations_.erase(allocation);
			setCarryFlag(cpu, false);
			return;
		}

		throw std::runtime_error("Unsupported INT 31h DPMI service.");
	}

	void RealModeServices::handleDpmiSelectorServices(CPU386& cpu)
	{
		const std::uint16_t function = cpu.read16(Gpr32::Eax);
		try
		{
			if (function == 0x0000 || function == 0x0001)
			{
				const std::uint16_t count = function == 0 ? 1 : cpu.read16(Gpr32::Ecx);
				const std::uint16_t selector = cpu.allocateLdtDescriptors(count);
				cpu.write16(Gpr32::Eax, selector);
				setCarryFlag(cpu, false);
				return;
			}
			if (function == 0x0002)
			{
				cpu.freeLdtDescriptor(cpu.read16(Gpr32::Ebx));
				setCarryFlag(cpu, false);
				return;
			}
			if (function == 0x0007)
			{
				cpu.setLdtDescriptorBase(cpu.read16(Gpr32::Ebx), (static_cast<std::uint32_t>(cpu.read16(Gpr32::Ecx)) << 16) | cpu.read16(Gpr32::Edx));
				setCarryFlag(cpu, false);
				return;
			}
			if (function == 0x0008)
			{
				cpu.setLdtDescriptorLimit(cpu.read16(Gpr32::Ebx), (static_cast<std::uint32_t>(cpu.read16(Gpr32::Ecx)) << 16) | cpu.read16(Gpr32::Edx));
				setCarryFlag(cpu, false);
				return;
			}
			if (function == 0x0009)
			{
				cpu.setLdtDescriptorAccess(cpu.read16(Gpr32::Ebx), cpu.read8(Gpr8::Cl), cpu.read8(Gpr8::Ch));
				setCarryFlag(cpu, false);
				return;
			}
		}
		catch (const std::exception&)
		{
			cpu.write16(Gpr32::Eax, 0x8011);
			setCarryFlag(cpu, true);
			return;
		}
	}
}
