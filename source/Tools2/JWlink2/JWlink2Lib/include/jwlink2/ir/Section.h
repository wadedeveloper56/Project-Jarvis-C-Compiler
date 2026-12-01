#pragma once

#include <jwlink2/ir/Relocation.h>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace jwlink2
{
	using SectionId = std::uint32_t;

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
