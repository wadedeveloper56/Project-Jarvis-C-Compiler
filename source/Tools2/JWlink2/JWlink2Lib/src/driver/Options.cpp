#include <jwlink2/driver/Options.h>
#include <jwlink2/diag/Diagnostic.h>

#include <charconv>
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
	}

	bool parse_options(std::span<const std::string_view> arguments, LinkOptions& options, DiagnosticEngine& diagnostics)
	{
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
				if (equal_ascii(value, "CONSOLE")) options.subsystem = SubsystemMode::Console;
				else if (equal_ascii(value, "WINDOWS")) options.subsystem = SubsystemMode::Gui;
				else if (equal_ascii(value, "NATIVE")) options.subsystem = SubsystemMode::Native;
				else { report(diagnostics, DiagCode::JWL1007, "unsupported subsystem option"); return false; }
			}
			else if (equal_ascii(key, "DRIVER"))
			{
				options.output_kind = OutputKind::Driver;
				options.subsystem = SubsystemMode::Native;
				if (!value.empty())
				{
					if (!equal_ascii(value, "WDM")) { report(diagnostics, DiagCode::JWL1007, "unsupported driver type"); return false; }
					options.driver_wdm = true;
				}
			}
			else if (equal_ascii(key, "DLL")) options.output_kind = OutputKind::Dll;
			else if (equal_ascii(key, "FLAT16") || equal_ascii(key, "FLAT32") || equal_ascii(key, "FLAT64"))
			{
				options.format = equal_ascii(key, "FLAT16") ? BinaryFormat::Flat16 : (equal_ascii(key, "FLAT32") ? BinaryFormat::Flat32 : BinaryFormat::Flat64);
				options.output_kind = OutputKind::FlatBinary;
			}
			else if (equal_ascii(key, "PE32") || equal_ascii(key, "PE32+"))
			{
				options.format = equal_ascii(key, "PE32") ? BinaryFormat::Pe32 : BinaryFormat::Pe32Plus;
				options.machine = equal_ascii(key, "PE32") ? TargetMachine::X86 : TargetMachine::X64;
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
					if (equal_ascii(value, "DOS")) { options.machine = TargetMachine::I86; options.format = BinaryFormat::DosMz; }
					else if (equal_ascii(value, "NE16")) { options.machine = TargetMachine::I86; options.format = BinaryFormat::Ne; }
					else if (equal_ascii(value, "I386") || equal_ascii(value, "X86")) { options.machine = TargetMachine::X86; options.format = BinaryFormat::Pe32; }
					else if (equal_ascii(value, "X64") || equal_ascii(value, "AMD64")) { options.machine = TargetMachine::X64; options.format = BinaryFormat::Pe32Plus; }
					else if (equal_ascii(value, "I86")) options.machine = TargetMachine::I86;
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
