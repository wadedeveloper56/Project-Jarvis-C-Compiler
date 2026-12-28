#pragma once

#include "ResourceModel.h"

#include <filesystem>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace jwrc2
{
	struct PreprocessorOptions
	{
		std::vector<std::filesystem::path> include_paths;
		std::unordered_map<std::string, std::string> definitions;
	};

	[[nodiscard]] PreprocessOutput preprocess_source(
		std::string_view source,
		const std::filesystem::path& source_path,
		const PreprocessorOptions& options = {});

	[[nodiscard]] PreprocessOutput preprocess_file(
		const std::filesystem::path& source_path,
		const PreprocessorOptions& options = {});
}
