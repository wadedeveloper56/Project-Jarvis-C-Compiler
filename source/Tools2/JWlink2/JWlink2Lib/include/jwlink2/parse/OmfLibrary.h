#pragma once

#include <jwlink2/diag/DiagnosticEngine.h>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace jwlink2::parse
{
	struct OmfImportDefinitionComment
	{
		std::string module_name;
		std::string import_name;
		std::string imported_module;
		std::vector<std::byte> comment_record;
	};

	struct OmfLibraryMember
	{
		std::string module_name;
		std::uint64_t file_offset = 0;
		std::vector<std::byte> object_bytes;
		std::vector<OmfImportDefinitionComment> import_definitions;
	};

	struct OmfLibrary
	{
		std::string library_name;
		std::uint32_t page_size = 0;
		std::uint32_t dictionary_offset = 0;
		std::uint16_t dictionary_block_count = 0;
		std::vector<OmfLibraryMember> members;
		std::vector<std::byte> dictionary;
	};

	[[nodiscard]] std::optional<OmfLibrary> parse_omf_library(
		std::span<const std::byte> bytes,
		std::string_view library_name,
		DiagnosticEngine& diagnostics);
}
