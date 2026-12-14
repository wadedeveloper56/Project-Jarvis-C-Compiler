#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace emulatorlib
{
	class MemoryBus
	{
	public:
		static constexpr std::size_t DefaultMemorySize = 16u * 1024u * 1024u;

		explicit MemoryBus(std::size_t memorySize = DefaultMemorySize, bool a20Enabled = false);

		std::size_t size() const noexcept;
		bool a20Enabled() const noexcept;
		void setA20Enabled(bool enabled) noexcept;

		std::uint8_t read8(std::uint32_t address) const;
		std::uint16_t read16(std::uint32_t address) const;
		std::uint32_t read32(std::uint32_t address) const;
		void write8(std::uint32_t address, std::uint8_t value);
		void write16(std::uint32_t address, std::uint16_t value);
		void write32(std::uint32_t address, std::uint32_t value);

	private:
		std::size_t translateAddress(std::uint64_t address) const;
		std::uint8_t readByte(std::uint64_t address) const;
		void writeByte(std::uint64_t address, std::uint8_t value);

		std::vector<std::uint8_t> memory_;
		bool a20Enabled_;
	};
}
