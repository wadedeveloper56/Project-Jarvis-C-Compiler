#include "pch.h"
#include <jwlink2/io/ByteStream.h>

#include <limits>
#include <utility>

namespace jwlink2::io
{
	ByteReader::ByteReader(std::span<const std::byte> bytes) noexcept : bytes_(bytes) {}

	std::uint64_t ByteReader::position() const noexcept { return position_; }
	std::uint64_t ByteReader::size() const noexcept { return static_cast<std::uint64_t>(bytes_.size()); }
	std::uint64_t ByteReader::remaining() const noexcept { return size() - position_; }
	bool ByteReader::at_end() const noexcept { return position_ == size(); }

	bool ByteReader::can_read(std::uint64_t count) const noexcept
	{
		return count <= remaining();
	}

	bool ByteReader::seek(std::uint64_t position) noexcept
	{
		if (position > size()) return false;
		position_ = position;
		return true;
	}

	bool ByteReader::skip(std::uint64_t count) noexcept
	{
		if (!can_read(count)) return false;
		position_ += count;
		return true;
	}

	bool ByteReader::read_bytes(std::span<std::byte> destination) noexcept
	{
		const auto count = static_cast<std::uint64_t>(destination.size());
		if (!can_read(count)) return false;
		for (std::uint64_t i = 0; i < count; ++i)
		{
			destination[static_cast<std::size_t>(i)] = bytes_[static_cast<std::size_t>(position_ + i)];
		}
		position_ += count;
		return true;
	}

	bool ByteReader::read_bytes(std::uint64_t count, std::span<const std::byte>& value) noexcept
	{
		if (!can_read(count) || count > static_cast<std::uint64_t>((std::numeric_limits<std::size_t>::max)())) return false;
		value = bytes_.subspan(static_cast<std::size_t>(position_), static_cast<std::size_t>(count));
		position_ += count;
		return true;
	}

	bool ByteReader::read_u8(std::uint8_t& value) noexcept
	{
		if (!can_read(1)) return false;
		value = std::to_integer<std::uint8_t>(bytes_[static_cast<std::size_t>(position_++)]);
		return true;
	}

	bool ByteReader::read_u16_le(std::uint16_t& value) noexcept
	{
		if (!can_read(2)) return false;
		std::uint8_t b0 = 0, b1 = 0;
		if (!read_u8(b0) || !read_u8(b1)) return false;
		value = static_cast<std::uint16_t>(b0) | static_cast<std::uint16_t>(static_cast<std::uint16_t>(b1) << 8);
		return true;
	}

	bool ByteReader::read_u16_be(std::uint16_t& value) noexcept
	{
		if (!can_read(2)) return false;
		std::uint8_t b0 = 0, b1 = 0;
		if (!read_u8(b0) || !read_u8(b1)) return false;
		value = static_cast<std::uint16_t>(static_cast<std::uint16_t>(b0) << 8) | static_cast<std::uint16_t>(b1);
		return true;
	}

	bool ByteReader::read_u32_le(std::uint32_t& value) noexcept
	{
		if (!can_read(4)) return false;
		std::uint16_t low = 0, high = 0;
		if (!read_u16_le(low) || !read_u16_le(high)) return false;
		value = static_cast<std::uint32_t>(low) | (static_cast<std::uint32_t>(high) << 16);
		return true;
	}

	bool ByteReader::read_u32_be(std::uint32_t& value) noexcept
	{
		if (!can_read(4)) return false;
		std::uint16_t high = 0, low = 0;
		if (!read_u16_be(high) || !read_u16_be(low)) return false;
		value = (static_cast<std::uint32_t>(high) << 16) | static_cast<std::uint32_t>(low);
		return true;
	}

	bool ByteReader::read_u64_le(std::uint64_t& value) noexcept
	{
		if (!can_read(8)) return false;
		std::uint32_t low = 0, high = 0;
		if (!read_u32_le(low) || !read_u32_le(high)) return false;
		value = static_cast<std::uint64_t>(low) | (static_cast<std::uint64_t>(high) << 32);
		return true;
	}

	bool ByteReader::read_u64_be(std::uint64_t& value) noexcept
	{
		if (!can_read(8)) return false;
		std::uint32_t high = 0, low = 0;
		if (!read_u32_be(high) || !read_u32_be(low)) return false;
		value = (static_cast<std::uint64_t>(high) << 32) | static_cast<std::uint64_t>(low);
		return true;
	}

	void ByteWriter::write_integer(std::uint64_t value, std::uint8_t width, bool big_endian)
	{
		for (std::uint8_t i = 0; i < width; ++i)
		{
			const std::uint8_t shift_index = big_endian ? static_cast<std::uint8_t>(width - 1 - i) : i;
			const auto byte = static_cast<std::uint8_t>((value >> (static_cast<unsigned>(shift_index) * 8U)) & 0xFFU);
			bytes_.push_back(static_cast<std::byte>(byte));
		}
	}

	void ByteWriter::write_u8(std::uint8_t value) { write_integer(value, 1, false); }
	void ByteWriter::write_u16_le(std::uint16_t value) { write_integer(value, 2, false); }
	void ByteWriter::write_u16_be(std::uint16_t value) { write_integer(value, 2, true); }
	void ByteWriter::write_u32_le(std::uint32_t value) { write_integer(value, 4, false); }
	void ByteWriter::write_u32_be(std::uint32_t value) { write_integer(value, 4, true); }
	void ByteWriter::write_u64_le(std::uint64_t value) { write_integer(value, 8, false); }
	void ByteWriter::write_u64_be(std::uint64_t value) { write_integer(value, 8, true); }

	void ByteWriter::write_bytes(std::span<const std::byte> bytes)
	{
		bytes_.insert(bytes_.end(), bytes.begin(), bytes.end());
	}

	bool ByteWriter::write_padding(std::uint64_t count, std::byte value)
	{
		const auto available = bytes_.max_size() - bytes_.size();
		if (count > static_cast<std::uint64_t>(available)) return false;
		bytes_.insert(bytes_.end(), static_cast<std::size_t>(count), value);
		return true;
	}

	bool ByteWriter::patch_u16_le(std::uint64_t offset, std::uint16_t value) noexcept
	{
		if (offset > bytes_.size() || bytes_.size() - static_cast<std::size_t>(offset) < 2) return false;
		for (unsigned i = 0; i < 2; ++i) bytes_[static_cast<std::size_t>(offset) + i] = static_cast<std::byte>((value >> (i * 8U)) & 0xFFU);
		return true;
	}

	bool ByteWriter::patch_u32_le(std::uint64_t offset, std::uint32_t value) noexcept
	{
		if (offset > bytes_.size() || bytes_.size() - static_cast<std::size_t>(offset) < 4) return false;
		for (unsigned i = 0; i < 4; ++i) bytes_[static_cast<std::size_t>(offset) + i] = static_cast<std::byte>((value >> (i * 8U)) & 0xFFU);
		return true;
	}

	bool ByteWriter::patch_u64_le(std::uint64_t offset, std::uint64_t value) noexcept
	{
		if (offset > bytes_.size() || bytes_.size() - static_cast<std::size_t>(offset) < 8) return false;
		for (unsigned i = 0; i < 8; ++i) bytes_[static_cast<std::size_t>(offset) + i] = static_cast<std::byte>((value >> (i * 8U)) & 0xFFU);
		return true;
	}

	std::uint64_t ByteWriter::size() const noexcept { return static_cast<std::uint64_t>(bytes_.size()); }
	std::span<const std::byte> ByteWriter::bytes() const noexcept { return bytes_; }
	std::vector<std::byte> ByteWriter::release() && noexcept { return std::move(bytes_); }
}
