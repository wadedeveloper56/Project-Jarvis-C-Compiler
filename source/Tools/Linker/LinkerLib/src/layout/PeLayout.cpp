#include "pch.h"
#include <jwlink2/layout/PeLayout.h>

#include <algorithm>
#include <cctype>
#include <limits>
#include <string_view>

namespace jwlink2::layout
{
	namespace
	{
		constexpr std::uint32_t image_scn_cnt_code = 0x00000020;
		constexpr std::uint32_t image_scn_cnt_initialized_data = 0x00000040;
		constexpr std::uint32_t image_scn_cnt_uninitialized_data = 0x00000080;
		constexpr std::uint32_t image_scn_mem_discardable = 0x02000000;
		constexpr std::uint32_t image_scn_mem_execute = 0x20000000;
		constexpr std::uint32_t image_scn_mem_read = 0x40000000;
		constexpr std::uint32_t image_scn_mem_write = 0x80000000;

		bool align_up(std::uint64_t value, std::uint64_t alignment, std::uint64_t& aligned)
		{
			if (alignment == 0 || value > std::numeric_limits<std::uint64_t>::max() - (alignment - 1)) return false;
			aligned = (value + alignment - 1) / alignment * alignment;
			return true;
		}

		bool equals_ascii(std::string_view left, std::string_view right)
		{
			if (left.size() != right.size()) return false;
			for (std::size_t i = 0; i < left.size(); ++i)
			{
				const auto a = static_cast<unsigned char>(left[i]);
				const auto b = static_cast<unsigned char>(right[i]);
				if (std::tolower(a) != std::tolower(b)) return false;
			}
			return true;
		}

		bool contains_ascii(std::string_view value, std::string_view part)
		{
			if (part.empty() || value.size() < part.size()) return false;
			for (std::size_t offset = 0; offset <= value.size() - part.size(); ++offset)
				if (equals_ascii(value.substr(offset, part.size()), part)) return true;
			return false;
		}

		std::uint32_t source_characteristics(const Section& section, bool driver)
		{
			const auto name = std::string_view(section.name);
			std::uint32_t characteristics = image_scn_mem_read;
			if (equals_ascii(name, ".text") || equals_ascii(name, "code"))
				characteristics |= image_scn_cnt_code | image_scn_mem_execute;
			else if (equals_ascii(name, ".bss"))
				characteristics |= image_scn_cnt_uninitialized_data | image_scn_mem_write;
			else
			{
				characteristics |= image_scn_cnt_initialized_data;
				if (!equals_ascii(name, ".rdata") && !equals_ascii(name, ".pdata") && !equals_ascii(name, ".xdata"))
					characteristics |= image_scn_mem_write;
			}
			if ((section.characteristics & SectionDiscardable) != 0 || (driver && contains_ascii(name, "INIT")))
				characteristics |= image_scn_mem_discardable;
			return characteristics;
		}

		std::uint32_t synthesized_characteristics(const PeSection& section)
		{
			if (section.characteristics != 0) return section.characteristics;
			return image_scn_cnt_initialized_data | image_scn_mem_read | image_scn_mem_write;
		}

		void report_overflow(LinkerContext& context)
		{
			context.diagnostics.report({Severity::Error, DiagCode::JWL5003, "PE image layout exceeds 32-bit addressable limits", std::nullopt, std::nullopt, std::nullopt});
		}
	}

	std::optional<PeLayout> build_pe_layout(
		LinkerContext& context,
		const ResolutionResult& resolution,
		std::vector<PeSection> synthesized_sections)
	{
		PeLayout result;
		result.placements.resize(context.modules.size());
		for (std::size_t module = 0; module < context.modules.size(); ++module)
			result.placements[module].resize(context.modules[module].sections.size());

		for (std::size_t module = 0; module < context.modules.size(); ++module)
		{
			for (std::size_t section_index = 0; section_index < context.modules[module].sections.size(); ++section_index)
			{
				if (module < resolution.live_sections.size() && section_index < resolution.live_sections[module].size() && !resolution.live_sections[module][section_index]) continue;
				const auto& source = context.modules[module].sections[section_index];
				if (equals_ascii(source.name, ".reloc")) continue;
				PeSection section;
				section.name = source.name;
				section.data = source.data;
				const auto virtual_size = std::max<std::uint64_t>(source.data.size(), source.virtual_size);
				if (virtual_size > std::numeric_limits<std::uint32_t>::max())
				{
					report_overflow(context);
					return std::nullopt;
				}
				section.virtual_size = static_cast<std::uint32_t>(virtual_size);
				section.characteristics = source_characteristics(source, context.options.output_kind == OutputKind::Driver);
				section.source = PeSectionPlacement{module, section_index, 0, 0};
				result.sections.push_back(std::move(section));
			}
		}
		for (auto& section : synthesized_sections)
		{
			section.characteristics = synthesized_characteristics(section);
			section.source.reset();
			const auto virtual_size = std::max<std::uint64_t>(section.data.size(), section.virtual_size);
			if (virtual_size > std::numeric_limits<std::uint32_t>::max())
			{
				report_overflow(context);
				return std::nullopt;
			}
			section.virtual_size = static_cast<std::uint32_t>(virtual_size);
			result.sections.push_back(std::move(section));
		}

		if (result.sections.size() > std::numeric_limits<std::uint16_t>::max())
		{
			report_overflow(context);
			return std::nullopt;
		}
		const auto machine = context.options.machine.value_or(context.modules.empty() ? TargetMachine::X86 : context.modules.front().machine);
		const std::uint64_t optional_header_size = machine == TargetMachine::X64 ? 240 : 224;
		const std::uint64_t headers_end = 0x80 + 4 + 20 + optional_header_size + result.sections.size() * 40;
		std::uint64_t size_of_headers = 0;
		if (!align_up(headers_end, pe_file_alignment, size_of_headers) || size_of_headers > std::numeric_limits<std::uint32_t>::max())
		{
			report_overflow(context);
			return std::nullopt;
		}
		result.size_of_headers = static_cast<std::uint32_t>(size_of_headers);

		std::uint64_t next_rva = pe_section_alignment;
		std::uint64_t next_raw = size_of_headers;
		for (std::size_t index = 0; index < result.sections.size(); ++index)
		{
			auto& section = result.sections[index];
			std::uint64_t aligned_rva = 0;
			std::uint64_t aligned_raw = 0;
			std::uint64_t raw_size = 0;
			if (!align_up(next_rva, pe_section_alignment, aligned_rva) ||
				!align_up(next_raw, pe_file_alignment, aligned_raw) ||
				!align_up(section.data.size(), pe_file_alignment, raw_size) ||
				aligned_rva > std::numeric_limits<std::uint32_t>::max() ||
				aligned_raw > std::numeric_limits<std::uint32_t>::max() ||
				raw_size > std::numeric_limits<std::uint32_t>::max() ||
				section.virtual_size > std::numeric_limits<std::uint32_t>::max() ||
				aligned_rva + section.virtual_size > std::numeric_limits<std::uint32_t>::max() ||
				aligned_raw + raw_size > std::numeric_limits<std::uint32_t>::max())
			{
				report_overflow(context);
				return std::nullopt;
			}
			section.relative_virtual_address = static_cast<std::uint32_t>(aligned_rva);
			section.raw_file_offset = static_cast<std::uint32_t>(aligned_raw);
			section.raw_data_size = static_cast<std::uint32_t>(raw_size);
			if (section.source)
			{
				auto placement = *section.source;
				placement.relative_virtual_address = section.relative_virtual_address;
				placement.raw_file_offset = section.raw_file_offset;
				result.placements[placement.module][placement.section] = placement;
				section.source = placement;
			}
			next_rva = aligned_rva + std::max<std::uint64_t>(section.virtual_size, 1);
			next_raw = aligned_raw + raw_size;
		}
		std::uint64_t image_size = 0;
		if (!align_up(next_rva, pe_section_alignment, image_size) || image_size > std::numeric_limits<std::uint32_t>::max())
		{
			report_overflow(context);
			return std::nullopt;
		}
		result.size_of_image = static_cast<std::uint32_t>(image_size);
		return result;
	}
}
