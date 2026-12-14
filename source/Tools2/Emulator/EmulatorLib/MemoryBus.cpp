#include "pch.h"
#include "MemoryBus.h"

#include <stdexcept>

namespace emulatorlib
{
	MemoryBus::MemoryBus(std::size_t memorySize, bool a20Enabled)
		: memory_(memorySize),
		  a20Enabled_(a20Enabled)
	{
		if (memorySize == 0)
		{
			throw std::invalid_argument("MemoryBus must have a non-zero size.");
		}
	}

	std::size_t MemoryBus::size() const noexcept
	{
		return memory_.size();
	}

	bool MemoryBus::a20Enabled() const noexcept
	{
		return a20Enabled_;
	}

	void MemoryBus::setA20Enabled(bool enabled) noexcept
	{
		a20Enabled_ = enabled;
	}

	std::uint8_t MemoryBus::read8(std::uint32_t address) const
	{
		return readByte(address);
	}

	std::uint16_t MemoryBus::read16(std::uint32_t address) const
	{
		const std::uint64_t wideAddress = address;
		return static_cast<std::uint16_t>(
			static_cast<std::uint32_t>(readByte(wideAddress)) |
			(static_cast<std::uint32_t>(readByte(wideAddress + 1)) << 8));
	}

	std::uint32_t MemoryBus::read32(std::uint32_t address) const
	{
		const std::uint64_t wideAddress = address;
		return static_cast<std::uint32_t>(readByte(wideAddress)) |
			(static_cast<std::uint32_t>(readByte(wideAddress + 1)) << 8) |
			(static_cast<std::uint32_t>(readByte(wideAddress + 2)) << 16) |
			(static_cast<std::uint32_t>(readByte(wideAddress + 3)) << 24);
	}

	void MemoryBus::write8(std::uint32_t address, std::uint8_t value)
	{
		writeByte(address, value);
	}

	void MemoryBus::write16(std::uint32_t address, std::uint16_t value)
	{
		const std::uint64_t wideAddress = address;
		writeByte(wideAddress, static_cast<std::uint8_t>(value));
		writeByte(wideAddress + 1, static_cast<std::uint8_t>(value >> 8));
	}

	void MemoryBus::write32(std::uint32_t address, std::uint32_t value)
	{
		const std::uint64_t wideAddress = address;
		writeByte(wideAddress, static_cast<std::uint8_t>(value));
		writeByte(wideAddress + 1, static_cast<std::uint8_t>(value >> 8));
		writeByte(wideAddress + 2, static_cast<std::uint8_t>(value >> 16));
		writeByte(wideAddress + 3, static_cast<std::uint8_t>(value >> 24));
	}

	std::size_t MemoryBus::translateAddress(std::uint64_t address) const
	{
		if (!a20Enabled_)
		{
			address &= ~(std::uint64_t{1} << 20);
		}

		if (address >= memory_.size())
		{
			throw std::out_of_range("MemoryBus address is outside physical memory.");
		}

		return static_cast<std::size_t>(address);
	}

	std::uint8_t MemoryBus::readByte(std::uint64_t address) const
	{
		return memory_[translateAddress(address)];
	}

	void MemoryBus::writeByte(std::uint64_t address, std::uint8_t value)
	{
		memory_[translateAddress(address)] = value;
	}
}
