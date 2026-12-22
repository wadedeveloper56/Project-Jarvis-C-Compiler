#include "pch.h"
#include <jwlink2/emit/NeEmitter.h>

#include <jwlink2/layout/SegmentedLayout.h>
#include <jwlink2/parse/DefFile.h>
#include <jwlink2/resolve/EntryPoint.h>

#include <algorithm>
#include <array>
#include <limits>
#include <string>
#include <utility>

namespace jwlink2::emit
{
	namespace
	{
		constexpr std::size_t mz_header_size = 64;
		constexpr std::size_t ne_header_size = 64;
		constexpr std::size_t segment_record_size = 8;
		constexpr std::uint64_t alignment = 16;
		constexpr std::uint16_t ne_gui = 0x0300;
		constexpr std::uint16_t ne_console = 0x0200;
		constexpr std::uint16_t ne_library = 0x8000;
		constexpr std::uint16_t seg_data = 0x0001;
		constexpr std::uint16_t seg_loaded = 0x0004;
		constexpr std::uint16_t seg_movable = 0x0010;
		constexpr std::uint16_t seg_preload = 0x0040;
		constexpr std::uint16_t module_singledat = 0x0008;

		void report(LinkerContext& context, DiagCode code, std::string message, std::optional<std::string> symbol = {})
		{
			context.diagnostics.report({Severity::Error, code, std::move(message), std::nullopt, std::nullopt, std::move(symbol)});
		}

		void put16(std::vector<std::byte>& bytes, std::size_t offset, std::uint16_t value)
		{
			bytes[offset] = static_cast<std::byte>(value & 0xFFU);
			bytes[offset + 1] = static_cast<std::byte>(value >> 8);
		}

		void put32(std::vector<std::byte>& bytes, std::size_t offset, std::uint32_t value)
		{
			put16(bytes, offset, static_cast<std::uint16_t>(value));
			put16(bytes, offset + 2, static_cast<std::uint16_t>(value >> 16));
		}
	}

	std::optional<std::vector<std::byte>> emit_ne_binary(
		LinkerContext& context,
		const ResolutionResult& resolution,
		const std::optional<parse::DefFile>& definition)
	{
		auto layout = layout::build_segmented_layout(context, resolution);
		if (!layout) return std::nullopt;
		if (layout->segments.size() > 254)
		{
			report(context, DiagCode::JWL5001, "NE segment table limit exceeded");
			return std::nullopt;
		}

		const bool is_driver = context.options.output_kind == OutputKind::Driver;
		const bool is_dll = context.options.output_kind == OutputKind::Dll || is_driver;
		if (is_driver)
		{
			bool has_driver_proc = false;
			bool has_wep = false;
			for (const auto& module : context.modules)
				for (const auto& symbol : module.symbols)
				{
					has_driver_proc |= symbol.name == "DriverProc" || symbol.name == "_DriverProc@16";
					has_wep |= symbol.name == "WEP" || symbol.name == "_WEP@4";
				}
			if (!has_driver_proc || !has_wep)
			{
				report(context, DiagCode::JWL5004, "16-bit device driver requires DriverProc and WEP");
				return std::nullopt;
			}
		}

		struct Entry { std::uint32_t offset; std::uint16_t length; std::uint16_t flags; std::uint16_t minimum; };
		std::vector<Entry> entries;
		std::vector<std::byte> segment_data;
		std::vector<std::vector<std::optional<std::uint64_t>>> section_addresses(context.modules.size());
		std::vector<std::uint64_t> segment_bases;
		for (const auto& segment : layout->segments)
		{
			const auto aligned = (segment_data.size() + alignment - 1) & ~(alignment - 1);
			segment_data.resize((size_t)aligned, std::byte{0});
			if (aligned / alignment > std::numeric_limits<std::uint16_t>::max())
			{
				report(context, DiagCode::JWL5001, "NE segment data offset exceeds format limits");
				return std::nullopt;
			}
			std::uint16_t flags = seg_data;
			flags |= seg_loaded;
			if (!segment.fixed) flags |= seg_movable;
			if (segment.preload || is_driver) flags |= seg_preload;
			entries.push_back({static_cast<std::uint32_t>(aligned / alignment), static_cast<std::uint16_t>(segment.virtual_size == 0x10000 ? 0 : segment.virtual_size), flags, 0});
			segment_bases.push_back(aligned);
			for (const auto& placement : segment.sections)
			{
				section_addresses[placement.module].resize(context.modules[placement.module].sections.size());
				section_addresses[placement.module][placement.section] = aligned + placement.offset;
			}
			segment_data.insert(segment_data.end(), segment.data.begin(), segment.data.end());
		}
		if (entries.size() > 254)
		{
			report(context, DiagCode::JWL5001, "NE segment table limit exceeded");
			return std::nullopt;
		}
		std::vector<std::pair<std::size_t, std::uint16_t>> relocation_patches;
		for (std::size_t m = 0; m < context.modules.size(); ++m)
			for (const auto& section : context.modules[m].sections)
				for (const auto& relocation : section.relocations)
				{
					if (relocation.target >= context.modules[m].symbols.size() || relocation.width == 0 || relocation.width > 4 ||
						relocation.offset > section.data.size() || relocation.width > section.data.size() - relocation.offset)
					{
						report(context, DiagCode::JWL4003, "unsupported or out-of-range NE relocation");
						return std::nullopt;
					}
					if (relocation.encoding != RelocationEncoding::Segment && relocation.encoding != RelocationEncoding::FarPointer)
					{
						report(context, DiagCode::JWL4003, "NE relocation requires a segment or far-pointer fixup", context.modules[m].symbols[relocation.target].name);
						return std::nullopt;
					}
				}
		for (std::size_t m = 0; m < context.modules.size(); ++m)
			for (std::size_t s = 0; s < context.modules[m].sections.size(); ++s)
		{
			const auto& section = context.modules[m].sections[s];
			if (m < resolution.live_sections.size() && s < resolution.live_sections[m].size() && !resolution.live_sections[m][s]) continue;
			const auto source_address = section_addresses[m][s];
			if (!source_address) continue;
			for (const auto& relocation : section.relocations)
			{
				const auto& target_symbol = context.modules[m].symbols[relocation.target];
				std::size_t target_module = m;
				std::uint64_t target_address = target_symbol.value;
				if (target_symbol.section)
				{
					bool found = false;
					for (std::size_t other = 0; other < context.modules.size() && !found; ++other)
						for (const auto& candidate : context.modules[other].symbols)
							if (candidate.name == target_symbol.name && candidate.binding != SymbolBinding::Undefined && candidate.section && *candidate.section < section_addresses[other].size() && section_addresses[other][*candidate.section])
							{
								target_module = other;
								target_address = *section_addresses[other][*candidate.section] + candidate.value;
								found = true;
								break;
							}
					if (!found)
					{
						report(context, DiagCode::JWL3001, "unresolved NE relocation symbol " + target_symbol.name, target_symbol.name);
						return std::nullopt;
					}
				}
				const auto source_offset = *source_address + relocation.offset;
				const auto source_segment = static_cast<std::size_t>(std::find_if(layout->segments.begin(), layout->segments.end(), [&](const layout::SegmentedSegment& candidate)
					{ return std::any_of(candidate.sections.begin(), candidate.sections.end(), [&](const layout::SegmentedSectionPlacement& placement) { return placement.module == m && placement.section == s; }); }) - layout->segments.begin());
				const auto target_section = context.modules[target_module].symbols[relocation.target].section;
				std::size_t target_segment = source_segment;
				if (target_section)
					for (std::size_t i = 0; i < layout->segments.size(); ++i)
						if (std::any_of(layout->segments[i].sections.begin(), layout->segments[i].sections.end(), [&](const layout::SegmentedSectionPlacement& placement) { return placement.module == target_module && placement.section == *target_section; })) { target_segment = i; break; }
				const auto target_relative = target_address + static_cast<std::uint64_t>(relocation.addend);
				if (source_segment >= segment_bases.size() || target_segment >= segment_bases.size())
				{
					report(context, DiagCode::JWL4003, "NE relocation references an invalid segment", target_symbol.name);
					return std::nullopt;
				}
				const auto patch_offset = static_cast<std::size_t>(source_offset);
				if (relocation.encoding == RelocationEncoding::Segment)
				{
					relocation_patches.emplace_back(patch_offset, static_cast<std::uint16_t>(target_relative));
				}
				else
				{
					relocation_patches.emplace_back(patch_offset, static_cast<std::uint16_t>(target_relative));
					relocation_patches.emplace_back(patch_offset + 2, static_cast<std::uint16_t>(target_segment + 1));
				}
				(void)source_segment;
			}
		}

		const auto entry_name = is_driver ? std::optional<std::string>{"DriverProc"} : infer_entry_point(context.options, TargetMachine::I86);
		std::uint16_t entry_segment = 1;
		std::uint16_t entry_offset = 0;
		if (entry_name)
		{
			bool found = false;
			for (std::size_t m = 0; m < context.modules.size() && !found; ++m)
			for (const auto& symbol : context.modules[m].symbols)
				if ((symbol.name == *entry_name || (is_driver && symbol.name == "_DriverProc@16")) && symbol.section)
					{
						for (std::size_t i = 0; i < layout->segments.size(); ++i)
							for (const auto& placement : layout->segments[i].sections)
								if (placement.module == m && placement.section == *symbol.section)
								{
									if (i + 1 > std::numeric_limits<std::uint8_t>::max())
									{
										report(context, DiagCode::JWL5002, "NE entry segment ordinal exceeds 255", *entry_name);
										return std::nullopt;
									}
									entry_segment = static_cast<std::uint16_t>(i + 1);
									const auto relative = static_cast<std::uint64_t>(placement.offset) + symbol.value;
									if (relative > std::numeric_limits<std::uint16_t>::max())
									{
										report(context, DiagCode::JWL5002, "NE entry offset exceeds 16-bit range", *entry_name);
										return std::nullopt;
									}
									entry_offset = static_cast<std::uint16_t>(relative);
									found = true;
									break;
								}
					}
			if (!found)
			{
				report(context, DiagCode::JWL3003, "unresolved entry point symbol " + *entry_name, *entry_name);
				return std::nullopt;
			}
		}

		const std::size_t entry_table_offset = ne_header_size;
		struct NeExportEntry { std::uint16_t ordinal; std::uint8_t segment; std::uint16_t offset; std::string name; };
		std::vector<NeExportEntry> exports;
		const auto find_export = [&](std::string name, std::optional<std::uint16_t> ordinal) -> std::optional<NeExportEntry>
		{
			const std::string lookup = name;
			for (std::size_t m = 0; m < context.modules.size(); ++m)
				for (const auto& symbol : context.modules[m].symbols)
					if ((symbol.name == lookup || (symbol.name == "_" + lookup) || (lookup == "DriverProc" && symbol.name == "_DriverProc@16") || (lookup == "WEP" && symbol.name == "_WEP@4")) && symbol.section)
						for (std::size_t i = 0; i < layout->segments.size(); ++i)
							for (const auto& placement : layout->segments[i].sections)
								if (placement.module == m && placement.section == *symbol.section && i < 254)
								{
									const auto offset = static_cast<std::uint64_t>(placement.offset) + symbol.value;
									if (offset <= std::numeric_limits<std::uint16_t>::max())
										return NeExportEntry{ordinal.value_or(static_cast<std::uint16_t>(exports.size() + 1)), static_cast<std::uint8_t>(i + 1), static_cast<std::uint16_t>(offset), std::move(name)};
								}
			return std::nullopt;
		};
		if (definition)
			for (const auto& exported : definition->exports)
			{
				auto entry = find_export(exported.internal_name.value_or(exported.name), exported.ordinal);
				if (!entry)
				{
					report(context, DiagCode::JWL3004, "NE export symbol has no segment definition", exported.name);
					return std::nullopt;
				}
				entry->name = exported.noname ? std::string{} : exported.name;
				exports.push_back(std::move(*entry));
			}
		if (is_driver)
			for (const auto* driver_export : { "DriverProc", "WEP" })
				if (std::none_of(exports.begin(), exports.end(), [&](const NeExportEntry& entry) { return entry.name == driver_export; }))
				{
					auto entry = find_export(driver_export, std::nullopt);
					if (entry) exports.push_back(std::move(*entry));
				}
		std::sort(exports.begin(), exports.end(), [](const NeExportEntry& left, const NeExportEntry& right) { return left.ordinal < right.ordinal; });
		for (std::size_t i = 1; i < exports.size(); ++i)
			if (exports[i].ordinal == exports[i - 1].ordinal)
			{
				report(context, DiagCode::JWL5002, "duplicate NE export ordinal", exports[i].name);
				return std::nullopt;
			}
		std::vector<std::byte> entry_table;
		std::uint32_t next_ordinal = 1;
		for (const auto& entry : exports)
		{
			if (entry.ordinal < next_ordinal || entry.ordinal > 65535)
			{
				report(context, DiagCode::JWL5002, "NE export ordinal out of range", entry.name);
				return std::nullopt;
			}
			while (next_ordinal < entry.ordinal)
			{
				entry_table.push_back(std::byte{1});
				entry_table.push_back(std::byte{0});
				++next_ordinal;
			}
			entry_table.push_back(std::byte{1});
			entry_table.push_back(static_cast<std::byte>(entry.segment));
			entry_table.push_back(std::byte{0});
			entry_table.push_back(static_cast<std::byte>(entry.offset & 0xFFU));
			entry_table.push_back(static_cast<std::byte>(entry.offset >> 8));
			++next_ordinal;
		}
		if (exports.empty()) entry_table.clear();
		else entry_table.push_back(std::byte{0});
		if (entry_table.size() > 0xFFFF)
		{
			report(context, DiagCode::JWL5002, "NE entry table exceeds 65535 bytes");
			return std::nullopt;
		}
		const std::size_t entry_table_size = entry_table.size();
		const std::size_t segment_table_offset = entry_table_offset + entry_table_size;
		const std::size_t resource_table_offset = segment_table_offset + entries.size() * segment_record_size;
		const std::size_t resident_names_offset = resource_table_offset + 2;
		std::vector<std::byte> resident_table;
		const auto append_resident = [&](const std::string& name, std::uint16_t ordinal)
		{
			if (name.size() > 255) return false;
			resident_table.push_back(static_cast<std::byte>(name.size()));
			for (const char ch : name) resident_table.push_back(static_cast<std::byte>(ch));
			resident_table.push_back(static_cast<std::byte>(ordinal & 0xFFU));
			resident_table.push_back(static_cast<std::byte>(ordinal >> 8));
			return true;
		};
		if (!append_resident(context.options.output_path.stem().string(), 0))
		{
			report(context, DiagCode::JWL5002, "NE module name exceeds 255 characters");
			return std::nullopt;
		}
		for (const auto& entry : exports)
			if (!entry.name.empty() && !append_resident(entry.name, entry.ordinal))
			{
				report(context, DiagCode::JWL5002, "NE export name exceeds 255 characters", entry.name);
				return std::nullopt;
			}
		resident_table.push_back(std::byte{0});
		const std::size_t module_refs_offset = resident_names_offset + resident_table.size();
		const std::size_t imported_names_offset = module_refs_offset;
		const std::size_t nonresident_offset = imported_names_offset;
		const std::size_t header_offset = (mz_header_size + alignment - 1) & ~(alignment - 1);
		const std::size_t image_data_offset = (header_offset + module_refs_offset + alignment - 1) & ~(alignment - 1);
		const std::size_t resident_names = header_offset + resident_names_offset;
		std::vector<std::byte> output(image_data_offset + segment_data.size(), std::byte{0});
		put16(output, 0, 0x5A4D);
		put16(output, 2, static_cast<std::uint16_t>(output.size() % 512));
		put16(output, 4, static_cast<std::uint16_t>((output.size() + 511) / 512));
		put16(output, 8, static_cast<std::uint16_t>(header_offset / 16));
		put32(output, 60, static_cast<std::uint32_t>(header_offset));

		const auto ne = header_offset;
		put16(output, ne, 0x454E);
		put16(output, ne + 4, static_cast<std::uint16_t>(entry_table_offset));
		put16(output, ne + 6, static_cast<std::uint16_t>(entry_table_size));
		put32(output, ne + 8, 0);
		const bool has_single_data = is_driver || std::any_of(layout->segments.begin(), layout->segments.end(), [](const layout::SegmentedSegment& segment) { return segment.single_data; });
		const std::uint16_t subsystem_flags = context.options.subsystem == SubsystemMode::Console ? ne_console : ne_gui;
		put16(output, ne + 12, static_cast<std::uint16_t>(subsystem_flags | (is_dll ? ne_library : 0) | (has_single_data ? module_singledat : 0)));
		put16(output, ne + 14, static_cast<std::uint16_t>(layout->dgroup_segment ? *layout->dgroup_segment + 1 : 0));
		put16(output, ne + 16, 0);
		put16(output, ne + 18, 0);
		put16(output, ne + 20, entry_offset);
		put16(output, ne + 22, entry_segment);
		put16(output, ne + 24, 0);
		put16(output, ne + 26, 0);
		put16(output, ne + 28, static_cast<std::uint16_t>(entries.size()));
		put16(output, ne + 30, 0);
		put16(output, ne + 32, 0);
		put16(output, ne + 34, static_cast<std::uint16_t>(segment_table_offset));
		put16(output, ne + 36, static_cast<std::uint16_t>(resource_table_offset));
		put16(output, ne + 38, static_cast<std::uint16_t>(resident_names_offset));
		put16(output, ne + 40, static_cast<std::uint16_t>(module_refs_offset));
		put16(output, ne + 42, static_cast<std::uint16_t>(imported_names_offset));
		put32(output, ne + 44, static_cast<std::uint32_t>(nonresident_offset));
		output[ne + 48] = std::byte{0};
		output[ne + 49] = std::byte{0};
		output[ne + 50] = std::byte{4};
		output[ne + 51] = std::byte{0};
		output[ne + 52] = std::byte{0};
		output[ne + 53] = std::byte{0};
		output[ne + 54] = std::byte{2};
		output[ne + 55] = std::byte{0};
		put16(output, ne + 56, 0);
		put16(output, ne + 58, 0);
		put16(output, ne + 60, 0);
		put16(output, ne + 62, 0x0300);
		std::copy(entry_table.begin(), entry_table.end(), output.begin() + static_cast<std::ptrdiff_t>(ne + entry_table_offset));

		for (std::size_t i = 0; i < entries.size(); ++i)
		{
			const std::size_t offset = ne + segment_table_offset + i * segment_record_size;
			const auto file_sector = (image_data_offset + static_cast<std::size_t>(entries[i].offset) * alignment) / alignment;
			if (file_sector > std::numeric_limits<std::uint16_t>::max())
			{
				report(context, DiagCode::JWL5001, "NE segment file offset exceeds format limits");
				return std::nullopt;
			}
			put16(output, offset, static_cast<std::uint16_t>(file_sector));
			put16(output, offset + 2, entries[i].length);
			put16(output, offset + 4, entries[i].flags);
			put16(output, offset + 6, entries[i].minimum);
		}
		put16(output, ne + resource_table_offset, 0);
		std::copy(resident_table.begin(), resident_table.end(), output.begin() + static_cast<std::ptrdiff_t>(resident_names));
		std::copy(segment_data.begin(), segment_data.end(), output.begin() + static_cast<std::ptrdiff_t>(image_data_offset));
		for (const auto& [offset, value] : relocation_patches) put16(output, image_data_offset + offset, value);
		(void)definition;
		return output;
	}
}
