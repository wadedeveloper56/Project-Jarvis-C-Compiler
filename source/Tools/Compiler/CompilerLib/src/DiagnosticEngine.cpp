#include "compiler/DiagnosticEngine.h"

#include <array>
#include <format>
#include <string>

namespace compiler
{
	namespace
	{
		constexpr std::array catalog{
			DiagDescriptor{ DiagId::NoteRelatedLocation, Severity::Note, "N0001", "", "related location" },
			DiagDescriptor{ DiagId::UnknownEscapeSequence, Severity::Warning, "W1001", "unknown-escape", "unknown escape sequence '{}'" },
			DiagDescriptor{ DiagId::MacroRedefined, Severity::Warning, "W1002", "macro-redefined", "macro '{}' redefined" },
			DiagDescriptor{ DiagId::UnusedVariable, Severity::Warning, "W1004", "unused-variable", "unused variable '{}'" },
			DiagDescriptor{ DiagId::InvalidCharacter, Severity::Error, "E2001", "", "invalid character '{}'" },
			DiagDescriptor{ DiagId::UnterminatedComment, Severity::Error, "E2002", "", "unterminated block comment" },
			DiagDescriptor{ DiagId::UnterminatedStringLiteral, Severity::Error, "E2003", "", "unterminated string or character literal" },
			DiagDescriptor{ DiagId::InvalidNumericLiteral, Severity::Error, "E2004", "", "invalid numeric preprocessing token '{}'" },
			DiagDescriptor{ DiagId::ExpectedToken, Severity::Error, "E2201", "", "expected '{}', found '{}'" },
			DiagDescriptor{ DiagId::InvalidTypeSpecifierCombination, Severity::Error, "E2401", "", "invalid combination of type specifiers" },
			DiagDescriptor{ DiagId::ConflictingDeclaration, Severity::Error, "E2402", "", "conflicting declaration of '{}'" },
			DiagDescriptor{ DiagId::InvalidFunctionDeclarator, Severity::Error, "E2403", "", "invalid function declarator for '{}'" },
			DiagDescriptor{ DiagId::UnknownTypeName, Severity::Error, "E2404", "", "unknown type name '{}'" },
			DiagDescriptor{ DiagId::UndeclaredIdentifier, Severity::Error, "E2405", "", "use of undeclared identifier '{}'" },
			DiagDescriptor{ DiagId::InvalidConstantExpression, Severity::Error, "E2406", "", "expression is not an integer constant expression" },
			DiagDescriptor{ DiagId::InvalidInitializer, Severity::Error, "E2407", "", "invalid initializer for '{}'" },
			DiagDescriptor{ DiagId::InvalidCast, Severity::Error, "E2408", "", "invalid cast expression" },
			DiagDescriptor{ DiagId::InvalidUnaryOperand, Severity::Error, "E2409", "", "invalid operand type for unary operator '{}'" },
			DiagDescriptor{ DiagId::InvalidBinaryOperands, Severity::Error, "E2410", "", "invalid operand types for binary operator '{}'" },
			DiagDescriptor{ DiagId::InvalidAssignmentTarget, Severity::Error, "E2411", "", "expression is not a modifiable lvalue" },
			DiagDescriptor{ DiagId::InvalidAssignmentConversion, Severity::Error, "E2412", "", "incompatible types in assignment" },
			DiagDescriptor{ DiagId::InvalidCallArguments, Severity::Error, "E2413", "", "invalid function call arguments" },
			DiagDescriptor{ DiagId::InvalidReturnValue, Severity::Error, "E2414", "", "invalid return value" },
			DiagDescriptor{ DiagId::IncompleteTacLowering, Severity::Error, "E2415", "", "cannot lower translation unit completely to TAC" },
			DiagDescriptor{ DiagId::InvalidSizeofOperand, Severity::Error, "E2416", "", "sizeof requires a complete object type" },
			DiagDescriptor{ DiagId::InvalidCaseLabel, Severity::Error, "E2417", "", "case/default label is outside a switch or duplicated" },
			DiagDescriptor{ DiagId::InvalidJumpStatement, Severity::Error, "E2418", "", "break/continue statement is outside a valid loop or switch" },
			DiagDescriptor{ DiagId::InvalidGotoTarget, Severity::Error, "E2419", "", "goto target label '{}' is not defined in this function" },
			DiagDescriptor{ DiagId::InvalidObjectType, Severity::Error, "E2420", "", "object '{}' has an incomplete type" },
			DiagDescriptor{ DiagId::UnsupportedMasmCodeGeneration, Severity::Error, "E2421", "", "cannot generate MASM: {}" },
			DiagDescriptor{ DiagId::InputFileNotFound, Severity::Error, "E2601", "", "unable to open input file '{}'" },
			DiagDescriptor{ DiagId::IncludeNotFound, Severity::Error, "E2101", "", "include file not found '{}'" },
			DiagDescriptor{ DiagId::InvalidPreprocessorDirective, Severity::Error, "E2103", "", "invalid preprocessor directive '{}'" },
			DiagDescriptor{ DiagId::ConditionalDirectiveMismatch, Severity::Error, "E2104", "", "mismatched conditional directive '{}'" },
			DiagDescriptor{ DiagId::MacroExpansionDepthExceeded, Severity::Error, "E2105", "", "macro expansion depth exceeded for '{}'" },
			DiagDescriptor{ DiagId::IncludeDepthExceeded, Severity::Error, "E2106", "", "include nesting depth exceeded for '{}'" },
			DiagDescriptor{ DiagId::PreprocessorError, Severity::Error, "E2107", "", "#error {}" },
			DiagDescriptor{ DiagId::InvalidCommandLine, Severity::Error, "E2602", "", "invalid command-line option '{}'" },
			DiagDescriptor{ DiagId::TooManyErrors, Severity::Error, "E2603", "", "maximum error count reached" },
			DiagDescriptor{ DiagId::OutputFileWriteFailure, Severity::Error, "E2604", "", "unable to write output file '{}'" },
			DiagDescriptor{ DiagId::FatalDiagnostic, Severity::Fatal, "F9001", "", "fatal error: {}" }
		};

		[[nodiscard]] std::string_view severityName(Severity severity) noexcept
		{
			switch (severity)
			{
			case Severity::Note: return "note";
			case Severity::Warning: return "warning";
			case Severity::Error: return "error";
			case Severity::Fatal: return "fatal";
			}
			return "error";
		}
	}

	const DiagDescriptor& descriptorFor(DiagId id) noexcept
	{
		for (const auto& descriptor : catalog)
		{
			if (descriptor.id == id)
			{
				return descriptor;
			}
		}
		return catalog[6];
	}

	DiagnosticEngine::DiagnosticEngine(const SourceManager& sources, std::size_t maxErrors)
		: sources_(sources), maxErrors_(maxErrors == 0 ? 1 : maxErrors)
	{
	}

	void DiagnosticEngine::configureWarningOptions(std::span<const std::string_view> options)
	{
		for (const auto option : options)
		{
			if (option == "-Werror")
			{
				warningsAsErrors_ = true;
			}
			else if (option == "-Wall" || option == "-Wextra")
			{
			}
			else if (option.starts_with("-Wno-"))
			{
				const auto warningName = option.substr(5);
				bool found = false;
				for (const auto& descriptor : catalog)
				{
					if (descriptor.severity == Severity::Warning && descriptor.warningName == warningName)
					{
						suppressedWarnings_.push_back(descriptor.id);
						found = true;
						break;
					}
				}
				if (!found)
				{
					static_cast<void>(report(DiagId::InvalidCommandLine, {}, option));
				}
			}
			else
			{
				static_cast<void>(report(DiagId::InvalidCommandLine, {}, option));
			}
		}
	}

	std::span<const Diagnostic> DiagnosticEngine::diagnostics() const noexcept
	{
		return diagnostics_;
	}

	std::size_t DiagnosticEngine::errorCount() const noexcept
	{
		return errorCount_;
	}

	bool DiagnosticEngine::hasErrors() const noexcept
	{
		return errorCount_ != 0;
	}

	bool DiagnosticEngine::hasFatalError() const noexcept
	{
		return fatalError_;
	}

	bool DiagnosticEngine::shouldHalt() const noexcept
	{
		return fatalError_ || errorCount_ >= maxErrors_;
	}

	std::string DiagnosticEngine::render(const Diagnostic& diagnostic) const
	{
		const auto positionInfo = sources_.position(diagnostic.location);
		const auto* sourcePath = sources_.path(diagnostic.location.file);
		const auto fileName = sourcePath == nullptr ? std::string("<unknown>") : sourcePath->generic_string();
		const auto sourceLine = sources_.lineText(diagnostic.location);
		const auto caret = std::string(positionInfo.column > 0 ? positionInfo.column - 1 : 0, ' ');
		return std::format("{}:{}:{}: {} {}: {}\n{}\n{}^", fileName, positionInfo.line, positionInfo.column,
			severityName(diagnostic.severity), descriptorFor(diagnostic.id).spelling, diagnostic.message, sourceLine, caret);
	}

	std::string DiagnosticEngine::renderAll() const
	{
		std::string output;
		for (const auto& diagnostic : diagnostics_)
		{
			output += render(diagnostic);
			output.push_back('\n');
		}
		return output;
	}

	bool DiagnosticEngine::reportFormatted(DiagId id, SourceLocation location, std::string message)
	{
		if (shouldHalt())
		{
			return false;
		}

		const auto& descriptor = descriptorFor(id);
		if (descriptor.severity == Severity::Warning && isSuppressed(id))
		{
			return false;
		}

		auto severity = descriptor.severity;
		if (severity == Severity::Warning && warningsAsErrors_)
		{
			severity = Severity::Error;
		}

		diagnostics_.push_back({ id, severity, location, std::move(message) });
		if (severity == Severity::Error || severity == Severity::Fatal)
		{
			++errorCount_;
		}
		if (severity == Severity::Fatal)
		{
			fatalError_ = true;
		}
		return true;
	}

	bool DiagnosticEngine::isSuppressed(DiagId id) const noexcept
	{
		for (const auto suppressed : suppressedWarnings_)
		{
			if (suppressed == id)
			{
				return true;
			}
		}
		return false;
	}
}
