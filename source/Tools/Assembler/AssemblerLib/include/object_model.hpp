#pragma once

#include "diagnostics.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

namespace assemblerlib
{
	enum class RelocationKind : std::uint8_t
	{
		PcRelative8,
		PcRelative16,
		PcRelative32,
		Absolute8,
		Absolute16,
		Absolute32,
		Absolute64,
		Addr32NoBase,
		Pointer16_16
	};

	struct UnwindCode
	{
		std::uint8_t code_offset{};
		std::uint8_t operation{};
		std::uint8_t info{};
		std::uint32_t extra{};
		std::uint8_t extra_slots{};
	};

	struct UnwindProcedure
	{
		std::string name;
		std::string section;
		std::uint64_t begin_offset{};
		std::uint64_t end_offset{};
		std::uint8_t prologue_size{};
		std::uint8_t frame_register{};
		std::uint8_t frame_offset{};
		std::vector<UnwindCode> codes;
	};

	struct Relocation
	{
		std::size_t section_index{};
		std::uint64_t offset{};
		RelocationKind kind{ RelocationKind::PcRelative32 };
		std::uint8_t width{};
		std::uint8_t pc_bias{};
		std::string target_symbol;
		std::int64_t addend{};
		SourceLocation location;
	};

	struct ObjectSection
	{
		std::string name;
		std::string group;
		std::vector<std::uint8_t> bytes;
		std::uint64_t size{};
		std::uint32_t alignment{ 1 };
		std::string class_name;
		std::uint64_t uninitialized_size{};
	};

	struct ObjectGroup
	{
		std::string name;
		std::vector<std::string> sections;
		SourceLocation location;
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

	struct ObjectModule
	{
		std::uint8_t bitness{ 32 };
		std::vector<ObjectSection> sections;
		std::vector<ObjectGroup> groups;
		std::vector<UnwindProcedure> unwind_procedures;
		std::vector<Symbol> symbol_records;
		std::vector<Relocation> relocations;
		std::optional<std::string> start_address_symbol;
	};
}
