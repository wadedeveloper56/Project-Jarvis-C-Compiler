#pragma once

#include <jwlink2/ir/Relocation.h>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace jwlink2
{
	using SectionId = std::uint32_t;

	enum SectionCharacteristics : std::uint32_t
	{
		SectionMovable = 0x0001,
		SectionDiscardable = 0x0002,
		SectionSingleData = 0x0004,
	};

	struct Section
	{
		std::string name;
		std::string group;
		std::string class_name;
		std::vector<std::byte> data;
		std::uint64_t virtual_size = 0;
		std::uint32_t alignment = 1;
		std::uint32_t characteristics = 0;
		std::vector<Relocation> relocations;
	};
}
