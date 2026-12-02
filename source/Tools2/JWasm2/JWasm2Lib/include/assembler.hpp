#pragma once

#include "diagnostics.hpp"
#include "parser.hpp"

#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

namespace jwasm2lib
{
	struct AssemblerOptions
	{
		std::uint8_t bitness{ 32 };
};

	struct AssemblyResult
	{
		std::vector<std::uint8_t> bytes;
		std::unordered_map<std::string, std::uint64_t> symbols;
	};

	class Assembler
	{
	public:
		Assembler(AssemblerOptions options, DiagnosticEngine& diagnostics);
		AssemblyResult assemble(const ParseResult& parse_result);

	private:
		AssemblerOptions options_;
		DiagnosticEngine& diagnostics_;
	};
}
