#pragma once

#include <linker/diag/DiagnosticEngine.h>
#include <linker/ir/InputModule.h>
#include <cstddef>
#include <optional>
#include <span>
#include <string_view>

namespace linker::parse
{
	[[nodiscard]] std::optional<InputModule> parse_coff_object(
		std::span<const std::byte> bytes,
		std::string_view module_name,
		DiagnosticEngine& diagnostics);
}
