#include <jwlink2/resolve/SymbolResolver.h>
#include <jwlink2/resolve/EntryPoint.h>

#include <jwlink2/parse/CoffObject.h>

#include <algorithm>
#include <deque>
#include <set>
#include <unordered_map>
#include <unordered_set>

namespace jwlink2
{
	namespace
	{
		void report(LinkerContext& context, DiagCode code, std::string message, std::optional<std::string> module = {}, std::optional<std::string> symbol = {})
		{
			context.diagnostics.report({Severity::Error, code, std::move(message), std::nullopt, std::move(module), std::move(symbol)});
		}

		using DefinitionMap = std::unordered_map<std::string, std::pair<std::size_t, std::size_t>>;

		DefinitionMap definitions(const LinkerContext& context)
		{
			DefinitionMap found;
			for (std::size_t m = 0; m < context.modules.size(); ++m)
				for (std::size_t s = 0; s < context.modules[m].symbols.size(); ++s)
				{
					const auto& symbol = context.modules[m].symbols[s];
					if (symbol.binding == SymbolBinding::Global || symbol.binding == SymbolBinding::Absolute || symbol.binding == SymbolBinding::Import)
						found.try_emplace(symbol.name, m, s);
				}
			return found;
		}

		bool section_symbol(const Symbol& symbol)
		{
			return symbol.binding == SymbolBinding::Global || symbol.binding == SymbolBinding::Absolute || symbol.binding == SymbolBinding::Import;
		}
	}

	std::optional<ResolutionResult> resolve_symbols(
		LinkerContext& context,
		const std::vector<parse::CoffArchive>& archives,
		const std::optional<parse::DefFile>& definition)
	{
		if (context.options.machine)
		{
			for (const auto& module : context.modules)
				if (module.machine != *context.options.machine)
					report(context, DiagCode::JWL3007, "input object machine does not match target", module.module_name);
		}

		std::vector<std::vector<bool>> extracted;
		extracted.reserve(archives.size());
		for (const auto& archive : archives) extracted.emplace_back(archive.members.size(), false);
		bool changed = true;
		while (changed)
		{
			changed = false;
			auto defs = definitions(context);
			std::unordered_set<std::string> unresolved;
			for (const auto& module : context.modules)
				for (const auto& symbol : module.symbols)
					if (symbol.binding == SymbolBinding::Undefined && !defs.contains(symbol.name)) unresolved.insert(symbol.name);
			for (std::size_t a = 0; a < archives.size(); ++a)
			{
				for (std::size_t i = 0; i < archives[a].members.size(); ++i)
				{
					if (extracted[a][i]) continue;
					const auto& member = archives[a].members[i];
					if (member.kind == parse::CoffArchiveMemberKind::LinkerMember || member.kind == parse::CoffArchiveMemberKind::LongNameTable) continue;
					if (member.kind == parse::CoffArchiveMemberKind::ShortImport)
					{
						if (!member.short_import || !unresolved.contains(member.short_import->import_name)) continue;
						InputModule import_module;
						import_module.module_name = member.name;
						import_module.machine = member.short_import->machine == 0x8664 ? TargetMachine::X64 : TargetMachine::X86;
						import_module.from_archive = true;
						import_module.archive_member_name = member.name;
						Symbol imported;
						imported.name = member.short_import->import_name;
						imported.binding = SymbolBinding::Import;
						imported.import_dll_name = member.short_import->dll_name;
						imported.import_hint_or_ordinal = member.short_import->ordinal_or_hint;
						imported.import_by_ordinal = member.short_import->name_type == parse::CoffImportNameType::Ordinal;
						import_module.symbols.push_back(std::move(imported));
						context.modules.push_back(std::move(import_module));
						extracted[a][i] = true;
						changed = true;
						defs = definitions(context);
						unresolved.clear();
						for (const auto& module : context.modules)
							for (const auto& symbol : module.symbols)
								if (symbol.binding == SymbolBinding::Undefined && !defs.contains(symbol.name)) unresolved.insert(symbol.name);
						continue;
					}
					if (!member.omf_imports.empty())
					{
						const auto needed = std::find_if(member.omf_imports.begin(), member.omf_imports.end(), [&](const std::string& name) { return unresolved.contains(name); });
						if (needed == member.omf_imports.end()) continue;
						InputModule import_module;
						import_module.module_name = member.name;
						import_module.machine = TargetMachine::I86;
						import_module.from_archive = true;
						import_module.archive_member_name = member.name;
						for (const auto& import_name : member.omf_imports)
						{
							Symbol imported;
							imported.name = import_name;
							imported.binding = SymbolBinding::Import;
							import_module.symbols.push_back(std::move(imported));
						}
						context.modules.push_back(std::move(import_module));
						extracted[a][i] = true;
						changed = true;
						defs = definitions(context);
						unresolved.clear();
						for (const auto& module : context.modules)
							for (const auto& symbol : module.symbols)
								if (symbol.binding == SymbolBinding::Undefined && !defs.contains(symbol.name)) unresolved.insert(symbol.name);
						continue;
					}
					if (member.kind != parse::CoffArchiveMemberKind::Object) continue;
					DiagnosticEngine parse_diagnostics;
					auto candidate = parse::parse_coff_object(member.bytes, member.name, parse_diagnostics);
					if (!candidate) continue;
					const bool needed = std::any_of(candidate->symbols.begin(), candidate->symbols.end(), [&](const Symbol& symbol)
						{ return section_symbol(symbol) && unresolved.contains(symbol.name); });
					if (!needed) continue;
					candidate->from_archive = true;
					candidate->archive_member_name = member.name;
					context.modules.push_back(std::move(*candidate));
					extracted[a][i] = true;
					changed = true;
					defs = definitions(context);
					unresolved.clear();
					for (const auto& module : context.modules)
						for (const auto& symbol : module.symbols)
							if (symbol.binding == SymbolBinding::Undefined && !defs.contains(symbol.name)) unresolved.insert(symbol.name);
				}
			}
		}

		auto defs = definitions(context);
		bool error = context.diagnostics.has_errors();
		std::unordered_set<std::string> unique_definitions;
		for (const auto& module : context.modules)
			for (const auto& symbol : module.symbols)
				if (section_symbol(symbol) && !unique_definitions.insert(symbol.name).second)
				{
					report(context, DiagCode::JWL3002, "multiply defined symbol " + symbol.name, module.module_name, symbol.name);
					error = true;
				}

			for (const auto& module : context.modules)
				for (const auto& symbol : module.symbols)
					if (symbol.binding == SymbolBinding::Undefined && !defs.contains(symbol.name))
					{
						report(context, DiagCode::JWL3001, "unresolved external symbol " + symbol.name, module.module_name, symbol.name);
						error = true;
					}

			for (const auto& module : context.modules)
				for (const auto& section : module.sections)
					for (const auto& relocation : section.relocations)
						if (relocation.target >= module.symbols.size() ||
							(module.symbols[relocation.target].binding == SymbolBinding::Undefined && !defs.contains(module.symbols[relocation.target].name)))
						{
							const std::string name = relocation.target < module.symbols.size() ? module.symbols[relocation.target].name : "<invalid>";
						if (std::none_of(context.diagnostics.records().begin(), context.diagnostics.records().end(), [&](const Diagnostic& d)
							{ return d.code == DiagCode::JWL3001 && d.symbol_name == name; }))
						{
							report(context, DiagCode::JWL3001, "unresolved external symbol " + name, module.module_name, name);
							error = true;
						}
						}

			if (definition)
			{
				std::set<std::uint16_t> ordinals;
				for (const auto& exported : definition->exports)
				{
					if (exported.ordinal && !ordinals.insert(*exported.ordinal).second)
					{
						report(context, DiagCode::JWL3005, "duplicate export ordinal", {}, exported.name);
						error = true;
					}
					const auto internal = exported.internal_name.value_or(exported.name);
					if (!defs.contains(internal))
					{
						report(context, DiagCode::JWL3004, "exported symbol not found " + internal, {}, internal);
						error = true;
					}
				}
			}

			if (error) return std::nullopt;
			TargetMachine machine = context.options.machine.value_or(context.modules.empty() ? TargetMachine::X86 : context.modules.front().machine);
			auto entry_name = infer_entry_point(context.options, machine);
			if (context.options.output_kind == OutputKind::Driver)
			{
				const std::vector<std::string> candidates = machine == TargetMachine::X86
					? std::vector<std::string>{"_DriverEntry@8", "DriverEntry", "_DriverProc@8", "DriverProc"}
					: std::vector<std::string>{"DriverEntry", "DriverProc"};
				for (const auto& candidate : candidates)
					if (defs.contains(candidate)) { entry_name = candidate; break; }
			}
			ResolutionResult result;
			if (entry_name)
			{
				const auto entry = defs.find(*entry_name);
				if (entry == defs.end())
				{
					const auto code = context.options.output_kind == OutputKind::Driver ? DiagCode::JWL5004 : DiagCode::JWL3003;
					const auto message = context.options.output_kind == OutputKind::Driver
						? "missing DriverEntry or DriverProc for /DRIVER"
						: "unresolved entry point symbol " + *entry_name;
					report(context, code, message, {}, *entry_name);
					return std::nullopt;
				}
				result.entry_symbol = static_cast<SymbolId>(entry->second.second);
			}
			else if (context.options.output_kind == OutputKind::Driver)
			{
				report(context, DiagCode::JWL5004, "missing DriverEntry or DriverProc for /DRIVER");
				return std::nullopt;
			}

			result.live_sections.resize(context.modules.size());
			for (std::size_t m = 0; m < context.modules.size(); ++m) result.live_sections[m].resize(context.modules[m].sections.size(), false);
			std::deque<std::pair<std::size_t, SectionId>> pending;
			if (result.entry_symbol)
			{
				const auto entry = defs.find(*entry_name);
				if (entry != defs.end())
				{
					const auto& symbol = context.modules[entry->second.first].symbols[entry->second.second];
					if (symbol.section) pending.emplace_back(entry->second.first, *symbol.section);
				}
			}
			if (pending.empty())
				for (std::size_t m = 0; m < context.modules.size(); ++m)
					for (std::size_t s = 0; s < context.modules[m].sections.size(); ++s) pending.emplace_back(m, static_cast<SectionId>(s));
			while (!pending.empty())
			{
				const auto [m, s] = pending.front(); pending.pop_front();
				if (m >= context.modules.size() || s >= context.modules[m].sections.size() || result.live_sections[m][s]) continue;
				result.live_sections[m][s] = true;
				for (const auto& relocation : context.modules[m].sections[s].relocations)
				{
					if (relocation.target >= context.modules[m].symbols.size()) continue;
					const auto& target = context.modules[m].symbols[relocation.target];
					const auto found = defs.find(target.name);
					if (found == defs.end()) continue;
					const auto& resolved = context.modules[found->second.first].symbols[found->second.second];
					if (resolved.section) pending.emplace_back(found->second.first, *resolved.section);
				}
			}
		return result;
	}
}
