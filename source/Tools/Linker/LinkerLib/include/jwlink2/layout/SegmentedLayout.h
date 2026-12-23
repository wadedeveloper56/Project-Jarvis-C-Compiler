#pragma once

#include <jwlink2/ir/LinkerContext.h>
#include <jwlink2/resolve/SymbolResolver.h>

#include <optional>
#include <vector>

namespace jwlink2::layout
{
	struct SegmentedSectionPlacement
	{
		std::size_t module = 0;
		std::size_t section = 0;
		std::uint32_t offset = 0;
	};

	struct SegmentedSegment
	{
		std::string name;
		std::string group;
		std::vector<std::byte> data;
		std::uint32_t virtual_size = 0;
		bool fixed = true;
		bool preload = true;
		bool single_data = false;
		std::vector<SegmentedSectionPlacement> sections;
	};

	struct SegmentedLayout
	{
		std::vector<SegmentedSegment> segments;
		std::optional<std::size_t> dgroup_segment;
	};

	[[nodiscard]] std::optional<SegmentedLayout> build_segmented_layout(
		LinkerContext& context,
		const ResolutionResult& resolution);
}
