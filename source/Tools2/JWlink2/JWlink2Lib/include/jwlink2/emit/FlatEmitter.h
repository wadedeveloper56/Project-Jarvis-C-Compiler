#pragma once

#include <jwlink2/ir/LinkerContext.h>
#include <jwlink2/resolve/SymbolResolver.h>
#include <optional>
#include <vector>

namespace jwlink2::emit
{
	[[nodiscard]] std::optional<std::vector<std::byte>> emit_flat_binary(
		LinkerContext& context,
		const ResolutionResult& resolution,
		BinaryFormat format);
}
