#pragma once

#include <jwlink2/diag/Diagnostic.h>
#include <cstddef>
#include <span>
#include <unordered_set>
#include <vector>

namespace jwlink2
{
	class DiagnosticEngine
	{
	public:
		void set_warnings_as_errors(bool enabled) noexcept;
		[[nodiscard]] bool warnings_as_errors() const noexcept;
		void suppress_warning(DiagCode code);
		void clear_suppressed_warnings() noexcept;
		void report(Diagnostic diagnostic);

		[[nodiscard]] std::span<const Diagnostic> records() const noexcept;
		[[nodiscard]] std::size_t error_count() const noexcept;
		[[nodiscard]] std::size_t warning_count() const noexcept;
		[[nodiscard]] bool has_fatal() const noexcept;
		[[nodiscard]] bool has_errors() const noexcept;
		void clear() noexcept;

	private:
		std::vector<Diagnostic> records_;
		std::unordered_set<DiagCode> suppressed_warnings_;
		std::size_t error_count_ = 0;
		std::size_t warning_count_ = 0;
		bool warnings_as_errors_ = false;
		bool has_fatal_ = false;
	};
}
