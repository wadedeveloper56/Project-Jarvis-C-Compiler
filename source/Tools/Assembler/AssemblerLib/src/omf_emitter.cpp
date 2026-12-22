#include "pch.h"
#include "omf_emitter.hpp"

#include <algorithm>
#include <limits>
#include <unordered_map>

namespace assemblerlib
{
	namespace
	{
		using Bytes = std::vector<std::uint8_t>;

		constexpr std::size_t max_record_payload = 1024;

		void append_u16(Bytes& bytes, std::uint16_t value)
		{
			bytes.push_back(static_cast<std::uint8_t>(value & 0xFF));
			bytes.push_back(static_cast<std::uint8_t>(value >> 8));
		}

		void append_locat(Bytes& bytes, std::uint8_t location, std::size_t offset, bool segment_relative)
		{
			bytes.push_back(static_cast<std::uint8_t>(0x80 | (segment_relative ? 0x40 : 0) |
				((location & 0x0F) << 2) | ((offset >> 8) & 0x03)));
			bytes.push_back(static_cast<std::uint8_t>(offset & 0xFF));
		}

		bool append_index(Bytes& bytes, std::size_t index)
		{
			if (index > 0x7FFF) return false;
			if (index < 0x80) bytes.push_back(static_cast<std::uint8_t>(index));
			else
			{
				bytes.push_back(static_cast<std::uint8_t>((index >> 8) | 0x80));
				bytes.push_back(static_cast<std::uint8_t>(index & 0xFF));
			}
			return true;
		}

		bool append_name(Bytes& bytes, const std::string& name)
		{
			if (name.size() > 255) return false;
			bytes.push_back(static_cast<std::uint8_t>(name.size()));
			bytes.insert(bytes.end(), name.begin(), name.end());
			return true;
		}

		bool append_record(Bytes& output, std::uint8_t type, const Bytes& payload)
		{
			if (payload.size() > 0xFFFE) return false;
			const auto length = static_cast<std::uint16_t>(payload.size() + 1);
			output.push_back(type);
			append_u16(output, length);
			std::uint8_t checksum = static_cast<std::uint8_t>(type + (length & 0xFF) + (length >> 8));
			for (const auto byte : payload)
			{
				output.push_back(byte);
				checksum = static_cast<std::uint8_t>(checksum + byte);
			}
			output.push_back(static_cast<std::uint8_t>(0 - checksum));
			return true;
		}

		bool fail(DiagnosticEngine& diagnostics, DiagCode code, std::string message)
		{
			diagnostics.report(code, Severity::Error, std::move(message));
			return false;
		}

		std::optional<std::uint16_t> relocation_displacement(const Symbol& symbol, const Relocation& relocation)
		{
			const bool external = symbol.kind == SymbolKind::External || symbol.binding == SymbolBinding::External;
			if (external)
			{
				if (relocation.addend < 0 || relocation.addend > 0xFFFF) return std::nullopt;
				return static_cast<std::uint16_t>(relocation.addend);
			}
			if (symbol.offset > 0xFFFF) return std::nullopt;
			const auto base = static_cast<std::int64_t>(symbol.offset);
			if (relocation.addend < -base || relocation.addend > 0xFFFF - base) return std::nullopt;
			return static_cast<std::uint16_t>(base + relocation.addend);
		}
	}

	bool emit_omf(const ObjectModule& module, std::vector<std::uint8_t>& output,
		DiagnosticEngine& diagnostics)
	{
		if (module.bitness != 16)
			return fail(diagnostics, DiagCode::InvalidOmfRecord, "OMF output requires a 16-bit module");
		if (module.sections.size() > 0x7FFF || module.groups.size() > 0x7FFF)
			return fail(diagnostics, DiagCode::InvalidOmfRecord, "OMF index limit exceeded");

		std::vector<std::string> names;
		std::unordered_map<std::string, std::size_t> name_indices;
		auto intern_name = [&](const std::string& name)
		{
			const auto found = name_indices.find(name);
			if (found != name_indices.end()) return found->second;
			const auto index = names.size() + 1;
			names.push_back(name);
			name_indices.emplace(name, index);
			return index;
		};
		intern_name("");

		for (const auto& section : module.sections)
		{
			if (section.name.empty())
				return fail(diagnostics, DiagCode::InvalidOmfRecord, "OMF section name cannot be empty");
			if (section.size > 0x10000 || section.uninitialized_size > section.size ||
				section.bytes.size() > section.size - section.uninitialized_size ||
				section.bytes.size() + section.uninitialized_size != section.size)
				return fail(diagnostics, DiagCode::OmfSegmentTooLarge,
					"OMF section size is inconsistent or exceeds 64 KiB: " + section.name);
			if (section.uninitialized_size != 0 && !section.bytes.empty())
				return fail(diagnostics, DiagCode::InvalidOmfRecord,
					"OMF cannot emit mixed initialized and uninitialized section contents: " + section.name);
			if (section.alignment != 1 && section.alignment != 2 && section.alignment != 16 && section.alignment != 256)
				return fail(diagnostics, DiagCode::InvalidOmfRecord, "OMF section alignment is unsupported: " + section.name);
			intern_name(section.name);
			intern_name(section.class_name);
			intern_name(section.group);
		}
		intern_name("DATA");
		for (const auto& group : module.groups)
		{
			if (group.name.empty())
				return fail(diagnostics, DiagCode::InvalidOmfRecord, "OMF group name cannot be empty");
			intern_name(group.name);
		}
		for (const auto& symbol : module.symbol_records)
			if (symbol.binding == SymbolBinding::Public || symbol.kind == SymbolKind::External ||
				symbol.binding == SymbolBinding::External)
				intern_name(symbol.name);
		if (names.size() > 0x7FFF)
			return fail(diagnostics, DiagCode::InvalidOmfRecord, "OMF name index limit exceeded");
		if (module.sections.size() > 0x7FFF - names.size())
			return fail(diagnostics, DiagCode::InvalidOmfRecord, "OMF segment index space is exceeded by logical names");
		std::unordered_map<std::string, std::size_t> group_indices;
		for (std::size_t index = 0; index < module.groups.size(); ++index)
			if (!group_indices.emplace(module.groups[index].name, index + 1).second)
				return fail(diagnostics, DiagCode::InvalidOmfRecord,
					"duplicate OMF group name: " + module.groups[index].name);
		for (const auto& section : module.sections)
			if (!section.group.empty() && !group_indices.contains(section.group))
				return fail(diagnostics, DiagCode::InvalidOmfRecord,
					"OMF section references unknown group: " + section.group);
		for (const auto& name : names)
			if (name.size() > 255)
				return fail(diagnostics, DiagCode::InvalidOmfRecord, "OMF name exceeds 255 bytes: " + name);
		for (const auto& symbol : module.symbol_records)
			if ((symbol.kind == SymbolKind::External || symbol.binding == SymbolBinding::External ||
				symbol.binding == SymbolBinding::Public) && symbol.name.empty())
				return fail(diagnostics, DiagCode::InvalidOmfRecord, "OMF public/external symbol name cannot be empty");

		Bytes result;
		Bytes payload;
		if (!append_name(payload, "Assembler"))
			return fail(diagnostics, DiagCode::InvalidOmfRecord, "invalid OMF module name");
		if (!append_record(result, 0x80, payload))
			return fail(diagnostics, DiagCode::InvalidOmfRecord, "invalid OMF THEADR record");

		payload.clear();
		for (std::size_t index = 0; index < names.size(); ++index)
		{
			Bytes entry;
			if (!append_name(entry, names[index]))
				return fail(diagnostics, DiagCode::InvalidOmfRecord, "invalid OMF name");
			if (payload.size() + entry.size() > max_record_payload)
			{
				if (!append_record(result, 0x96, payload))
					return fail(diagnostics, DiagCode::InvalidOmfRecord, "invalid OMF LNAMES record");
				payload.clear();
			}
			payload.insert(payload.end(), entry.begin(), entry.end());
		}
		if (!append_record(result, 0x96, payload))
			return fail(diagnostics, DiagCode::InvalidOmfRecord, "invalid OMF LNAMES record");

		for (std::size_t index = 0; index < module.sections.size(); ++index)
		{
			const auto& section = module.sections[index];
			payload.clear();
			const std::uint16_t length = section.size == 0x10000 ? std::uint16_t{ 0 } : static_cast<std::uint16_t>(section.size);
			const std::uint8_t alignment = section.alignment == 1 ? std::uint8_t{ 1 } : section.alignment == 2 ? std::uint8_t{ 2 } :
				section.alignment == 16 ? std::uint8_t{ 3 } : std::uint8_t{ 4 };
			payload.push_back(static_cast<std::uint8_t>((alignment << 5) | 0x08 | (section.size == 0x10000 ? 0x02 : 0)));
			append_u16(payload, length);
			if (!append_index(payload, name_indices.at(section.name)) ||
				!append_index(payload, section.class_name.empty() ? name_indices.at("DATA") : name_indices.at(section.class_name)) ||
				!append_index(payload, name_indices.at("")))
				return fail(diagnostics, DiagCode::InvalidOmfRecord, "invalid OMF SEGDEF index");
			if (!append_record(result, 0x98, payload))
				return fail(diagnostics, DiagCode::InvalidOmfRecord, "invalid OMF SEGDEF record");
		}

		for (const auto& group : module.groups)
		{
			payload.clear();
			if (!append_index(payload, name_indices.at(group.name)))
				return fail(diagnostics, DiagCode::InvalidOmfRecord, "invalid OMF group name index");
			for (const auto& section_name : group.sections)
			{
				const auto section = std::find_if(module.sections.begin(), module.sections.end(),
					[&](const ObjectSection& candidate) { return candidate.name == section_name; });
				if (section == module.sections.end())
					return fail(diagnostics, DiagCode::InvalidOmfRecord, "OMF group references unknown section: " + section_name);
				const auto index = static_cast<std::size_t>(std::distance(module.sections.begin(), section)) + 1;
				payload.push_back(0xFF);
				if (!append_index(payload, index))
					return fail(diagnostics, DiagCode::InvalidOmfRecord, "invalid OMF group member index");
			}
			if (!append_record(result, 0x9A, payload))
				return fail(diagnostics, DiagCode::InvalidOmfRecord, "invalid OMF GRPDEF record");
		}

		std::vector<const Symbol*> externals;
		std::unordered_map<std::string, std::size_t> external_indices;
		for (const auto& symbol : module.symbol_records)
		{
			if (symbol.kind != SymbolKind::External && symbol.binding != SymbolBinding::External) continue;
			if (external_indices.contains(symbol.name))
				return fail(diagnostics, DiagCode::InvalidOmfRecord, "duplicate OMF external symbol: " + symbol.name);
			externals.push_back(&symbol);
			external_indices.emplace(symbol.name, externals.size());
		}
		if (!externals.empty())
		{
			payload.clear();
			for (const auto* symbol : externals)
			{
				Bytes entry;
				if (!append_name(entry, symbol->name) || !append_index(entry, 0))
					return fail(diagnostics, DiagCode::InvalidOmfRecord, "invalid OMF external symbol");
				if (payload.size() + entry.size() > max_record_payload)
				{
					if (!append_record(result, 0x8C, payload))
						return fail(diagnostics, DiagCode::InvalidOmfRecord, "invalid OMF EXTDEF record");
					payload.clear();
				}
				payload.insert(payload.end(), entry.begin(), entry.end());
			}
			if (!append_record(result, 0x8C, payload))
				return fail(diagnostics, DiagCode::InvalidOmfRecord, "OMF EXTDEF record is too large");
		}
		std::unordered_map<std::string, const Symbol*> symbols_by_name;
		for (const auto& symbol : module.symbol_records)
			if (!symbols_by_name.emplace(symbol.name, &symbol).second)
				return fail(diagnostics, DiagCode::InvalidOmfRecord, "duplicate OMF symbol: " + symbol.name);
		const Symbol* start_symbol = nullptr;
		std::size_t start_segment_index = 0;
		if (module.start_address_symbol)
		{
			const auto entry = symbols_by_name.find(*module.start_address_symbol);
			if (entry == symbols_by_name.end() || entry->second->kind != SymbolKind::Label ||
				entry->second->binding == SymbolBinding::External || !entry->second->defined)
				return fail(diagnostics, DiagCode::InvalidRelocationTarget,
					"OMF start address must name a defined segment label: " + *module.start_address_symbol);
			const auto section = std::find_if(module.sections.begin(), module.sections.end(),
				[&](const ObjectSection& candidate) { return candidate.name == entry->second->section; });
			if (section == module.sections.end() || entry->second->offset >= section->size ||
				entry->second->offset > 0xFFFF)
				return fail(diagnostics, DiagCode::InvalidRelocationTarget,
					"OMF start address is outside its segment: " + *module.start_address_symbol);
			start_symbol = entry->second;
			start_segment_index = static_cast<std::size_t>(std::distance(module.sections.begin(), section)) + 1;
		}
		for (const auto& relocation : module.relocations)
		{
			if (relocation.section_index >= module.sections.size())
				return fail(diagnostics, DiagCode::InvalidOmfRecord, "OMF relocation section index is invalid");
			const bool rel16 = relocation.kind == RelocationKind::PcRelative16 && relocation.width == 2 &&
				relocation.pc_bias >= relocation.width;
			const bool absolute8 = relocation.kind == RelocationKind::Absolute8 && relocation.width == 1;
			const bool absolute16 = relocation.kind == RelocationKind::Absolute16 && relocation.width == 2;
			const bool absolute32 = relocation.kind == RelocationKind::Absolute32 && relocation.width == 4;
			const bool pointer16_16 = relocation.kind == RelocationKind::Pointer16_16 && relocation.width == 4;
			if (!rel16 && !absolute8 && !absolute16 && !absolute32 && !pointer16_16)
				return fail(diagnostics, DiagCode::InvalidOmfRecord,
					"OMF relocation kind or field width is unsupported");
			const auto& section = module.sections[relocation.section_index];
			if (relocation.offset > section.bytes.size() || relocation.width > section.bytes.size() - relocation.offset)
				return fail(diagnostics, DiagCode::InvalidOmfRecord, "OMF relocation field lies outside its section");
			const auto target = symbols_by_name.find(relocation.target_symbol);
			if (target == symbols_by_name.end())
				return fail(diagnostics, DiagCode::InvalidRelocationTarget,
					"OMF relocation target is missing: " + relocation.target_symbol);
			const auto& symbol = *target->second;
			if (symbol.kind == SymbolKind::External || symbol.binding == SymbolBinding::External)
			{
				if (!external_indices.contains(symbol.name))
					return fail(diagnostics, DiagCode::InvalidRelocationTarget,
						"OMF external relocation target is not declared: " + symbol.name);
			}
			else if (symbol.kind != SymbolKind::Label || symbol.section.empty() ||
				std::none_of(module.sections.begin(), module.sections.end(),
					[&](const ObjectSection& candidate) { return candidate.name == symbol.section; }))
				return fail(diagnostics, DiagCode::InvalidRelocationTarget,
					"OMF relocation target is not a segment label: " + symbol.name);
			if (!relocation_displacement(symbol, relocation))
				return fail(diagnostics, DiagCode::RelocationOutOfRange,
					"OMF target displacement is outside the 16-bit segment");
		}

		for (const auto& symbol : module.symbol_records)
		{
			if (symbol.binding != SymbolBinding::Public || symbol.kind != SymbolKind::Label) continue;
			const auto section = std::find_if(module.sections.begin(), module.sections.end(),
				[&](const ObjectSection& candidate) { return candidate.name == symbol.section; });
			if (section == module.sections.end() || symbol.offset > 0xFFFF)
				return fail(diagnostics, DiagCode::InvalidOmfRecord, "invalid OMF public symbol: " + symbol.name);
			const auto segment_index = static_cast<std::size_t>(std::distance(module.sections.begin(), section)) + 1;
			payload.clear();
			if (!append_index(payload, 0) || !append_index(payload, segment_index) ||
				!append_name(payload, symbol.name))
				return fail(diagnostics, DiagCode::InvalidOmfRecord, "invalid OMF public symbol index");
			append_u16(payload, static_cast<std::uint16_t>(symbol.offset));
			payload.push_back(0);
			if (!append_record(result, 0x90, payload))
				return fail(diagnostics, DiagCode::InvalidOmfRecord, "OMF PUBDEF record is too large");
		}

		for (std::size_t section_index = 0; section_index < module.sections.size(); ++section_index)
		{
			const auto& section = module.sections[section_index];
			for (std::size_t offset = 0; offset < section.bytes.size();)
			{
				auto chunk_size = std::min(max_record_payload, section.bytes.size() - offset);
				for (const auto& relocation : module.relocations)
					if (relocation.section_index == section_index && relocation.offset >= offset &&
						relocation.offset < offset + chunk_size &&
						relocation.offset + relocation.width > offset + chunk_size)
						chunk_size = static_cast<std::size_t>(relocation.offset - offset);
				if (chunk_size == 0)
					return fail(diagnostics, DiagCode::InvalidOmfRecord, "OMF relocation cannot fit in a LEDATA record");
				payload.clear();
				if (!append_index(payload, section_index + 1))
					return fail(diagnostics, DiagCode::InvalidOmfRecord, "invalid OMF LEDATA segment index");
				append_u16(payload, static_cast<std::uint16_t>(offset));
				const auto data_start = payload.size();
				payload.insert(payload.end(), section.bytes.begin() + offset,
					section.bytes.begin() + offset + chunk_size);
				Bytes fixups;
				for (const auto& relocation : module.relocations)
				{
					if (relocation.section_index != section_index || relocation.offset < offset ||
						relocation.offset + relocation.width > offset + chunk_size) continue;
					const bool rel16 = relocation.kind == RelocationKind::PcRelative16;
					const bool absolute8 = relocation.kind == RelocationKind::Absolute8;
					const bool absolute32 = relocation.kind == RelocationKind::Absolute32;
					const bool pointer16_16 = relocation.kind == RelocationKind::Pointer16_16;
					const auto local_offset = static_cast<std::size_t>(relocation.offset - offset);
					const auto location = pointer16_16 ? 3 : absolute32 ? 9 : absolute8 ? 0 : 1;
					append_locat(fixups, static_cast<std::uint8_t>(location), local_offset, !rel16);
					const auto target = symbols_by_name.at(relocation.target_symbol);
					const bool external = target->kind == SymbolKind::External ||
						target->binding == SymbolBinding::External;
					fixups.push_back(static_cast<std::uint8_t>(0x40 | (external ? 2 : 0)));
					const auto target_index = external ? external_indices.at(target->name) :
						static_cast<std::size_t>(std::distance(module.sections.begin(),
							std::find_if(module.sections.begin(), module.sections.end(),
								[&](const ObjectSection& candidate) { return candidate.name == target->section; }))) + 1;
					if (!append_index(fixups, target_index))
						return fail(diagnostics, DiagCode::InvalidOmfRecord, "invalid OMF FIXUPP target index");
					const auto displacement = relocation_displacement(*target, relocation);
					if (!displacement)
						return fail(diagnostics, DiagCode::RelocationOutOfRange,
							"OMF 16-bit target displacement is out of range");
					append_u16(fixups, *displacement);
					const auto patch = data_start + local_offset;
					if (rel16)
					{
						const auto initial = static_cast<std::uint16_t>(0 -
							(relocation.offset + relocation.pc_bias));
						payload[patch] = static_cast<std::uint8_t>(initial & 0xFF);
						payload[patch + 1] = static_cast<std::uint8_t>(initial >> 8);
					}
					else
						std::fill_n(payload.begin() + patch, relocation.width, std::uint8_t{ 0 });
				}
				if (!append_record(result, 0xA0, payload))
					return fail(diagnostics, DiagCode::InvalidOmfRecord, "invalid OMF LEDATA record");
				if (!fixups.empty() && !append_record(result, 0x9C, fixups))
					return fail(diagnostics, DiagCode::InvalidOmfRecord, "invalid OMF FIXUPP record");
				offset += chunk_size;
			}
		}

		payload.clear();
		if (start_symbol)
		{
			payload.push_back(0xC1);
			payload.push_back(0);
			if (!append_index(payload, start_segment_index) || !append_index(payload, start_segment_index))
				return fail(diagnostics, DiagCode::InvalidOmfRecord, "invalid OMF start-address segment index");
			append_u16(payload, static_cast<std::uint16_t>(start_symbol->offset));
		}
		else
			payload.push_back(0);
		if (!append_record(result, 0x8A, payload))
			return fail(diagnostics, DiagCode::InvalidOmfRecord, "invalid OMF MODEND record");
		output = std::move(result);
		return true;
	}
}
