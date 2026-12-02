#include "pch.h"
#include "lexer.hpp"

#include <cctype>
#include <utility>

namespace jwasm2lib
{
	namespace
	{
		bool is_identifier_start(unsigned char character) noexcept
		{
			return std::isalpha(character) != 0 || character == '_' || character == '@' ||
				character == '$' || character == '?' || character == '.';
		}

		bool is_identifier_continue(unsigned char character) noexcept
		{
			return std::isalnum(character) != 0 || character == '_' || character == '@' ||
				character == '$' || character == '?' || character == '.';
		}
	}

	std::string uppercase_identifier(std::string_view text)
	{
		std::string result;
		result.reserve(text.size());
		for (const unsigned char character : text)
			result.push_back(static_cast<char>(std::toupper(character)));
		return result;
	}

	Lexer::Lexer(std::string_view source, LexerOptions options, DiagnosticEngine& diagnostics)
		: source_(source), options_(std::move(options)), diagnostics_(diagnostics)
	{
	}

	std::vector<Token> Lexer::tokenize()
	{
		std::vector<Token> tokens;
		std::size_t offset = 0;
		std::uint32_t line = 1;
		std::uint32_t column = 1;

		auto location = [&]()
		{
			return SourceLocation{ options_.file_name, line, column, {} };
		};
		auto advance = [&](char character)
		{
			++offset;
			if (character == '\n')
			{
				++line;
				column = 1;
			}
			else
				++column;
		};
		auto emit = [&](TokenKind kind, std::size_t begin, SourceLocation start)
		{
			std::string text(source_.substr(begin, offset - begin));
			const auto canonical = kind == TokenKind::Identifier ? uppercase_identifier(text) : text;
			tokens.push_back(Token{ kind, std::move(text), canonical, std::move(start) });
		};

		while (offset < source_.size())
		{
			const auto character = static_cast<unsigned char>(source_[offset]);
			if (character == ' ' || character == '\t' || character == '\v' || character == '\f')
			{
				advance(static_cast<char>(character));
				continue;
			}
			if (character == '\r' || character == '\n')
			{
				const auto start = location();
				const auto begin = offset;
				if (character == '\r')
				{
					advance('\r');
					if (offset < source_.size() && source_[offset] == '\n')
						++offset;
					++line;
					column = 1;
				}
				else
					advance('\n');
				emit(TokenKind::Newline, begin, start);
				continue;
			}
			if (character == ';')
			{
				while (offset < source_.size() && source_[offset] != '\r' && source_[offset] != '\n')
					advance(source_[offset]);
				continue;
			}

			const auto start = location();
			const auto begin = offset;
			if (character == '\'' || character == '"')
			{
				const auto quote = static_cast<char>(character);
				advance(quote);
				bool terminated = false;
				while (offset < source_.size())
				{
					const char current = source_[offset];
					if (current == '\r' || current == '\n')
						break;
					advance(current);
					if (current == quote)
					{
						if (offset < source_.size() && source_[offset] == quote)
							advance(source_[offset]);
						else
						{
							terminated = true;
							break;
						}
					}
				}
				emit(TokenKind::String, begin, start);
				if (!terminated)
					diagnostics_.report(DiagCode::UnterminatedConstruct, Severity::Error,
						"unterminated string literal", start);
				continue;
			}

			if (std::isdigit(character) != 0)
			{
				while (offset < source_.size() &&
					std::isalnum(static_cast<unsigned char>(source_[offset])) != 0)
					advance(source_[offset]);
				emit(TokenKind::Number, begin, start);
				continue;
			}
			if (is_identifier_start(character))
			{
				advance(static_cast<char>(character));
				while (offset < source_.size() &&
					is_identifier_continue(static_cast<unsigned char>(source_[offset])))
					advance(source_[offset]);
				emit(TokenKind::Identifier, begin, start);
				continue;
			}

			advance(static_cast<char>(character));
			TokenKind kind = TokenKind::Unknown;
			switch (character)
			{
			case ',': kind = TokenKind::Comma; break;
			case ':':
				if (offset < source_.size() && source_[offset] == ':')
				{
					advance(source_[offset]);
					kind = TokenKind::DoubleColon;
				}
				else kind = TokenKind::Colon;
				break;
			case '[': kind = TokenKind::OpenBracket; break;
			case ']': kind = TokenKind::CloseBracket; break;
			case '(': kind = TokenKind::OpenParen; break;
			case ')': kind = TokenKind::CloseParen; break;
			case '+': kind = TokenKind::Plus; break;
			case '-': kind = TokenKind::Minus; break;
			case '*': kind = TokenKind::Star; break;
			case '/': kind = TokenKind::Slash; break;
			case '=': kind = TokenKind::Equal; break;
			case '<': kind = TokenKind::Less; break;
			case '>': kind = TokenKind::Greater; break;
			case '&': kind = TokenKind::Ampersand; break;
			case '|': kind = TokenKind::Pipe; break;
			case '^': kind = TokenKind::Caret; break;
			case '~': kind = TokenKind::Tilde; break;
			case '%': kind = TokenKind::Percent; break;
			default:
				diagnostics_.report(DiagCode::UnexpectedToken, Severity::Error,
					"unrecognized character", start);
				break;
			}
			emit(kind, begin, start);
		}

		tokens.push_back(Token{ TokenKind::EndOfFile, {}, {},
			SourceLocation{ options_.file_name, line, column, {} } });
		return tokens;
	}
}
