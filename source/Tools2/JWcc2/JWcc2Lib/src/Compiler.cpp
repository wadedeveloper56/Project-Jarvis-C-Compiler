#include "jwcc2/Compiler.h"

#include "jwcc2/DiagnosticEngine.h"
#include "jwcc2/Lexer.h"
#include "jwcc2/Parser.h"
#include "jwcc2/Preprocessor.h"
#include "jwcc2/Semantic.h"
#include "jwcc2/SourceManager.h"
#include "jwcc2/Tac.h"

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
			const auto file = sources.loadFile(input);
			if (!file)
			{
				static_cast<void>(diagnostics.report(DiagId::InputFileNotFound, {}, input.generic_string()));
				continue;
			}

			Preprocessor preprocessor(sources, diagnostics, options);
			const auto preprocessed = preprocessor.preprocess(*file);
			Lexer lexer(preprocessed, diagnostics);
			const auto tokens = lexer.lex();
			Parser parser(tokens, diagnostics);
			auto unit = parser.parseTranslationUnit();
			if (!diagnostics.hasErrors())
			{
				const TargetInfo target(options.target);
				SemanticAnalyzer analyzer(target, diagnostics);
				if (analyzer.analyze(unit) && !diagnostics.hasErrors())
				{
					TacLowerer lowerer;
					const auto module = lowerer.lower(unit);
					if (!module.complete || std::any_of(module.functions.begin(), module.functions.end(),
						[](const TacFunction& function) { return !function.complete; }))
					{
						static_cast<void>(diagnostics.report(DiagId::IncompleteTacLowering, {}));
					}
				}
			}
		}

		if (!diagnostics.diagnostics().empty())
		{
			std::cerr << diagnostics.renderAll();
		}
		return diagnostics.hasErrors() ? 1 : 0;
	}
}
