#include "pch.h"
#include <jwlink2/emit/ImportLibraries.h>

#include <jwlink2/io/ByteStream.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <limits>
#include <string_view>
#include <unordered_set>
#include <unordered_map>
#include <vector>

namespace jwlink2::emit
{
	namespace
	{
		constexpr std::uint32_t page_size = 512;
		constexpr std::uint32_t dictionary_size = 512;
		constexpr std::size_t dictionary_hash_size = 474;

		void append_record(io::ByteWriter& output, std::uint8_t type, std::span<const std::byte> payload)
		{
			const auto length = static_cast<std::uint16_t>(payload.size() + 1);
			output.write_u8(type);
			output.write_u16_le(length);
			output.write_bytes(payload);
			std::uint32_t sum = type + static_cast<std::uint8_t>(length & 0xFFU) + static_cast<std::uint8_t>(length >> 8);
			for (const auto byte : payload) sum += std::to_integer<std::uint8_t>(byte);
			output.write_u8(static_cast<std::uint8_t>(0U - sum));
		}

		void write_name(io::ByteWriter& writer, std::string_view name)
		{
			writer.write_u8(static_cast<std::uint8_t>(name.size()));
			writer.write_bytes(std::as_bytes(std::span(name.data(), name.size())));
		}
	}

	std::optional<std::vector<std::byte>> generate_omf_import_library(std::span<const OmfImport> imports)
	{
		if (imports.empty()) return std::nullopt;
		for (const auto& import : imports)
			if (import.import_name.empty() || import.module_name.empty() || import.import_name.size() > 255 || import.module_name.size() > 255)
				return std::nullopt;

		io::ByteWriter result;
		io::ByteWriter libhead;
		libhead.write_u8(0);
		libhead.write_u8(0);
		libhead.write_u8(0);
		libhead.write_u16_le(1);
		libhead.write_u8(0);
		if (!libhead.write_padding(page_size - 3 - 1 - 6, std::byte{0})) return std::nullopt;
		append_record(result, 0xF0, libhead.bytes());

		for (std::size_t i = 0; i < imports.size(); ++i)
		{
			io::ByteWriter module;
			io::ByteWriter header;
			const auto module_name = "IMP" + std::to_string(i + 1);
			write_name(header, module_name);
			append_record(module, 0x80, header.bytes());
			io::ByteWriter comment;
			comment.write_u8(0);
			comment.write_u8(0xA0);
			comment.write_u8(1);
			write_name(comment, imports[i].import_name);
			write_name(comment, imports[i].module_name);
			comment.write_u8(0);
			append_record(module, 0x88, comment.bytes());
			io::ByteWriter modend;
			append_record(module, 0x8A, modend.bytes());
			result.write_bytes(module.bytes());
			const auto padding = (page_size - (module.size() % page_size)) % page_size;
			if (!result.write_padding(padding)) return std::nullopt;
		}

		const auto dictionary_offset = result.size();
		if (dictionary_offset > 0xFFFFFFU || dictionary_offset % page_size != 0 || dictionary_offset / page_size > std::numeric_limits<std::uint16_t>::max()) return std::nullopt;
		io::ByteWriter dictionary;
		std::array<std::byte, dictionary_hash_size> hash_table{};
		std::array<std::byte, 37> block_bits{};
		std::unordered_set<std::size_t> occupied;
		for (const auto& import : imports)
		{
			std::uint16_t hash = 0;
			for (const auto ch : import.import_name)
			{
				hash = static_cast<std::uint16_t>((hash >> 1) | (hash << 15));
				hash = static_cast<std::uint16_t>(hash + static_cast<unsigned char>(ch));
			}
			const auto bucket = static_cast<std::size_t>(hash % dictionary_hash_size);
			std::size_t position = bucket;
			while (position < dictionary_hash_size && occupied.contains(position)) ++position;
			if (position == dictionary_hash_size) position = 0;
			while (position < dictionary_hash_size && occupied.contains(position)) ++position;
			if (position >= dictionary_hash_size) return std::nullopt;
			occupied.insert(position);
			hash_table[position] = static_cast<std::byte>(hash & 0xFFU);
			const auto bitmap_index = position / 13;
			block_bits[bitmap_index] |= static_cast<std::byte>(1U << (position % 8));
		}
		dictionary.write_bytes(hash_table);
		dictionary.write_bytes(block_bits);
		dictionary.write_u8(0);
		if (dictionary.size() > dictionary_size) return std::nullopt;
		if (!dictionary.write_padding(dictionary_size - dictionary.size(), std::byte{0})) return std::nullopt;
		result.write_bytes(dictionary.bytes());
		auto bytes = std::move(result).release();
		bytes[3] = static_cast<std::byte>(dictionary_offset & 0xFFU);
		bytes[4] = static_cast<std::byte>((dictionary_offset >> 8) & 0xFFU);
		bytes[5] = static_cast<std::byte>((dictionary_offset >> 16) & 0xFFU);
		std::uint32_t header_sum = 0xF0U + static_cast<std::uint8_t>(bytes[1]) + static_cast<std::uint8_t>(bytes[2]);
		for (std::size_t i = 3; i + 1 < page_size; ++i) header_sum += std::to_integer<std::uint8_t>(bytes[i]);
		bytes[page_size - 1] = static_cast<std::byte>(0U - header_sum);
		return bytes;
	}
}
