#pragma once

#include <jwlink2/ir/LinkerContext.h>
#include <jwlink2/parse/DefFile.h>
#include <jwlink2/resolve/SymbolResolver.h>

#include <optional>
#include <vector>

namespace jwlink2::emit
{
	[[nodiscard]] std::optional<std::vector<std::byte>> emit_pe_binary(
		LinkerContext& context,
		const ResolutionResult& resolution,
		const std::optional<parse::DefFile>& definition = std::nullopt);
}
