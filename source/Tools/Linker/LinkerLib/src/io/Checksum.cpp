#include "pch.h"
#include <jwlink2/io/Checksum.h>

#include <limits>

namespace jwlink2::io
{
	std::optional<std::uint32_t> compute_pe_checksum(
		std::span<const std::byte> image,
		std::uint64_t checksum_field_offset) noexcept
	{
		constexpr std::uint64_t checksum_field_size = 4;
		const auto image_size = static_cast<std::uint64_t>(image.size());
		if (image_size > (std::numeric_limits<std::uint32_t>::max)() ||
			checksum_field_offset % 2 != 0 ||
			checksum_field_offset > image_size ||
			image_size - checksum_field_offset < checksum_field_size)
		{
			return std::nullopt;
		}

		std::uint64_t sum = 0;
		for (std::uint64_t offset = 0; offset < image_size; offset += 2)
		{
			if (offset == checksum_field_offset || offset == checksum_field_offset + 2)
			{
				continue;
			}

			std::uint16_t word = std::to_integer<std::uint8_t>(image[static_cast<std::size_t>(offset)]);
			if (offset + 1 < image_size)
			{
				word |= static_cast<std::uint16_t>(
					static_cast<std::uint16_t>(std::to_integer<std::uint8_t>(image[static_cast<std::size_t>(offset + 1)])) << 8);
			}
			sum += word;
			sum = (sum & 0xFFFFU) + (sum >> 16);
		}

		sum = (sum & 0xFFFFU) + (sum >> 16);
		sum = (sum & 0xFFFFU) + (sum >> 16);
		sum += image_size;
		return static_cast<std::uint32_t>(sum);
	}
}
