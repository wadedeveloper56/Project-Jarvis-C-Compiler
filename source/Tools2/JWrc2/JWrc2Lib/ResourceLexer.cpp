#include "pch.h"
#include "ResourceLexer.h"

namespace jwrc2
{
	namespace
	{
		bool is_identifier_start(unsigned char character)
		{
			return std::isalpha(character) != 0 || character == '_';
		}

		bool is_identifier_continue(unsigned char character)
		{
			return is_identifier_start(character) || std::isdigit(character) != 0;
		}

		bool is_number_continue(unsigned char character)
		{
			return std::isalnum(character) != 0 || character == '_';
		}

		bool is_two_character_punctuation(std::string_view text)
		{
			constexpr std::array<std::string_view, 12> operators{
				"<<", ">>", "<=", ">=", "==", "!=", "&&", "||", "++", "--", "->", "::"
			};
			return std::find(operators.begin(), operators.end(), text) != operators.end();
		}
	}

	LexOutput lex_source(
		std::string_view source,
		const std::filesystem::path& source_path,
		std::span<const SourceLocation> line_locations)
	{
		LexOutput result;
		std::size_t offset = 0;
		std::size_t line = 1;
		std::size_t column = 1;

		const auto location = [&]()
		{
			if (line <= line_locations.size())
			{
				SourceLocation mapped = line_locations[line - 1];
				mapped.column += column - 1;
				return mapped;
			}
			return SourceLocation{ source_path, line, column };
		};

		const auto advance = [&](char character)
		{
			++offset;
			if (character == '\n')
			{
				++line;
				column = 1;
			}
			else
			{
				++column;
			}
		};

		while (offset < source.size())
		{
			const unsigned char character = static_cast<unsigned char>(source[offset]);
			if (character == '\r' || character == '\n')
			{
				const SourceLocation token_location = location();
				if (character == '\r')
				{
					++offset;
					if (offset < source.size() && source[offset] == '\n')
					{
						++offset;
					}
					++line;
					column = 1;
				}
				else
				{
					advance(static_cast<char>(character));
				}
				result.tokens.push_back({ TokenKind::newline, "\\n", token_location, false });
				continue;
			}
			if (std::isspace(character) != 0)
			{
				advance(static_cast<char>(character));
				continue;
			}

			const SourceLocation token_location = location();
			const std::size_t start = offset;
			bool wide = false;
			char quote = '\0';
			if (character == 'L' && offset + 1 < source.size() && (source[offset + 1] == '"' || source[offset + 1] == '\''))
			{
				wide = true;
				quote = source[offset + 1];
				advance('L');
				advance(quote);
			}
			else if (character == '"' || character == '\'')
			{
				quote = static_cast<char>(character);
				advance(quote);
			}

			if (quote != '\0')
			{
				const std::size_t value_start = offset;
				bool escaped = false;
				bool terminated = false;
				while (offset < source.size())
				{
					const char current = source[offset];
					if (escaped)
					{
						escaped = false;
						advance(current);
					}
					else if (current == '\\')
					{
						escaped = true;
						advance(current);
					}
					else if (current == quote)
					{
						const std::string value(source.substr(value_start, offset - value_start));
						advance(current);
						result.tokens.push_back({ quote == '"' ? TokenKind::string_literal : TokenKind::character_literal,
							value, token_location, wide });
						terminated = true;
						break;
					}
					else if (current == '\n' || current == '\r')
					{
						break;
					}
					else
					{
						advance(current);
					}
				}
				if (!terminated)
				{
					result.diagnostics.push_back({ token_location, "unterminated string or character literal" });
					result.tokens.push_back({ quote == '"' ? TokenKind::string_literal : TokenKind::character_literal,
						std::string(source.substr(value_start, offset - value_start)), token_location, wide });
				}
				continue;
			}

			if (is_identifier_start(character))
			{
				advance(static_cast<char>(character));
				while (offset < source.size() && is_identifier_continue(static_cast<unsigned char>(source[offset])))
				{
					advance(source[offset]);
				}
				result.tokens.push_back({ TokenKind::identifier, std::string(source.substr(start, offset - start)), token_location, false });
				continue;
			}

			if (std::isdigit(character) != 0)
			{
				advance(static_cast<char>(character));
				while (offset < source.size() && is_number_continue(static_cast<unsigned char>(source[offset])))
				{
					advance(source[offset]);
				}
				result.tokens.push_back({ TokenKind::number, std::string(source.substr(start, offset - start)), token_location, false });
				continue;
			}

			if (offset + 1 < source.size() && is_two_character_punctuation(source.substr(offset, 2)))
			{
				const std::string punctuation(source.substr(offset, 2));
				advance(source[offset]);
				advance(source[offset]);
				result.tokens.push_back({ TokenKind::punctuation, punctuation, token_location, false });
				continue;
			}

			const std::string punctuation(1, static_cast<char>(character));
			advance(static_cast<char>(character));
			result.tokens.push_back({ TokenKind::punctuation, punctuation, token_location, false });
		}

		result.tokens.push_back({ TokenKind::end, {}, location(), false });
		return result;
	}
}
