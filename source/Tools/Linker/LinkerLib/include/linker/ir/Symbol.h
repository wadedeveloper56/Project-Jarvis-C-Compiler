#pragma once

#include <linker/ir/Section.h>
#include <cstdint>
#include <optional>
#include <string>

namespace linker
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
