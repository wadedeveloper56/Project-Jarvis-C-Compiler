#pragma once

#include <cstdint>
#include <variant>
#include <cstddef>
#include <vector>

namespace jwlink2
{
	using SymbolId = std::uint32_t;

	enum class RelocationEncoding : std::uint8_t
	{
		Absolute,
		PcRelative,
		Segment,
		FarPointer,
		SectionRelative,
	};

	struct CoffRelocationData
	{
		std::uint16_t machine = 0;
		std::uint16_t type = 0;
	};

	struct OmfFixupData
	{
		std::uint8_t location_type = 0;
		std::uint8_t frame_method = 0;
		std::uint8_t target_method = 0;
		std::uint16_t frame_datum = 0;
		std::uint16_t target_datum = 0;
		bool self_relative = false;
		bool segment_relative = false;
		bool frame_threaded = false;
		bool target_threaded = false;
		std::vector<std::byte> raw_subrecord;
	};

	struct Relocation
	{
		std::uint64_t offset = 0;
		RelocationEncoding encoding = RelocationEncoding::Absolute;
		std::uint8_t width = 0;
		SymbolId target = 0;
		std::int64_t addend = 0;
		std::variant<CoffRelocationData, OmfFixupData> details = CoffRelocationData{};
	};

	struct OmfFixupRecord
	{
		std::uint32_t section_index = 0;
		std::uint64_t data_record_offset = 0;
		bool is_32_bit = false;
		std::vector<std::byte> payload;
	};
}
