#pragma once

#include <linker/ir/LinkerContext.h>
#include <linker/parse/CoffArchive.h>
#include <linker/parse/DefFile.h>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace linker
{
	struct ResolutionResult
	{
		std::optional<SymbolId> entry_symbol;
		std::vector<std::vector<bool>> live_sections;
	};

	[[nodiscard]] std::optional<ResolutionResult> resolve_symbols(
		LinkerContext& context,
		const std::vector<parse::CoffArchive>& archives = {},
		const std::optional<parse::DefFile>& definition = std::nullopt);
}
