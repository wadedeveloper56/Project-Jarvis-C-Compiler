#pragma once

#include "DiagnosticEngine.h"
#include "Token.h"

#include <vector>

namespace compiler
{
	class Lexer
	{
	public:
		Lexer(const MappedSource& source, DiagnosticEngine& diagnostics);

		[[nodiscard]] std::vector<Token> lex();

	private:
		void skipTrivia();
		[[nodiscard]] Token lexIdentifierOrKeyword();
		[[nodiscard]] Token lexNumber();
		[[nodiscard]] Token lexQuotedLiteral(std::size_t prefixLength, char quote);
		[[nodiscard]] Token lexPunctuator();
		[[nodiscard]] bool isIdentifierStart(char value) const noexcept;
		[[nodiscard]] bool isIdentifierContinue(char value) const noexcept;
		[[nodiscard]] bool hasPrefix(char prefix, char quote) const noexcept;

		const MappedSource& source_;
		DiagnosticEngine& diagnostics_;
		std::size_t offset_{};
	};
}
