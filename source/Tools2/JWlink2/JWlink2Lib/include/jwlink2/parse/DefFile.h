#pragma once

#include <jwlink2/diag/DiagnosticEngine.h>
#include <cstddef>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace jwlink2::parse
{
	struct DefExport
	{
		std::string name;
		std::optional<std::string> internal_name;
		std::optional<std::uint16_t> ordinal;
		bool noname = false;
		bool is_private = false;
	};

	struct DefFile
	{
		std::optional<std::string> library_name;
		std::vector<DefExport> exports;
	};

	[[nodiscard]] std::optional<DefFile> parse_def_file(
		std::span<const std::byte> bytes,
		std::string_view source_name,
		DiagnosticEngine& diagnostics);
}
