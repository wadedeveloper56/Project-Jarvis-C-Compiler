#include "pch.h"
#include "driver.hpp"

#include "assembler.hpp"
#include "diagnostics.hpp"
#include "parser.hpp"
#include "options.hpp"
#include "preprocessor.hpp"
#include "omf_emitter.hpp"
#include "coff_emitter.hpp"
#include "map_emitter.hpp"

namespace assemblerlib
{
	int Driver::run(int argc, char* argv[])
	{
		std::cout << "Assembler -- MASM Assembler (x86/x64) v1.00.00 (C) Copyright 2025-2026 Christopher D. Wade.\n";

		if (argc < 0 || (argc > 0 && argv == nullptr))
		{
			return 1;
		}

		std::vector<std::string_view> arguments;
		arguments.reserve(argc > 1 ? static_cast<std::size_t>(argc - 1) : 0);
		for (int i = 1; i < argc; ++i)
		{
			arguments.emplace_back(argv[i] == nullptr ? "" : argv[i]);
		}
		if (arguments.empty())
		{
			std::cout << usage_text();
			return 1;
		}

		Options options;
		DiagnosticEngine diagnostics;
		const bool valid = parse_options(arguments, options, diagnostics);
		apply_diagnostic_options(options, diagnostics);

		if (options.help_requested && !diagnostics.has_errors())
		{
			std::cout << usage_text();
			return 0;
		}
		if (valid && !options.output_file)
			diagnostics.report(DiagCode::InvalidOptionValue, Severity::Error,
				"-o <file> is required for output");
		if (valid && !diagnostics.has_errors())
		{
			std::vector<std::string> input_sources;
			std::vector<PreprocessorInput> preprocessor_inputs;
			input_sources.reserve(options.input_files.size());
			preprocessor_inputs.reserve(options.input_files.size());
			for (const auto& file_name : options.input_files)
			{
				std::ifstream input(file_name, std::ios::binary);
				if (!input)
				{
					SourceLocation location;
					location.file = file_name;
					diagnostics.report(DiagCode::FileReadFailure, Severity::Error,
						"unable to open input file", std::move(location));
					break;
				}
				input_sources.emplace_back(std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>());
				if (input.bad())
				{
					SourceLocation location;
					location.file = file_name;
					diagnostics.report(DiagCode::FileReadFailure, Severity::Error,
						"failed while reading input file", std::move(location));
					break;
				}
				preprocessor_inputs.push_back({ input_sources.back(), file_name });
			}

			if (!diagnostics.has_errors())
			{
				PreprocessorOptions preprocessor_options;
				for (const auto& directory : options.include_directories)
					preprocessor_options.include_directories.emplace_back(directory);
				preprocessor_options.predefined_symbols = options.defines;
				Preprocessor preprocessor(std::move(preprocessor_options), diagnostics);
				const auto preprocessed = preprocessor.process(preprocessor_inputs);
				Parser parser({ options.bitness }, diagnostics);
				const auto parsed = parser.parse(preprocessed);
				if (!diagnostics.has_errors())
				{
					Assembler assembler({ options.bitness, options.output_format == OutputFormat::FlatBinary,
						options.output_format == OutputFormat::Object }, diagnostics);
					const auto assembled = assembler.assemble(parsed);
					if (!diagnostics.has_errors())
					{
						std::vector<std::uint8_t> output_bytes;
						std::string map_text;
						if (options.output_format == OutputFormat::Object)
						{
							const auto emitted = options.bitness == 16 ?
								emit_omf(assembled, output_bytes, diagnostics) :
								emit_coff(assembled, output_bytes, diagnostics);
							if (!emitted)
								output_bytes.clear();
							if (options.map_file && !diagnostics.has_errors() && !emit_map(assembled,
								std::filesystem::path(options.input_files.front()).filename().string(), map_text, diagnostics))
								output_bytes.clear();
						}
						else
						{
							output_bytes = assembled.bytes;
							if (options.map_file && !emit_map(assembled,
								std::filesystem::path(options.input_files.front()).filename().string(), map_text, diagnostics))
								output_bytes.clear();
						}
						if (diagnostics.has_errors())
							goto report_diagnostics;
						if (options.map_file)
						{
							std::ofstream map_output(*options.map_file, std::ios::binary | std::ios::trunc);
							if (!map_output)
								diagnostics.report(DiagCode::FileWriteFailure, Severity::Error,
									"unable to open map file " + *options.map_file);
							else
							{
								map_output.write(map_text.data(), static_cast<std::streamsize>(map_text.size()));
								if (!map_output)
									diagnostics.report(DiagCode::FileWriteFailure, Severity::Error,
										"failed while writing map file " + *options.map_file);
							}
						}
						if (diagnostics.has_errors())
							goto report_diagnostics;
						std::ofstream output(*options.output_file, std::ios::binary | std::ios::trunc);
						if (!output)
							diagnostics.report(DiagCode::FileWriteFailure, Severity::Error,
								"unable to open output file " + *options.output_file);
						else
						{
							if (!output_bytes.empty())
								output.write(reinterpret_cast<const char*>(output_bytes.data()),
									static_cast<std::streamsize>(output_bytes.size()));
							if (!output)
								diagnostics.report(DiagCode::FileWriteFailure, Severity::Error,
									"failed while writing output file " + *options.output_file);
						}
					}
				}
			}
		}

	report_diagnostics:
		for (const auto& diagnostic : diagnostics.diagnostics())
		{
			std::cerr << format_diagnostic(diagnostic) << '\n';
		}
		return valid && !diagnostics.has_errors() ? 0 : 1;
	}
}
