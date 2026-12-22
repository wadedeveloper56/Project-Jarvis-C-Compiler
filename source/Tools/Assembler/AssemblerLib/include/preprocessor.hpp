#pragma once

#include "diagnostics.hpp"

#include <filesystem>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace assemblerlib
{
	struct PreprocessorOptions
	{
		std::vector<std::filesystem::path> include_directories;
		std::unordered_map<std::string, std::string> predefined_symbols;
		std::uint32_t maximum_expansion_depth{ 64 };
	};

	struct PreprocessorInput
	{
		std::string_view source;
		std::string file_name;
	};

	struct PreprocessedSource
	{
		std::string text;
		std::vector<SourceLocation> line_locations;
	};

	class Preprocessor
	{
	public:
		Preprocessor(PreprocessorOptions options, DiagnosticEngine& diagnostics);
		PreprocessedSource process(std::string_view source, std::string file_name = {});
		PreprocessedSource process(std::span<const PreprocessorInput> inputs);

	private:
		PreprocessorOptions options_;
		DiagnosticEngine& diagnostics_;
	};
}
