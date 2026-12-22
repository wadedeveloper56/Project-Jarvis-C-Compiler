#include "pch.h"
#include "options.hpp"

namespace assemblerlib
{
	namespace
	{
		void report_option_error(DiagnosticEngine& diagnostics, DiagCode code,
			std::string message, std::size_t argument_index)
		{
			SourceLocation location;
			location.file = "<command line>";
			location.column = static_cast<std::uint32_t>(argument_index + 1);
			diagnostics.report(code, Severity::Error, std::move(message), std::move(location));
		}

		bool parse_warning_code(std::string_view text, DiagCode& code)
		{
			if (!text.empty() && (text.front() == 'A' || text.front() == 'a'))
			{
				text.remove_prefix(1);
			}
			unsigned value = 0;
			const auto result = std::from_chars(text.data(), text.data() + text.size(), value);
			if (result.ec != std::errc{} || result.ptr != text.data() + text.size() ||
				value < 4000 || value > 4999)
			{
				return false;
			}
			code = static_cast<DiagCode>(value);
			return true;
		}

		bool parse_define(std::string_view definition, std::string& name, std::string& value)
		{
			const auto equals = definition.find('=');
			const auto name_view = definition.substr(0, equals);
			if (name_view.empty())
			{
				return false;
			}
			name.assign(name_view);
			value = equals == std::string_view::npos ? "1" : std::string(definition.substr(equals + 1));
			return true;
		}
	}

	bool parse_options(std::span<const std::string_view> arguments, Options& options,
		DiagnosticEngine& diagnostics)
	{
		options = Options{};
		bool valid = true;
		std::optional<std::uint8_t> selected_bitness;

		const auto require_value = [&](std::size_t& index, std::string_view option, std::string_view& value)
		{
			if (index + 1 >= arguments.size())
			{
				report_option_error(diagnostics, DiagCode::MissingOptionValue,
					"missing value for " + std::string(option), index);
				valid = false;
				return false;
			}
			value = arguments[++index];
			if (value.empty())
			{
				report_option_error(diagnostics, DiagCode::MissingOptionValue,
					"missing value for " + std::string(option), index);
				valid = false;
				return false;
			}
			return true;
		};

		for (std::size_t i = 0; i < arguments.size(); ++i)
		{
			const auto argument = arguments[i];
			if (argument == "--help")
			{
				options.help_requested = true;
			}
			else if (argument == "-16" || argument == "-32" || argument == "-64")
			{
				const auto bitness = static_cast<std::uint8_t>((argument[1] - '0') * 10 + (argument[2] - '0'));
				if (selected_bitness && *selected_bitness != bitness)
				{
					report_option_error(diagnostics, DiagCode::ConflictingBitness,
						"conflicting target bitness options", i);
					valid = false;
				}
				selected_bitness = bitness;
				options.bitness = bitness;
			}
			else if (argument == "-o" || argument == "-map" || argument == "-I" || argument == "-D" || argument == "-f")
			{
				std::string_view value;
				if (!require_value(i, argument, value))
				{
					continue;
				}
				if (argument == "-o")
				{
					options.output_file = std::string(value);
				}
				else if (argument == "-map")
				{
					options.map_file = std::string(value);
				}
				else if (argument == "-f")
				{
					if (value == "bin") options.output_format = OutputFormat::FlatBinary;
					else if (value == "obj") options.output_format = OutputFormat::Object;
					else
					{
						report_option_error(diagnostics, DiagCode::InvalidOptionValue,
							"output format must be bin or obj", i);
						valid = false;
					}
				}
				else if (argument == "-I")
				{
					options.include_directories.emplace_back(value);
				}
				else
				{
					std::string name;
					std::string define_value;
					if (!parse_define(value, name, define_value))
					{
						report_option_error(diagnostics, DiagCode::InvalidOptionValue,
							"invalid -D definition", i);
						valid = false;
					}
					else
					{
						options.defines.insert_or_assign(std::move(name), std::move(define_value));
					}
				}
			}
			else if (argument.size() == 3 && argument.substr(0, 2) == "-W" &&
				argument[2] >= '0' && argument[2] <= '4')
			{
				options.warning_level = static_cast<std::uint8_t>(argument[2] - '0');
			}
			else if (argument == "-WX")
			{
				options.warnings_as_errors = true;
			}
			else if (argument.starts_with("-wd"))
			{
				DiagCode code{};
				if (!parse_warning_code(argument.substr(3), code))
				{
					report_option_error(diagnostics, DiagCode::InvalidOptionValue,
						"invalid warning code for -wd", i);
					valid = false;
				}
				else
				{
					options.disabled_warnings.push_back(code);
				}
			}
			else if (!argument.empty() && argument.front() == '-')
			{
				report_option_error(diagnostics, DiagCode::InvalidOption,
					"invalid option: " + std::string(argument), i);
				valid = false;
			}
			else
			{
				options.input_files.emplace_back(argument);
			}
		}

		if (!options.help_requested && options.input_files.empty())
		{
			report_option_error(diagnostics, DiagCode::MissingInput,
				"no input files specified", arguments.size());
			valid = false;
		}
		return valid && !diagnostics.has_errors();
	}

	void apply_diagnostic_options(const Options& options, DiagnosticEngine& diagnostics)
	{
		diagnostics.set_warning_level(options.warning_level);
		diagnostics.set_warnings_as_errors(options.warnings_as_errors);
		for (const auto code : options.disabled_warnings)
		{
			diagnostics.disable_warning(code);
		}
	}

	std::string usage_text()
	{
		return "Usage: Assembler [options] <input>...\n"
			"Assemble one or more MASM-compatible source files.\n\n"
			"Options:\n"
			"  -16, -32, -64       Select the target bitness (default: -32).\n"
			"  -f bin|obj          Select flat binary or relocatable object output (default: bin).\n"
			"                      Object output is OMF for -16 and COFF for -32/-64.\n"
			"  -o <file>           Write the assembled binary or object to <file> (required).\n"
			"  -map <file>         Write a section and public-symbol map to <file>.\n"
			"  -I <dir>            Add <dir> to the include-file search path; may be repeated.\n"
			"  -D <sym>[=val]      Define a preprocessor symbol (default value: 1); may be repeated.\n"
			"  -W0 through -W4     Set warning level (default: -W1; -W0 disables warnings).\n"
			"  -WX                 Treat warnings as errors.\n"
			"  -wd<num>            Disable warning A<num>, where <num> is in the range 4000-4999.\n"
			"  --help              Display this help text.\n\n"
			"Examples:\n"
			"  Assembler -32 -o program.bin source.asm\n"
			"  Assembler -64 -f obj -o module.obj -map module.map source.asm\n"
			"  Assembler -I include -D DEBUG=1 -W2 -o program.bin main.asm\n";
	}
}
