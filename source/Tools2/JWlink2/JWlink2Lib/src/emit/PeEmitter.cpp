#include <jwlink2/emit/PeEmitter.h>

#include <jwlink2/io/ByteStream.h>
#include <jwlink2/io/Checksum.h>
#include <jwlink2/io/FormatHeaders.h>
#include <jwlink2/layout/PeLayout.h>
#include <jwlink2/resolve/EntryPoint.h>

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdint>
#include <limits>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

namespace jwlink2::emit
{
	namespace
	{
		constexpr std::uint16_t coff_machine_x86 = 0x014C;
		constexpr std::uint16_t coff_machine_x64 = 0x8664;
		constexpr std::uint32_t image_file_executable = 0x0002;
		constexpr std::uint32_t image_file_32bit_machine = 0x0100;
		constexpr std::uint32_t image_file_dll = 0x2000;
		constexpr std::uint32_t image_dllcharacteristics_dynamic_base = 0x0040;
		constexpr std::uint32_t image_dllcharacteristics_wdm_driver = 0x2000;
		constexpr std::uint32_t image_scn_cnt_initialized_data = 0x00000040;
		constexpr std::uint32_t image_scn_mem_read = 0x40000000;
		constexpr std::uint32_t image_scn_mem_write = 0x80000000;
		constexpr std::uint32_t checksum_offset = 0xD8;

		struct ImportRecord
		{
			std::string name;
			std::string dll;
			std::uint16_t hint_or_ordinal = 0;
			bool by_ordinal = false;
		};

		struct ImportImage
		{
			std::vector<std::byte> data;
			std::uint32_t directory_size = 0;
			std::uint32_t iat_rva = 0;
			std::uint32_t iat_size = 0;
			std::unordered_map<std::string, std::uint32_t> iat_by_name;
		};

		struct ExportRecord
		{
			std::string name;
			std::string internal_name;
			std::uint16_t ordinal = 0;
			bool noname = false;
		};

		struct DataDirectory
		{
			std::uint32_t rva = 0;
			std::uint32_t size = 0;
		};

		using DefinitionMap = std::unordered_map<std::string, std::pair<std::size_t, std::size_t>>;

		void report(LinkerContext& context, DiagCode code, std::string message)
		{
			context.diagnostics.report({Severity::Error, code, std::move(message), std::nullopt, std::nullopt, std::nullopt});
		}

		bool align_to(std::size_t value, std::size_t alignment, std::size_t& result)
		{
			if (alignment == 0 || value > std::numeric_limits<std::size_t>::max() - alignment + 1) return false;
			result = (value + alignment - 1) / alignment * alignment;
			return true;
		}

		void put_u16(std::vector<std::byte>& data, std::size_t offset, std::uint16_t value)
		{
			data[offset] = static_cast<std::byte>(value & 0xFFU);
			data[offset + 1] = static_cast<std::byte>((value >> 8) & 0xFFU);
		}

		void put_u32(std::vector<std::byte>& data, std::size_t offset, std::uint32_t value)
		{
			for (unsigned int i = 0; i < 4; ++i) data[offset + i] = static_cast<std::byte>((value >> (i * 8)) & 0xFFU);
		}

		void put_u64(std::vector<std::byte>& data, std::size_t offset, std::uint64_t value)
		{
			for (unsigned int i = 0; i < 8; ++i) data[offset + i] = static_cast<std::byte>((value >> (i * 8)) & 0xFFU);
		}

		void append_string(std::vector<std::byte>& data, std::string_view value)
		{
			for (const auto ch : value) data.push_back(static_cast<std::byte>(static_cast<unsigned char>(ch)));
			data.push_back(std::byte{0});
		}

		std::vector<ImportRecord> collect_imports(const LinkerContext& context)
		{
			std::vector<ImportRecord> imports;
			for (const auto& module : context.modules)
				for (const auto& symbol : module.symbols)
					if (symbol.binding == SymbolBinding::Import && symbol.import_dll_name)
						imports.push_back({symbol.name, *symbol.import_dll_name, symbol.import_hint_or_ordinal, symbol.import_by_ordinal});
			std::sort(imports.begin(), imports.end(), [](const ImportRecord& left, const ImportRecord& right)
				{ return left.dll == right.dll ? left.name < right.name : left.dll < right.dll; });
			imports.erase(std::unique(imports.begin(), imports.end(), [](const ImportRecord& left, const ImportRecord& right)
				{ return left.name == right.name && left.dll == right.dll; }), imports.end());
			return imports;
		}

		ImportImage make_import_image(const std::vector<ImportRecord>& imports, bool is_64_bit, std::uint32_t base_rva)
		{
			ImportImage result;
			if (imports.empty()) return result;
			const std::size_t thunk_size = is_64_bit ? 8 : 4;
			std::map<std::string, std::vector<const ImportRecord*>> grouped;
			for (const auto& item : imports) grouped[item.dll].push_back(&item);
			const auto descriptor_size = (grouped.size() + 1) * 20;
			result.data.resize(descriptor_size, std::byte{0});
			std::size_t cursor = descriptor_size;
			struct Tables { std::size_t ilt; std::size_t iat; std::size_t dll_name; std::vector<std::size_t> names; };
			std::vector<Tables> tables;
			for (const auto& [dll, entries] : grouped)
			{
				std::size_t aligned = 0;
				if (!align_to(cursor, thunk_size, aligned)) return {};
				cursor = aligned;
				Tables table{};
				table.ilt = cursor;
				cursor += thunk_size * (entries.size() + 1);
				table.iat = cursor;
				cursor += thunk_size * (entries.size() + 1);
				table.names.reserve(entries.size());
				for (const auto* entry : entries)
				{
					if (entry->by_ordinal) table.names.push_back(std::numeric_limits<std::size_t>::max());
					else
					{
					if (!align_to(cursor, 2, aligned)) return {};
					cursor = aligned;
					table.names.push_back(cursor);
					cursor += 2 + entry->name.size() + 1;
				}
				}
				table.dll_name = cursor;
				cursor += dll.size() + 1;
				tables.push_back(std::move(table));
			}
			result.data.resize(cursor, std::byte{0});
			result.directory_size = static_cast<std::uint32_t>(descriptor_size);
			std::size_t descriptor_index = 0;
			for (const auto& [dll, entries] : grouped)
			{
				const auto& table = tables[descriptor_index];
				const auto descriptor = descriptor_index * 20;
				put_u32(result.data, descriptor, base_rva + static_cast<std::uint32_t>(table.ilt));
				put_u32(result.data, descriptor + 12, base_rva + static_cast<std::uint32_t>(table.dll_name));
				put_u32(result.data, descriptor + 16, base_rva + static_cast<std::uint32_t>(table.iat));
				if (descriptor_index == 0)
				{
					result.iat_rva = base_rva + static_cast<std::uint32_t>(table.iat);
					result.iat_size = static_cast<std::uint32_t>(thunk_size * (entries.size() + 1));
				}
				for (std::size_t i = 0; i < entries.size(); ++i)
				{
					const auto& entry = *entries[i];
					std::uint64_t thunk = 0;
					if (entry.by_ordinal)
						thunk = (is_64_bit ? 0x8000000000000000ULL : 0x80000000ULL) | entry.hint_or_ordinal;
					else
						thunk = base_rva + static_cast<std::uint32_t>(table.names[i]);
					const auto ilt_slot = table.ilt + i * thunk_size;
					const auto iat_slot = table.iat + i * thunk_size;
					if (is_64_bit) { put_u64(result.data, ilt_slot, thunk); put_u64(result.data, iat_slot, thunk); }
					else { put_u32(result.data, ilt_slot, static_cast<std::uint32_t>(thunk)); put_u32(result.data, iat_slot, static_cast<std::uint32_t>(thunk)); }
					if (!entry.by_ordinal)
					{
						put_u16(result.data, table.names[i], entry.hint_or_ordinal);
						for (std::size_t c = 0; c < entry.name.size(); ++c) result.data[table.names[i] + 2 + c] = static_cast<std::byte>(static_cast<unsigned char>(entry.name[c]));
						result.iat_by_name.try_emplace(entry.name, base_rva + static_cast<std::uint32_t>(iat_slot));
					}
					else result.iat_by_name.try_emplace(entry.name, base_rva + static_cast<std::uint32_t>(iat_slot));
				}
				for (std::size_t c = 0; c < dll.size(); ++c) result.data[table.dll_name + c] = static_cast<std::byte>(static_cast<unsigned char>(dll[c]));
				++descriptor_index;
			}
			return result;
		}

		std::vector<ExportRecord> collect_exports(const parse::DefFile& definition)
		{
			std::vector<ExportRecord> result;
			std::uint32_t next_ordinal = 1;
			for (const auto& exported : definition.exports)
			{
				const auto ordinal = exported.ordinal.value_or(static_cast<std::uint16_t>(next_ordinal));
				result.push_back({exported.name, exported.internal_name.value_or(exported.name), ordinal, exported.noname});
				next_ordinal = std::max(next_ordinal, static_cast<std::uint32_t>(ordinal) + 1);
			}
			return result;
		}

		std::vector<std::byte> make_export_image(
			const std::vector<ExportRecord>& exports,
			const std::unordered_map<std::string, std::uint32_t>& symbol_rvas,
			std::string_view module_name,
			std::uint32_t base_rva)
		{
			if (exports.empty()) return {};
			std::uint16_t max_ordinal = 0;
			std::size_t named_count = 0;
			for (const auto& item : exports)
			{
				max_ordinal = std::max(max_ordinal, item.ordinal);
				if (!item.noname) ++named_count;
			}
			const std::size_t functions_offset = 40;
			const std::size_t names_offset = functions_offset + static_cast<std::size_t>(max_ordinal) * 4;
			const std::size_t ordinals_offset = names_offset + named_count * 4;
			std::vector<std::byte> data(ordinals_offset + named_count * 2, std::byte{0});
			std::size_t cursor = data.size();
			const auto dll_name_offset = cursor;
			append_string(data, module_name);
			std::vector<std::pair<std::size_t, const ExportRecord*>> named_exports;
			for (const auto& item : exports)
			{
				const auto found = symbol_rvas.find(item.internal_name);
				if (found != symbol_rvas.end() && item.ordinal > 0) put_u32(data, functions_offset + (item.ordinal - 1) * 4, found->second);
				if (!item.noname)
				{
					const auto name_offset = data.size();
					append_string(data, item.name);
					named_exports.emplace_back(name_offset, &item);
				}
			}
			for (std::size_t i = 0; i < named_exports.size(); ++i)
			{
				put_u32(data, names_offset + i * 4, base_rva + static_cast<std::uint32_t>(named_exports[i].first));
				put_u16(data, ordinals_offset + i * 2, static_cast<std::uint16_t>(named_exports[i].second->ordinal - 1));
			}
			put_u32(data, 12, base_rva + static_cast<std::uint32_t>(dll_name_offset));
			put_u32(data, 16, 1);
			put_u32(data, 20, max_ordinal);
			put_u32(data, 24, static_cast<std::uint32_t>(named_count));
			put_u32(data, 28, base_rva + static_cast<std::uint32_t>(functions_offset));
			put_u32(data, 32, base_rva + static_cast<std::uint32_t>(names_offset));
			put_u32(data, 36, base_rva + static_cast<std::uint32_t>(ordinals_offset));
			return data;
		}

		std::vector<std::byte> make_relocation_image(
			const std::vector<std::pair<std::uint32_t, std::uint16_t>>& relocations)
		{
			std::map<std::uint32_t, std::vector<std::uint16_t>> pages;
			for (const auto& [rva, type] : relocations)
				pages[rva & ~std::uint32_t{0xFFF}].push_back(static_cast<std::uint16_t>((type << 12) | (rva & 0xFFF)));
			std::vector<std::byte> data;
			for (auto& [page, entries] : pages)
			{
				if (entries.size() % 2 != 0) entries.push_back(0);
				const auto block_size = static_cast<std::uint32_t>(8 + entries.size() * 2);
				const auto base = data.size();
				data.resize(base + block_size, std::byte{0});
				put_u32(data, base, page);
				put_u32(data, base + 4, block_size);
				for (std::size_t i = 0; i < entries.size(); ++i) put_u16(data, base + 8 + i * 2, entries[i]);
			}
			return data;
		}

		DefinitionMap collect_definitions(const LinkerContext& context)
		{
			DefinitionMap result;
			for (std::size_t m = 0; m < context.modules.size(); ++m)
				for (std::size_t s = 0; s < context.modules[m].symbols.size(); ++s)
				{
					const auto& symbol = context.modules[m].symbols[s];
					if (symbol.binding == SymbolBinding::Global || symbol.binding == SymbolBinding::Absolute || symbol.binding == SymbolBinding::Import)
						result.try_emplace(symbol.name, m, s);
				}
			return result;
		}

		std::uint32_t find_section_rva(const layout::PeLayout& image, std::size_t module, std::size_t section)
		{
			if (module >= image.placements.size() || section >= image.placements[module].size() || !image.placements[module][section]) return 0;
			return image.placements[module][section]->relative_virtual_address;
		}

		bool is_name(const std::string& value, std::string_view expected)
		{
			if (value.size() != expected.size()) return false;
			for (std::size_t i = 0; i < value.size(); ++i)
				if (std::tolower(static_cast<unsigned char>(value[i])) != std::tolower(static_cast<unsigned char>(expected[i]))) return false;
			return true;
		}

		std::uint32_t get_entry_rva(const LinkerContext& context, const layout::PeLayout& image)
		{
			if (context.options.entry_symbol)
				for (std::size_t m = 0; m < context.modules.size(); ++m)
					for (const auto& symbol : context.modules[m].symbols)
						if (symbol.name == *context.options.entry_symbol && symbol.section)
							return find_section_rva(image, m, *symbol.section) + static_cast<std::uint32_t>(symbol.value);
			if (context.options.output_kind == OutputKind::Driver)
			{
				const std::array<std::string_view, 4> names = {"DriverEntry", "_DriverEntry@8", "DriverProc", "_DriverProc@8"};
				for (const auto name : names)
					for (std::size_t m = 0; m < context.modules.size(); ++m)
						for (const auto& symbol : context.modules[m].symbols)
							if (symbol.name == name && symbol.section) return find_section_rva(image, m, *symbol.section) + static_cast<std::uint32_t>(symbol.value);
				return 0;
			}
			const auto machine = context.options.machine.value_or(context.modules.empty() ? TargetMachine::X86 : context.modules.front().machine);
			const auto name = infer_entry_point(context.options, machine);
			if (!name) return 0;
			for (std::size_t m = 0; m < context.modules.size(); ++m)
				for (const auto& symbol : context.modules[m].symbols)
					if (symbol.name == *name && symbol.section) return find_section_rva(image, m, *symbol.section) + static_cast<std::uint32_t>(symbol.value);
			return 0;
		}

		std::optional<std::vector<std::byte>> emit_pe(
			LinkerContext& context,
			const ResolutionResult& resolution,
			const std::optional<parse::DefFile>& definition)
		{
			const auto machine = context.options.machine.value_or(context.modules.empty() ? TargetMachine::X86 : context.modules.front().machine);
			if (machine != TargetMachine::X86 && machine != TargetMachine::X64)
			{
				report(context, DiagCode::JWL1007, "PE output requires /MACHINE:X86 or /MACHINE:X64");
				return std::nullopt;
			}
			const bool is_64_bit = machine == TargetMachine::X64;
			const auto image_base = context.options.image_base.value_or(
				context.options.output_kind == OutputKind::Driver ? 0x10000ULL : (is_64_bit ? 0x140000000ULL : 0x400000ULL));
			if (!is_64_bit && image_base > std::numeric_limits<std::uint32_t>::max())
			{
				report(context, DiagCode::JWL4004, "PE32 image base exceeds 32-bit address range");
				return std::nullopt;
			}

			const auto imports = collect_imports(context);
			const auto exports = definition ? collect_exports(*definition) : std::vector<ExportRecord>{};
			std::vector<layout::PeSection> synthesized;
			if (!imports.empty())
			{
				layout::PeSection idata;
				idata.name = ".idata";
				idata.data = make_import_image(imports, is_64_bit, 0).data;
				idata.characteristics = image_scn_cnt_initialized_data | image_scn_mem_read | image_scn_mem_write;
				synthesized.push_back(std::move(idata));
			}
			if (!exports.empty())
			{
				layout::PeSection edata;
				edata.name = ".edata";
				edata.data = make_export_image(exports, {}, context.options.output_path.stem().string(), 0);
				edata.characteristics = image_scn_cnt_initialized_data | image_scn_mem_read;
				synthesized.push_back(std::move(edata));
			}

			std::size_t reloc_count = 0;
			std::size_t preserved_reloc_size = 0;
			for (const auto& module : context.modules)
				for (const auto& section : module.sections)
				{
					if (is_name(section.name, ".reloc")) preserved_reloc_size += section.data.size();
					for (const auto& relocation : section.relocations)
						if (relocation.encoding == RelocationEncoding::Absolute) ++reloc_count;
				}
			if (reloc_count != 0 || preserved_reloc_size != 0)
			{
				layout::PeSection reloc;
				reloc.name = ".reloc";
				reloc.data.resize(preserved_reloc_size + reloc_count * 12 + 8, std::byte{0});
				reloc.characteristics = image_scn_cnt_initialized_data | image_scn_mem_read;
				synthesized.push_back(std::move(reloc));
			}

			auto image = layout::build_pe_layout(context, resolution, std::move(synthesized));
			if (!image) return std::nullopt;
			const auto section_count = image->sections.size();
			if (section_count > 96)
			{
				report(context, DiagCode::JWL5003, "PE section count exceeds loader limit");
				return std::nullopt;
			}

			const auto definitions = collect_definitions(context);
			std::unordered_map<std::string, std::uint32_t> symbol_rvas;
			std::vector<std::vector<std::uint32_t>> symbol_values(context.modules.size());
			for (std::size_t m = 0; m < context.modules.size(); ++m)
			{
				symbol_values[m].resize(context.modules[m].symbols.size());
				for (std::size_t s = 0; s < context.modules[m].symbols.size(); ++s)
				{
					const auto& symbol = context.modules[m].symbols[s];
					std::uint32_t rva = static_cast<std::uint32_t>(symbol.value);
					if (symbol.section) rva = find_section_rva(*image, m, *symbol.section) + static_cast<std::uint32_t>(symbol.value);
					symbol_values[m][s] = rva;
					if (symbol.binding != SymbolBinding::Undefined) symbol_rvas.try_emplace(symbol.name, rva);
				}
			}
			std::unordered_map<std::string, std::uint32_t> import_iat;
			for (auto& section : image->sections)
				if (is_name(section.name, ".idata"))
				{
					auto idata = make_import_image(imports, is_64_bit, section.relative_virtual_address);
					section.data = std::move(idata.data);
					if (idata.iat_rva != 0) import_iat = std::move(idata.iat_by_name);
				}
			for (const auto& [name, iat_rva] : import_iat) symbol_rvas[name] = iat_rva;
			for (auto& section : image->sections)
				if (is_name(section.name, ".edata"))
					section.data = make_export_image(exports, symbol_rvas, context.options.output_path.stem().string(), section.relative_virtual_address);

			std::vector<std::pair<std::uint32_t, std::uint16_t>> base_relocations;
			for (std::size_t m = 0; m < context.modules.size(); ++m)
			{
				for (std::size_t s = 0; s < context.modules[m].sections.size(); ++s)
				{
					if (m >= image->placements.size() || s >= image->placements[m].size() || !image->placements[m][s]) continue;
					const auto placement = *image->placements[m][s];
					auto output_section = std::find_if(image->sections.begin(), image->sections.end(), [&](const layout::PeSection& candidate)
						{ return candidate.source && candidate.source->module == m && candidate.source->section == s; });
					if (output_section == image->sections.end()) continue;
					for (const auto& relocation : context.modules[m].sections[s].relocations)
					{
						if (relocation.target >= context.modules[m].symbols.size() || relocation.offset > output_section->data.size() ||
							relocation.width > output_section->data.size() - relocation.offset)
						{
							report(context, DiagCode::JWL4003, "PE relocation target or patch offset is out of range");
						return std::nullopt;
						}
						const auto& target_symbol = context.modules[m].symbols[relocation.target];
						std::int64_t target_rva = symbol_values[m][relocation.target];
						if (target_symbol.binding == SymbolBinding::Import)
						{
						const auto iat = import_iat.find(target_symbol.name);
						if (iat == import_iat.end())
						{
							report(context, DiagCode::JWL3001, "import has no PE import descriptor: " + target_symbol.name);
							return std::nullopt;
						}
						target_rva = iat->second;
					}
					else if (target_symbol.binding == SymbolBinding::Undefined)
					{
						const auto resolved = definitions.find(target_symbol.name);
						if (resolved == definitions.end())
						{
							report(context, DiagCode::JWL3001, "unresolved external symbol " + target_symbol.name);
							return std::nullopt;
						}
						target_rva = symbol_values[resolved->second.first][resolved->second.second];
					}
					const auto* coff = std::get_if<CoffRelocationData>(&relocation.details);
					std::uint64_t absolute_value = image_base + static_cast<std::uint64_t>(target_rva + relocation.addend);
					std::int64_t value = 0;
					if (relocation.encoding == RelocationEncoding::PcRelative)
						value = target_rva + relocation.addend - static_cast<std::int64_t>(placement.relative_virtual_address + relocation.offset + relocation.width);
					else if (relocation.encoding == RelocationEncoding::SectionRelative && target_symbol.section)
						value = static_cast<std::int64_t>(target_symbol.value) + relocation.addend;
					else value = static_cast<std::int64_t>(absolute_value);

					if (relocation.width == 2)
					{
						if (value < 0 || value > 0xFFFF) { report(context, DiagCode::JWL4003, "16-bit PE relocation is out of range"); return std::nullopt; }
						put_u16(output_section->data, static_cast<std::size_t>(relocation.offset), static_cast<std::uint16_t>(value));
					}
					else if (relocation.width == 4)
					{
						if (value < 0 || static_cast<std::uint64_t>(value) > std::numeric_limits<std::uint32_t>::max()) { report(context, DiagCode::JWL4003, "32-bit PE relocation is out of range"); return std::nullopt; }
						put_u32(output_section->data, static_cast<std::size_t>(relocation.offset), static_cast<std::uint32_t>(value));
					}
					else if (relocation.width == 8)
						put_u64(output_section->data, static_cast<std::size_t>(relocation.offset), absolute_value);
					else { report(context, DiagCode::JWL2006, "unsupported PE relocation width"); return std::nullopt; }

					if (relocation.encoding == RelocationEncoding::Absolute)
					{
						const auto type = relocation.width == 8 ? 10 : (relocation.width == 4 ? 3 : 0);
						if (type == 0) { report(context, DiagCode::JWL2006, "unsupported PE base relocation width"); return std::nullopt; }
						base_relocations.emplace_back(placement.relative_virtual_address + static_cast<std::uint32_t>(relocation.offset), static_cast<std::uint16_t>(type));
					}
					(void)coff;
				}
				}
			}

			DataDirectory export_directory, import_directory, relocation_directory, iat_directory;
			for (const auto& section : image->sections)
			{
				if (is_name(section.name, ".edata") && !exports.empty()) export_directory = {section.relative_virtual_address, static_cast<std::uint32_t>(section.data.size())};
				if (is_name(section.name, ".idata") && !imports.empty())
				{
					const auto idata = make_import_image(imports, is_64_bit, section.relative_virtual_address);
					import_directory = {section.relative_virtual_address, idata.directory_size};
					iat_directory = {idata.iat_rva, idata.iat_size};
				}
			}
			for (auto& section : image->sections)
				if (section.source && is_name(section.name, ".reloc") && relocation_directory.rva == 0)
					relocation_directory = {section.relative_virtual_address, static_cast<std::uint32_t>(section.data.size())};
			for (auto& section : image->sections)
				if (!section.source && is_name(section.name, ".reloc"))
				{
					std::vector<std::byte> preserved;
					for (const auto& input : image->sections)
						if (input.source && is_name(input.name, ".reloc")) preserved.insert(preserved.end(), input.data.begin(), input.data.end());
					const auto generated = make_relocation_image(base_relocations);
					preserved.insert(preserved.end(), generated.begin(), generated.end());
					if (preserved.size() > section.raw_data_size) { report(context, DiagCode::JWL5003, "PE base relocation table exceeds its reserved layout"); return std::nullopt; }
					section.virtual_size = static_cast<std::uint32_t>(preserved.size());
					section.data = std::move(preserved);
					section.data.resize(section.raw_data_size, std::byte{0});
					relocation_directory = {section.relative_virtual_address, static_cast<std::uint32_t>(section.virtual_size)};
				}

			if (context.options.output_kind == OutputKind::Driver && get_entry_rva(context, *image) == 0)
			{
				report(context, DiagCode::JWL5004, "missing DriverEntry or DriverProc for /DRIVER");
				return std::nullopt;
			}
			const auto entry_rva = get_entry_rva(context, *image);
			const std::uint64_t optional_size = is_64_bit ? 240 : 224;
			const std::uint64_t nt_offset = 0x80;
			io::ByteWriter header;
			std::vector<std::byte> dos(0x80, std::byte{0});
			dos[0] = std::byte{'M'}; dos[1] = std::byte{'Z'};
			put_u32(dos, 0x3C, static_cast<std::uint32_t>(nt_offset));
			header.write_bytes(dos);
			header.write_u32_le(0x00004550);
			header.write_u16_le(is_64_bit ? coff_machine_x64 : coff_machine_x86);
			header.write_u16_le(static_cast<std::uint16_t>(section_count));
			header.write_u32_le(0);
			header.write_u32_le(0);
			header.write_u32_le(0);
			header.write_u16_le(static_cast<std::uint16_t>(optional_size));
			std::uint16_t file_characteristics = static_cast<std::uint16_t>(image_file_executable | (is_64_bit ? 0 : image_file_32bit_machine));
			if (context.options.output_kind == OutputKind::Dll) file_characteristics |= static_cast<std::uint16_t>(image_file_dll);
			header.write_u16_le(file_characteristics);

			io::ByteWriter optional;
			optional.write_u16_le(is_64_bit ? 0x20B : 0x10B);
			optional.write_u8(0); optional.write_u8(0);
			std::uint32_t code_size = 0, initialized_size = 0, uninitialized_size = 0, base_code = 0, base_data = 0;
			for (const auto& section : image->sections)
			{
				if ((section.characteristics & 0x20) != 0) { code_size += section.raw_data_size; if (base_code == 0) base_code = section.relative_virtual_address; }
				else if ((section.characteristics & 0x80) != 0) uninitialized_size += section.virtual_size;
				else initialized_size += section.raw_data_size;
				if (!is_64_bit && (section.characteristics & 0x20) == 0 && base_data == 0) base_data = section.relative_virtual_address;
			}
			optional.write_u32_le(code_size);
			optional.write_u32_le(initialized_size);
			optional.write_u32_le(uninitialized_size);
			optional.write_u32_le(entry_rva);
			optional.write_u32_le(base_code);
			if (!is_64_bit) optional.write_u32_le(base_data);
			if (is_64_bit) optional.write_u64_le(image_base); else optional.write_u32_le(static_cast<std::uint32_t>(image_base));
			optional.write_u32_le(layout::pe_section_alignment);
			optional.write_u32_le(layout::pe_file_alignment);
			optional.write_u16_le(6); optional.write_u16_le(0);
			optional.write_u16_le(0); optional.write_u16_le(0);
			optional.write_u16_le(6); optional.write_u16_le(0);
			optional.write_u32_le(0);
			optional.write_u32_le(image->size_of_image);
			optional.write_u32_le(image->size_of_headers);
			optional.write_u32_le(0);
			const auto subsystem = context.options.output_kind == OutputKind::Driver || context.options.subsystem == SubsystemMode::Native
				? 1 : (context.options.subsystem == SubsystemMode::Gui ? 2 : 3);
			optional.write_u16_le(static_cast<std::uint16_t>(subsystem));
			std::uint16_t dll_characteristics = 0;
			if (context.options.driver_wdm) dll_characteristics |= static_cast<std::uint16_t>(image_dllcharacteristics_wdm_driver);
			if (relocation_directory.rva != 0) dll_characteristics |= static_cast<std::uint16_t>(image_dllcharacteristics_dynamic_base);
			optional.write_u16_le(dll_characteristics);
			if (is_64_bit)
			{
				optional.write_u64_le(0x100000); optional.write_u64_le(0x1000);
				optional.write_u64_le(0x100000); optional.write_u64_le(0x1000);
			}
			else
			{
				optional.write_u32_le(0x100000); optional.write_u32_le(0x1000);
				optional.write_u32_le(0x100000); optional.write_u32_le(0x1000);
			}
			optional.write_u32_le(0);
			optional.write_u32_le(is_64_bit ? 16 : 16);
			const std::array<DataDirectory, 16> directories = {
				export_directory, import_directory, DataDirectory{}, DataDirectory{}, DataDirectory{}, relocation_directory,
				DataDirectory{}, DataDirectory{}, DataDirectory{}, DataDirectory{}, DataDirectory{}, DataDirectory{}, iat_directory,
				DataDirectory{}, DataDirectory{}, DataDirectory{}
			};
			for (const auto& directory : directories) { optional.write_u32_le(directory.rva); optional.write_u32_le(directory.size); }
			if (optional.size() != optional_size) { report(context, DiagCode::JWL5003, "invalid PE optional header size"); return std::nullopt; }
		header.write_bytes(optional.bytes());
			for (const auto& section : image->sections)
			{
				std::array<std::byte, 8> name{};
				for (std::size_t i = 0; i < std::min<std::size_t>(name.size(), section.name.size()); ++i) name[i] = static_cast<std::byte>(static_cast<unsigned char>(section.name[i]));
				header.write_bytes(name);
				header.write_u32_le(section.virtual_size);
				header.write_u32_le(section.relative_virtual_address);
				header.write_u32_le(section.raw_data_size);
				header.write_u32_le(section.raw_file_offset);
				header.write_u32_le(0); header.write_u32_le(0);
				header.write_u16_le(0); header.write_u16_le(0);
				header.write_u32_le(section.characteristics);
			}
			if (header.size() > image->size_of_headers || image->size_of_headers > std::numeric_limits<std::size_t>::max())
			{
				report(context, DiagCode::JWL5003, "PE headers exceed SizeOfHeaders");
				return std::nullopt;
			}
			std::uint64_t file_size = image->size_of_headers;
			for (const auto& section : image->sections) file_size = std::max<std::uint64_t>(file_size, static_cast<std::uint64_t>(section.raw_file_offset) + section.raw_data_size);
			if (file_size > std::numeric_limits<std::size_t>::max()) { report(context, DiagCode::JWL5003, "PE file size overflow"); return std::nullopt; }
			std::vector<std::byte> output(static_cast<std::size_t>(file_size), std::byte{0});
			std::copy(header.bytes().begin(), header.bytes().end(), output.begin());
			for (const auto& section : image->sections)
			{
				const auto copy_size = std::min<std::size_t>(section.data.size(), section.raw_data_size);
				std::copy_n(section.data.begin(), copy_size, output.begin() + section.raw_file_offset);
			}
			const auto checksum = io::compute_pe_checksum(output, checksum_offset);
			if (!checksum) { report(context, DiagCode::JWL5003, "failed to calculate PE checksum"); return std::nullopt; }
			put_u32(output, checksum_offset, *checksum);
			return output;
		}
	}

	std::optional<std::vector<std::byte>> emit_pe_binary(
		LinkerContext& context,
		const ResolutionResult& resolution,
		const std::optional<parse::DefFile>& definition)
	{
		return emit_pe(context, resolution, definition);
	}
}
