#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace jwlink2::io
{
	class ByteReader
	{
	public:
		explicit ByteReader(std::span<const std::byte> bytes) noexcept;

		[[nodiscard]] std::uint64_t position() const noexcept;
		[[nodiscard]] std::uint64_t size() const noexcept;
		[[nodiscard]] std::uint64_t remaining() const noexcept;
		[[nodiscard]] bool at_end() const noexcept;
		[[nodiscard]] bool seek(std::uint64_t position) noexcept;
		[[nodiscard]] bool skip(std::uint64_t count) noexcept;
		[[nodiscard]] bool read_bytes(std::span<std::byte> destination) noexcept;
		[[nodiscard]] bool read_bytes(std::uint64_t count, std::span<const std::byte>& value) noexcept;

		[[nodiscard]] bool read_u8(std::uint8_t& value) noexcept;
		[[nodiscard]] bool read_u16_le(std::uint16_t& value) noexcept;
		[[nodiscard]] bool read_u16_be(std::uint16_t& value) noexcept;
		[[nodiscard]] bool read_u32_le(std::uint32_t& value) noexcept;
		[[nodiscard]] bool read_u32_be(std::uint32_t& value) noexcept;
		[[nodiscard]] bool read_u64_le(std::uint64_t& value) noexcept;
		[[nodiscard]] bool read_u64_be(std::uint64_t& value) noexcept;

	private:
		[[nodiscard]] bool can_read(std::uint64_t count) const noexcept;
		std::span<const std::byte> bytes_;
		std::uint64_t position_ = 0;
	};

	class ByteWriter
	{
	public:
		void write_u8(std::uint8_t value);
		void write_u16_le(std::uint16_t value);
		void write_u16_be(std::uint16_t value);
		void write_u32_le(std::uint32_t value);
		void write_u32_be(std::uint32_t value);
		void write_u64_le(std::uint64_t value);
		void write_u64_be(std::uint64_t value);
		void write_bytes(std::span<const std::byte> bytes);
		[[nodiscard]] bool write_padding(std::uint64_t count, std::byte value = std::byte{0});
		[[nodiscard]] bool patch_u16_le(std::uint64_t offset, std::uint16_t value) noexcept;
		[[nodiscard]] bool patch_u32_le(std::uint64_t offset, std::uint32_t value) noexcept;
		[[nodiscard]] bool patch_u64_le(std::uint64_t offset, std::uint64_t value) noexcept;
		[[nodiscard]] std::uint64_t size() const noexcept;
		[[nodiscard]] std::span<const std::byte> bytes() const noexcept;
		[[nodiscard]] std::vector<std::byte> release() && noexcept;

	private:
		void write_integer(std::uint64_t value, std::uint8_t width, bool big_endian);
		std::vector<std::byte> bytes_;
	};
}
