#pragma once

#include <jwlink2/diag/DiagnosticEngine.h>
#include <jwlink2/ir/InputModule.h>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace jwlink2
{
	enum class OutputKind : std::uint8_t
	{
		Executable,
		Dll,
		Driver,
		FlatBinary,
	};

	enum class SubsystemMode : std::uint8_t
	{
		Gui,
		Console,
		Native,
		Dos,
	};

	enum class BinaryFormat : std::uint8_t
	{
		Flat16,
		Flat32,
		Flat64,
		DosMz,
		Ne,
		Pe32,
		Pe32Plus,
	};

	struct LinkOptions
	{
		std::optional<TargetMachine> machine;
		OutputKind output_kind = OutputKind::Executable;
		SubsystemMode subsystem = SubsystemMode::Console;
		std::optional<BinaryFormat> format;
		std::filesystem::path output_path;
		std::vector<std::filesystem::path> input_paths;
		std::vector<std::filesystem::path> library_paths;
		std::optional<std::filesystem::path> definition_file;
		std::optional<std::filesystem::path> import_library_path;
		std::optional<std::string> entry_symbol;
		std::optional<std::uint64_t> image_base;
		bool warnings_as_errors = false;
		bool driver_wdm = false;
		bool pad_bss = false;
		std::vector<DiagCode> suppressed_warnings;
	};

	struct LinkerContext
	{
		LinkOptions options;
		std::vector<InputModule> modules;
		std::vector<Archive> archives;
		DiagnosticEngine diagnostics;
	};
}
