#pragma once

#include "diagnostics.hpp"

#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace assemblerlib
{
	enum class OutputFormat : std::uint8_t
	{
	FlatBinary,
	Object
	};

	struct Options
	{
		std::uint8_t bitness{ 32 };
		OutputFormat output_format{ OutputFormat::FlatBinary };
		std::optional<std::string> output_file;
		std::optional<std::string> map_file;
		std::vector<std::string> include_directories;
		std::unordered_map<std::string, std::string> defines;
		std::vector<std::string> input_files;
		std::uint8_t warning_level{ 1 };
		bool warnings_as_errors{ false };
		std::vector<DiagCode> disabled_warnings;
		bool help_requested{ false };
	};

	bool parse_options(std::span<const std::string_view> arguments, Options& options,
		DiagnosticEngine& diagnostics);
	void apply_diagnostic_options(const Options& options, DiagnosticEngine& diagnostics);
	std::string usage_text();
}
