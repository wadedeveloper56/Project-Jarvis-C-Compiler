#include "pch.h"
#include <jwlink2/parse/CoffObject.h>

#include <jwlink2/io/ByteStream.h>
#include <jwlink2/ir/Relocation.h>

#include <algorithm>
#include <array>
#include <bit>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <string>
#include <vector>

namespace jwlink2::parse
{
	namespace
	{
		constexpr std::uint16_t coff_machine_i386 = 0x014C;
		constexpr std::uint16_t coff_machine_amd64 = 0x8664;
		constexpr std::uint32_t image_scn_lnk_nreloc_ovfl = 0x01000000;
		constexpr std::uint8_t image_sym_class_external = 2;
		constexpr std::uint8_t image_sym_class_static = 3;
		constexpr std::uint8_t image_sym_class_weak_external = 105;
		constexpr std::uint64_t coff_symbol_size = 18;
		constexpr std::uint64_t coff_section_header_size = 40;
		constexpr std::uint64_t coff_relocation_size = 10;

		struct RawSection
		{
			std::array<std::byte, 8> name{};
			std::uint32_t virtual_size_or_physical_address = 0;
			std::uint32_t virtual_address = 0;
			std::uint32_t raw_size = 0;
			std::uint32_t raw_offset = 0;
			std::uint32_t reloc_offset = 0;
			std::uint16_t reloc_count = 0;
			std::uint32_t characteristics = 0;
		};

		struct RawSymbol
		{
			std::array<std::byte, 8> name{};
			std::uint32_t value = 0;
			std::int16_t section_number = 0;
			std::uint16_t type = 0;
			std::uint8_t storage_class = 0;
			std::uint8_t auxiliary_count = 0;
		};

		void report_error(DiagnosticEngine& diagnostics, DiagCode code, std::string message, std::string_view module)
		{
			diagnostics.report({Severity::Error, code, std::move(message), std::nullopt, std::string(module), std::nullopt});
		}

		bool read_section(jwlink2::io::ByteReader& reader, RawSection& section)
		{
			std::span<const std::byte> name;
			if (!reader.read_bytes(8, name)) return false;
			std::copy(name.begin(), name.end(), section.name.begin());
			return reader.read_u32_le(section.virtual_size_or_physical_address) &&
				reader.read_u32_le(section.virtual_address) &&
				reader.read_u32_le(section.raw_size) &&
				reader.read_u32_le(section.raw_offset) &&
				reader.read_u32_le(section.reloc_offset) &&
				reader.skip(4) &&
				reader.read_u16_le(section.reloc_count) &&
				reader.skip(2) &&
				reader.read_u32_le(section.characteristics);
		}

		bool read_symbol(jwlink2::io::ByteReader& reader, RawSymbol& symbol)
		{
			std::span<const std::byte> name;
			if (!reader.read_bytes(8, name)) return false;
			std::copy(name.begin(), name.end(), symbol.name.begin());
			std::uint16_t raw_section_number = 0;
			if (!reader.read_u32_le(symbol.value) || !reader.read_u16_le(raw_section_number)) return false;
			symbol.section_number = std::bit_cast<std::int16_t>(raw_section_number);
			return reader.read_u16_le(symbol.type) &&
				reader.read_u8(symbol.storage_class) &&
				reader.read_u8(symbol.auxiliary_count);
		}

		std::optional<std::string> read_string_at(
			std::span<const std::byte> file,
			std::uint64_t table_offset,
			std::uint64_t table_size,
			std::uint32_t offset)
		{
			if (offset < 4 || offset >= table_size || table_offset > file.size() || table_size > file.size() - table_offset)
			{
				return std::nullopt;
			}
			const auto start = table_offset + offset;
			const auto limit = table_offset + table_size;
			std::uint64_t end = start;
			while (end < limit && file[static_cast<std::size_t>(end)] != std::byte{0}) ++end;
			if (end == limit) return std::nullopt;
			const auto* data = reinterpret_cast<const char*>(file.data() + static_cast<std::size_t>(start));
			return std::string(data, static_cast<std::size_t>(end - start));
		}

		std::optional<std::string> resolve_name(
			std::span<const std::byte> file,
			const std::array<std::byte, 8>& name,
			std::uint64_t string_table_offset,
			std::uint64_t string_table_size,
			bool section_name)
		{
			if (section_name && name[0] == std::byte{'/'})
			{
				std::string digits;
				for (std::size_t i = 1; i < name.size() && name[i] != std::byte{0}; ++i)
				{
					const char ch = static_cast<char>(std::to_integer<unsigned char>(name[i]));
					if (ch < '0' || ch > '9') return std::nullopt;
					digits.push_back(ch);
				}
				std::uint32_t offset = 0;
				const auto parsed = std::from_chars(digits.data(), digits.data() + digits.size(), offset);
				if (digits.empty() || parsed.ec != std::errc{} || parsed.ptr != digits.data() + digits.size()) return std::nullopt;
				return read_string_at(file, string_table_offset, string_table_size, offset);
			}

			const bool long_symbol_name = !section_name &&
				std::all_of(name.begin(), name.begin() + 4, [](std::byte value) { return value == std::byte{0}; });
			if (long_symbol_name)
			{
				const std::uint32_t offset =
					static_cast<std::uint32_t>(std::to_integer<std::uint8_t>(name[4])) |
					(static_cast<std::uint32_t>(std::to_integer<std::uint8_t>(name[5])) << 8) |
					(static_cast<std::uint32_t>(std::to_integer<std::uint8_t>(name[6])) << 16) |
					(static_cast<std::uint32_t>(std::to_integer<std::uint8_t>(name[7])) << 24);
				return read_string_at(file, string_table_offset, string_table_size, offset);
			}

			std::size_t length = 0;
			while (length < name.size() && name[length] != std::byte{0}) ++length;
			const auto* data = reinterpret_cast<const char*>(name.data());
			return std::string(data, length);
		}

		std::optional<std::pair<RelocationEncoding, std::uint8_t>> relocation_encoding(std::uint16_t machine, std::uint16_t type)
		{
			if (machine == coff_machine_i386)
			{
				switch (type)
				{
				case 0x0001: return std::pair{RelocationEncoding::Absolute, std::uint8_t{2}}; // DIR16
				case 0x0002: return std::pair{RelocationEncoding::PcRelative, std::uint8_t{2}}; // REL16
				case 0x0006: return std::pair{RelocationEncoding::Absolute, std::uint8_t{4}}; // DIR32
				case 0x0007: return std::pair{RelocationEncoding::SectionRelative, std::uint8_t{4}}; // DIR32NB
				case 0x000A: return std::pair{RelocationEncoding::SectionRelative, std::uint8_t{2}}; // SECTION
				case 0x000B: return std::pair{RelocationEncoding::SectionRelative, std::uint8_t{4}}; // SECREL
				case 0x0014: return std::pair{RelocationEncoding::PcRelative, std::uint8_t{4}}; // REL32
				default: return std::nullopt;
				}
			}
			if (machine == coff_machine_amd64)
			{
				switch (type)
				{
				case 0x0001: return std::pair{RelocationEncoding::Absolute, std::uint8_t{8}}; // ADDR64
				case 0x0002: return std::pair{RelocationEncoding::Absolute, std::uint8_t{4}}; // ADDR32
				case 0x0003: return std::pair{RelocationEncoding::SectionRelative, std::uint8_t{4}}; // ADDR32NB
				case 0x0004: case 0x0005: case 0x0006: case 0x0007:
				case 0x0008: case 0x0009:
					return std::pair{RelocationEncoding::PcRelative, std::uint8_t{4}}; // REL32[_1.._5]
				case 0x000A: return std::pair{RelocationEncoding::SectionRelative, std::uint8_t{2}}; // SECTION
				case 0x000B: return std::pair{RelocationEncoding::SectionRelative, std::uint8_t{4}}; // SECREL
				default: return std::nullopt;
				}
			}
			return std::nullopt;
		}
	}

	std::optional<InputModule> parse_coff_object(
		std::span<const std::byte> bytes,
		std::string_view module_name,
		DiagnosticEngine& diagnostics)
	{
		io::ByteReader reader(bytes);
		std::uint16_t machine = 0, section_count = 0, optional_header_size = 0, characteristics = 0;
		std::uint32_t timestamp = 0, symbol_table_offset = 0, symbol_count = 0;
		if (!reader.read_u16_le(machine) || !reader.read_u16_le(section_count) ||
			!reader.read_u32_le(timestamp) || !reader.read_u32_le(symbol_table_offset) ||
			!reader.read_u32_le(symbol_count) || !reader.read_u16_le(optional_header_size) ||
			!reader.read_u16_le(characteristics))
		{
			report_error(diagnostics, DiagCode::JWL2002, "truncated COFF file header", module_name);
			return std::nullopt;
		}
		(void)timestamp;
		(void)characteristics;

		TargetMachine target = TargetMachine::I86;
		if (machine == coff_machine_i386) target = TargetMachine::X86;
		else if (machine == coff_machine_amd64) target = TargetMachine::X64;
		else
		{
			report_error(diagnostics, DiagCode::JWL2004, "unsupported COFF machine architecture", module_name);
			return std::nullopt;
		}

		if (!reader.skip(optional_header_size))
		{
			report_error(diagnostics, DiagCode::JWL2002, "truncated COFF optional header", module_name);
			return std::nullopt;
		}
		const std::uint64_t section_table_offset = reader.position();
		const std::uint64_t section_table_size = static_cast<std::uint64_t>(section_count) * coff_section_header_size;
		if (section_table_offset > bytes.size() || section_table_size > bytes.size() - section_table_offset)
		{
			report_error(diagnostics, DiagCode::JWL2002, "truncated COFF section table", module_name);
			return std::nullopt;
		}

		const std::uint64_t symbol_table_size = static_cast<std::uint64_t>(symbol_count) * coff_symbol_size;
		if (symbol_count != 0 && (symbol_table_offset > bytes.size() || symbol_table_size > bytes.size() - symbol_table_offset))
		{
			report_error(diagnostics, DiagCode::JWL2002, "truncated COFF symbol table", module_name);
			return std::nullopt;
		}
		const std::uint64_t string_table_offset = static_cast<std::uint64_t>(symbol_table_offset) + symbol_table_size;
		std::uint64_t string_table_size = 0;
		if (symbol_count != 0 && string_table_offset < bytes.size())
		{
			io::ByteReader strings(bytes);
			std::uint32_t raw_string_table_size = 0;
			if (!strings.seek(string_table_offset) || !strings.read_u32_le(raw_string_table_size))
			{
				report_error(diagnostics, DiagCode::JWL2002, "invalid COFF string table", module_name);
				return std::nullopt;
			}
			string_table_size = raw_string_table_size;
			if (string_table_size < 4 || string_table_size > bytes.size() - string_table_offset)
			{
				report_error(diagnostics, DiagCode::JWL2002, "invalid COFF string table", module_name);
				return std::nullopt;
			}
		}
		else if (symbol_count != 0)
		{
			report_error(diagnostics, DiagCode::JWL2002, "missing COFF string table", module_name);
			return std::nullopt;
		}

		std::vector<RawSection> raw_sections(section_count);
		if (!reader.seek(section_table_offset))
		{
			report_error(diagnostics, DiagCode::JWL2002, "invalid COFF section table offset", module_name);
			return std::nullopt;
		}
		for (auto& section : raw_sections)
		{
			if (!read_section(reader, section))
			{
				report_error(diagnostics, DiagCode::JWL2002, "truncated COFF section header", module_name);
				return std::nullopt;
			}
		}

		InputModule module;
		module.module_name = std::string(module_name);
		module.source_path = std::filesystem::path(module.module_name);
		module.machine = target;
		module.sections.reserve(section_count);
		for (const auto& raw : raw_sections)
		{
			auto name = resolve_name(bytes, raw.name, string_table_offset, string_table_size, true);
			if (!name)
			{
				report_error(diagnostics, DiagCode::JWL2002, "invalid COFF section name", module_name);
				return std::nullopt;
			}
			Section section;
			section.name = std::move(*name);
			section.virtual_size = raw.raw_size;
			section.characteristics = raw.characteristics;
			section.alignment = 1;
			const std::uint32_t alignment_code = (raw.characteristics >> 20) & 0x0FU;
			if (alignment_code >= 1 && alignment_code <= 14)
			{
				section.alignment = 1U << (alignment_code - 1);
			}
			if (raw.raw_size != 0)
			{
				if (raw.raw_offset > bytes.size() || raw.raw_size > bytes.size() - raw.raw_offset)
				{
					report_error(diagnostics, DiagCode::JWL2002, "truncated raw section data: " + section.name, module_name);
					return std::nullopt;
				}
				const auto begin = bytes.begin() + static_cast<std::ptrdiff_t>(raw.raw_offset);
				section.data.assign(begin, begin + raw.raw_size);
			}
			module.sections.push_back(std::move(section));
		}

		std::vector<std::optional<SymbolId>> symbol_map(symbol_count);
		if (symbol_count != 0)
		{
			io::ByteReader symbol_reader(bytes);
			if (!symbol_reader.seek(symbol_table_offset))
			{
				report_error(diagnostics, DiagCode::JWL2002, "invalid COFF symbol table offset", module_name);
				return std::nullopt;
			}
			std::uint32_t index = 0;
			while (index < symbol_count)
			{
				RawSymbol raw{};
				if (!read_symbol(symbol_reader, raw))
				{
					report_error(diagnostics, DiagCode::JWL2002, "truncated COFF symbol record", module_name);
					return std::nullopt;
				}
				auto name = resolve_name(bytes, raw.name, string_table_offset, string_table_size, false);
				if (!name)
				{
					report_error(diagnostics, DiagCode::JWL2002, "invalid COFF symbol name", module_name);
					return std::nullopt;
				}

				Symbol symbol;
				symbol.name = std::move(*name);
				symbol.value = raw.value;
				if (raw.section_number > 0)
				{
					const auto section_index = static_cast<std::uint32_t>(raw.section_number - 1);
					if (section_index >= section_count)
					{
						report_error(diagnostics, DiagCode::JWL2002, "COFF symbol references an invalid section", module_name);
						return std::nullopt;
					}
					symbol.section = section_index;
					symbol.binding = raw.storage_class == image_sym_class_external ? SymbolBinding::Global : SymbolBinding::Local;
				}
				else if (raw.section_number == -1)
				{
					symbol.binding = SymbolBinding::Absolute;
				}
				else if (raw.section_number == 0)
				{
					symbol.binding = (raw.storage_class == image_sym_class_weak_external)
						? SymbolBinding::Weak : SymbolBinding::Undefined;
				}
				else
				{
					symbol.binding = SymbolBinding::Local;
				}
				if (raw.storage_class == image_sym_class_static) symbol.binding = SymbolBinding::Local;
				symbol.auxiliary_index = raw.auxiliary_count;
				symbol_map[index] = static_cast<SymbolId>(module.symbols.size());
				module.symbols.push_back(std::move(symbol));

				const std::uint32_t next = index + 1U + raw.auxiliary_count;
				if (next > symbol_count)
				{
					report_error(diagnostics, DiagCode::JWL2002, "COFF auxiliary symbol count exceeds symbol table", module_name);
					return std::nullopt;
				}
				if (raw.auxiliary_count != 0 && !symbol_reader.skip(static_cast<std::uint64_t>(raw.auxiliary_count) * coff_symbol_size))
				{
					report_error(diagnostics, DiagCode::JWL2002, "truncated COFF auxiliary symbol records", module_name);
					return std::nullopt;
				}
				index = next;
			}
		}

		for (std::size_t section_index = 0; section_index < raw_sections.size(); ++section_index)
		{
			const auto& raw = raw_sections[section_index];
			std::uint64_t relocation_count = raw.reloc_count;
			std::uint64_t first_index = 0;
			if ((raw.characteristics & image_scn_lnk_nreloc_ovfl) != 0)
			{
				if (raw.reloc_count != 0xFFFF || raw.reloc_offset > bytes.size() || bytes.size() - raw.reloc_offset < coff_relocation_size)
				{
					report_error(diagnostics, DiagCode::JWL2002, "invalid extended COFF relocation count", module_name);
					return std::nullopt;
				}
				io::ByteReader extended(bytes);
				if (!extended.seek(raw.reloc_offset)) return std::nullopt;
				std::uint32_t actual_count = 0;
				if (!extended.read_u32_le(actual_count) || actual_count == 0)
				{
					report_error(diagnostics, DiagCode::JWL2002, "invalid COFF relocation overflow record", module_name);
					return std::nullopt;
				}
				relocation_count = actual_count;
				first_index = 1;
			}
			const std::uint64_t relocation_bytes = relocation_count * coff_relocation_size;
			if (relocation_count != 0 && (raw.reloc_offset > bytes.size() || relocation_bytes > bytes.size() - raw.reloc_offset))
			{
				report_error(diagnostics, DiagCode::JWL2002, "truncated COFF relocation table", module_name);
				return std::nullopt;
			}
			io::ByteReader relocation_reader(bytes);
			if (!relocation_reader.seek(raw.reloc_offset + first_index * coff_relocation_size))
			{
				report_error(diagnostics, DiagCode::JWL2002, "invalid COFF relocation offset", module_name);
				return std::nullopt;
			}
			const std::uint64_t actual_relocations = relocation_count - first_index;
			for (std::uint64_t i = 0; i < actual_relocations; ++i)
			{
				std::uint32_t address = 0, symbol_index = 0;
				std::uint16_t type = 0;
				if (!relocation_reader.read_u32_le(address) || !relocation_reader.read_u32_le(symbol_index) || !relocation_reader.read_u16_le(type))
				{
					report_error(diagnostics, DiagCode::JWL2002, "truncated COFF relocation record", module_name);
					return std::nullopt;
				}
				const auto encoding = relocation_encoding(machine, type);
				if (!encoding)
				{
					report_error(diagnostics, DiagCode::JWL2006, "unsupported COFF relocation type " + std::to_string(type), module_name);
					return std::nullopt;
				}
				if (symbol_index >= symbol_map.size() || !symbol_map[symbol_index])
				{
					report_error(diagnostics, DiagCode::JWL2002, "COFF relocation references an invalid symbol-table entry", module_name);
					return std::nullopt;
				}
				if (address > module.sections[section_index].virtual_size ||
					encoding->second > module.sections[section_index].virtual_size - address)
				{
					report_error(diagnostics, DiagCode::JWL2002, "COFF relocation lies outside its section", module_name);
					return std::nullopt;
				}
				Relocation relocation;
				relocation.offset = address;
				relocation.encoding = encoding->first;
				relocation.width = encoding->second;
				relocation.target = *symbol_map[symbol_index];
				relocation.details = CoffRelocationData{machine, type};
				module.sections[section_index].relocations.push_back(std::move(relocation));
			}
		}

		return module;
	}
}

