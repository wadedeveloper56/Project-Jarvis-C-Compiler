#pragma once

#include <jwlink2/ir/LinkerContext.h>
#include <jwlink2/resolve/SymbolResolver.h>

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace jwlink2::layout
{
	inline constexpr std::uint32_t pe_file_alignment = 0x200;
	inline constexpr std::uint32_t pe_section_alignment = 0x1000;

	struct PeSectionPlacement
	{
		std::size_t module = 0;
		std::size_t section = 0;
		std::uint32_t relative_virtual_address = 0;
		std::uint32_t raw_file_offset = 0;
	};

	struct PeSection
	{
		std::string name;
		std::vector<std::byte> data;
		std::uint32_t virtual_size = 0;
		std::uint32_t relative_virtual_address = 0;
		std::uint32_t raw_file_offset = 0;
		std::uint32_t raw_data_size = 0;
		std::uint32_t characteristics = 0;
		std::optional<PeSectionPlacement> source;
	};

	struct PeLayout
	{
		std::uint32_t size_of_headers = 0;
		std::uint32_t size_of_image = 0;
		std::vector<PeSection> sections;
		std::vector<std::vector<std::optional<PeSectionPlacement>>> placements;
	};

	[[nodiscard]] std::optional<PeLayout> build_pe_layout(
		LinkerContext& context,
		const ResolutionResult& resolution,
		std::vector<PeSection> synthesized_sections = {});
}
