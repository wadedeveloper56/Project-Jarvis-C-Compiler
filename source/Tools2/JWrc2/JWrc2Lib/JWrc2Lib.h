#pragma once

#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace jwrc2
{
	enum class Target
	{
		ne,
		pe32,
		pe64
	};

	struct CommandLineOptions
	{
		std::string input_file;
		std::optional<std::string> output_file;
		std::vector<std::string> include_paths;
		std::unordered_map<std::string, std::string> definitions;
		bool resource_only = false;
		bool verbose = false;
		std::optional<Target> target;
		std::optional<std::string> bind_target;
	};

	struct ParseResult
	{
		std::optional<CommandLineOptions> options;
		std::string error;

		explicit operator bool() const noexcept
		{
			return options.has_value();
		}
	};

	[[nodiscard]] ParseResult parse_arguments(std::span<const std::string_view> args);
	[[nodiscard]] int run(std::span<const std::string_view> args);
}