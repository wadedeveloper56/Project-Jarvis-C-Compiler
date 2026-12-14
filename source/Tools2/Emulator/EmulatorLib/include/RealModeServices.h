#pragma once

#include <cstdint>
#include <cstddef>
#include <deque>
#include <string>
#include <vector>

namespace emulatorlib
{
	class CPU386;
	class MemoryBus;

	struct KeyStroke
	{
		std::uint8_t ascii;
		std::uint8_t scanCode;
	};

	class RealModeServices
	{
	public:
		void queueKey(std::uint8_t ascii, std::uint8_t scanCode);
		void handleInterrupt(std::uint8_t vector, CPU386& cpu, MemoryBus& memory);

		const std::string& consoleOutput() const noexcept;
		void clearConsoleOutput() noexcept;
		bool terminated() const noexcept;
		std::uint8_t exitCode() const noexcept;
		std::uint8_t videoMode() const noexcept;
		std::size_t activeDpmiAllocationCount() const noexcept;

	private:
		KeyStroke readKey();
		void writeConsole(std::uint8_t value);
		void setZeroFlag(CPU386& cpu, bool enabled) const noexcept;
		void setCarryFlag(CPU386& cpu, bool enabled) const noexcept;
		void handleDpmiInterrupt(CPU386& cpu, MemoryBus& memory);
		void handleDpmiSelectorServices(CPU386& cpu);

		std::deque<KeyStroke> keyboard_;
		std::string consoleOutput_;
		bool terminated_ = false;
		std::uint8_t exitCode_ = 0;
		std::uint8_t videoMode_ = 3;
		std::uint16_t nextDosSegment_ = 0x2000;
		std::uint32_t nextLinearAddress_ = 0x00100000;
		std::uint16_t nextAllocationHandle_ = 1;
		struct DpmiAllocation
		{
			std::uint16_t handle;
			std::uint32_t address;
			std::uint32_t size;
			bool dosBlock;
		};
		std::vector<DpmiAllocation> dpmiAllocations_;
	};
}
