#include "pch.h"
#include "diagnostics.hpp"

#include <algorithm>
#include <iomanip>
#include <sstream>
#include <utility>

namespace jwasm2lib
{
	void DiagnosticEngine::set_warning_level(std::uint8_t level) noexcept
	{
		warning_level_ = std::min<std::uint8_t>(level, 4);
	}

	void DiagnosticEngine::set_warnings_as_errors(bool enabled) noexcept
	{
		warnings_as_errors_ = enabled;
	}

	void DiagnosticEngine::disable_warning(DiagCode code)
	{
		disabled_warnings_.insert(static_cast<std::uint16_t>(code));
	}

	void DiagnosticEngine::report(DiagCode code, Severity severity, std::string message,
		SourceLocation location, std::uint8_t warning_level)
	{
		if (severity == Severity::Warning)
		{
			if (warning_level > warning_level_ ||
				disabled_warnings_.contains(static_cast<std::uint16_t>(code)))
			{
				return;
			}
			if (warnings_as_errors_)
			{
				severity = Severity::Error;
			}
		}

		diagnostics_.push_back({ severity, code, std::move(message), std::move(location), warning_level });
	}

	const std::vector<Diagnostic>& DiagnosticEngine::diagnostics() const noexcept
	{
		return diagnostics_;
	}

	bool DiagnosticEngine::has_errors() const noexcept
	{
		return std::any_of(diagnostics_.begin(), diagnostics_.end(), [](const Diagnostic& diagnostic)
		{
			return diagnostic.severity == Severity::Fatal || diagnostic.severity == Severity::Error;
		});
	}

	std::size_t DiagnosticEngine::error_count() const noexcept
	{
		return static_cast<std::size_t>(std::count_if(diagnostics_.begin(), diagnostics_.end(), [](const Diagnostic& diagnostic)
		{
			return diagnostic.severity == Severity::Fatal || diagnostic.severity == Severity::Error;
		}));
	}

	void DiagnosticEngine::clear() noexcept
	{
		diagnostics_.clear();
	}

	std::string format_diagnostic(const Diagnostic& diagnostic)
	{
		std::ostringstream output;
		const auto& location = diagnostic.location;
		output << (location.file.empty() ? "<command line>" : location.file)
			<< '(' << location.line << ',' << location.column << "): ";

		switch (diagnostic.severity)
		{
		case Severity::Fatal: output << "fatal error"; break;
		case Severity::Error: output << "error"; break;
		case Severity::Warning: output << "warning"; break;
		case Severity::Note: output << "note"; break;
		}

		output << " A" << std::setfill('0') << std::setw(4)
			<< static_cast<unsigned>(diagnostic.code) << ": " << diagnostic.message;
		for (const auto& frame : location.macro_stack)
		{
			output << "\n  expanded from macro " << frame.macro_name << " at "
				<< (frame.file.empty() ? "<unknown>" : frame.file)
				<< '(' << frame.line << ',' << frame.column << ')';
		}
		return output.str();
	}
}
