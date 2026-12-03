#pragma once

#include "diagnostics.hpp"
#include "parser.hpp"

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace jwasm2lib
{
	struct AssemblerOptions
	{
		std::uint8_t bitness{ 32 };
		bool emit_flat_image{ true };
};

	enum class SymbolKind : std::uint8_t
	{
		Label,
		Constant,
		External
	};

	enum class SymbolBinding : std::uint8_t
	{
		Local,
		Public,
		Private,
		External
	};

	struct Symbol
	{
		std::string name;
		SymbolKind kind{ SymbolKind::Label };
		std::string section;
		std::uint64_t offset{};
		std::int64_t value{};
		SourceLocation location;
		SymbolBinding binding{ SymbolBinding::Local };
		std::string declared_type;
		bool defined{ true };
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

	struct AssemblyResult
	{
		struct Section
		{
			std::string name;
			std::string group;
			std::vector<std::uint8_t> bytes;
			std::uint64_t size{};
		};

		struct Group
		{
			std::string name;
			std::vector<std::string> sections;
			SourceLocation location;
		};

		std::vector<std::uint8_t> bytes;
		std::vector<Section> sections;
		std::vector<Group> groups;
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
