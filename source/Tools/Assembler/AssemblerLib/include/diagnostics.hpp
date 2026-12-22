#pragma once

#include <cstdint>
#include <cstddef>
#include <string>
#include <unordered_set>
#include <vector>

namespace assemblerlib
{
	enum class Severity : std::uint8_t
	{
		Fatal,
		Error,
		Warning,
		Note
	};

	enum class DiagCode : std::uint16_t
	{
		InvalidOption = 1001,
		MissingOptionValue = 1002,
		InvalidOptionValue = 1003,
		ConflictingBitness = 1004,
		MissingInput = 1005,
		FileReadFailure = 1006,
		FileWriteFailure = 1007,
		InternalFailure = 1008,

		UnexpectedToken = 2001,
		UnterminatedConstruct = 2002,
		InvalidExpression = 2003,
		InvalidDirective = 2004,
		UndefinedSymbol = 2005,
		RedefinedSymbol = 2006,
		InvalidDeclaration = 2007,
		InvalidMacroArguments = 2008,
		InvalidConditional = 2009,
		InvalidOperand = 2010,
		NoInstructionForm = 2011,
		CpuFeatureDisabled = 2012,
		InvalidRegister = 2013,
		HighByteWithRex = 2014,
		ValueOutOfRange = 2015,
		BranchOutOfRange = 2016,
		InvalidAddressing16 = 2017,
		InvalidAddressing3264 = 2018,
		InvalidPrefix = 2019,
		InvalidVexForm = 2020,
		BitnessMismatch = 2021,
		UnresolvedConstant = 2022,
		InvalidProcedure = 2023,
		UnsupportedConstruct = 2024,

		OmfSegmentTooLarge = 3001,
		InvalidOmfRecord = 3002,
		InvalidCoffTable = 3003,
		InvalidCoffRelocation = 3004,
		InvalidRelocationTarget = 3005,
		RelocationOutOfRange = 3006,
		InvalidUnwindInfo = 3007,
		InvalidMapData = 3008,

		TruncatedValue = 4001,
		RedundantPrefix = 4002,
		UnreachableCode = 4003,
		ImplicitOperandSize = 4004,
		Deprecated16BitConstruct = 4005,
		Deprecated3DNowConstruct = 4006,
		SuspiciousOverride = 4007,
		BranchRelaxed = 4008,
		MacroRedefined = 4009,

		MacroExpansionNote = 5001,
		RelaxationNote = 5002,
		MapSymbolOmitted = 5003,
		CompatibilityFallback = 5004
	};

	struct MacroExpansionFrame
	{
		std::string macro_name;
		std::string file;
		std::uint32_t line{ 1 };
		std::uint32_t column{ 1 };
	};

	struct SourceLocation
	{
		std::string file;
		std::uint32_t line{ 1 };
		std::uint32_t column{ 1 };
		std::vector<MacroExpansionFrame> macro_stack;
	};

	struct Diagnostic
	{
		Severity severity;
		DiagCode code;
		std::string message;
		SourceLocation location;
		std::uint8_t warning_level{ 1 };
	};

	class DiagnosticEngine
	{
	public:
		void set_warning_level(std::uint8_t level) noexcept;
		void set_warnings_as_errors(bool enabled) noexcept;
		void disable_warning(DiagCode code);
		void report(DiagCode code, Severity severity, std::string message,
			SourceLocation location = {}, std::uint8_t warning_level = 1);

		const std::vector<Diagnostic>& diagnostics() const noexcept;
		bool has_errors() const noexcept;
		std::size_t error_count() const noexcept;
		void clear() noexcept;

	private:
		std::uint8_t warning_level_{ 1 };
		bool warnings_as_errors_{ false };
		std::unordered_set<std::uint16_t> disabled_warnings_;
		std::vector<Diagnostic> diagnostics_;
	};

	std::string format_diagnostic(const Diagnostic& diagnostic);
}
