#include "pch.h"
#include <jwlink2/parse/CoffArchive.h>

#include <jwlink2/io/ByteStream.h>

#include <algorithm>
#include <array>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <system_error>
#include <vector>

namespace jwlink2::parse
{
	namespace
	{
		constexpr std::array<std::byte, 8> archive_signature{
			std::byte{'!'}, std::byte{'<'}, std::byte{'a'}, std::byte{'r'},
			std::byte{'c'}, std::byte{'h'}, std::byte{'>'}, std::byte{'\n'}};
		constexpr std::uint64_t archive_member_header_size = 60;
		constexpr std::uint16_t coff_import_signature2 = 0xFFFF;
		constexpr std::uint16_t coff_machine_i386 = 0x014C;
		constexpr std::uint16_t coff_machine_amd64 = 0x8664;

		struct PendingSymbol
		{
			std::string name;
			std::uint64_t member_offset = 0;
		};

		void report_error(DiagnosticEngine& diagnostics, DiagCode code, std::string message, std::string_view library)
		{
			diagnostics.report({Severity::Error, code, std::move(message), std::nullopt, std::string(library), std::nullopt});
		}

		std::string trim_field(std::span<const std::byte> field)
		{
			std::size_t length = field.size();
			while (length > 0 && (field[length - 1] == std::byte{' '} || field[length - 1] == std::byte{0})) --length;
			return std::string(reinterpret_cast<const char*>(field.data()), length);
		}

		std::optional<std::uint64_t> parse_decimal(std::string_view value)
		{
			std::uint64_t result = 0;
			const auto parsed = std::from_chars(value.data(), value.data() + value.size(), result, 10);
			if (value.empty() || parsed.ec != std::errc{} || parsed.ptr != value.data() + value.size()) return std::nullopt;
			return result;
		}

		bool read_be32(io::ByteReader& reader, std::uint32_t& value)
		{
			return reader.read_u32_be(value);
		}

		bool read_le32(io::ByteReader& reader, std::uint32_t& value)
		{
			return reader.read_u32_le(value);
		}

		bool read_c_string(std::span<const std::byte> data, std::uint64_t& offset, std::string& value)
		{
			if (offset >= data.size()) return false;
			const auto start = static_cast<std::size_t>(offset);
			std::size_t end = start;
			while (end < data.size() && data[end] != std::byte{0}) ++end;
			if (end == data.size()) return false;
			value.assign(reinterpret_cast<const char*>(data.data() + start), end - start);
			offset = static_cast<std::uint64_t>(end) + 1;
			return true;
		}

		bool decode_short_import(std::span<const std::byte> data, CoffShortImport& result)
		{
			if (data.size() < 20) return false;
			io::ByteReader reader(data);
			std::uint16_t sig1 = 0, sig2 = 0, version = 0, machine = 0;
			std::uint32_t timestamp = 0, data_size = 0;
			std::uint16_t ordinal_or_hint = 0, type_name = 0;
			if (!reader.read_u16_le(sig1) || !reader.read_u16_le(sig2) || !reader.read_u16_le(version) ||
				!reader.read_u16_le(machine) || !reader.read_u32_le(timestamp) || !reader.read_u32_le(data_size) ||
				!reader.read_u16_le(ordinal_or_hint) || !reader.read_u16_le(type_name)) return false;
			(void)version;
			if (sig1 != 0 || sig2 != coff_import_signature2 || data_size != data.size() - 20 ||
				(machine != coff_machine_i386 && machine != coff_machine_amd64)) return false;

			const std::uint8_t raw_import_type = static_cast<std::uint8_t>(type_name & 0x3U);
			const std::uint8_t raw_name_type = static_cast<std::uint8_t>((type_name >> 2) & 0x7U);
			const auto strings = data.subspan(20);
			std::uint64_t string_offset = 0;
			if (!read_c_string(strings, string_offset, result.import_name) ||
				!read_c_string(strings, string_offset, result.dll_name)) return false;
			if (raw_name_type == static_cast<std::uint8_t>(CoffImportNameType::ExportAs))
			{
				std::string export_as;
				if (!read_c_string(strings, string_offset, export_as)) return false;
				result.export_as_name = std::move(export_as);
			}
			if (string_offset != strings.size()) return false;
			result.machine = machine;
			result.timestamp = timestamp;
			result.ordinal_or_hint = ordinal_or_hint;
			result.import_type = static_cast<CoffImportType>(raw_import_type);
			result.name_type = static_cast<CoffImportNameType>(raw_name_type);
			return true;
		}

		bool decode_first_linker_member(
			std::span<const std::byte> data,
			std::vector<PendingSymbol>& symbols)
		{
			io::ByteReader reader(data);
			std::uint32_t count = 0;
			if (!read_be32(reader, count)) return false;
			const std::uint64_t offset_bytes = static_cast<std::uint64_t>(count) * 4;
			if (offset_bytes > reader.remaining()) return false;
			std::vector<std::uint32_t> offsets(count);
			for (auto& offset : offsets) if (!read_be32(reader, offset)) return false;
			std::uint64_t names_offset = reader.position();
			for (std::uint32_t i = 0; i < count; ++i)
			{
				std::string name;
				if (!read_c_string(data, names_offset, name)) return false;
				symbols.push_back({std::move(name), offsets[i]});
			}
			return names_offset == data.size();
		}

		bool decode_second_linker_member(
			std::span<const std::byte> data,
			std::vector<PendingSymbol>& symbols,
			std::vector<std::uint32_t>& indexed_offsets)
		{
			io::ByteReader reader(data);
			std::uint32_t member_count = 0;
			if (!read_le32(reader, member_count)) return false;
			const std::uint64_t member_offset_bytes = static_cast<std::uint64_t>(member_count) * 4;
			if (member_offset_bytes > reader.remaining()) return false;
			indexed_offsets.resize(member_count);
			for (auto& offset : indexed_offsets) if (!read_le32(reader, offset)) return false;

			std::uint32_t symbol_count = 0;
			if (!read_le32(reader, symbol_count)) return false;
			const std::uint64_t index_bytes = static_cast<std::uint64_t>(symbol_count) * 2;
			if (index_bytes > reader.remaining()) return false;
			std::vector<std::uint16_t> indexes(symbol_count);
			for (auto& index : indexes) if (!reader.read_u16_le(index)) return false;

			std::uint64_t names_offset = reader.position();
			for (std::uint32_t i = 0; i < symbol_count; ++i)
			{
				std::string name;
				if (!read_c_string(data, names_offset, name) || indexes[i] == 0 || indexes[i] > indexed_offsets.size()) return false;
				symbols.push_back({std::move(name), indexed_offsets[indexes[i] - 1]});
			}
			return names_offset == data.size();
		}
	}

	std::optional<CoffArchive> parse_coff_archive(
		std::span<const std::byte> bytes,
		std::string_view library_name,
		DiagnosticEngine& diagnostics)
	{
		if (bytes.size() < archive_signature.size() || !std::equal(archive_signature.begin(), archive_signature.end(), bytes.begin()))
		{
			report_error(diagnostics, DiagCode::JWL2001, "unrecognized COFF archive magic header", library_name);
			return std::nullopt;
		}

		CoffArchive archive;
		archive.library_name = std::string(library_name);
		std::vector<PendingSymbol> pending_symbols;
		std::vector<std::uint32_t> second_member_offsets;
		std::vector<std::uint64_t> ordinary_member_offsets;
		std::string long_name_table;
		std::uint64_t position = archive_signature.size();
		std::uint32_t linker_member_count = 0;

		while (position < bytes.size())
		{
			if (bytes.size() - position < archive_member_header_size)
			{
				report_error(diagnostics, DiagCode::JWL2005, "truncated COFF archive member header", library_name);
				return std::nullopt;
			}
			const auto header_span = bytes.subspan(static_cast<std::size_t>(position), static_cast<std::size_t>(archive_member_header_size));
			const auto name_text = trim_field(header_span.first(16));
			const auto size_text = trim_field(header_span.subspan(48, 10));
			if (header_span[58] != std::byte{'`'} || header_span[59] != std::byte{'\n'})
			{
				report_error(diagnostics, DiagCode::JWL2005, "invalid COFF archive member trailer", library_name);
				return std::nullopt;
			}
			const auto member_size = parse_decimal(size_text);
			if (!member_size)
			{
				report_error(diagnostics, DiagCode::JWL2005, "invalid COFF archive member size", library_name);
				return std::nullopt;
			}
			const std::uint64_t data_offset = position + archive_member_header_size;
			if (data_offset > bytes.size() || *member_size > bytes.size() - data_offset)
			{
				report_error(diagnostics, DiagCode::JWL2002, "truncated COFF archive member data", library_name);
				return std::nullopt;
			}
			const auto member_data = bytes.subspan(static_cast<std::size_t>(data_offset), static_cast<std::size_t>(*member_size));

			if (name_text == "/" || name_text == "/SYM64/")
			{
				if (linker_member_count >= 2)
				{
					report_error(diagnostics, DiagCode::JWL2005, "duplicate COFF archive linker member", library_name);
					return std::nullopt;
				}
				if (name_text == "/SYM64/")
				{
					report_error(diagnostics, DiagCode::JWL2005, "64-bit COFF archive linker member is unsupported", library_name);
					return std::nullopt;
				}
				bool valid = false;
				if (linker_member_count == 0)
				{
					valid = decode_first_linker_member(member_data, pending_symbols);
				}
				else
				{
					valid = decode_second_linker_member(member_data, pending_symbols, second_member_offsets);
				}
				if (!valid)
				{
					report_error(diagnostics, DiagCode::JWL2005, "malformed COFF archive linker member", library_name);
					return std::nullopt;
				}
				++linker_member_count;
				CoffArchiveMember member;
				member.name = name_text;
				member.header_offset = position;
				member.kind = CoffArchiveMemberKind::LinkerMember;
				member.bytes.assign(member_data.begin(), member_data.end());
				archive.members.push_back(std::move(member));
			}
			else if (name_text == "//")
			{
				if (!long_name_table.empty())
				{
					report_error(diagnostics, DiagCode::JWL2005, "duplicate COFF archive long-name table", library_name);
					return std::nullopt;
				}
				long_name_table.assign(reinterpret_cast<const char*>(member_data.data()), member_data.size());
				CoffArchiveMember member;
				member.name = name_text;
				member.header_offset = position;
				member.kind = CoffArchiveMemberKind::LongNameTable;
				member.bytes.assign(member_data.begin(), member_data.end());
				archive.members.push_back(std::move(member));
			}
			else
			{
				std::string member_name;
				if (!name_text.empty() && name_text.front() == '/' && name_text.size() > 1 && name_text[1] >= '0' && name_text[1] <= '9')
				{
					const auto long_offset = parse_decimal(std::string_view(name_text).substr(1));
					if (!long_offset || *long_offset >= long_name_table.size())
					{
						report_error(diagnostics, DiagCode::JWL2005, "invalid COFF archive long-name offset", library_name);
						return std::nullopt;
					}
					const std::size_t start = static_cast<std::size_t>(*long_offset);
					std::size_t end = start;
					while (end < long_name_table.size() && long_name_table[end] != '\n' && long_name_table[end] != '\0') ++end;
					if (end == long_name_table.size())
					{
						report_error(diagnostics, DiagCode::JWL2005, "unterminated COFF archive long name", library_name);
						return std::nullopt;
					}
					member_name.assign(long_name_table.data() + start, end - start);
					if (!member_name.empty() && member_name.back() == '/') member_name.pop_back();
				}
				else
				{
					member_name = name_text;
					if (!member_name.empty() && member_name.back() == '/') member_name.pop_back();
				}

				CoffArchiveMember member;
				member.name = std::move(member_name);
				member.header_offset = position;
				member.bytes.assign(member_data.begin(), member_data.end());
				if (member_data.size() >= 4 && member_data[0] == std::byte{0} && member_data[1] == std::byte{0} &&
					member_data[2] == std::byte{0xFF} && member_data[3] == std::byte{0xFF})
				{
					CoffShortImport short_import;
					if (!decode_short_import(member_data, short_import))
					{
						report_error(diagnostics, DiagCode::JWL2005, "malformed COFF short-import object", library_name);
						return std::nullopt;
					}
					member.kind = CoffArchiveMemberKind::ShortImport;
					member.short_import = std::move(short_import);
				}
				else
				{
					member.kind = CoffArchiveMemberKind::Object;
				}
				ordinary_member_offsets.push_back(position);
				archive.members.push_back(std::move(member));
			}

			const std::uint64_t member_end = data_offset + *member_size;
			const std::uint64_t padding = *member_size & 1U;
			if (padding != 0 && member_end >= bytes.size())
			{
				report_error(diagnostics, DiagCode::JWL2002, "missing COFF archive alignment byte", library_name);
				return std::nullopt;
			}
			position = member_end + padding;
		}

		for (const auto& pending : pending_symbols)
		{
			if (!std::binary_search(ordinary_member_offsets.begin(), ordinary_member_offsets.end(), pending.member_offset))
			{
				report_error(diagnostics, DiagCode::JWL2005, "COFF archive symbol references an invalid member offset", library_name);
				return std::nullopt;
			}
			archive.symbols.push_back({pending.name, pending.member_offset});
		}
		if (!second_member_offsets.empty())
		{
			for (const auto offset : second_member_offsets)
			{
				if (!std::binary_search(ordinary_member_offsets.begin(), ordinary_member_offsets.end(), offset))
				{
					report_error(diagnostics, DiagCode::JWL2005, "COFF second linker member references an invalid offset", library_name);
					return std::nullopt;
				}
			}
		}
		return archive;
	}
}
