#include "jwcc2/Compiler.h"

#include "jwcc2/DiagnosticEngine.h"
#include "jwcc2/SourceManager.h"

#include <iostream>
#include <string_view>
#include <vector>

namespace jwcc2
{
	int runCompiler(const CompilerOptions& options)
	{
		SourceManager sources;
		DiagnosticEngine diagnostics(sources, options.maxErrors);
		std::vector<std::string_view> warningOptions;
		warningOptions.reserve(options.warningOptions.size());
		for (const auto& option : options.warningOptions)
		{
			warningOptions.push_back(option);
		}
		diagnostics.configureWarningOptions(warningOptions);

		if (!options.commandLineError.empty())
		{
			static_cast<void>(diagnostics.report(DiagId::InvalidCommandLine, {}, options.commandLineError));
		}
		if (options.inputs.empty() && options.commandLineError.empty())
		{
			static_cast<void>(diagnostics.report(DiagId::InvalidCommandLine, {}, "no input files"));
		}

		for (const auto& input : options.inputs)
		{
			if (diagnostics.shouldHalt())
			{
				break;
			}
			if (!sources.loadFile(input))
			{
				static_cast<void>(diagnostics.report(DiagId::InputFileNotFound, {}, input.generic_string()));
			}
		}

		if (!diagnostics.diagnostics().empty())
		{
			std::cerr << diagnostics.renderAll();
		}
		return diagnostics.hasErrors() ? 1 : 0;
	}
}
