#include "pch.h"
#include <jwlink2/emit/CoffImportLibrary.h>

#include <jwlink2/io/ByteStream.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <string>
#include <string_view>
#include <vector>

namespace jwlink2::emit
{
	namespace
	{
		constexpr std::array<std::byte, 8> archive_signature{
			std::byte{'!'}, std::byte{'<'}, std::byte{'a'}, std::byte{'r'},
			std::byte{'c'}, std::byte{'h'}, std::byte{'>'}, std::byte{'\n'}};

		struct IndexedSymbol
		{
			std::string name;
			std::uint32_t member_index = 0;
			std::uint32_t member_offset = 0;
		};

		std::string decimal_field(std::uint64_t value)
		{
			return std::to_string(value);
		}

		bool write_field(io::ByteWriter& writer, std::string_view value, std::size_t width)
		{
			if (value.size() > width) return false;
			writer.write_bytes(std::as_bytes(std::span(value.data(), value.size())));
			return writer.write_padding(width - value.size(), std::byte{' '});
		}

		bool append_member(io::ByteWriter& archive, std::string_view name, std::span<const std::byte> data)
		{
			io::ByteWriter header;
			if (!write_field(header, name, 16) || !write_field(header, "0", 12) ||
				!write_field(header, "0", 6) || !write_field(header, "0", 6) ||
				!write_field(header, "0", 8) || !write_field(header, decimal_field(data.size()), 10)) return false;
			header.write_u8('`');
			header.write_u8('\n');
			if (header.size() != 60) return false;
			archive.write_bytes(header.bytes());
			archive.write_bytes(data);
			if ((data.size() & 1U) != 0) archive.write_u8('\n');
			return true;
		}

		bool valid_import(const CoffImport& import)
		{
			if (import.import_name.empty() || import.dll_name.empty() || import.import_name.find('\0') != std::string::npos ||
				import.dll_name.find('\0') != std::string::npos || (import.machine != 0x014C && import.machine != 0x8664)) return false;
			if (import.name_type == parse::CoffImportNameType::ExportAs)
				return import.export_as_name && !import.export_as_name->empty() && import.export_as_name->find('\0') == std::string::npos;
			return !import.export_as_name;
		}

		void append_c_string(io::ByteWriter& writer, std::string_view value)
		{
			writer.write_bytes(std::as_bytes(std::span(value.data(), value.size())));
			writer.write_u8(0);
		}
	}

	std::optional<std::vector<std::byte>> generate_coff_import_library(std::span<const CoffImport> imports)
	{
		if (imports.empty() || imports.size() > std::numeric_limits<std::uint16_t>::max()) return std::nullopt;
		for (const auto& import : imports) if (!valid_import(import)) return std::nullopt;
		for (std::size_t i = 0; i < imports.size(); ++i)
			for (std::size_t j = i + 1; j < imports.size(); ++j)
				if (imports[i].import_name == imports[j].import_name) return std::nullopt;

		std::vector<std::vector<std::byte>> object_members;
		object_members.reserve(imports.size());
		for (const auto& import : imports)
		{
			io::ByteWriter strings;
			append_c_string(strings, import.import_name);
			append_c_string(strings, import.dll_name);
			if (import.export_as_name) append_c_string(strings, *import.export_as_name);
			if (strings.size() > std::numeric_limits<std::uint32_t>::max()) return std::nullopt;
			io::ByteWriter object;
			object.write_u16_le(0);
			object.write_u16_le(0xFFFF);
			object.write_u16_le(0);
			object.write_u16_le(import.machine);
			object.write_u32_le(import.timestamp);
			object.write_u32_le(static_cast<std::uint32_t>(strings.size()));
			object.write_u16_le(import.hint_or_ordinal);
			const auto type_name = static_cast<std::uint16_t>(
				(static_cast<std::uint16_t>(import.name_type) << 2) | static_cast<std::uint16_t>(import.import_type));
			object.write_u16_le(type_name);
			object.write_bytes(strings.bytes());
			object_members.push_back(std::move(object).release());
		}

		std::vector<std::string> symbol_names;
		symbol_names.reserve(imports.size() * 2);
		for (const auto& import : imports)
		{
			symbol_names.push_back(import.import_name);
			symbol_names.push_back("__imp_" + import.import_name);
		}
		std::uint64_t first_member_size = 4 + symbol_names.size() * 4;
		for (const auto& name : symbol_names) first_member_size += name.size() + 1;
		std::uint64_t second_member_size = 4 + imports.size() * 4 + 4 + symbol_names.size() * 2;
		for (const auto& name : symbol_names) second_member_size += name.size() + 1;
		if (first_member_size > std::numeric_limits<std::uint32_t>::max() || second_member_size > std::numeric_limits<std::uint32_t>::max()) return std::nullopt;
		const auto padded_member_size = [](std::uint64_t size) { return 60 + size + (size & 1U); };
		const std::uint64_t second_member_offset = 8 + padded_member_size(first_member_size);
		std::uint64_t object_offset = second_member_offset + padded_member_size(second_member_size);
		std::vector<std::uint32_t> object_offsets;
		object_offsets.reserve(imports.size());
		for (const auto& object : object_members)
		{
			if (object_offset > std::numeric_limits<std::uint32_t>::max()) return std::nullopt;
			object_offsets.push_back(static_cast<std::uint32_t>(object_offset));
			object_offset += padded_member_size(object.size());
		}
		if (symbol_names.size() > std::numeric_limits<std::uint32_t>::max()) return std::nullopt;

		std::vector<IndexedSymbol> indexed;
		indexed.reserve(symbol_names.size());
		for (std::size_t i = 0; i < imports.size(); ++i)
		{
			indexed.push_back({symbol_names[i * 2], static_cast<std::uint32_t>(i + 1), object_offsets[i]});
			indexed.push_back({symbol_names[i * 2 + 1], static_cast<std::uint32_t>(i + 1), object_offsets[i]});
		}
		std::sort(indexed.begin(), indexed.end(), [](const IndexedSymbol& a, const IndexedSymbol& b) { return a.name < b.name; });

		io::ByteWriter first_member;
		first_member.write_u32_be(static_cast<std::uint32_t>(symbol_names.size()));
		for (const auto& symbol : indexed) first_member.write_u32_be(symbol.member_offset);
		for (const auto& symbol : indexed) append_c_string(first_member, symbol.name);
		if (first_member.size() != first_member_size) return std::nullopt;

		io::ByteWriter second_member;
		second_member.write_u32_le(static_cast<std::uint32_t>(imports.size()));
		for (const auto offset : object_offsets) second_member.write_u32_le(offset);
		second_member.write_u32_le(static_cast<std::uint32_t>(indexed.size()));
		for (const auto& symbol : indexed) second_member.write_u16_le(static_cast<std::uint16_t>(symbol.member_index));
		for (const auto& symbol : indexed) append_c_string(second_member, symbol.name);
		if (second_member.size() != second_member_size) return std::nullopt;

		io::ByteWriter archive;
		archive.write_bytes(archive_signature);
		if (!append_member(archive, "/", first_member.bytes()) || !append_member(archive, "/", second_member.bytes())) return std::nullopt;
		for (std::size_t i = 0; i < object_members.size(); ++i)
			if (!append_member(archive, "i" + std::to_string(i) + ".obj/", object_members[i])) return std::nullopt;
		return std::move(archive).release();
	}
}
