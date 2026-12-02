#include "pch.h"
#include <jwlink2/emit/FlatEmitter.h>

#include <algorithm>
#include <limits>
#include <optional>
#include <string>

namespace jwlink2::emit
{
	namespace
	{
		struct Placement
		{
			std::size_t module = 0;
			std::size_t section = 0;
			std::uint64_t offset = 0;
		};

		void report(LinkerContext& context, DiagCode code, std::string message, std::optional<std::string> module = {}, std::optional<std::string> symbol = {})
		{
			context.diagnostics.report({Severity::Error, code, std::move(message), std::nullopt, std::move(module), std::move(symbol)});
		}

		bool is_bss(const Section& section)
		{
			return section.data.empty() && section.virtual_size != 0;
		}

		bool add_signed(std::uint64_t base, std::int64_t addend, std::int64_t& result)
		{
			const auto maximum = static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max());
			if (base > maximum) return false;
			if (addend >= 0)
			{
				const auto positive = static_cast<std::uint64_t>(addend);
				if (base > maximum - positive) return false;
				result = static_cast<std::int64_t>(base + positive);
				return true;
			}
			const auto magnitude = static_cast<std::uint64_t>(-(addend + 1)) + 1U;
			if (base < magnitude) return false;
			result = static_cast<std::int64_t>(base - magnitude);
			return true;
		}

		bool subtract_signed(std::int64_t left, std::int64_t right, std::int64_t& result)
		{
			if ((right > 0 && left < std::numeric_limits<std::int64_t>::min() + right) ||
				(right < 0 && left > std::numeric_limits<std::int64_t>::max() + right)) return false;
			result = left - right;
			return true;
		}
	}

	std::optional<std::vector<std::byte>> emit_flat_binary(
		LinkerContext& context,
		const ResolutionResult& resolution,
		BinaryFormat format)
	{
		if (format != BinaryFormat::Flat16 && format != BinaryFormat::Flat32 && format != BinaryFormat::Flat64) return std::nullopt;
		const std::uint64_t image_base = context.options.image_base.value_or(format == BinaryFormat::Flat16 ? 0x0100U : 0U);
		std::vector<Placement> placements;
		std::vector<std::vector<std::uint64_t>> section_offsets(context.modules.size());
		std::uint64_t cursor = 0;
		std::optional<std::pair<std::size_t, std::size_t>> last_non_bss;
		for (std::size_t m = 0; m < context.modules.size(); ++m)
			for (std::size_t s = 0; s < context.modules[m].sections.size(); ++s)
				if (m >= resolution.live_sections.size() || s >= resolution.live_sections[m].size() || resolution.live_sections[m][s])
					if (!is_bss(context.modules[m].sections[s])) last_non_bss = std::pair{m, s};
		for (std::size_t m = 0; m < context.modules.size(); ++m)
		{
			section_offsets[m].resize(context.modules[m].sections.size(), std::numeric_limits<std::uint64_t>::max());
			for (std::size_t s = 0; s < context.modules[m].sections.size(); ++s)
			{
				if (m < resolution.live_sections.size() && s < resolution.live_sections[m].size() && !resolution.live_sections[m][s]) continue;
				const auto& section = context.modules[m].sections[s];
				if (section.alignment == 0 || (section.alignment & (section.alignment - 1U)) != 0)
				{
					report(context, DiagCode::JWL4004, "invalid section alignment", context.modules[m].module_name);
					return std::nullopt;
				}
				const std::uint64_t mask = section.alignment - 1U;
				if (cursor > std::numeric_limits<std::uint64_t>::max() - mask) { report(context, DiagCode::JWL4003, "flat image layout overflow"); return std::nullopt; }
				cursor = (cursor + mask) & ~mask;
				section_offsets[m][s] = cursor;
				placements.push_back({m, s, cursor});
				std::uint64_t size = std::max<std::uint64_t>(section.data.size(), section.virtual_size);
				const bool trailing_bss = is_bss(section) && (!last_non_bss || std::pair{m, s} > *last_non_bss);
				if (trailing_bss && !context.options.pad_bss) size = 0;
				if (cursor > std::numeric_limits<std::uint64_t>::max() - size) { report(context, DiagCode::JWL4003, "flat image layout overflow"); return std::nullopt; }
				cursor += size;
			}
		}
		std::uint64_t output_size = cursor;
		if (!context.options.output_path.empty() && context.options.output_path.extension() == ".com" && output_size > 0xFF00)
		{
			report(context, DiagCode::JWL4005, "flat binary .com exceeds 0xFF00 bytes");
			return std::nullopt;
		}
		if (output_size > std::numeric_limits<std::size_t>::max()) { report(context, DiagCode::JWL4003, "flat image size exceeds host limits"); return std::nullopt; }
		std::vector<std::byte> output(static_cast<std::size_t>(output_size), std::byte{0});
		std::vector<std::vector<std::uint64_t>> symbol_addresses(context.modules.size());
		for (std::size_t m = 0; m < context.modules.size(); ++m)
		{
			symbol_addresses[m].resize(context.modules[m].symbols.size());
			for (std::size_t i = 0; i < context.modules[m].symbols.size(); ++i)
			{
				const auto& symbol = context.modules[m].symbols[i];
				if (symbol.section && *symbol.section < section_offsets[m].size() && section_offsets[m][*symbol.section] != std::numeric_limits<std::uint64_t>::max())
				{
					const auto offset = section_offsets[m][*symbol.section];
					if (image_base > std::numeric_limits<std::uint64_t>::max() - offset ||
						image_base + offset > std::numeric_limits<std::uint64_t>::max() - symbol.value)
					{
						report(context, DiagCode::JWL4003, "symbol address overflow", context.modules[m].module_name, symbol.name);
						return std::nullopt;
					}
					symbol_addresses[m][i] = image_base + offset + symbol.value;
				}
				else symbol_addresses[m][i] = symbol.value;
				if (symbol.binding == SymbolBinding::Import)
				{
					report(context, DiagCode::JWL3006, "dynamic import is disallowed in flat binary output", context.modules[m].module_name, symbol.name);
					return std::nullopt;
				}
			}
		}
		for (const auto& place : placements)
		{
			const auto& module = context.modules[place.module];
			const auto& section = module.sections[place.section];
			std::copy(section.data.begin(), section.data.end(), output.begin() + static_cast<std::ptrdiff_t>(place.offset));
			for (const auto& relocation : section.relocations)
			{
				if (relocation.target >= symbol_addresses[place.module].size() || relocation.width == 0 || relocation.width > 8 ||
					relocation.offset > section.data.size() || relocation.width > section.data.size() - relocation.offset)
				{
					report(context, DiagCode::JWL4003, "relocation target or location is out of range", module.module_name);
					return std::nullopt;
				}
				const auto& target_symbol = module.symbols[relocation.target];
				std::uint64_t target = symbol_addresses[place.module][relocation.target];
				if (target_symbol.binding == SymbolBinding::Undefined)
				{
					bool found = false;
					for (std::size_t other = 0; other < context.modules.size() && !found; ++other)
						for (std::size_t symbol = 0; symbol < context.modules[other].symbols.size(); ++symbol)
							if (context.modules[other].symbols[symbol].name == target_symbol.name && context.modules[other].symbols[symbol].binding != SymbolBinding::Undefined)
							{ target = symbol_addresses[other][symbol]; found = true; break; }
					if (!found) { report(context, DiagCode::JWL3001, "unresolved external symbol " + target_symbol.name, module.module_name, target_symbol.name); return std::nullopt; }
				}
				if (image_base > std::numeric_limits<std::uint64_t>::max() - place.offset ||
					image_base + place.offset > std::numeric_limits<std::uint64_t>::max() - relocation.offset)
				{
					report(context, DiagCode::JWL4003, "relocation location overflow", module.module_name);
					return std::nullopt;
				}
				const std::uint64_t location = image_base + place.offset + relocation.offset;
				const std::uint64_t output_location = place.offset + relocation.offset;
				std::int64_t signed_target = 0;
				if (!add_signed(target, relocation.addend, signed_target))
				{
					report(context, DiagCode::JWL4003, "relocation target overflow", module.module_name, target_symbol.name);
					return std::nullopt;
				}
				std::int64_t value = signed_target;
				if (relocation.encoding == RelocationEncoding::PcRelative)
				{
					if (location > static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max()) - relocation.width ||
						!subtract_signed(value, static_cast<std::int64_t>(location + relocation.width), value))
					{
						report(context, DiagCode::JWL4003, "PC-relative relocation overflow", module.module_name, target_symbol.name);
						return std::nullopt;
					}
				}
				const unsigned bits = static_cast<unsigned>(relocation.width) * 8U;
				if (relocation.encoding == RelocationEncoding::PcRelative && bits < 64)
				{
					const auto min = -(std::int64_t{1} << (bits - 1U));
					const auto max = (std::int64_t{1} << (bits - 1U)) - 1;
					if (value < min || value > max) { report(context, DiagCode::JWL4003, "PC-relative relocation overflow", module.module_name, target_symbol.name); return std::nullopt; }
				}
				else if (relocation.encoding == RelocationEncoding::Absolute && bits < 64 &&
					(signed_target < 0 || static_cast<std::uint64_t>(signed_target) >= (std::uint64_t{1} << bits)))
				{
					report(context, DiagCode::JWL4003, "absolute relocation overflow", module.module_name, target_symbol.name); return std::nullopt;
				}
				const auto raw = static_cast<std::uint64_t>(value);
				for (std::uint8_t b = 0; b < relocation.width; ++b) output[static_cast<std::size_t>(output_location + b)] = static_cast<std::byte>((raw >> (8U * b)) & 0xFFU);
			}
		}
		if (!context.options.output_path.empty() && context.options.output_path.extension() == ".com" && format == BinaryFormat::Flat16 && output.size() > 0xFF00)
		{
			report(context, DiagCode::JWL4005, "flat binary .com exceeds 0xFF00 bytes");
			return std::nullopt;
		}
		return output;
	}
}
