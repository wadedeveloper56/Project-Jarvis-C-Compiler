#pragma once

#include <jwlink2/ir/LinkerContext.h>
#include <jwlink2/parse/CoffArchive.h>
#include <jwlink2/parse/DefFile.h>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace jwlink2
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
