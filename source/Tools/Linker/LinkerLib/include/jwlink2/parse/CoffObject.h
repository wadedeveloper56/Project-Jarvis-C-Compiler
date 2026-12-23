#pragma once

#include <jwlink2/diag/DiagnosticEngine.h>
#include <jwlink2/ir/InputModule.h>
#include <cstddef>
#include <optional>
#include <span>
#include <string_view>

namespace jwlink2::parse
{
	[[nodiscard]] std::optional<InputModule> parse_coff_object(
		std::span<const std::byte> bytes,
		std::string_view module_name,
		DiagnosticEngine& diagnostics);
}
