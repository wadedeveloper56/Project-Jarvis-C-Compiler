#pragma once

#include <cstdint>

namespace emulatorlib
{
	enum class SegmentOperation
	{
		Read,
		Write,
		Execute
	};

	class SegmentRegister
	{
	public:
		void loadRealMode(std::uint16_t selector) noexcept;
		void loadDescriptor(std::uint16_t selector, std::uint32_t base, std::uint32_t limit, bool is32Bit, std::uint8_t access) noexcept;

		std::uint16_t selector() const noexcept;
		std::uint32_t base() const noexcept;
		std::uint32_t limit() const noexcept;
		bool is_32bit() const noexcept;
		std::uint8_t access() const noexcept;

		std::uint32_t translate(std::uint32_t offset, std::uint32_t width = 1, SegmentOperation operation = SegmentOperation::Read) const;

	private:
		void validateAccess(SegmentOperation operation) const;

		std::uint16_t selector_ = 0;
		std::uint32_t base_ = 0;
		std::uint32_t limit_ = 0xFFFF;
		bool is32Bit_ = false;
		std::uint8_t access_ = 0x93;
	};
}
