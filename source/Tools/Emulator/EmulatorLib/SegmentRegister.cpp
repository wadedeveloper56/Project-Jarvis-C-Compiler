#include "pch.h"
#include "SegmentRegister.h"

#include <limits>
#include <stdexcept>

namespace emulatorlib
{
	void SegmentRegister::loadRealMode(std::uint16_t selector) noexcept
	{
		selector_ = selector;
		base_ = static_cast<std::uint32_t>(selector) << 4;
		limit_ = 0xFFFF;
		is32Bit_ = false;
		access_ = 0x93;
	}

	void SegmentRegister::loadDescriptor(std::uint16_t selector, std::uint32_t base, std::uint32_t limit, bool is32Bit, std::uint8_t access) noexcept
	{
		selector_ = selector;
		base_ = base;
		limit_ = limit;
		is32Bit_ = is32Bit;
		access_ = access;
	}

	std::uint16_t SegmentRegister::selector() const noexcept
	{
		return selector_;
	}

	std::uint32_t SegmentRegister::base() const noexcept
	{
		return base_;
	}

	std::uint32_t SegmentRegister::limit() const noexcept
	{
		return limit_;
	}

	bool SegmentRegister::is_32bit() const noexcept
	{
		return is32Bit_;
	}

	std::uint8_t SegmentRegister::access() const noexcept
	{
		return access_;
	}

	std::uint32_t SegmentRegister::translate(std::uint32_t offset, std::uint32_t width, SegmentOperation operation) const
	{
		if (width == 0)
		{
			throw std::invalid_argument("Segment access width must be non-zero.");
		}

		validateAccess(operation);

		const std::uint64_t lastOffset = static_cast<std::uint64_t>(offset) + width - 1;
		if (lastOffset > limit_)
		{
			throw std::out_of_range("Segment access exceeds the cached segment limit.");
		}

		const std::uint64_t linearAddress = static_cast<std::uint64_t>(base_) + offset;
		const std::uint64_t lastLinearAddress = static_cast<std::uint64_t>(base_) + lastOffset;
		if (lastLinearAddress > std::numeric_limits<std::uint32_t>::max())
		{
			throw std::out_of_range("Segment translation exceeds the 32-bit linear address space.");
		}

		return static_cast<std::uint32_t>(linearAddress);
	}

	void SegmentRegister::validateAccess(SegmentOperation operation) const
	{
		constexpr std::uint8_t Present = 0x80;
		constexpr std::uint8_t Descriptor = 0x10;
		constexpr std::uint8_t Executable = 0x08;
		constexpr std::uint8_t ReadableOrWritable = 0x02;

		if ((access_ & Present) == 0 || (access_ & Descriptor) == 0)
		{
			throw std::runtime_error("Segment descriptor is not present or is not a code/data descriptor.");
		}

		const bool isCodeSegment = (access_ & Executable) != 0;
		const bool canReadCodeOrWriteData = (access_ & ReadableOrWritable) != 0;

		if (operation == SegmentOperation::Execute && !isCodeSegment)
		{
			throw std::runtime_error("Execution requires a code segment.");
		}
		if (operation == SegmentOperation::Read && isCodeSegment && !canReadCodeOrWriteData)
		{
			throw std::runtime_error("Code segment is not readable.");
		}
		if (operation == SegmentOperation::Write && (isCodeSegment || !canReadCodeOrWriteData))
		{
			throw std::runtime_error("Segment is not writable.");
		}
	}
}
