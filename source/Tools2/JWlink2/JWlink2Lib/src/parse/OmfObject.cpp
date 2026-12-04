#include "pch.h"
#include <jwlink2/parse/OmfObject.h>

#include <jwlink2/io/ByteStream.h>

#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <limits>
#include <optional>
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
		constexpr std::uint8_t rec_extdef = 0x8C;
		constexpr std::uint8_t rec_pubdef16 = 0x90;
		constexpr std::uint8_t rec_pubdef32 = 0x91;
		constexpr std::uint8_t rec_coment = 0x88;
		constexpr std::uint8_t rec_lnames = 0x96;
		constexpr std::uint8_t rec_segdef16 = 0x98;
		constexpr std::uint8_t rec_segdef32 = 0x99;
		constexpr std::uint8_t rec_grpdef = 0x9A;
		constexpr std::uint8_t rec_fixupp16 = 0x9C;
		constexpr std::uint8_t rec_fixupp32 = 0x9D;
		constexpr std::uint8_t rec_ledata16 = 0xA0;
		constexpr std::uint8_t rec_ledata32 = 0xA1;
		constexpr std::uint8_t rec_lidata16 = 0xA2;
		constexpr std::uint8_t rec_lidata32 = 0xA3;
		constexpr std::uint32_t max_iterated_depth = 64;

		struct Record
		{
			std::uint8_t type = 0;
			std::span<const std::byte> payload;
		};

		struct ThreadDatum
		{
			std::uint8_t method = 0;
			std::uint16_t datum = 0;
		};

		void report_error(DiagnosticEngine& diagnostics, DiagCode code, std::string message, std::string_view module)
		{
			diagnostics.report({Severity::Error, code, std::move(message), std::nullopt, std::string(module), std::nullopt});
		}

		bool next_record(io::ByteReader& reader, Record& record, DiagnosticEngine& diagnostics, std::string_view module)
		{
			if (reader.at_end()) return false;
			std::uint8_t type = 0;
			std::uint16_t length = 0;
			if (!reader.read_u8(type) || !reader.read_u16_le(length) || length == 0)
			{
				report_error(diagnostics, DiagCode::JWL2002, "invalid or truncated OMF record header", module);
				return false;
			}
			std::span<const std::byte> body;
			if (!reader.read_bytes(length, body))
			{
				report_error(diagnostics, DiagCode::JWL2002, "truncated OMF record", module);
				return false;
			}

			std::uint32_t sum = type + static_cast<std::uint8_t>(length & 0xFFU) + static_cast<std::uint8_t>(length >> 8);
			for (const auto byte : body) sum += std::to_integer<std::uint8_t>(byte);
			if ((sum & 0xFFU) != 0)
			{
				report_error(diagnostics, DiagCode::JWL2003, "invalid OMF record checksum", module);
				return false;
			}
			record.type = type;
			record.payload = body.first(body.size() - 1);
			return true;
		}

		bool read_index(io::ByteReader& reader, std::uint16_t& index)
		{
			std::uint8_t first = 0;
			if (!reader.read_u8(first)) return false;
			if ((first & 0x80U) == 0)
			{
				index = first;
				return true;
			}
			std::uint8_t second = 0;
			if (!reader.read_u8(second)) return false;
			index = static_cast<std::uint16_t>((static_cast<std::uint16_t>(first & 0x7FU) << 8) | second);
			return true;
		}

		bool read_omf_name(io::ByteReader& reader, std::string& value)
		{
			std::uint8_t length = 0;
			if (!reader.read_u8(length)) return false;
			std::span<const std::byte> bytes;
			if (!reader.read_bytes(length, bytes)) return false;
			if (bytes.empty()) value.clear();
			else value.assign(reinterpret_cast<const char*>(bytes.data()), bytes.size());
			return true;
		}

		std::uint32_t alignment_from_code(std::uint8_t code)
		{
			switch (code)
			{
			case 1: return 1;
			case 2: return 2;
			case 3: return 16;
			case 4: return 256;
			case 5: return 4;
			default: return 1;
			}
		}

		std::optional<std::uint8_t> relocation_width(std::uint8_t location_type)
		{
			switch (location_type)
			{
			case 0: case 4: return std::uint8_t{1};
			case 1: case 2: case 5: return std::uint8_t{2};
			case 3: return std::uint8_t{4};
			case 9: case 13: return std::uint8_t{4};
			case 11: return std::uint8_t{6};
			default: return std::nullopt;
			}
		}

		bool expand_iterated_block(
			io::ByteReader& reader,
			bool is32,
			std::uint32_t depth,
			std::uint64_t limit,
			std::vector<std::byte>& output)
		{
			if (depth >= max_iterated_depth) return false;
			std::uint32_t repeat_count = 0;
			std::uint16_t block_count = 0;
			if (is32)
			{
				if (!reader.read_u32_le(repeat_count)) return false;
			}
			else
			{
				std::uint16_t repeat16 = 0;
				if (!reader.read_u16_le(repeat16)) return false;
				repeat_count = repeat16;
			}
			if (!reader.read_u16_le(block_count)) return false;

			std::vector<std::byte> unit;
			if (block_count == 0)
			{
				std::uint8_t byte_count = 0;
				std::span<const std::byte> literal;
				if (!reader.read_u8(byte_count) || !reader.read_bytes(byte_count, literal)) return false;
				unit.assign(literal.begin(), literal.end());
			}
			else
			{
				for (std::uint16_t child = 0; child < block_count; ++child)
				{
					std::vector<std::byte> child_data;
					if (!expand_iterated_block(reader, is32, depth + 1, limit, child_data) ||
						unit.size() > limit || child_data.size() > limit - unit.size()) return false;
					unit.insert(unit.end(), child_data.begin(), child_data.end());
				}
			}

			if (repeat_count != 0 && unit.size() > limit / repeat_count) return false;
			const auto expanded_size = static_cast<std::uint64_t>(unit.size()) * repeat_count;
			if (expanded_size > limit - output.size() || expanded_size > output.max_size() - output.size()) return false;
			for (std::uint32_t repeat = 0; repeat < repeat_count; ++repeat)
			{
				output.insert(output.end(), unit.begin(), unit.end());
			}
			return true;
		}

		bool read_frame_or_target_datum(io::ByteReader& reader, std::uint8_t method, bool frame, std::uint16_t& value)
		{
			if (frame && method == 3) return reader.read_u16_le(value);
			if (!frame && method == 3) return reader.read_u16_le(value);
			return read_index(reader, value);
		}
	}

	std::optional<InputModule> parse_omf_object(
		std::span<const std::byte> bytes,
		std::string_view module_name,
		DiagnosticEngine& diagnostics)
	{
		io::ByteReader reader(bytes);
		Record record;
		if (!next_record(reader, record, diagnostics, module_name))
		{
			if (!diagnostics.has_errors()) report_error(diagnostics, DiagCode::JWL2001, "unrecognized input: expected OMF THEADR", module_name);
			return std::nullopt;
		}
		if (record.type != rec_theadr)
		{
			report_error(diagnostics, DiagCode::JWL2001, "unrecognized input: expected OMF THEADR", module_name);
			return std::nullopt;
		}

		io::ByteReader theadr(record.payload);
		std::string internal_module_name;
		if (!read_omf_name(theadr, internal_module_name) || !theadr.at_end())
		{
			report_error(diagnostics, DiagCode::JWL2002, "malformed OMF THEADR record", module_name);
			return std::nullopt;
		}

		InputModule module;
		module.module_name = internal_module_name.empty() ? std::string(module_name) : internal_module_name;
		module.source_path = std::filesystem::path(std::string(module_name));
		module.machine = TargetMachine::I86;
		std::vector<std::string> names(1);
		std::vector<SymbolId> external_symbols;
		std::optional<std::uint32_t> last_data_section;
		std::uint64_t last_data_offset = 0;
		std::array<std::optional<ThreadDatum>, 4> frame_threads{};
		std::array<std::optional<ThreadDatum>, 4> target_threads{};
		bool saw_modend = false;

		while (!reader.at_end())
		{
			if (!next_record(reader, record, diagnostics, module.module_name)) return std::nullopt;
			io::ByteReader body(record.payload);
			const bool is_32_bit = record.type == rec_segdef32 || record.type == rec_pubdef32 ||
				record.type == rec_ledata32 || record.type == rec_lidata32 || record.type == rec_fixupp32 || record.type == rec_modend32;

			switch (record.type)
			{
			case rec_lnames:
				while (!body.at_end())
				{
					std::string name;
					if (!read_omf_name(body, name))
					{
						report_error(diagnostics, DiagCode::JWL2002, "truncated OMF LNAMES record", module.module_name);
						return std::nullopt;
					}
					names.push_back(std::move(name));
				}
				break;

			case rec_segdef16:
			case rec_segdef32:
			{
				std::uint8_t attributes = 0;
				if (!body.read_u8(attributes))
				{
					report_error(diagnostics, DiagCode::JWL2002, "truncated OMF SEGDEF record", module.module_name);
					return std::nullopt;
				}
				const std::uint8_t alignment_code = static_cast<std::uint8_t>(attributes >> 5);
				std::uint16_t absolute_frame = 0;
				std::uint8_t absolute_offset = 0;
				if (alignment_code == 0 && (!body.read_u16_le(absolute_frame) || !body.read_u8(absolute_offset)))
				{
					report_error(diagnostics, DiagCode::JWL2002, "truncated absolute OMF SEGDEF fields", module.module_name);
					return std::nullopt;
				}
				std::uint32_t length = 0;
				if (is_32_bit)
				{
					if (!body.read_u32_le(length))
					{
						report_error(diagnostics, DiagCode::JWL2002, "truncated 32-bit OMF SEGDEF length", module.module_name);
						return std::nullopt;
					}
				}
				else
				{
					std::uint16_t length16 = 0;
					if (!body.read_u16_le(length16))
					{
						report_error(diagnostics, DiagCode::JWL2002, "truncated OMF SEGDEF length", module.module_name);
						return std::nullopt;
					}
					length = length16;
					if (length == 0 && (attributes & 0x02U) != 0) length = 65536;
				}
				std::uint16_t segment_name_index = 0, class_name_index = 0, overlay_name_index = 0;
				if (!read_index(body, segment_name_index) || !read_index(body, class_name_index) || !read_index(body, overlay_name_index) ||
					!body.at_end() || segment_name_index >= names.size() || class_name_index >= names.size() || overlay_name_index >= names.size())
				{
					report_error(diagnostics, DiagCode::JWL2002, "invalid OMF SEGDEF name index or trailing bytes", module.module_name);
					return std::nullopt;
				}
				(void)absolute_frame;
				(void)absolute_offset;
				Section section;
				section.name = names[segment_name_index];
				section.virtual_size = length;
				section.alignment = alignment_from_code(alignment_code);
				if (class_name_index != 0) section.class_name = names[class_name_index];
				module.sections.push_back(std::move(section));
				break;
			}

			case rec_grpdef:
			{
				std::uint16_t group_name_index = 0;
				if (!read_index(body, group_name_index) || group_name_index >= names.size())
				{
					report_error(diagnostics, DiagCode::JWL2002, "invalid OMF GRPDEF group name", module.module_name);
					return std::nullopt;
				}
				while (!body.at_end())
				{
					std::uint8_t component = 0;
					std::uint16_t segment_index = 0;
					if (!body.read_u8(component) || component != 0xFF || !read_index(body, segment_index) ||
						segment_index == 0 || segment_index > module.sections.size())
					{
						report_error(diagnostics, DiagCode::JWL2002, "invalid OMF GRPDEF component", module.module_name);
						return std::nullopt;
					}
					module.sections[segment_index - 1].group = names[group_name_index];
				}
				break;
			}

			case rec_extdef:
				while (!body.at_end())
				{
					std::string name;
					std::uint16_t type_index = 0;
					if (!read_omf_name(body, name) || !read_index(body, type_index))
					{
						report_error(diagnostics, DiagCode::JWL2002, "truncated OMF EXTDEF record", module.module_name);
						return std::nullopt;
					}
					(void)type_index;
					Symbol symbol;
					symbol.name = std::move(name);
					symbol.binding = SymbolBinding::Undefined;
					external_symbols.push_back(static_cast<SymbolId>(module.symbols.size()));
					module.symbols.push_back(std::move(symbol));
				}
				break;

			case rec_pubdef16:
			case rec_pubdef32:
			{
				std::uint16_t group_index = 0, segment_index = 0;
				if (!read_index(body, group_index) || !read_index(body, segment_index))
				{
					report_error(diagnostics, DiagCode::JWL2002, "truncated OMF PUBDEF header", module.module_name);
					return std::nullopt;
				}
				std::uint16_t absolute_frame = 0;
				if (segment_index == 0 && !body.read_u16_le(absolute_frame))
				{
					report_error(diagnostics, DiagCode::JWL2002, "truncated absolute OMF PUBDEF frame", module.module_name);
					return std::nullopt;
				}
				if (segment_index > module.sections.size())
				{
					report_error(diagnostics, DiagCode::JWL2002, "OMF PUBDEF references an invalid segment", module.module_name);
					return std::nullopt;
				}
				while (!body.at_end())
				{
					std::string name;
					std::uint32_t value = 0;
					std::uint16_t type_index = 0;
					if (!read_omf_name(body, name) ||
						(is_32_bit ? !body.read_u32_le(value) : ![&body, &value]() {
							std::uint16_t short_value = 0;
							if (!body.read_u16_le(short_value)) return false;
							value = short_value;
							return true;
						}()) || !read_index(body, type_index))
					{
						report_error(diagnostics, DiagCode::JWL2002, "truncated OMF PUBDEF symbol", module.module_name);
						return std::nullopt;
					}
					(void)group_index;
					(void)absolute_frame;
					(void)type_index;
					Symbol symbol;
					symbol.name = std::move(name);
					symbol.binding = segment_index == 0 ? SymbolBinding::Absolute : SymbolBinding::Global;
					if (segment_index != 0) symbol.section = static_cast<SectionId>(segment_index - 1);
					symbol.value = value;
					module.symbols.push_back(std::move(symbol));
				}
				break;
			}

			case rec_ledata16:
			case rec_ledata32:
			case rec_lidata16:
			case rec_lidata32:
			{
				std::uint16_t segment_index = 0;
				std::uint32_t data_offset = 0;
				if (!read_index(body, segment_index) ||
					(is_32_bit ? !body.read_u32_le(data_offset) : ![&body, &data_offset]() {
						std::uint16_t short_offset = 0;
						if (!body.read_u16_le(short_offset)) return false;
						data_offset = short_offset;
						return true;
					}()) || segment_index == 0 || segment_index > module.sections.size())
				{
					report_error(diagnostics, DiagCode::JWL2002, "invalid OMF LEDATA/LIDATA segment or offset", module.module_name);
					return std::nullopt;
				}
				Section& section = module.sections[segment_index - 1];
				std::vector<std::byte> initialized;
				if (record.type == rec_ledata16 || record.type == rec_ledata32)
				{
					std::span<const std::byte> payload;
					if (!body.read_bytes(body.remaining(), payload))
					{
						report_error(diagnostics, DiagCode::JWL2002, "truncated OMF LEDATA bytes", module.module_name);
						return std::nullopt;
					}
					initialized.assign(payload.begin(), payload.end());
				}
				else
				{
					const std::uint64_t limit = section.virtual_size >= data_offset ? section.virtual_size - data_offset : 0;
					while (!body.at_end())
					{
						if (!expand_iterated_block(body, is_32_bit, 0, limit, initialized))
						{
							report_error(diagnostics, DiagCode::JWL2002, "malformed or oversized OMF LIDATA expansion", module.module_name);
							return std::nullopt;
						}
					}
				}
				if (data_offset > section.virtual_size || initialized.size() > section.virtual_size - data_offset ||
					data_offset > static_cast<std::uint64_t>((std::numeric_limits<std::size_t>::max)()) ||
					initialized.size() > (std::numeric_limits<std::size_t>::max)() - static_cast<std::size_t>(data_offset))
				{
					report_error(diagnostics, DiagCode::JWL2002, "OMF data record exceeds its segment", module.module_name);
					return std::nullopt;
				}
				const std::size_t end = static_cast<std::size_t>(data_offset) + initialized.size();
				if (end > section.data.max_size())
				{
					report_error(diagnostics, DiagCode::JWL2002, "OMF initialized data exceeds host container limits", module.module_name);
					return std::nullopt;
				}
				if (section.data.size() < end) section.data.resize(end, std::byte{0});
				std::copy(initialized.begin(), initialized.end(), section.data.begin() + static_cast<std::ptrdiff_t>(data_offset));
				last_data_section = static_cast<std::uint32_t>(segment_index - 1);
				last_data_offset = data_offset;
				break;
			}

			case rec_fixupp16:
			case rec_fixupp32:
			{
				if (!last_data_section)
				{
					report_error(diagnostics, DiagCode::JWL2002, "OMF FIXUPP record has no preceding LEDATA/LIDATA context", module.module_name);
					return std::nullopt;
				}
				OmfFixupRecord raw_record;
				raw_record.section_index = *last_data_section;
				raw_record.data_record_offset = last_data_offset;
				raw_record.is_32_bit = is_32_bit;
				raw_record.payload.assign(record.payload.begin(), record.payload.end());
				module.omf_fixup_records.push_back(std::move(raw_record));

				while (!body.at_end())
				{
					const std::uint64_t subrecord_start = body.position();
					std::uint8_t locat = 0;
					if (!body.read_u8(locat))
					{
						report_error(diagnostics, DiagCode::JWL2002, "truncated OMF FIXUPP subrecord", module.module_name);
						return std::nullopt;
					}
					if ((locat & 0x80U) == 0)
					{
						const bool target_thread = (locat & 0x40U) != 0;
						const std::uint8_t method = static_cast<std::uint8_t>((locat >> 2) & 0x0FU);
						const std::uint8_t thread_number = static_cast<std::uint8_t>(locat & 0x03U);
						std::uint16_t datum = 0;
						if (method <= 3 && !read_frame_or_target_datum(body, method, !target_thread, datum))
						{
							report_error(diagnostics, DiagCode::JWL2002, "truncated OMF FIXUPP THREAD datum", module.module_name);
							return std::nullopt;
						}
						auto& threads = target_thread ? target_threads : frame_threads;
						threads[thread_number] = ThreadDatum{method, datum};
						continue;
					}

					std::uint8_t locat_low = 0, fix_data = 0;
					if (!body.read_u8(locat_low) || !body.read_u8(fix_data))
					{
						report_error(diagnostics, DiagCode::JWL2002, "truncated OMF FIXUP subrecord", module.module_name);
						return std::nullopt;
					}
					const std::uint8_t location_type = static_cast<std::uint8_t>((locat >> 2) & 0x0FU);
					const std::uint16_t location_offset = static_cast<std::uint16_t>(((locat & 0x03U) << 8) | locat_low);
					const bool frame_is_threaded = (fix_data & 0x80U) != 0;
					const std::uint8_t frame_method = static_cast<std::uint8_t>((fix_data >> 4) & 0x07U);
					const bool has_displacement = (fix_data & 0x08U) == 0;
					const bool target_is_threaded = (fix_data & 0x04U) != 0;
					const std::uint8_t target_method = static_cast<std::uint8_t>(fix_data & 0x03U);
					OmfFixupData details;
					details.location_type = location_type;
					details.frame_method = frame_method;
					details.target_method = target_method;
					details.self_relative = (locat & 0x40U) == 0;
					details.segment_relative = (locat & 0x40U) != 0;
					details.frame_threaded = frame_is_threaded;
					details.target_threaded = target_is_threaded;

					if (frame_is_threaded)
					{
						const auto thread = frame_threads[frame_method & 0x03U];
						if (!thread)
						{
							report_error(diagnostics, DiagCode::JWL2002, "OMF FIXUP references an undefined frame thread", module.module_name);
							return std::nullopt;
						}
						details.frame_method = thread->method;
						details.frame_datum = thread->datum;
					}
					else if (frame_method != 4 && frame_method != 5 && frame_method != 6)
					{
						if (!read_frame_or_target_datum(body, frame_method, true, details.frame_datum))
						{
							report_error(diagnostics, DiagCode::JWL2002, "truncated OMF FIXUP frame datum", module.module_name);
							return std::nullopt;
						}
					}

					if (target_is_threaded)
					{
						const auto thread = target_threads[target_method & 0x03U];
						if (!thread)
						{
							report_error(diagnostics, DiagCode::JWL2002, "OMF FIXUP references an undefined target thread", module.module_name);
							return std::nullopt;
						}
						details.target_method = thread->method;
						details.target_datum = thread->datum;
					}
					else if (!read_frame_or_target_datum(body, target_method, false, details.target_datum))
					{
						report_error(diagnostics, DiagCode::JWL2002, "truncated OMF FIXUP target datum", module.module_name);
						return std::nullopt;
					}

					std::int64_t addend = 0;
					if (has_displacement)
					{
						if (is_32_bit)
						{
							std::uint32_t raw_displacement = 0;
							if (!body.read_u32_le(raw_displacement))
							{
								report_error(diagnostics, DiagCode::JWL2002, "truncated OMF FIXUP displacement", module.module_name);
								return std::nullopt;
							}
							addend = std::bit_cast<std::int32_t>(raw_displacement);
						}
						else
						{
							std::uint16_t raw_displacement = 0;
							if (!body.read_u16_le(raw_displacement))
							{
								report_error(diagnostics, DiagCode::JWL2002, "truncated OMF FIXUP displacement", module.module_name);
								return std::nullopt;
							}
							addend = std::bit_cast<std::int16_t>(raw_displacement);
						}
					}

					const auto width = relocation_width(location_type);
					if (!width)
					{
						diagnostics.report({Severity::Warning, DiagCode::JWL2006, "unsupported OMF fixup location type " + std::to_string(location_type), std::nullopt, module.module_name, std::nullopt});
						continue;
					}
					const std::uint64_t relocation_offset = last_data_offset + location_offset;
					const Section& section = module.sections[*last_data_section];
					if (relocation_offset > section.virtual_size || *width > section.virtual_size - relocation_offset)
					{
						report_error(diagnostics, DiagCode::JWL2002, "OMF FIXUP location lies outside its segment", module.module_name);
						return std::nullopt;
					}
					const auto raw_subrecord = record.payload.subspan(static_cast<std::size_t>(subrecord_start),
						static_cast<std::size_t>(body.position() - subrecord_start));
					details.raw_subrecord.assign(raw_subrecord.begin(), raw_subrecord.end());

					Relocation relocation;
					relocation.offset = relocation_offset;
					relocation.width = *width;
					relocation.encoding = location_type == 2 ? RelocationEncoding::Segment :
						(location_type == 3 || location_type == 11 ? RelocationEncoding::FarPointer :
						 (details.self_relative ? RelocationEncoding::PcRelative : RelocationEncoding::Absolute));
					relocation.addend = addend;
					if (details.target_method == 2 && details.target_datum != 0 && details.target_datum <= external_symbols.size())
					{
						relocation.target = external_symbols[details.target_datum - 1];
					}
					relocation.details = std::move(details);
					module.sections[*last_data_section].relocations.push_back(std::move(relocation));
				}
				break;
			}

			case rec_modend16:
			case rec_modend32:
				saw_modend = true;
				if (!reader.at_end())
				{
					report_error(diagnostics, DiagCode::JWL2002, "unexpected data after OMF MODEND", module.module_name);
					return std::nullopt;
				}
				break;

			case rec_coment:
				// COMENT payloads are interpreted by library/archive consumers;
				// all record bytes and checksum have already been validated.
				break;

			default:
				// Valid OMF records outside this linker's supported subset are
				// safely skipped; known input semantics are never guessed.
				break;
			}

			if (saw_modend) break;
		}

		if (!saw_modend)
		{
			report_error(diagnostics, DiagCode::JWL2002, "OMF module is missing MODEND", module.module_name);
			return std::nullopt;
		}
		return module;
	}
}
