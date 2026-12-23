#pragma once

#include "Diagnostic.h"

#include <format>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace compiler
{
	class DiagnosticEngine
	{
	public:
		explicit DiagnosticEngine(const SourceManager& sources, std::size_t maxErrors = 20);

		void configureWarningOptions(std::span<const std::string_view> options);

		template <typename... Args>
		[[nodiscard]] bool report(DiagId id, SourceLocation location, Args&&... args)
		{
			const auto& descriptor = descriptorFor(id);
			auto message = std::vformat(descriptor.messageFormat, std::make_format_args(args...));
			return reportFormatted(id, location, std::move(message));
		}

		[[nodiscard]] std::span<const Diagnostic> diagnostics() const noexcept;
		[[nodiscard]] std::size_t errorCount() const noexcept;
		[[nodiscard]] bool hasErrors() const noexcept;
		[[nodiscard]] bool hasFatalError() const noexcept;
		[[nodiscard]] bool shouldHalt() const noexcept;
		[[nodiscard]] std::string render(const Diagnostic& diagnostic) const;
		[[nodiscard]] std::string renderAll() const;

	private:
		[[nodiscard]] bool reportFormatted(DiagId id, SourceLocation location, std::string message);
		[[nodiscard]] bool isSuppressed(DiagId id) const noexcept;

		const SourceManager& sources_;
		std::vector<Diagnostic> diagnostics_;
		std::vector<DiagId> suppressedWarnings_;
		std::size_t maxErrors_;
		std::size_t errorCount_{};
		bool warningsAsErrors_{};
		bool fatalError_{};
	};
}
