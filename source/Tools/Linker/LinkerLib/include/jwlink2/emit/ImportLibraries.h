#pragma once

#include <cstddef>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace jwlink2::emit
{
	struct OmfImport
	{
		std::string import_name;
		std::string module_name;
	};

	[[nodiscard]] std::optional<std::vector<std::byte>> generate_omf_import_library(
		std::span<const OmfImport> imports);
}
