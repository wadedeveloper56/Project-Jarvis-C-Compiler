#pragma once

#include <jwlink2/parse/CoffArchive.h>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace jwlink2::emit
{
	struct CoffImport
	{
		std::string import_name;
		std::string dll_name;
		std::uint16_t machine = 0x014C;
		std::uint32_t timestamp = 0;
		std::uint16_t hint_or_ordinal = 0;
		parse::CoffImportType import_type = parse::CoffImportType::Code;
		parse::CoffImportNameType name_type = parse::CoffImportNameType::Name;
		std::optional<std::string> export_as_name;
	};

	[[nodiscard]] std::optional<std::vector<std::byte>> generate_coff_import_library(
		std::span<const CoffImport> imports);
}
