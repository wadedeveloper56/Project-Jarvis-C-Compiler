#include "pch.h"
#include "map_emitter.hpp"

#include <algorithm>
#include <iomanip>
#include <sstream>
#include <unordered_map>
#include <unordered_set>

namespace assemblerlib
{
	namespace
	{
		bool fail(DiagnosticEngine& diagnostics, std::string message)
		{
			diagnostics.report(DiagCode::InvalidMapData, Severity::Error, std::move(message));
			return false;
		}

		std::string format_offset(std::uint64_t offset)
		{
			std::ostringstream value;
			value << std::uppercase << std::hex << std::setfill('0') << std::setw(8) << offset;
			return value.str();
		}
	}

	bool emit_map(const AssemblyResult& module, const std::string& module_name,
		std::string& output, DiagnosticEngine& diagnostics)
	{
		if (module_name.empty())
			return fail(diagnostics, "map module name cannot be empty");

		std::unordered_map<std::string, const ObjectSection*> sections_by_name;
		for (const auto& section : module.sections)
		{
			if (section.name.empty() || section.uninitialized_size > section.size ||
				section.bytes.size() > section.size - section.uninitialized_size ||
				section.bytes.size() + section.uninitialized_size != section.size || section.alignment == 0 ||
				(section.alignment & (section.alignment - 1)) != 0)
				return fail(diagnostics, "map section has an invalid name or inconsistent size");
			if (!sections_by_name.emplace(section.name, &section).second)
				return fail(diagnostics, "map contains duplicate section: " + section.name);
		}

		std::vector<const ObjectSection*> sections;
		sections.reserve(module.sections.size());
		for (const auto& section : module.sections) sections.push_back(&section);
		std::sort(sections.begin(), sections.end(), [](const ObjectSection* left, const ObjectSection* right)
		{
			return left->name < right->name;
		});

		std::vector<const Symbol*> public_symbols;
		std::unordered_set<std::string> symbol_names;
		for (const auto& symbol : module.symbol_records)
		{
			if (symbol.name.empty() || !symbol_names.insert(symbol.name).second)
				return fail(diagnostics, "map contains an empty or duplicate symbol name");
			if (symbol.binding != SymbolBinding::Public) continue;
			if (symbol.kind != SymbolKind::Label || !symbol.defined || !sections_by_name.contains(symbol.section))
				return fail(diagnostics, "map public symbol is not a defined section label: " + symbol.name);
			if (symbol.offset > sections_by_name.at(symbol.section)->size)
				return fail(diagnostics, "map public symbol is outside its section: " + symbol.name);
			public_symbols.push_back(&symbol);
		}

		std::sort(public_symbols.begin(), public_symbols.end(), [](const Symbol* left, const Symbol* right)
		{
			return left->name < right->name;
		});
		std::ostringstream map;
		map << "Assembler section-relative map\n"
			<< "Module: " << module_name << "\n"
			<< "Entry point: ";
		if (module.start_address_symbol)
		{
			const auto entry = std::find_if(module.symbol_records.begin(), module.symbol_records.end(),
				[&](const Symbol& symbol) { return symbol.name == *module.start_address_symbol; });
			if (entry == module.symbol_records.end() || entry->kind != SymbolKind::Label || !entry->defined ||
				!sections_by_name.contains(entry->section) || entry->offset > sections_by_name.at(entry->section)->size)
				return fail(diagnostics, "map entry point is not a defined section label: " + *module.start_address_symbol);
			map << entry->name << " (" << entry->section << ":" << format_offset(entry->offset) << ")\n";
		}
		else map << "<not specified>\n";
		map << "Addresses are section-relative offsets; load addresses and RVAs are unavailable before linking.\n\n"
			<< "Sections (name-sorted)\n"
			<< "Name                 Length   Align  Class                Type\n";
		for (const auto* section : sections)
			map << std::left << std::setw(20) << section->name << std::right << format_offset(section->size) << "   "
				<< std::setw(5) << section->alignment << "  " << std::left << std::setw(20)
				<< (section->class_name.empty() ? "<none>" : section->class_name)
				<< (section->uninitialized_size != 0 ? "BSS" : "initialized") << "\n";

		map << "\nPublic symbols (name-sorted)\n"
			<< "Name                 Section              Offset\n";
		for (const auto* symbol : public_symbols)
			map << std::left << std::setw(20) << symbol->name << std::setw(21) << symbol->section
				<< format_offset(symbol->offset) << "\n";

		std::sort(public_symbols.begin(), public_symbols.end(), [](const Symbol* left, const Symbol* right)
		{
			if (left->section != right->section) return left->section < right->section;
			if (left->offset != right->offset) return left->offset < right->offset;
			return left->name < right->name;
		});
		map << "\nPublic symbols (section/offset-sorted)\n"
			<< "Section              Offset   Name\n";
		for (const auto* symbol : public_symbols)
			map << std::left << std::setw(21) << symbol->section << format_offset(symbol->offset)
				<< "   " << symbol->name << "\n";

		output = map.str();
		return true;
	}
}
