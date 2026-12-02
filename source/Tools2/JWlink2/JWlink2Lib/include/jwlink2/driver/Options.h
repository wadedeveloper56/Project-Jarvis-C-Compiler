#pragma once

#include <jwlink2/ir/LinkerContext.h>
#include <optional>
#include <span>
#include <string_view>

namespace jwlink2
{
	[[nodiscard]] bool parse_options(
		std::span<const std::string_view> arguments,
		LinkOptions& options,
		DiagnosticEngine& diagnostics);
}
