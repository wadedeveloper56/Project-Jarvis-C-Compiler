#include "pch.h"
#include <jwlink2/parse/OmfLibrary.h>

#include <jwlink2/io/ByteStream.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace jwlink2::parse
{
	namespace
	{
		constexpr std::uint8_t rec_theadr = 0x80;
		constexpr std::uint8_t rec_modend16 = 0x8A;
		constexpr std::uint8_t rec_modend32 = 0x8B;
		constexpr std::uint8_t rec_coment = 0x88;
		constexpr std::uint8_t omf_library_header = 0xF0;
		constexpr std::uint8_t omf_comment_class_impdef = 0xA0;
		constexpr std::uint64_t dictionary_block_size = 512;

		struct LibraryRecord
		{
			std::uint8_t type = 0;
			std::span<const std::byte> payload;
			std::span<const std::byte> full_bytes;
		};

		void report_error(DiagnosticEngine& diagnostics, DiagCode code, std::string message, std::string_view library)
		{
			diagnostics.report({Severity::Error, code, std::move(message), std::nullopt, std::string(library), std::nullopt});
		}

		bool read_record(io::ByteReader& reader, LibraryRecord& record)
		{
			std::uint8_t type = 0;
			std::uint16_t length = 0;
			if (!reader.read_u8(type) || !reader.read_u16_le(length) || length == 0) return false;
			std::span<const std::byte> record_body;
			if (!reader.read_bytes(length, record_body)) return false;
			std::uint32_t sum = type + static_cast<std::uint8_t>(length & 0xFFU) + static_cast<std::uint8_t>(length >> 8);
			for (const auto byte : record_body) sum += std::to_integer<std::uint8_t>(byte);
			if ((sum & 0xFFU) != 0) return false;
			record.type = type;
			record.payload = record_body.first(record_body.size() - 1);
			return true;
		}

		std::string decode_theadr_name(std::span<const std::byte> payload, bool& valid)
		{
			io::ByteReader reader(payload);
			std::uint8_t length = 0;
			std::span<const std::byte> name;
			valid = reader.read_u8(length) && reader.read_bytes(length, name) && reader.at_end();
			if (!valid || name.empty()) return {};
			return std::string(reinterpret_cast<const char*>(name.data()), name.size());
		}

		bool all_zero(std::span<const std::byte> data)
		{
			return std::all_of(data.begin(), data.end(), [](std::byte value) { return value == std::byte{0}; });
		}

		bool checked_align(std::uint64_t value, std::uint64_t alignment, std::uint64_t& aligned)
		{
			if (alignment == 0 || value > (std::numeric_limits<std::uint64_t>::max)() - (alignment - 1)) return false;
			aligned = ((value + alignment - 1) / alignment) * alignment;
			return true;
		}
	}

	std::optional<OmfLibrary> parse_omf_library(
		std::span<const std::byte> bytes,
		std::string_view library_name,
		DiagnosticEngine& diagnostics)
	{
		if (bytes.size() < 3)
		{
			report_error(diagnostics, DiagCode::JWL2001, "unrecognized input: OMF library header is missing", library_name);
			return std::nullopt;
		}

		io::ByteReader header_reader(bytes);
		std::uint8_t type = 0;
		std::uint16_t length = 0;
		if (!header_reader.read_u8(type) || !header_reader.read_u16_le(length) || type != omf_library_header)
		{
			report_error(diagnostics, DiagCode::JWL2001, "unrecognized input: expected OMF LIBHEAD", library_name);
			return std::nullopt;
		}
		if (length == 0 || !header_reader.skip(length))
		{
			report_error(diagnostics, DiagCode::JWL2002, "truncated OMF LIBHEAD record", library_name);
			return std::nullopt;
		}
		const std::uint64_t page_size = static_cast<std::uint64_t>(length) + 3;
		if (page_size < 16 || (page_size & (page_size - 1)) != 0 || page_size > bytes.size())
		{
			report_error(diagnostics, DiagCode::JWL2005, "invalid OMF library page size", library_name);
			return std::nullopt;
		}

		io::ByteReader fields(bytes.subspan(3, static_cast<std::size_t>(length - 1)));
		std::uint8_t dict0 = 0, dict1 = 0, dict2 = 0;
		std::uint16_t dictionary_blocks = 0;
		std::uint8_t flags = 0;
		if (!fields.read_u8(dict0) || !fields.read_u8(dict1) || !fields.read_u8(dict2) ||
			!fields.read_u16_le(dictionary_blocks) || !fields.read_u8(flags))
		{
			report_error(diagnostics, DiagCode::JWL2002, "truncated OMF LIBHEAD fields", library_name);
			return std::nullopt;
		}
		(void)flags;
		const std::uint32_t dictionary_offset = static_cast<std::uint32_t>(dict0) |
			(static_cast<std::uint32_t>(dict1) << 8) | (static_cast<std::uint32_t>(dict2) << 16);
		const std::uint64_t dictionary_size = static_cast<std::uint64_t>(dictionary_blocks) * dictionary_block_size;
		if (dictionary_offset < page_size || dictionary_offset > bytes.size() ||
			dictionary_size > bytes.size() - dictionary_offset || dictionary_offset % page_size != 0)
		{
			report_error(diagnostics, DiagCode::JWL2005, "invalid OMF LIBDIC offset, size, or page alignment", library_name);
			return std::nullopt;
		}

		OmfLibrary library;
		library.library_name = std::string(library_name);
		library.page_size = static_cast<std::uint32_t>(page_size);
		library.dictionary_offset = dictionary_offset;
		library.dictionary_block_count = dictionary_blocks;
		library.dictionary.assign(bytes.begin() + static_cast<std::ptrdiff_t>(dictionary_offset),
			bytes.begin() + static_cast<std::ptrdiff_t>(dictionary_offset + dictionary_size));

		std::uint64_t position = page_size;
		while (position < dictionary_offset)
		{
			const std::uint64_t remaining_before_dictionary = dictionary_offset - position;
			if (remaining_before_dictionary < 3)
			{
				if (all_zero(bytes.subspan(static_cast<std::size_t>(position), static_cast<std::size_t>(remaining_before_dictionary)))) break;
				report_error(diagnostics, DiagCode::JWL2002, "truncated OMF module page before LIBDIC", library_name);
				return std::nullopt;
			}
			const auto first_page = bytes.subspan(static_cast<std::size_t>(position),
				static_cast<std::size_t>(std::min(page_size, remaining_before_dictionary)));
			if (first_page[0] != static_cast<std::byte>(rec_theadr))
			{
				if (all_zero(first_page))
				{
					position += page_size;
					continue;
				}
				report_error(diagnostics, DiagCode::JWL2005, "unexpected data at OMF library module page boundary", library_name);
				return std::nullopt;
			}

			io::ByteReader module_reader(bytes);
			if (!module_reader.seek(position))
			{
				report_error(diagnostics, DiagCode::JWL2002, "invalid OMF module offset", library_name);
				return std::nullopt;
			}
			LibraryRecord record;
			if (!read_record(module_reader, record))
			{
				report_error(diagnostics, DiagCode::JWL2002, "truncated or invalid-checksum OMF THEADR in library", library_name);
				return std::nullopt;
			}
			if (record.type != rec_theadr)
			{
				report_error(diagnostics, DiagCode::JWL2005, "OMF library module does not begin with THEADR", library_name);
				return std::nullopt;
			}
			bool valid_name = false;
			OmfLibraryMember member;
			member.module_name = decode_theadr_name(record.payload, valid_name);
			member.file_offset = position;
			if (!valid_name)
			{
				report_error(diagnostics, DiagCode::JWL2002, "malformed OMF THEADR in library", library_name);
				return std::nullopt;
			}

			bool found_modend = false;
			while (module_reader.position() < dictionary_offset)
			{
				const std::uint64_t record_start = module_reader.position();
				if (!read_record(module_reader, record))
				{
					report_error(diagnostics, DiagCode::JWL2002, "truncated or invalid-checksum OMF record in library module", library_name);
					return std::nullopt;
				}
				if (record.type == rec_coment && record.payload.size() >= 2 &&
					std::to_integer<std::uint8_t>(record.payload[1]) == omf_comment_class_impdef)
				{
					const std::uint64_t full_size = module_reader.position() - record_start;
					OmfImportDefinitionComment definition;
					definition.module_name = member.module_name;
					const auto comment = bytes.subspan(static_cast<std::size_t>(record_start), static_cast<std::size_t>(full_size));
					definition.comment_record.assign(comment.begin(), comment.end());
					io::ByteReader import_reader(record.payload.subspan(2));
					std::uint8_t import_flags = 0;
					std::uint8_t import_length = 0;
					if (import_reader.read_u8(import_flags) && import_reader.read_u8(import_length))
					{
						std::span<const std::byte> import_name;
						if (import_reader.read_bytes(import_length, import_name) && import_reader.read_u8(import_length))
						{
							std::span<const std::byte> imported_module;
						if (import_reader.read_bytes(import_length, imported_module))
							definition.imported_module.assign(reinterpret_cast<const char*>(imported_module.data()), imported_module.size());
						definition.import_name.assign(reinterpret_cast<const char*>(import_name.data()), import_name.size());
						(void)import_flags;
					}
					}
					member.import_definitions.push_back(std::move(definition));
				}
				if (record.type == rec_modend16 || record.type == rec_modend32)
				{
					found_modend = true;
					break;
				}
			}
			if (!found_modend)
			{
				report_error(diagnostics, DiagCode::JWL2002, "OMF library module is missing MODEND before LIBDIC", library_name);
				return std::nullopt;
			}
			const std::uint64_t module_end = module_reader.position();
			if (module_end > dictionary_offset)
			{
				report_error(diagnostics, DiagCode::JWL2002, "OMF library module overlaps LIBDIC", library_name);
				return std::nullopt;
			}
			const auto object = bytes.subspan(static_cast<std::size_t>(position), static_cast<std::size_t>(module_end - position));
			member.object_bytes.assign(object.begin(), object.end());
			library.members.push_back(std::move(member));

			std::uint64_t next_page = 0;
			if (!checked_align(module_end, page_size, next_page) || next_page > dictionary_offset)
			{
				report_error(diagnostics, DiagCode::JWL2005, "OMF module page alignment overlaps LIBDIC", library_name);
				return std::nullopt;
			}
			position = next_page;
		}

		return library;
	}
}
