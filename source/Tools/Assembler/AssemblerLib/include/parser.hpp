#pragma once

#include "diagnostics.hpp"
#include "preprocessor.hpp"

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace assemblerlib
{
	enum class AstKind : std::uint8_t
	{
		Directive,
		Segment,
		Group,
		Procedure,
		ProcedureEnd,
		UnwindDirective,
		Prototype,
		Invoke,
		Structure,
		Union,
		Record,
		Typedef,
		Constant,
		Data,
		Reservation,
		Alignment,
		Declaration,
		Instruction,
		Conditional,
		Loop,
		Label,
		Unknown
	};

	struct AstNode
	{
		AstKind kind{ AstKind::Unknown };
		std::string name;
		std::string directive;
		std::string operands;
		std::vector<std::string> attributes;
		std::vector<AstNode> children;
		SourceLocation location;
	};

	struct ParserOptions
	{
		std::uint8_t bitness{ 32 };
	};

	struct ParseResult
	{
		std::vector<AstNode> nodes;
	};

	class Parser
	{
	public:
		Parser(ParserOptions options, DiagnosticEngine& diagnostics);
		ParseResult parse(std::string_view source, std::string file_name = {});
		ParseResult parse(const PreprocessedSource& source);

	private:
		ParserOptions options_;
		DiagnosticEngine& diagnostics_;
	};
}
