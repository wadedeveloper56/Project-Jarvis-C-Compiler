#pragma once

#include "CompilerOptions.h"
#include "DiagnosticEngine.h"
#include "Macro.h"
#include "SourceManager.h"

#include <filesystem>
#include <cstddef>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace compiler
{
	class Preprocessor
	{
	public:
		Preprocessor(SourceManager& sources, DiagnosticEngine& diagnostics, const CompilerOptions& options);

		[[nodiscard]] MappedSource preprocess(SourceFileId input);

	private:
		struct ConditionalFrame
		{
			bool parentActive{};
			bool branchTaken{};
			bool active{};
			bool sawElse{};
			SourceLocation location;
		};

		[[nodiscard]] MappedSource processFile(SourceFileId file, std::size_t depth);
		void definePredefinedMacros();
		void defineCommandLineMacros();
		void processDirective(std::string_view directive, std::string_view argument,
			SourceLocation location, SourceFileId file, std::size_t depth,
			std::vector<ConditionalFrame>& conditionals, MappedSource& output);
		void processConditional(std::string_view directive, std::string_view argument,
			SourceLocation location, std::vector<ConditionalFrame>& conditionals);
		[[nodiscard]] bool isActive(const std::vector<ConditionalFrame>& conditionals) const noexcept;
		[[nodiscard]] bool evaluateCondition(std::string_view expression, SourceLocation location);
		[[nodiscard]] MappedSource expandMacros(std::string_view text, std::span<const SourceLocation> origins,
			SourceLocation fallback, std::size_t depth, std::vector<std::string>& disabled);
		[[nodiscard]] std::string substituteMacro(const MacroDefinition& macro,
			const std::vector<std::string>& arguments, SourceLocation location);
		[[nodiscard]] std::optional<SourceFileId> resolveInclude(std::string_view argument,
			SourceFileId includingFile, SourceLocation location);
		void appendMapped(MappedSource& output, std::string_view text, SourceLocation location) const;
		void appendOriginal(MappedSource& output, std::string_view text,
			std::span<const SourceLocation> origins) const;
		[[nodiscard]] std::string stripComments(std::string_view text, bool& inBlockComment) const;

		SourceManager& sources_;
		DiagnosticEngine& diagnostics_;
		const CompilerOptions& options_;
		std::unordered_map<std::string, MacroDefinition> macros_;
		std::vector<std::string> activeIncludes_;
		bool commandLineMacrosDefined_{};
	};
}
