#pragma once

#include <filesystem>
#include <cstddef>
#include <string>
#include <vector>

namespace compiler
{
	enum class TargetArch
	{
		Masm16,
		Masm32,
		Masm64
	};

	struct CompilerOptions
	{
		TargetArch target{ TargetArch::Masm64 };
		std::vector<std::filesystem::path> inputs;
		std::filesystem::path output;
		std::vector<std::filesystem::path> includePaths;
		std::vector<std::string> defines;
		std::vector<std::string> warningOptions;
		std::string commandLineError;
		std::size_t maxErrors{ 20 };
	};
}
