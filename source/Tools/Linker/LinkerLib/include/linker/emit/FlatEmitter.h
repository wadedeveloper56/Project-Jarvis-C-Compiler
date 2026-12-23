#pragma once

#include <linker/ir/LinkerContext.h>
#include <linker/resolve/SymbolResolver.h>
#include <optional>
#include <vector>

namespace linker::emit
{
	[[nodiscard]] std::optional<std::vector<std::byte>> emit_flat_binary(
		LinkerContext& context,
		const ResolutionResult& resolution,
		BinaryFormat format);
}
