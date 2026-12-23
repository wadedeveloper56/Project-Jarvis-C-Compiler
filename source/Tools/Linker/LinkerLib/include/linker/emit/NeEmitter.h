#pragma once

#include <linker/ir/LinkerContext.h>
#include <linker/parse/DefFile.h>
#include <linker/resolve/SymbolResolver.h>

#include <optional>
#include <vector>

namespace linker::emit
{
	[[nodiscard]] std::optional<std::vector<std::byte>> emit_ne_binary(
		LinkerContext& context,
		const ResolutionResult& resolution,
		const std::optional<parse::DefFile>& definition = std::nullopt);
}
