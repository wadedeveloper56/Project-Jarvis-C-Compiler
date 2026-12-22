#pragma once

#include "diagnostics.hpp"

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace assemblerlib
{
	enum class TokenKind : std::uint8_t
	{
		Identifier,
		Number,
		String,
		Comma,
		Colon,
		DoubleColon,
		OpenBracket,
		CloseBracket,
		OpenParen,
		CloseParen,
		Plus,
		Minus,
		Star,
		Slash,
		Equal,
		Less,
		Greater,
		Ampersand,
		Pipe,
		Caret,
		Tilde,
		Percent,
		Newline,
		EndOfFile,
		Unknown
	};

	struct Token
	{
		TokenKind kind{ TokenKind::Unknown };
		std::string text;
		std::string canonical;
		SourceLocation location;
	};

	struct LexerOptions
	{
		std::string file_name;
	};

	class Lexer
	{
	public:
		Lexer(std::string_view source, LexerOptions options, DiagnosticEngine& diagnostics);
		std::vector<Token> tokenize();

	private:
		std::string_view source_;
		LexerOptions options_;
		DiagnosticEngine& diagnostics_;
	};

	std::string uppercase_identifier(std::string_view text);
}
