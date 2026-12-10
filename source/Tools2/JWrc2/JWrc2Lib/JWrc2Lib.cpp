
#include "pch.h"
#include "framework.h"
#include "JWrc2Lib.h"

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
		ParseResult result = parse_arguments(args);
		if (!result)
		{
			std::cerr << "jwrc2: " << result.error << '\n';
			return 2;
		}

		return 0;
	}
}
