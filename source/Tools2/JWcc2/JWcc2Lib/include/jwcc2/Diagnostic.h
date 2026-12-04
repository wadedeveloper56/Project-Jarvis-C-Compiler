#pragma once

#include "SourceManager.h"

#include <cstdint>
#include <string>
#include <string_view>

namespace jwcc2
{
	enum class Severity : std::uint8_t
	{
		Note,
		Warning,
		Error,
		Fatal
	};

	enum class DiagId : std::uint16_t
	{
		NoteRelatedLocation = 1,
		UnknownEscapeSequence = 1001,
		UnusedVariable = 1004,
		InvalidCharacter = 2001,
		ExpectedToken = 2201,
		InputFileNotFound = 2601,
		InvalidCommandLine = 2602,
		TooManyErrors = 2603,
		FatalDiagnostic = 9001
	};

	struct Diagnostic
	{
		DiagId id;
		Severity severity;
		SourceLocation location;
		std::string message;
	};

	struct DiagDescriptor
	{
		DiagId id;
		Severity severity;
		std::string_view spelling;
		std::string_view warningName;
		std::string_view messageFormat;
	};

	[[nodiscard]] const DiagDescriptor& descriptorFor(DiagId id) noexcept;
}
