#pragma once

#include <linker/ir/LinkerContext.h>
#include <optional>
#include <span>
#include <string_view>

namespace linker
{
	[[nodiscard]] bool parse_options(
		std::span<const std::string_view> arguments,
		LinkOptions& options,
		DiagnosticEngine& diagnostics);
}
