#pragma once

#include <linker/diag/DiagCode.h>
#include <optional>
#include <string>

namespace linker
{
	enum class Severity : std::uint8_t
	{
		Warning,
		Error,
		Fatal,
	};

	struct Diagnostic
	{
		Severity severity = Severity::Error;
		DiagCode code = DiagCode::JWL1001;
		std::string message;
		std::optional<std::string> source_file;
		std::optional<std::string> module_name;
		std::optional<std::string> symbol_name;
	};

	[[nodiscard]] std::string format_diagnostic(const Diagnostic& diagnostic);
}
