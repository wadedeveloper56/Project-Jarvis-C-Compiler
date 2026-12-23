#pragma once

#include "SourceManager.h"

#include <cstdint>
#include <string>
#include <string_view>

namespace compiler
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
		MacroRedefined = 1002,
		UnusedVariable = 1004,
		InvalidCharacter = 2001,
		UnterminatedComment = 2002,
		UnterminatedStringLiteral = 2003,
		InvalidNumericLiteral = 2004,
		ExpectedToken = 2201,
		InvalidTypeSpecifierCombination = 2401,
		ConflictingDeclaration = 2402,
		InvalidFunctionDeclarator = 2403,
		UnknownTypeName = 2404,
		UndeclaredIdentifier = 2405,
		InvalidConstantExpression = 2406,
		InvalidInitializer = 2407,
		InvalidCast = 2408,
		InvalidUnaryOperand = 2409,
		InvalidBinaryOperands = 2410,
		InvalidAssignmentTarget = 2411,
		InvalidAssignmentConversion = 2412,
		InvalidCallArguments = 2413,
		InvalidReturnValue = 2414,
		IncompleteTacLowering = 2415,
		InvalidSizeofOperand = 2416,
		InvalidCaseLabel = 2417,
		InvalidJumpStatement = 2418,
		InvalidGotoTarget = 2419,
		InvalidObjectType = 2420,
		UnsupportedMasmCodeGeneration = 2421,
		IncludeNotFound = 2101,
		InvalidPreprocessorDirective = 2103,
		ConditionalDirectiveMismatch = 2104,
		MacroExpansionDepthExceeded = 2105,
		IncludeDepthExceeded = 2106,
		PreprocessorError = 2107,
		InputFileNotFound = 2601,
		InvalidCommandLine = 2602,
		TooManyErrors = 2603,
		OutputFileWriteFailure = 2604,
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
