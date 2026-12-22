#include "pch.h"
#include <jwlink2/emit/MzEmitter.h>

#include <jwlink2/io/FormatHeaders.h>
#include <jwlink2/layout/SegmentedLayout.h>
#include <jwlink2/resolve/EntryPoint.h>

#include <algorithm>
#include <limits>
#include <string>
#include <utility>

namespace jwlink2::emit
{
	namespace
	{
		constexpr std::size_t mz_header_size = 64;
		constexpr std::size_t relocation_entry_size = 4;
		constexpr std::uint64_t paragraph_size = 16;

		void report(LinkerContext& context, DiagCode code, std::string message, std::optional<std::string> symbol = {})
		{
			context.diagnostics.report({Severity::Error, code, std::move(message), std::nullopt, std::nullopt, std::move(symbol)});
		}

		void write_u16(std::vector<std::byte>& bytes, std::size_t offset, std::uint16_t value)
		{
			bytes[offset] = static_cast<std::byte>(value & 0xFFU);
			bytes[offset + 1] = static_cast<std::byte>(value >> 8);
		}

		void write_u32(std::vector<std::byte>& bytes, std::size_t offset, std::uint32_t value)
		{
			write_u16(bytes, offset, static_cast<std::uint16_t>(value));
			write_u16(bytes, offset + 2, static_cast<std::uint16_t>(value >> 16));
		}
	}

	std::optional<std::vector<std::byte>> emit_mz_binary(LinkerContext& context, const ResolutionResult& resolution)
	{
		for (const auto& module : context.modules)
			for (const auto& symbol : module.symbols)
				if (symbol.binding == SymbolBinding::Import)
				{
					context.diagnostics.report({Severity::Error, DiagCode::JWL3006, "DOS MZ output does not support dynamic imports", std::nullopt, module.module_name, symbol.name});
					return std::nullopt;
				}
		auto layout = layout::build_segmented_layout(context, resolution);
		if (!layout) return std::nullopt;
		std::vector<std::byte> image;
		std::vector<std::pair<std::uint16_t, std::uint16_t>> relocations;
		std::vector<std::pair<std::uint64_t, std::uint16_t>> patches;
		std::vector<std::vector<std::optional<std::uint64_t>>> section_addresses(context.modules.size());
		for (const auto& segment : layout->segments)
		{
			const std::uint64_t segment_base = (image.size() + paragraph_size - 1) & ~(paragraph_size - 1);
			if (segment_base > std::numeric_limits<std::uint16_t>::max() * paragraph_size)
			{
				report(context, DiagCode::JWL4001, "DOS MZ segment base exceeds 16-bit address space");
				return std::nullopt;
			}
			image.resize(static_cast<std::size_t>(segment_base), std::byte{0});
			image.insert(image.end(), segment.data.begin(), segment.data.end());
			for (const auto& placement : segment.sections)
			{
				section_addresses[placement.module].resize(context.modules[placement.module].sections.size());
				section_addresses[placement.module][placement.section] = segment_base + placement.offset;
			}
		}
		std::vector<std::vector<std::uint64_t>> symbol_addresses(context.modules.size());
		for (std::size_t m = 0; m < context.modules.size(); ++m)
		{
			symbol_addresses[m].resize(context.modules[m].symbols.size());
			for (std::size_t i = 0; i < context.modules[m].symbols.size(); ++i)
			{
				const auto& symbol = context.modules[m].symbols[i];
				if (symbol.section && *symbol.section < section_addresses[m].size() && section_addresses[m][*symbol.section])
					symbol_addresses[m][i] = *section_addresses[m][*symbol.section] + symbol.value;
				else symbol_addresses[m][i] = symbol.value;
			}
		}
		for (const auto& segment : layout->segments)
		{
			const std::uint64_t segment_base = [&]()
			{
				for (const auto& placement : segment.sections)
					if (section_addresses[placement.module][placement.section]) return *section_addresses[placement.module][placement.section] - placement.offset;
				return std::uint64_t{0};
			}();
			for (const auto& placement : segment.sections)
			{
				const auto& source = context.modules[placement.module].sections[placement.section];
				for (const auto& relocation : source.relocations)
				{
					if (relocation.target >= context.modules[placement.module].symbols.size() || relocation.width != 2 ||
						relocation.offset > source.data.size() || relocation.width > source.data.size() - relocation.offset)
					{
						report(context, DiagCode::JWL4003, "unsupported or out-of-range DOS MZ relocation");
						return std::nullopt;
					}
					const auto& symbol = context.modules[placement.module].symbols[relocation.target];
					std::uint64_t target = symbol_addresses[placement.module][relocation.target];
					if (symbol.binding == SymbolBinding::Undefined)
					{
						bool found = false;
						for (std::size_t other = 0; other < context.modules.size() && !found; ++other)
							for (std::size_t i = 0; i < context.modules[other].symbols.size(); ++i)
								if (context.modules[other].symbols[i].name == symbol.name && context.modules[other].symbols[i].binding != SymbolBinding::Undefined)
								{
									target = symbol_addresses[other][i];
									found = true;
									break;
								}
						if (!found) { report(context, DiagCode::JWL3001, "unresolved external symbol " + symbol.name, symbol.name); return std::nullopt; }
					}
					if (relocation.encoding != RelocationEncoding::Segment && relocation.encoding != RelocationEncoding::FarPointer)
					{
						report(context, DiagCode::JWL4003, "DOS MZ relocation requires a segment or far-pointer fixup", symbol.name);
						return std::nullopt;
					}
					const std::uint64_t offset = segment_base + placement.offset + relocation.offset;
					const auto field_offset = relocation.encoding == RelocationEncoding::FarPointer ? offset + 2 : offset;
					if (field_offset > image.size() || 2 > image.size() - field_offset || field_offset / paragraph_size > std::numeric_limits<std::uint16_t>::max())
					{
						report(context, DiagCode::JWL4003, "DOS MZ relocation offset exceeds 16-bit range", symbol.name);
						return std::nullopt;
					}
					const auto target_relative = target + static_cast<std::uint64_t>(relocation.addend);
					if (relocation.encoding == RelocationEncoding::FarPointer)
					{
						if (target_relative > std::numeric_limits<std::uint16_t>::max() * paragraph_size)
						{
							report(context, DiagCode::JWL4003, "DOS MZ far-pointer target exceeds 16-bit range", symbol.name);
						return std::nullopt;
						}
						patches.emplace_back(offset, static_cast<std::uint16_t>(target_relative % paragraph_size));
					}
					const auto target_paragraph = target_relative / paragraph_size;
					if (target_paragraph > std::numeric_limits<std::uint16_t>::max())
					{
						report(context, DiagCode::JWL4003, "DOS MZ target segment exceeds 16-bit range", symbol.name);
						return std::nullopt;
					}
					patches.emplace_back(field_offset, static_cast<std::uint16_t>(target_paragraph));
					relocations.emplace_back(static_cast<std::uint16_t>(field_offset % paragraph_size), static_cast<std::uint16_t>(field_offset / paragraph_size));
				}
			}
		}
		if (image.empty()) image.resize(1, std::byte{0});
		const std::size_t relocation_offset = mz_header_size;
		const std::size_t header_size = (relocation_offset + relocations.size() * relocation_entry_size + 15U) & ~std::size_t{15U};
		if (header_size / paragraph_size > std::numeric_limits<std::uint16_t>::max() || image.size() > std::numeric_limits<std::uint32_t>::max() - header_size)
		{
			report(context, DiagCode::JWL4003, "DOS MZ image exceeds format limits");
			return std::nullopt;
		}
		const std::size_t file_size = header_size + image.size();
		std::vector<std::byte> output(file_size, std::byte{0});
		write_u16(output, 0, 0x5A4D);
		write_u16(output, 6, static_cast<std::uint16_t>(relocations.size()));
		write_u16(output, 8, static_cast<std::uint16_t>(header_size / paragraph_size));
		write_u16(output, 10, 0xFFFF);
		write_u16(output, 12, 0xFFFF);
		std::uint16_t entry_cs = 0;
		std::uint16_t entry_ip = 0;
		const auto machine = context.options.machine.value_or(context.modules.empty() ? TargetMachine::I86 : context.modules.front().machine);
		const auto entry_name = infer_entry_point(context.options, machine);
		if (entry_name)
		{
			bool found = false;
			for (std::size_t m = 0; m < context.modules.size() && !found; ++m)
				for (const auto& symbol : context.modules[m].symbols)
					if (symbol.name == *entry_name && symbol.section && *symbol.section < section_addresses[m].size() && section_addresses[m][*symbol.section])
					{
						const auto address = *section_addresses[m][*symbol.section] + symbol.value;
						entry_cs = static_cast<std::uint16_t>(address / paragraph_size);
						entry_ip = static_cast<std::uint16_t>(address % paragraph_size);
						found = true;
						break;
					}
			if (!found)
			{
				report(context, DiagCode::JWL3003, "unresolved entry point symbol " + *entry_name, *entry_name);
				return std::nullopt;
			}
		}
		write_u16(output, 14, 0);
		write_u16(output, 16, 0xFFFE);
		write_u16(output, 18, 0);
		write_u16(output, 20, entry_ip);
		write_u16(output, 22, entry_cs);
		write_u16(output, 24, static_cast<std::uint16_t>(relocation_offset));
		const std::size_t page_count = (file_size + 511U) / 512U;
		write_u16(output, 2, static_cast<std::uint16_t>(file_size % 512U));
		write_u16(output, 4, static_cast<std::uint16_t>(page_count));
		write_u32(output, 60, 0);
		for (std::size_t i = 0; i < relocations.size(); ++i)
		{
			write_u16(output, relocation_offset + i * relocation_entry_size, relocations[i].first);
			write_u16(output, relocation_offset + i * relocation_entry_size + 2, relocations[i].second);
		}
		std::copy(image.begin(), image.end(), output.begin() + static_cast<std::ptrdiff_t>(header_size));
		for (const auto& [offset, value] : patches) write_u16(output, header_size + static_cast<std::size_t>(offset), value);
		return output;
	}
}
