
#include "pch.h"
#include "framework.h"
#include "JWrc2Lib.h"
#include "Preprocessor.h"
#include "ResourceLexer.h"
#include "ResourceParser.h"
#include "ResourceWriter.h"
#include "ResourceBinder.h"

namespace jwrc2
{
	namespace
	{
		bool equals_ignore_case(std::string_view left, std::string_view right)
		{
			if (left.size() != right.size())
			{
				return false;
			}

			for (std::size_t index = 0; index < left.size(); ++index)
			{
				const auto left_char = static_cast<unsigned char>(left[index]);
				const auto right_char = static_cast<unsigned char>(right[index]);
				if (std::tolower(left_char) != std::tolower(right_char))
				{
					return false;
				}

			}

			return true;
		}

		bool starts_with_ignore_case(std::string_view value, std::string_view prefix)
		{
			return value.size() >= prefix.size() &&
				equals_ignore_case(value.substr(0, prefix.size()), prefix);
		}

		bool is_identifier(std::string_view value)
		{
			if (value.empty())
			{
				return false;
			}

			const auto is_start = [](unsigned char character)
			{
				return std::isalpha(character) != 0 || character == '_';
			};
			const auto is_continue = [&is_start](unsigned char character)
			{
				return is_start(character) || std::isdigit(character) != 0;
			};

			if (!is_start(static_cast<unsigned char>(value.front())))
			{
				return false;
			}

			return std::all_of(value.begin() + 1, value.end(), [&is_continue](char character)
			{
				return is_continue(static_cast<unsigned char>(character));
			});
		}

		bool read_option_value(
			std::span<const std::string_view> args,
			std::size_t& index,
			std::string_view inline_value,
			bool has_inline_value,
			std::string_view option_name,
			std::string& value,
			std::string& error)
		{
			if (has_inline_value)
			{
				value.assign(inline_value);
			}
			else if (index + 1 < args.size())
			{
				value.assign(args[++index]);
			}
			else
			{
				error = std::string(option_name) + " requires a value";
				return false;
			}

			if (value.empty())
			{
				error = std::string(option_name) + " requires a non-empty value";
				return false;
			}

			return true;
		}

		bool parse_target(std::string_view value, Target& target)
		{
			if (equals_ignore_case(value, "ne"))
			{
				target = Target::ne;
				return true;
			}
			if (equals_ignore_case(value, "pe32"))
			{
				target = Target::pe32;
				return true;
			}
			if (equals_ignore_case(value, "pe64"))
			{
				target = Target::pe64;
				return true;
			}
			return false;
		}

		void write_usage(std::ostream& output)
		{
			output <<
				"Usage: jwrc2 [options] <input.rc>\n"
				"Compile a Windows resource script to a .res file, or bind its resources into an executable.\n\n"
				"Required option:\n"
				"  --target <ne|pe32|pe64>  Select the output resource format: 16-bit NE, 32-bit PE, or 64-bit PE.\n\n"
				"Options:\n"
				"  /fo <file>               Set the output file. Without this option, the input name is used with a .res extension.\n"
				"                           With --bind, this is the bound executable output path; the .res intermediate is still\n"
				"                           written beside the input .rc file. Specify /fo when using --bind.\n"
				"  /i <directory>           Add a directory to search for included files. May be specified more than once.\n"
				"  /d <name>[=<value>]      Define a preprocessor symbol; the value defaults to 1.\n"
				"  /r                       Accept the resource-only compatibility switch; it currently has no additional effect.\n"
				"  /v                       Accept the verbose compatibility switch; it currently has no additional effect.\n"
				"  --bind <executable>      Bind compiled resources into the specified NE, PE32, or PE32+ executable.\n"
				"  /?, -h, --help           Display this help.\n\n"
				"Option values may be separated by a space or attached with '=' or ':' (for example, /fo:output.res, /i=include).\n"
				"Examples:\n"
				"  jwrc2 --target pe32 app.rc\n"
				"  jwrc2 --target pe64 --bind app.exe /fo app-with-resources.exe app.rc\n";
		}
	}

	ParseResult parse_arguments(std::span<const std::string_view> args)
	{
		CommandLineOptions options;
		std::string error;
		bool has_target = false;
		bool has_output = false;
		bool has_bind_target = false;

		for (std::size_t index = 0; index < args.size(); ++index)
		{
			const std::string_view argument = args[index];

			if (equals_ignore_case(argument, "/r"))
			{
				options.resource_only = true;
				continue;
			}
			if (equals_ignore_case(argument, "/v"))
			{
				options.verbose = true;
				continue;
			}

			if (starts_with_ignore_case(argument, "/fo"))
			{
				if (has_output)
				{
					return { std::nullopt, "/fo may only be specified once" };
				}

				std::string value;
				std::string_view inline_value = argument.substr(3);
				if (!inline_value.empty() && (inline_value.front() == '=' || inline_value.front() == ':'))
				{
					inline_value.remove_prefix(1);
				}
				if (!read_option_value(args, index, inline_value, argument.size() > 3, "/fo", value, error))
				{
					return { std::nullopt, std::move(error) };
				}
				options.output_file = std::move(value);
				has_output = true;
				continue;
			}

			if (starts_with_ignore_case(argument, "/i"))
			{
				std::string value;
				std::string_view inline_value = argument.substr(2);
				if (!inline_value.empty() && (inline_value.front() == '=' || inline_value.front() == ':'))
				{
					inline_value.remove_prefix(1);
				}
				if (!read_option_value(args, index, inline_value, argument.size() > 2, "/i", value, error))
				{
					return { std::nullopt, std::move(error) };
				}
				options.include_paths.push_back(std::move(value));
				continue;
			}

			if (starts_with_ignore_case(argument, "/d"))
			{
				std::string definition;
				std::string_view inline_value = argument.substr(2);
				if (!inline_value.empty() && (inline_value.front() == '=' || inline_value.front() == ':'))
				{
					inline_value.remove_prefix(1);
				}
				if (!read_option_value(args, index, inline_value, argument.size() > 2, "/d", definition, error))
				{
					return { std::nullopt, std::move(error) };
				}

				const std::size_t separator = definition.find('=');
				const std::string_view name(definition.data(), separator == std::string::npos ? definition.size() : separator);
				if (!is_identifier(name))
				{
					return { std::nullopt, "/d requires a valid identifier" };
				}
				const std::string value = separator == std::string::npos ? "1" : definition.substr(separator + 1);
				options.definitions[std::string(name)] = value;
				continue;
			}

			if (equals_ignore_case(argument, "--target") || starts_with_ignore_case(argument, "--target="))
			{
				if (has_target)
				{
					return { std::nullopt, "--target may only be specified once" };
				}

				std::string value;
				const bool has_inline_value = argument.size() > 8;
				const std::string_view inline_value = has_inline_value ? argument.substr(9) : std::string_view{};
				if (!read_option_value(args, index, inline_value, has_inline_value, "--target", value, error))
				{
					return { std::nullopt, std::move(error) };
				}
				Target target{};
				if (!parse_target(value, target))
				{
					return { std::nullopt, "--target must be ne, pe32, or pe64" };
				}
				options.target = target;
				has_target = true;
				continue;
			}

			if (equals_ignore_case(argument, "--bind") || starts_with_ignore_case(argument, "--bind="))
			{
				if (has_bind_target)
				{
					return { std::nullopt, "--bind may only be specified once" };
				}

				std::string value;
				const bool has_inline_value = argument.size() > 6;
				const std::string_view inline_value = has_inline_value ? argument.substr(7) : std::string_view{};
				if (!read_option_value(args, index, inline_value, has_inline_value, "--bind", value, error))
				{
					return { std::nullopt, std::move(error) };
				}
				options.bind_target = std::move(value);
				has_bind_target = true;
				continue;
			}

			if (!argument.empty() && (argument.front() == '/' || argument.front() == '-'))
			{
				return { std::nullopt, "unknown option: " + std::string(argument) };
			}

			if (!options.input_file.empty())
			{
				return { std::nullopt, "only one input .rc file may be specified" };
			}
			options.input_file.assign(argument);
		}

		if (options.input_file.empty())
		{
			return { std::nullopt, "an input .rc file is required" };
		}
		if (!has_target)
		{
			return { std::nullopt, "--target is required (ne, pe32, or pe64)" };
		}
		if (!has_output)
		{
			std::filesystem::path output_path(options.input_file);
			output_path.replace_extension(".res");
			options.output_file = output_path.string();
		}

		return { std::move(options), {} };
	}

	int run(std::span<const std::string_view> args)
	{
		std::cout << "JWrc2 -- Resource Compiler (x86/x64) v1.00.00 (C) Copyright 2025-2026 Christopher D. Wade.\n";

		if (args.empty() || (args.size() == 1 &&
			(equals_ignore_case(args.front(), "/?") || equals_ignore_case(args.front(), "-h") ||
				equals_ignore_case(args.front(), "--help"))))
		{
			write_usage(std::cout);
			return 0;
		}

		ParseResult result = parse_arguments(args);
		if (!result)
		{
			std::cerr << "jwrc2: " << result.error << '\n';
			return 2;
		}

		PreprocessorOptions preprocessor_options;
		for (const std::string& path : result.options->include_paths)
		{
			preprocessor_options.include_paths.emplace_back(path);
		}
		preprocessor_options.definitions = result.options->definitions;
		const std::filesystem::path input_path(result.options->input_file);
		const PreprocessOutput preprocessed = preprocess_file(input_path, preprocessor_options);
		for (const Diagnostic& diagnostic : preprocessed.diagnostics)
		{
			std::cerr << diagnostic.location.file.string() << ':' << diagnostic.location.line << ':'
				<< diagnostic.location.column << ": error: " << diagnostic.message << '\n';
		}
		if (!preprocessed.succeeded()) return 1;

		const LexOutput lexed = lex_source(preprocessed.text, input_path, preprocessed.line_locations);
		for (const Diagnostic& diagnostic : lexed.diagnostics)
		{
			std::cerr << diagnostic.location.file.string() << ':' << diagnostic.location.line << ':'
				<< diagnostic.location.column << ": error: " << diagnostic.message << '\n';
		}
		if (!lexed.succeeded()) return 1;

		const ResourceParseOutput parsed = parse_resource_script(lexed.tokens);
		for (const Diagnostic& diagnostic : parsed.diagnostics)
		{
			std::cerr << diagnostic.location.file.string() << ':' << diagnostic.location.line << ':'
				<< diagnostic.location.column << ": error: " << diagnostic.message << '\n';
		}
		if (!parsed.succeeded()) return 1;

		const ResourceWriteOutput written = write_resource_file(parsed.document, *result.options->target, input_path);
		for (const Diagnostic& diagnostic : written.diagnostics)
		{
			std::cerr << diagnostic.location.file.string() << ':' << diagnostic.location.line << ':'
				<< diagnostic.location.column << ": error: " << diagnostic.message << '\n';
		}
		if (!written.succeeded()) return 1;

		const auto write_file = [](const std::filesystem::path& path, std::span<const std::uint8_t> bytes)
		{
			std::ofstream output(path, std::ios::binary | std::ios::trunc);
			if (!output) return false;
			output.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
			return static_cast<bool>(output);
		};

		std::filesystem::path resource_output_path(*result.options->output_file);
		std::filesystem::path bound_output_path;
		if (result.options->bind_target)
		{
			bound_output_path = resource_output_path;
			resource_output_path = input_path;
			resource_output_path.replace_extension(".res");
			if (resource_output_path.lexically_normal() == bound_output_path.lexically_normal())
			{
				std::cerr << "jwrc2: resource intermediate and bound executable output paths must differ\n";
				return 1;
			}
		}
		if (!write_file(resource_output_path, written.bytes))
		{
			std::cerr << "jwrc2: cannot write resource output file: " << resource_output_path.string() << '\n';
			return 1;
		}
		if (!result.options->bind_target) return 0;

		std::ifstream target_input(*result.options->bind_target, std::ios::binary);
		if (!target_input)
		{
			std::cerr << "jwrc2: cannot open bind target: " << *result.options->bind_target << '\n';
			return 1;
		}
		const std::vector<char> target_file_bytes{
			std::istreambuf_iterator<char>(target_input), std::istreambuf_iterator<char>() };
		const std::vector<std::uint8_t> target_bytes(target_file_bytes.begin(), target_file_bytes.end());
		const ResourceBindOutput bound = bind_resources(*result.options->target, target_bytes, written.bytes);
		if (!bound.succeeded())
		{
			std::cerr << "jwrc2: bind failed: " << bound.error << '\n';
			return 1;
		}
		if (!write_file(bound_output_path, bound.bytes))
		{
			std::cerr << "jwrc2: cannot write bound executable output file: " << bound_output_path.string() << '\n';
			return 1;
		}
		return 0;
	}
}
