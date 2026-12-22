#include "compiler/Compiler.h"

#include "compiler/DiagnosticEngine.h"
#include "compiler/Lexer.h"
#include "compiler/MasmEmitter.h"
#include "compiler/Parser.h"
#include "compiler/Preprocessor.h"
#include "compiler/Semantic.h"
#include "compiler/SourceManager.h"
#include "compiler/Tac.h"

#include <algorithm>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string_view>
#include <vector>

namespace compiler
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

		TacModule combinedModule;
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
					combinedModule.complete = combinedModule.complete && module.complete;
					combinedModule.globals.insert(combinedModule.globals.end(),
						std::make_move_iterator(module.globals.begin()), std::make_move_iterator(module.globals.end()));
					combinedModule.functions.insert(combinedModule.functions.end(),
						std::make_move_iterator(module.functions.begin()), std::make_move_iterator(module.functions.end()));
				}
			}
		}

		if (!diagnostics.hasErrors() && (!combinedModule.functions.empty() || !combinedModule.globals.empty()))
		{
			auto emitter = createMasmEmitter(options.target);
			std::string assembly;
			std::string error;
			if (emitter == nullptr || !emitter->emit(combinedModule, assembly, error))
			{
				static_cast<void>(diagnostics.report(DiagId::UnsupportedMasmCodeGeneration, {}, error));
			}
			else if (options.output.empty())
			{
				std::cout << assembly;
			}
			else
			{
				std::ofstream output(options.output, std::ios::binary | std::ios::trunc);
				if (!output || !(output << assembly))
				{
					static_cast<void>(diagnostics.report(DiagId::OutputFileWriteFailure, {}, options.output.generic_string()));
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
