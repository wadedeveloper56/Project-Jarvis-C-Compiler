#pragma once

#include <jwlink2/ir/Section.h>
#include <cstdint>
#include <optional>
#include <string>

namespace jwlink2
{
	enum class SymbolBinding : std::uint8_t
	{
		Local,
		Global,
		Weak,
		Undefined,
		Absolute,
		Import,
	};

	struct Symbol
	{
		std::string name;
		SymbolBinding binding = SymbolBinding::Undefined;
		std::optional<SectionId> section;
		std::uint64_t value = 0;
		std::uint32_t auxiliary_index = 0;
		std::optional<std::string> import_dll_name;
		std::uint16_t import_hint_or_ordinal = 0;
		bool import_by_ordinal = false;
	};
}
