#include "pch.h"
#include "coff_emitter.hpp"

#include <algorithm>
#include <limits>
#include <unordered_map>

namespace jwasm2lib
{
	namespace
	{
		using Bytes = std::vector<std::uint8_t>;

		constexpr std::uint32_t image_scn_cnt_code = 0x00000020;
		constexpr std::uint32_t image_scn_cnt_initialized_data = 0x00000040;
		constexpr std::uint32_t image_scn_cnt_uninitialized_data = 0x00000080;
		constexpr std::uint32_t image_scn_mem_execute = 0x20000000;
		constexpr std::uint32_t image_scn_mem_read = 0x40000000;
		constexpr std::uint32_t image_scn_mem_write = 0x80000000;
		constexpr std::uint32_t image_scn_align_mask = 0x00F00000;
		constexpr std::uint32_t image_scn_align_shift = 20;
		constexpr std::uint16_t image_rel_i386_rel32 = 0x0014;
		constexpr std::uint16_t image_rel_i386_dir32 = 0x0006;
		constexpr std::uint16_t image_rel_amd64_rel32 = 0x0004;
		constexpr std::uint16_t image_rel_amd64_addr32 = 0x0002;

		void append_u16(Bytes& bytes, std::uint16_t value)
		{
			bytes.push_back(static_cast<std::uint8_t>(value));
			bytes.push_back(static_cast<std::uint8_t>(value >> 8));
		}

		void patch_u16(Bytes& bytes, std::size_t offset, std::uint16_t value)
		{
			bytes[offset] = static_cast<std::uint8_t>(value);
			bytes[offset + 1] = static_cast<std::uint8_t>(value >> 8);
		}

		void append_u32(Bytes& bytes, std::uint32_t value)
		{
			for (unsigned shift = 0; shift < 32; shift += 8)
				bytes.push_back(static_cast<std::uint8_t>(value >> shift));
		}

		void patch_u32(Bytes& bytes, std::size_t offset, std::uint32_t value)
		{
			for (unsigned shift = 0; shift < 32; shift += 8)
				bytes[offset + shift / 8] = static_cast<std::uint8_t>(value >> shift);
		}

		void append_fixed_name(Bytes& bytes, const std::string& name, std::size_t width)
		{
			for (std::size_t index = 0; index < width; ++index)
				bytes.push_back(index < name.size() ? static_cast<std::uint8_t>(name[index]) : 0);
		}

		bool fail(DiagnosticEngine& diagnostics, DiagCode code, std::string message)
		{
			diagnostics.report(code, Severity::Error, std::move(message));
			return false;
		}

		std::optional<std::uint32_t> section_alignment_characteristic(std::uint32_t alignment)
		{
			if (alignment == 0 || (alignment & (alignment - 1)) != 0 || alignment > 8192) return std::nullopt;
			std::uint32_t exponent = 0;
			while ((1u << exponent) != alignment) ++exponent;
			return (exponent + 1) << image_scn_align_shift;
		}

		std::uint32_t section_characteristics(const ObjectSection& section, std::uint32_t alignment)
		{
			const auto storage = section.uninitialized_size != 0 || section.name == ".bss" ?
				image_scn_cnt_uninitialized_data | image_scn_mem_read | image_scn_mem_write :
				image_scn_cnt_initialized_data | image_scn_mem_read | image_scn_mem_write;
			if (section.name == ".text")
				return image_scn_cnt_code | image_scn_mem_execute | image_scn_mem_read | alignment;
			if (section.uninitialized_size != 0 || section.name == ".bss")
				return image_scn_cnt_uninitialized_data | image_scn_mem_read | image_scn_mem_write | alignment;
			if (section.name == ".rdata")
				return image_scn_cnt_initialized_data | image_scn_mem_read | alignment;
			return storage;
		}

		bool write_symbol_name(Bytes& destination, const std::string& name,
			std::unordered_map<std::string, std::uint32_t>& string_offsets, Bytes& string_table)
		{
			if (name.size() <= 8)
			{
				append_fixed_name(destination, name, 8);
				return true;
			}
			const auto existing = string_offsets.find(name);
			std::uint32_t offset{};
			if (existing != string_offsets.end()) offset = existing->second;
			else
			{
				if (string_table.size() > std::numeric_limits<std::uint32_t>::max() - name.size() - 1)
					return false;
				offset = static_cast<std::uint32_t>(string_table.size());
				string_offsets.emplace(name, offset);
				string_table.insert(string_table.end(), name.begin(), name.end());
				string_table.push_back(0);
			}
			append_u32(destination, 0);
			append_u32(destination, offset);
			return true;
		}

		bool write_section_name(Bytes& header, const ObjectSection& section,
			std::unordered_map<std::string, std::uint32_t>& string_offsets, Bytes& string_table)
		{
			if (section.name.size() <= 8)
			{
				append_fixed_name(header, section.name, 8);
				return true;
			}
			auto found = string_offsets.find(section.name);
			std::uint32_t offset{};
			if (found != string_offsets.end()) offset = found->second;
			else
			{
				if (string_table.size() > std::numeric_limits<std::uint32_t>::max() - section.name.size() - 1)
					return false;
				offset = static_cast<std::uint32_t>(string_table.size());
				string_offsets.emplace(section.name, offset);
				string_table.insert(string_table.end(), section.name.begin(), section.name.end());
				string_table.push_back(0);
			}
			const auto encoded = "/" + std::to_string(offset);
			if (encoded.size() > 8) return false;
			append_fixed_name(header, encoded, 8);
			return true;
		}
	}

	bool emit_coff(const ObjectModule& module, std::vector<std::uint8_t>& output,
		DiagnosticEngine& diagnostics)
	{
		if (module.bitness != 32 && module.bitness != 64)
			return fail(diagnostics, DiagCode::InvalidCoffTable, "COFF output requires a 32-bit or 64-bit module");
		if (module.sections.size() > static_cast<std::size_t>(std::numeric_limits<std::int16_t>::max()))
			return fail(diagnostics, DiagCode::InvalidCoffTable, "COFF section count exceeds the file-header limit");
		if (!module.groups.empty())
			return fail(diagnostics, DiagCode::InvalidCoffTable, "COFF group definitions are not supported");

		std::unordered_map<std::string, std::size_t> section_indices;
		for (std::size_t index = 0; index < module.sections.size(); ++index)
		{
			const auto& section = module.sections[index];
			if (section.name.empty())
				return fail(diagnostics, DiagCode::InvalidCoffTable, "COFF section names cannot be empty");
			if (section.uninitialized_size > section.size ||
				section.bytes.size() > section.size - section.uninitialized_size ||
				section.bytes.size() + section.uninitialized_size != section.size || section.size == 0)
				return fail(diagnostics, DiagCode::InvalidCoffTable,
					"COFF section size must match initialized and uninitialized data: " + section.name);
			if (section.uninitialized_size != 0 && !section.bytes.empty())
				return fail(diagnostics, DiagCode::InvalidCoffTable,
					"COFF sections cannot mix initialized and uninitialized data: " + section.name);
			if (section.size > std::numeric_limits<std::uint32_t>::max())
				return fail(diagnostics, DiagCode::InvalidCoffTable, "COFF section exceeds 32-bit size limit");
			if (!section_alignment_characteristic(section.alignment))
				return fail(diagnostics, DiagCode::InvalidCoffTable, "COFF section alignment is invalid: " + section.name);
			if (!section_indices.emplace(section.name, index).second)
				return fail(diagnostics, DiagCode::InvalidCoffTable, "duplicate COFF section name: " + section.name);
		}

		std::vector<std::size_t> relocation_counts(module.sections.size());
		std::unordered_map<std::string, const Symbol*> symbols_by_name;
		for (const auto& symbol : module.symbol_records)
		{
			if (symbol.name.empty())
				return fail(diagnostics, DiagCode::InvalidCoffTable, "COFF symbol names cannot be empty");
			if ((symbol.kind == SymbolKind::External) != (symbol.binding == SymbolBinding::External))
				return fail(diagnostics, DiagCode::InvalidCoffTable,
					"COFF external symbol kind and binding disagree: " + symbol.name);
			if ((symbol.binding == SymbolBinding::Public || symbol.binding == SymbolBinding::Private) &&
				symbol.kind != SymbolKind::Label)
				return fail(diagnostics, DiagCode::InvalidCoffTable,
					"COFF public/private binding requires a label symbol: " + symbol.name);
			if (!symbols_by_name.emplace(symbol.name, &symbol).second)
				return fail(diagnostics, DiagCode::InvalidCoffTable, "duplicate COFF symbol: " + symbol.name);
		}
		for (const auto& relocation : module.relocations)
		{
			if (relocation.section_index >= module.sections.size())
				return fail(diagnostics, DiagCode::InvalidCoffRelocation, "COFF relocation section index is invalid");
			const bool pc_relative32 = relocation.kind == RelocationKind::PcRelative32 &&
				relocation.width == 4 && relocation.pc_bias == 4;
			const bool absolute32 = relocation.kind == RelocationKind::Absolute32 &&
				relocation.width == 4 && relocation.pc_bias == 0;
			if (!pc_relative32 && !absolute32)
				return fail(diagnostics, DiagCode::InvalidCoffRelocation,
					"COFF supports 32-bit PC-relative or absolute relocations");
			const auto& section = module.sections[relocation.section_index];
			if (relocation.offset > section.bytes.size() || relocation.width > section.bytes.size() - relocation.offset)
				return fail(diagnostics, DiagCode::InvalidCoffRelocation, "COFF relocation field is outside its section");
			if (!symbols_by_name.contains(relocation.target_symbol))
				return fail(diagnostics, DiagCode::InvalidRelocationTarget,
					"COFF relocation target is missing: " + relocation.target_symbol);
			const auto target = symbols_by_name.at(relocation.target_symbol);
			if (target->kind != SymbolKind::Label && target->kind != SymbolKind::External)
				return fail(diagnostics, DiagCode::InvalidRelocationTarget,
					"COFF relocation target must be a label or external symbol");
			if (target->kind == SymbolKind::Label &&
				(!target->defined || !section_indices.contains(target->section)))
				return fail(diagnostics, DiagCode::InvalidRelocationTarget,
					"COFF relocation label must be defined in a section");
			if (module.sections[relocation.section_index].name == ".bss")
				return fail(diagnostics, DiagCode::InvalidCoffRelocation,
					"COFF relocations into uninitialized .bss are unsupported");
			if (relocation.addend < std::numeric_limits<std::int32_t>::min() ||
				relocation.addend > std::numeric_limits<std::int32_t>::max())
				return fail(diagnostics, DiagCode::RelocationOutOfRange, "COFF relocation addend exceeds signed 32-bit range");
			if (++relocation_counts[relocation.section_index] > std::numeric_limits<std::uint16_t>::max())
				return fail(diagnostics, DiagCode::InvalidCoffRelocation, "COFF relocation count exceeds section-header limit");
		}
		for (std::size_t first = 0; first < module.relocations.size(); ++first)
			for (std::size_t second = first + 1; second < module.relocations.size(); ++second)
			{
				const auto& left = module.relocations[first];
				const auto& right = module.relocations[second];
				if (left.section_index == right.section_index && left.offset < right.offset + right.width &&
					right.offset < left.offset + left.width)
					return fail(diagnostics, DiagCode::InvalidCoffRelocation, "overlapping COFF relocations are unsupported");
			}

		std::vector<const Symbol*> symbol_order;
		symbol_order.reserve(module.symbol_records.size());
		for (const auto& symbol : module.symbol_records) symbol_order.push_back(&symbol);
		std::sort(symbol_order.begin(), symbol_order.end(), [](const Symbol* left, const Symbol* right)
		{
				return left->name < right->name;
		});
		if (symbol_order.size() > std::numeric_limits<std::uint32_t>::max() - module.sections.size())
			return fail(diagnostics, DiagCode::InvalidCoffTable, "COFF symbol table exceeds 32-bit index space");

		Bytes file(20 + module.sections.size() * 40, 0);
		Bytes string_table(4, 0);
		std::unordered_map<std::string, std::uint32_t> string_offsets;
		std::vector<std::uint32_t> section_raw_offsets(module.sections.size());
		std::vector<std::uint32_t> section_reloc_offsets(module.sections.size());
		for (std::size_t index = 0; index < module.sections.size(); ++index)
		{
			const auto& section = module.sections[index];
			const auto header_offset = 20 + index * 40;
			Bytes section_name;
			if (!write_section_name(section_name, section, string_offsets, string_table))
				return fail(diagnostics, DiagCode::InvalidCoffTable, "COFF long section name offset is not representable");
			std::copy(section_name.begin(), section_name.end(), file.begin() + header_offset);
			const auto is_bss = section.uninitialized_size != 0 || section.name == ".bss";
			if (is_bss && section.size == 0)
				return fail(diagnostics, DiagCode::InvalidCoffTable, ".bss section size cannot be zero");
			if (is_bss && std::any_of(section.bytes.begin(), section.bytes.end(), [](std::uint8_t byte) { return byte != 0; }))
				return fail(diagnostics, DiagCode::InvalidCoffTable, ".bss section contains initialized nonzero data");
			const auto raw_size = is_bss ? 0u : static_cast<std::uint32_t>(section.bytes.size());
			if (raw_size != 0)
			{
				while (file.size() % 4 != 0) file.push_back(0);
				if (file.size() > std::numeric_limits<std::uint32_t>::max() - raw_size)
					return fail(diagnostics, DiagCode::InvalidCoffTable, "COFF raw section exceeds 32-bit file-offset limit");
			}
			if (raw_size != 0 && file.size() > std::numeric_limits<std::uint32_t>::max())
				return fail(diagnostics, DiagCode::InvalidCoffTable, "COFF raw data offset exceeds 32-bit limit");
			const auto raw_offset = is_bss || raw_size == 0 ? 0u : static_cast<std::uint32_t>(file.size());
			patch_u32(file, header_offset + 8, static_cast<std::uint32_t>(section.size));
			patch_u32(file, header_offset + 16, raw_size);
			patch_u32(file, header_offset + 20, raw_offset);
			section_raw_offsets[index] = raw_offset;
			if (!is_bss && raw_size != 0) file.insert(file.end(), section.bytes.begin(), section.bytes.end());
			for (const auto& relocation : module.relocations)
				if (relocation.section_index == index)
					patch_u32(file, section_raw_offsets[index] + static_cast<std::size_t>(relocation.offset),
						static_cast<std::uint32_t>(static_cast<std::int32_t>(relocation.addend)));
			if (relocation_counts[index] != 0)
			{
				if (file.size() > std::numeric_limits<std::uint32_t>::max() - relocation_counts[index] * 10u)
					return fail(diagnostics, DiagCode::InvalidCoffTable, "COFF relocation table exceeds 32-bit file-offset limit");
				section_reloc_offsets[index] = static_cast<std::uint32_t>(file.size());
				for (const auto& relocation : module.relocations)
				{
					if (relocation.section_index != index) continue;
					const auto target_index = std::find_if(symbol_order.begin(), symbol_order.end(),
						[&](const Symbol* symbol) { return symbol->name == relocation.target_symbol; });
					if (target_index == symbol_order.end())
						return fail(diagnostics, DiagCode::InvalidRelocationTarget,
							"COFF relocation target is not in the symbol table: " + relocation.target_symbol);
					if (relocation.offset > std::numeric_limits<std::uint32_t>::max())
						return fail(diagnostics, DiagCode::InvalidCoffRelocation, "COFF relocation offset exceeds 32-bit range");
					append_u32(file, static_cast<std::uint32_t>(relocation.offset));
					append_u32(file, static_cast<std::uint32_t>(std::distance(symbol_order.begin(), target_index)));
					const auto relocation_type = relocation.kind == RelocationKind::Absolute32 ?
						(module.bitness == 32 ? image_rel_i386_dir32 : image_rel_amd64_addr32) :
						(module.bitness == 32 ? image_rel_i386_rel32 : image_rel_amd64_rel32);
					append_u16(file, relocation_type);
				}
			}
			patch_u32(file, header_offset + 24, section_reloc_offsets[index]);
			file[header_offset + 32] = static_cast<std::uint8_t>(relocation_counts[index]);
			file[header_offset + 33] = static_cast<std::uint8_t>(relocation_counts[index] >> 8);
			patch_u32(file, header_offset + 36, section_characteristics(section,
				*section_alignment_characteristic(section.alignment)));
		}

		if (file.size() > std::numeric_limits<std::uint32_t>::max())
			return fail(diagnostics, DiagCode::InvalidCoffTable, "COFF symbol table offset exceeds 32-bit limit");
		const auto symbol_table_offset = static_cast<std::uint32_t>(file.size());
		for (const auto* symbol : symbol_order)
		{
			if (file.size() > std::numeric_limits<std::uint32_t>::max() - 18u)
				return fail(diagnostics, DiagCode::InvalidCoffTable, "COFF symbol table exceeds 32-bit file-offset limit");
			if (!write_symbol_name(file, symbol->name, string_offsets, string_table))
				return fail(diagnostics, DiagCode::InvalidCoffTable, "COFF string table is too large");
			std::int32_t section_number = 0;
			std::uint32_t value = 0;
			std::uint8_t storage_class = 2;
			if (symbol->kind == SymbolKind::External || symbol->binding == SymbolBinding::External)
			{
				if (symbol->kind != SymbolKind::External || symbol->defined)
					return fail(diagnostics, DiagCode::InvalidCoffTable,
						"COFF external symbol must be an undefined external: " + symbol->name);
				storage_class = 2;
			}
			else
			{
				const auto section = section_indices.find(symbol->section);
				if (symbol->kind == SymbolKind::Label)
				{
					if (!symbol->defined || section == section_indices.end())
						return fail(diagnostics, DiagCode::InvalidCoffTable,
							"COFF label symbol must be defined in a section: " + symbol->name);
					section_number = static_cast<std::int32_t>(section->second + 1);
					if (symbol->offset > std::numeric_limits<std::uint32_t>::max())
						return fail(diagnostics, DiagCode::InvalidCoffTable, "COFF symbol offset exceeds 32-bit range");
					value = static_cast<std::uint32_t>(symbol->offset);
					storage_class = symbol->binding == SymbolBinding::Public ? 2 : 3;
				}
				else if (symbol->kind == SymbolKind::Constant)
				{
					if (symbol->value < 0 || static_cast<std::uint64_t>(symbol->value) > std::numeric_limits<std::uint32_t>::max())
						return fail(diagnostics, DiagCode::InvalidCoffTable, "COFF absolute symbol value exceeds 32-bit range");
					value = static_cast<std::uint32_t>(symbol->value);
					section_number = -1;
					storage_class = 3;
				}
				else
					return fail(diagnostics, DiagCode::InvalidCoffTable, "unsupported COFF symbol kind: " + symbol->name);
			}
			append_u32(file, value);
			append_u16(file, static_cast<std::uint16_t>(section_number));
			append_u16(file, 0);
			file.push_back(storage_class);
			file.push_back(0);
		}

		if (string_table.size() > std::numeric_limits<std::uint32_t>::max() ||
			file.size() > std::numeric_limits<std::uint32_t>::max() - string_table.size())
			return fail(diagnostics, DiagCode::InvalidCoffTable, "COFF string table exceeds file-offset limit");
		patch_u32(string_table, 0, static_cast<std::uint32_t>(string_table.size()));
		const auto string_table_offset = static_cast<std::uint32_t>(file.size());
		file.insert(file.end(), string_table.begin(), string_table.end());
		patch_u16(file, 0, module.bitness == 32 ? 0x014C : 0x8664);
		patch_u16(file, 2, static_cast<std::uint16_t>(module.sections.size()));
		patch_u32(file, 8, symbol_table_offset);
		patch_u32(file, 12, static_cast<std::uint32_t>(symbol_order.size()));
		patch_u16(file, 16, 0);
		patch_u16(file, 18, 0);
		if (string_table_offset + string_table.size() != file.size())
			return fail(diagnostics, DiagCode::InvalidCoffTable, "COFF string table size mismatch");
		output = std::move(file);
		return true;
	}
}
