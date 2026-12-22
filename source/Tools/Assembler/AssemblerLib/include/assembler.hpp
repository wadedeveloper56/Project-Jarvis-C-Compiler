#pragma once

#include "diagnostics.hpp"
#include "object_model.hpp"
#include "parser.hpp"

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace assemblerlib
{
	struct AssemblerOptions
	{
		std::uint8_t bitness{ 32 };
		bool emit_flat_image{ true };
		bool preserve_symbolic_fixups{};
};

	class SymbolTable
	{
	public:
		bool define(Symbol symbol);
		const Symbol* find(std::string_view name) const;
		std::optional<std::int64_t> evaluate(std::string_view expression) const;
		std::unordered_map<std::string, std::uint64_t> label_values() const;
		const std::unordered_map<std::string, Symbol>& entries() const noexcept;
		void clear() noexcept;

	private:
		std::unordered_map<std::string, Symbol> entries_;
	};

	struct AssemblyResult : ObjectModule
	{
		using Section = ObjectSection;
		using Group = ObjectGroup;

		std::vector<std::uint8_t> bytes;
		std::unordered_map<std::string, std::uint64_t> symbols;
		SymbolTable symbol_table;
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
