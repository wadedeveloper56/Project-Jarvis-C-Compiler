#include "pch.h"
#include <jwlink2/driver/Options.h>
#include <jwlink2/diag/Diagnostic.h>

#include <charconv>
#include <optional>
#include <string>

namespace jwlink2
{
	namespace
	{
		void report(DiagnosticEngine& diagnostics, DiagCode code, std::string message)
		{
			diagnostics.report({Severity::Error, code, std::move(message), std::nullopt, std::nullopt, std::nullopt});
		}

		bool parse_hex(std::string_view text, std::uint64_t& value)
		{
			if (text.starts_with("0x") || text.starts_with("0X")) text.remove_prefix(2);
			if (text.empty()) return false;
			const auto result = std::from_chars(text.data(), text.data() + text.size(), value, 16);
			return result.ec == std::errc{} && result.ptr == text.data() + text.size();
		}

		bool equal_ascii(std::string_view left, std::string_view right)
		{
			if (left.size() != right.size()) return false;
			for (std::size_t i = 0; i < left.size(); ++i)
			{
				char a = left[i], b = right[i];
				if (a >= 'a' && a <= 'z') a = static_cast<char>(a - 'a' + 'A');
				if (b >= 'a' && b <= 'z') b = static_cast<char>(b - 'a' + 'A');
				if (a != b) return false;
			}
			return true;
		}

		bool format_matches_machine(BinaryFormat format, TargetMachine machine)
		{
			switch (format)
			{
			case BinaryFormat::Flat16:
			case BinaryFormat::DosMz:
			case BinaryFormat::Ne:
				return machine == TargetMachine::I86;
			case BinaryFormat::Flat32:
			case BinaryFormat::Pe32:
				return machine == TargetMachine::X86;
			case BinaryFormat::Flat64:
			case BinaryFormat::Pe32Plus:
				return machine == TargetMachine::X64;
			}
			return false;
		}

		bool is_flat_format(BinaryFormat format)
		{
			return format == BinaryFormat::Flat16 || format == BinaryFormat::Flat32 || format == BinaryFormat::Flat64;
		}
	}

	bool parse_options(std::span<const std::string_view> arguments, LinkOptions& options, DiagnosticEngine& diagnostics)
	{
		std::optional<TargetMachine> selected_machine;
		std::optional<BinaryFormat> selected_format;
		std::optional<SubsystemMode> selected_subsystem;
		bool selected_driver = false;
		bool selected_dll = false;
		auto conflict = [&]()
		{
			report(diagnostics, DiagCode::JWL1007, "conflicting target/subsystem options");
			return false;
		};
		auto select_machine = [&](TargetMachine machine)
		{
			if (selected_machine && *selected_machine != machine) return conflict();
			if (selected_format && !format_matches_machine(*selected_format, machine)) return conflict();
			selected_machine = machine;
			options.machine = machine;
			return true;
		};
		auto select_format = [&](BinaryFormat format)
		{
			if (selected_format && *selected_format != format) return conflict();
			if (selected_machine && !format_matches_machine(format, *selected_machine)) return conflict();
			if ((selected_driver || selected_dll) && (is_flat_format(format) || format == BinaryFormat::DosMz)) return conflict();
			selected_format = format;
			options.format = format;
			if (is_flat_format(format)) options.output_kind = OutputKind::FlatBinary;
			return true;
		};
		auto select_subsystem = [&](SubsystemMode subsystem)
		{
			if (selected_subsystem && *selected_subsystem != subsystem) return conflict();
			if (selected_driver && subsystem != SubsystemMode::Native) return conflict();
			selected_subsystem = subsystem;
			options.subsystem = subsystem;
			return true;
		};
		auto select_driver = [&]()
		{
			if (selected_dll || (selected_subsystem && *selected_subsystem != SubsystemMode::Native) ||
				(selected_format && (is_flat_format(*selected_format) || *selected_format == BinaryFormat::DosMz))) return conflict();
			selected_driver = true;
			options.output_kind = OutputKind::Driver;
			options.subsystem = SubsystemMode::Native;
			return true;
		};
		auto select_dll = [&]()
		{
			if (selected_driver || (selected_format && (is_flat_format(*selected_format) || *selected_format == BinaryFormat::DosMz))) return conflict();
			selected_dll = true;
			options.output_kind = OutputKind::Dll;
			return true;
		};

		for (std::size_t i = 0; i < arguments.size(); ++i)
		{
			auto argument = arguments[i];
			if (argument.empty()) continue;
			if (argument.front() != '/' && argument.front() != '-')
			{
				options.input_paths.emplace_back(argument);
				continue;
			}
			argument.remove_prefix(1);
			const auto colon = argument.find(':');
			const auto key = argument.substr(0, colon);
			auto value = colon == std::string_view::npos ? std::string_view{} : argument.substr(colon + 1);
			auto require_value = [&]()
			{
				if (value.empty() && i + 1 < arguments.size()) value = arguments[++i];
				if (value.empty()) { report(diagnostics, DiagCode::JWL1002, "missing option argument for /" + std::string(key)); return false; }
				return true;
			};

			if (equal_ascii(key, "WX"))
			{
				options.warnings_as_errors = true;
				diagnostics.set_warnings_as_errors(true);
			}
			else if (equal_ascii(key, "NOWARN"))
			{
				if (!require_value()) return false;
				std::uint32_t numeric = 0;
				if (value.starts_with("JWL") || value.starts_with("jwl")) value.remove_prefix(3);
				const auto parsed = std::from_chars(value.data(), value.data() + value.size(), numeric);
				if (parsed.ec != std::errc{} || parsed.ptr != value.data() + value.size()) { report(diagnostics, DiagCode::JWL1002, "invalid /NOWARN: diagnostic code"); return false; }
				const auto code = static_cast<DiagCode>(numeric);
				options.suppressed_warnings.push_back(code);
				diagnostics.suppress_warning(code);
			}
			else if (equal_ascii(key, "SUBSYSTEM"))
			{
				if (!require_value()) return false;
				if (equal_ascii(value, "CONSOLE")) { if (!select_subsystem(SubsystemMode::Console)) return false; }
				else if (equal_ascii(value, "WINDOWS")) { if (!select_subsystem(SubsystemMode::Gui)) return false; }
				else if (equal_ascii(value, "NATIVE")) { if (!select_subsystem(SubsystemMode::Native)) return false; }
				else { report(diagnostics, DiagCode::JWL1007, "unsupported subsystem option"); return false; }
			}
			else if (equal_ascii(key, "DRIVER"))
			{
				if (!select_driver()) return false;
				if (!value.empty())
				{
					if (!equal_ascii(value, "WDM")) { report(diagnostics, DiagCode::JWL1007, "unsupported driver type"); return false; }
					options.driver_wdm = true;
				}
			}
			else if (equal_ascii(key, "DLL"))
			{
				if (!select_dll()) return false;
			}
			else if (equal_ascii(key, "FLAT16") || equal_ascii(key, "FLAT32") || equal_ascii(key, "FLAT64"))
			{
				const auto format = equal_ascii(key, "FLAT16") ? BinaryFormat::Flat16 : (equal_ascii(key, "FLAT32") ? BinaryFormat::Flat32 : BinaryFormat::Flat64);
				if (!select_format(format)) return false;
			}
			else if (equal_ascii(key, "PE32") || equal_ascii(key, "PE32+"))
			{
				const auto machine = equal_ascii(key, "PE32") ? TargetMachine::X86 : TargetMachine::X64;
				const auto format = equal_ascii(key, "PE32") ? BinaryFormat::Pe32 : BinaryFormat::Pe32Plus;
				if (!select_machine(machine) || !select_format(format)) return false;
			}
			else if (equal_ascii(key, "OUT") || equal_ascii(key, "MACHINE") || equal_ascii(key, "BASE") || equal_ascii(key, "ENTRY") || equal_ascii(key, "IMPLIB") || equal_ascii(key, "DEF"))
			{
				if (!require_value()) return false;
				if (equal_ascii(key, "OUT")) options.output_path = value;
				else if (equal_ascii(key, "ENTRY")) options.entry_symbol = std::string(value);
				else if (equal_ascii(key, "DEF")) options.definition_file = std::filesystem::path(value);
				else if (equal_ascii(key, "IMPLIB")) options.import_library_path = std::filesystem::path(value);
				else if (equal_ascii(key, "MACHINE"))
				{
					if (equal_ascii(value, "DOS"))
					{
						if (!select_machine(TargetMachine::I86) || !select_format(BinaryFormat::DosMz)) return false;
					}
					else if (equal_ascii(value, "NE16"))
					{
						if (!select_machine(TargetMachine::I86) || !select_format(BinaryFormat::Ne)) return false;
					}
					else if (equal_ascii(value, "I386") || equal_ascii(value, "X86"))
					{
						if (!select_machine(TargetMachine::X86)) return false;
						if (!selected_format) options.format = BinaryFormat::Pe32;
					}
					else if (equal_ascii(value, "X64") || equal_ascii(value, "AMD64"))
					{
						if (!select_machine(TargetMachine::X64)) return false;
						if (!selected_format) options.format = BinaryFormat::Pe32Plus;
					}
					else if (equal_ascii(value, "I86"))
					{
						if (!select_machine(TargetMachine::I86)) return false;
					}
					else { report(diagnostics, DiagCode::JWL1007, "unsupported /MACHINE target"); return false; }
				}
				else
				{
					std::uint64_t base = 0;
					if (!parse_hex(value, base)) { report(diagnostics, DiagCode::JWL4004, "invalid /BASE address"); return false; }
					options.image_base = base;
				}
			}
			else if (equal_ascii(key, "PADBSS")) options.pad_bss = true;
			else { report(diagnostics, DiagCode::JWL1001, "unknown option /" + std::string(key)); return false; }
		}
		if (options.input_paths.empty() && options.definition_file) options.input_paths.push_back(*options.definition_file);
		if (options.input_paths.empty()) { report(diagnostics, DiagCode::JWL1003, "no input files specified"); return false; }
		return !diagnostics.has_errors();
	}
}
