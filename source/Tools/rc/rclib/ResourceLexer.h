#pragma once

#include "ResourceModel.h"

#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace jwrc2
{
	enum class TokenKind
	{
		identifier,
		number,
		string_literal,
		character_literal,
		punctuation,
		newline,
		end
	};

	struct Token
	{
		TokenKind kind = TokenKind::end;
		std::string text;
		SourceLocation location;
		bool wide = false;
	};

	struct LexOutput
	{
		std::vector<Token> tokens;
		std::vector<Diagnostic> diagnostics;

		[[nodiscard]] bool succeeded() const noexcept
		{
			return diagnostics.empty();
		}
	};

	[[nodiscard]] LexOutput lex_source(
		std::string_view source,
		const std::filesystem::path& source_path = {},
		std::span<const SourceLocation> line_locations = {});
}
