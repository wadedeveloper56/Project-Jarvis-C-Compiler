#include "pch.h"
#include <jwlink2/diag/DiagnosticEngine.h>

#include <iomanip>
#include <sstream>
#include <utility>

namespace jwlink2
{
	std::string_view diag_code_name(DiagCode code) noexcept
	{
		switch (code)
		{
		case DiagCode::JWL1001: return "JWL1001";
		case DiagCode::JWL1002: return "JWL1002";
		case DiagCode::JWL1003: return "JWL1003";
		case DiagCode::JWL1004: return "JWL1004";
		case DiagCode::JWL1005: return "JWL1005";
		case DiagCode::JWL1006: return "JWL1006";
		case DiagCode::JWL1007: return "JWL1007";
		case DiagCode::JWL2001: return "JWL2001";
		case DiagCode::JWL2002: return "JWL2002";
		case DiagCode::JWL2003: return "JWL2003";
		case DiagCode::JWL2004: return "JWL2004";
		case DiagCode::JWL2005: return "JWL2005";
		case DiagCode::JWL2006: return "JWL2006";
		case DiagCode::JWL3001: return "JWL3001";
		case DiagCode::JWL3002: return "JWL3002";
		case DiagCode::JWL3003: return "JWL3003";
		case DiagCode::JWL3004: return "JWL3004";
		case DiagCode::JWL3005: return "JWL3005";
		case DiagCode::JWL3006: return "JWL3006";
		case DiagCode::JWL3007: return "JWL3007";
		case DiagCode::JWL4001: return "JWL4001";
		case DiagCode::JWL4002: return "JWL4002";
		case DiagCode::JWL4003: return "JWL4003";
		case DiagCode::JWL4004: return "JWL4004";
		case DiagCode::JWL4005: return "JWL4005";
		case DiagCode::JWL5001: return "JWL5001";
		case DiagCode::JWL5002: return "JWL5002";
		case DiagCode::JWL5003: return "JWL5003";
		case DiagCode::JWL5004: return "JWL5004";
		case DiagCode::JWL5005: return "JWL5005";
		}
		return "JWL0000";
	}

	std::string_view diag_code_description(DiagCode code) noexcept
	{
		switch (code)
		{
		case DiagCode::JWL1001: return "unknown CLI switch";
		case DiagCode::JWL1002: return "missing option argument";
		case DiagCode::JWL1003: return "no input files specified";
		case DiagCode::JWL1004: return "cannot open input file";
		case DiagCode::JWL1005: return "cannot write output file";
		case DiagCode::JWL1006: return "invalid .def file syntax";
		case DiagCode::JWL1007: return "conflicting target/subsystem options";
		case DiagCode::JWL2001: return "unrecognized object/archive header";
		case DiagCode::JWL2002: return "truncated record or section";
		case DiagCode::JWL2003: return "invalid OMF record checksum";
		case DiagCode::JWL2004: return "unsupported COFF machine architecture";
		case DiagCode::JWL2005: return "corrupt archive member header";
		case DiagCode::JWL2006: return "unsupported relocation type";
		case DiagCode::JWL3001: return "unresolved external symbol";
		case DiagCode::JWL3002: return "multiply defined symbol";
		case DiagCode::JWL3003: return "unresolved entry point symbol";
		case DiagCode::JWL3004: return "exported symbol not found";
		case DiagCode::JWL3005: return "duplicate export ordinal";
		case DiagCode::JWL3006: return "dynamic import disallowed in flat binary or DOS MZ output";
		case DiagCode::JWL3007: return "machine mismatch between input object and target";
		case DiagCode::JWL4001: return "16-bit segment exceeds 65536 bytes";
		case DiagCode::JWL4002: return "DGROUP exceeds 65536 bytes";
		case DiagCode::JWL4003: return "relocation target out of range";
		case DiagCode::JWL4004: return "unaligned base address or section alignment";
		case DiagCode::JWL4005: return "flat binary .com exceeds 0xFF00 bytes";
		case DiagCode::JWL5001: return "NE segment table limit exceeded (>254 segments)";
		case DiagCode::JWL5002: return "NE entry ordinal out of range";
		case DiagCode::JWL5003: return "PE header size overflow";
		case DiagCode::JWL5004: return "missing DriverEntry or DriverProc for /DRIVER";
		case DiagCode::JWL5005: return "import library generation failure";
		}
		return "unknown diagnostic code";
	}

	std::string format_diagnostic(const Diagnostic& diagnostic)
	{
		const char* severity = "error";
		switch (diagnostic.severity)
		{
		case Severity::Warning: severity = "warning"; break;
		case Severity::Error: severity = "error"; break;
		case Severity::Fatal: severity = "fatal error"; break;
		}

		std::ostringstream result;
		result << "jwlink2 : " << severity << ' ' << diag_code_name(diagnostic.code) << ": " << diagnostic.message;
		if (diagnostic.module_name)
		{
			result << " [in " << *diagnostic.module_name << ']';
		}
		else if (diagnostic.source_file)
		{
			result << " [in " << *diagnostic.source_file << ']';
		}
		if (diagnostic.symbol_name)
		{
			result << " [symbol " << *diagnostic.symbol_name << ']';
		}
		return result.str();
	}

	void DiagnosticEngine::set_warnings_as_errors(bool enabled) noexcept
	{
		warnings_as_errors_ = enabled;
	}

	bool DiagnosticEngine::warnings_as_errors() const noexcept
	{
		return warnings_as_errors_;
	}

	void DiagnosticEngine::suppress_warning(DiagCode code)
	{
		suppressed_warnings_.insert(code);
	}

	void DiagnosticEngine::clear_suppressed_warnings() noexcept
	{
		suppressed_warnings_.clear();
	}

	void DiagnosticEngine::report(Diagnostic diagnostic)
	{
		if (diagnostic.severity == Severity::Warning)
		{
			if (suppressed_warnings_.contains(diagnostic.code))
			{
				return;
			}
			if (warnings_as_errors_)
			{
				diagnostic.severity = Severity::Error;
			}
		}

		switch (diagnostic.severity)
		{
		case Severity::Warning:
			++warning_count_;
			break;
		case Severity::Error:
			++error_count_;
			break;
		case Severity::Fatal:
			++error_count_;
			has_fatal_ = true;
			break;
		}
		records_.push_back(std::move(diagnostic));
	}

	std::span<const Diagnostic> DiagnosticEngine::records() const noexcept
	{
		return records_;
	}

	std::size_t DiagnosticEngine::error_count() const noexcept
	{
		return error_count_;
	}

	std::size_t DiagnosticEngine::warning_count() const noexcept
	{
		return warning_count_;
	}

	bool DiagnosticEngine::has_fatal() const noexcept
	{
		return has_fatal_;
	}

	bool DiagnosticEngine::has_errors() const noexcept
	{
		return error_count_ != 0;
	}

	void DiagnosticEngine::clear() noexcept
	{
		records_.clear();
		error_count_ = 0;
		warning_count_ = 0;
		has_fatal_ = false;
	}
}
