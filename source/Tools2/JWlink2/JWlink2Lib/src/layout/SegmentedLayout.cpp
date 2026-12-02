#include "pch.h"
#include <jwlink2/layout/SegmentedLayout.h>

#include <algorithm>
#include <limits>
#include <string>
#include <unordered_map>

namespace jwlink2::layout
{
	namespace
	{
		constexpr std::uint64_t paragraph_size = 16;
		constexpr std::uint64_t maximum_segment_size = 0x10000;

		void report(LinkerContext& context, DiagCode code, std::string message, const std::string& module)
		{
			context.diagnostics.report({Severity::Error, code, std::move(message), std::nullopt, module, std::nullopt});
		}

		bool align_paragraph(std::uint64_t value, std::uint64_t& aligned)
		{
			if (value > std::numeric_limits<std::uint64_t>::max() - (paragraph_size - 1)) return false;
			aligned = (value + paragraph_size - 1) & ~(paragraph_size - 1);
			return true;
		}
	}

	std::optional<SegmentedLayout> build_segmented_layout(
		LinkerContext& context,
		const ResolutionResult& resolution)
	{
		SegmentedLayout result;
		std::unordered_map<std::string, std::size_t> named_groups;
		for (std::size_t m = 0; m < context.modules.size(); ++m)
		{
			for (std::size_t s = 0; s < context.modules[m].sections.size(); ++s)
			{
				if (m < resolution.live_sections.size() && s < resolution.live_sections[m].size() && !resolution.live_sections[m][s]) continue;
				const auto& section = context.modules[m].sections[s];
				const bool is_dgroup = section.group == "DGROUP";
				const std::string key = is_dgroup ? "DGROUP" : context.modules[m].module_name + "#" + std::to_string(s);
				std::size_t index = 0;
				const auto existing = named_groups.find(key);
				if (existing != named_groups.end()) index = existing->second;
				else
				{
					SegmentedSegment segment;
					segment.name = is_dgroup ? "DGROUP" : section.name;
					segment.group = section.group;
					segment.fixed = true;
					segment.preload = true;
					index = result.segments.size();
					result.segments.push_back(std::move(segment));
					named_groups.emplace(key, index);
					if (is_dgroup) result.dgroup_segment = index;
				}

				auto& segment = result.segments[index];
				std::uint64_t offset = 0;
				if (!align_paragraph(segment.virtual_size, offset))
				{
					report(context, DiagCode::JWL4001, "16-bit segment layout overflow", context.modules[m].module_name);
					return std::nullopt;
				}
				const std::uint64_t section_size = std::max<std::uint64_t>(section.data.size(), section.virtual_size);
				if (section_size > maximum_segment_size || offset > maximum_segment_size - section_size)
				{
					report(context, is_dgroup ? DiagCode::JWL4002 : DiagCode::JWL4001,
						is_dgroup ? "DGROUP exceeds 65536 bytes" : "16-bit segment exceeds 65536 bytes", context.modules[m].module_name);
					return std::nullopt;
				}
				segment.sections.push_back({m, s, static_cast<std::uint32_t>(offset)});
				const auto required = static_cast<std::size_t>(offset + section.data.size());
				if (segment.data.size() < required) segment.data.resize(required, std::byte{0});
				std::copy(section.data.begin(), section.data.end(), segment.data.begin() + static_cast<std::ptrdiff_t>(offset));
				segment.virtual_size = static_cast<std::uint32_t>(offset + section_size);
				segment.fixed = segment.fixed && (section.characteristics & SectionMovable) == 0;
				segment.preload = segment.preload && (section.characteristics & SectionDiscardable) == 0;
				segment.single_data = segment.single_data || (section.characteristics & SectionSingleData) != 0;
			}
		}
		return result;
	}
}
