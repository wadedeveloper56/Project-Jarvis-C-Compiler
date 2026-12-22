#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

namespace jwlink2::io
{
	// Calculates the PE OptionalHeader.CheckSum value. The checksum DWORD is
	// treated as zero while summing; nullopt indicates an invalid offset or
	// an image larger than the PE checksum's 32-bit file-length field.
	[[nodiscard]] std::optional<std::uint32_t> compute_pe_checksum(
		std::span<const std::byte> image,
		std::uint64_t checksum_field_offset) noexcept;
}
