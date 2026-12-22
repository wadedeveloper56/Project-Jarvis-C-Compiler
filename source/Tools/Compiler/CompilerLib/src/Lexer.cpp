#include "compiler/Lexer.h"

#include <array>
#include <string_view>
#include <utility>

namespace compiler
{
	namespace
	{
		constexpr std::pair<std::string_view, TokenKind> keywords[]{
			{ "auto", TokenKind::KwAuto },
			{ "break", TokenKind::KwBreak }, { "case", TokenKind::KwCase }, { "char", TokenKind::KwChar },
			{ "const", TokenKind::KwConst }, { "continue", TokenKind::KwContinue },
			{ "default", TokenKind::KwDefault }, { "do", TokenKind::KwDo }, { "double", TokenKind::KwDouble },
			{ "else", TokenKind::KwElse }, { "enum", TokenKind::KwEnum }, { "extern", TokenKind::KwExtern },
			{ "float", TokenKind::KwFloat }, { "for", TokenKind::KwFor }, { "goto", TokenKind::KwGoto },
			{ "if", TokenKind::KwIf }, { "inline", TokenKind::KwInline }, { "int", TokenKind::KwInt },
			{ "long", TokenKind::KwLong }, { "register", TokenKind::KwRegister },
			{ "restrict", TokenKind::KwRestrict }, { "return", TokenKind::KwReturn },
			{ "short", TokenKind::KwShort }, { "signed", TokenKind::KwSigned },
			{ "sizeof", TokenKind::KwSizeof }, { "static", TokenKind::KwStatic },
			{ "struct", TokenKind::KwStruct }, { "switch", TokenKind::KwSwitch },
			{ "typedef", TokenKind::KwTypedef }, { "union", TokenKind::KwUnion },
			{ "unsigned", TokenKind::KwUnsigned }, { "void", TokenKind::KwVoid },
			{ "volatile", TokenKind::KwVolatile }, { "while", TokenKind::KwWhile },
			{ "_Bool", TokenKind::KwBool }, { "_Complex", TokenKind::KwComplex },
			{ "_Imaginary", TokenKind::KwImaginary }
		};

		struct Punctuator
		{
			std::string_view text;
			TokenKind kind;
		};

		constexpr Punctuator punctuators[]{
			{ ">>=", TokenKind::ShiftRightAssign }, { "<<=", TokenKind::ShiftLeftAssign },
			{ "...", TokenKind::Ellipsis }, { "->", TokenKind::Arrow }, { "++", TokenKind::Increment },
			{ "--", TokenKind::Decrement }, { "<<", TokenKind::ShiftLeft }, { ">>", TokenKind::ShiftRight },
			{ "<=", TokenKind::LessEqual }, { ">=", TokenKind::GreaterEqual }, { "==", TokenKind::EqualEqual },
			{ "!=", TokenKind::NotEqual }, { "&&", TokenKind::LogicalAnd }, { "||", TokenKind::LogicalOr },
			{ "*=", TokenKind::MultiplyAssign }, { "/=", TokenKind::DivideAssign },
			{ "%=", TokenKind::ModuloAssign }, { "+=", TokenKind::AddAssign },
			{ "-=", TokenKind::SubtractAssign }, { "&=", TokenKind::AndAssign },
			{ "^=", TokenKind::XorAssign }, { "|=", TokenKind::OrAssign }, { "##", TokenKind::HashHash },
			{ "%:%:", TokenKind::HashHash },
			{ "<:", TokenKind::LBracket }, { ":>", TokenKind::RBracket }, { "<%", TokenKind::LBrace },
			{ "%>", TokenKind::RBrace }, { "%:", TokenKind::Hash },
			{ "(", TokenKind::LParen }, { ")", TokenKind::RParen }, { "[", TokenKind::LBracket },
			{ "]", TokenKind::RBracket }, { "{", TokenKind::LBrace }, { "}", TokenKind::RBrace },
			{ ".", TokenKind::Dot }, { "&", TokenKind::Ampersand }, { "*", TokenKind::Star },
			{ "+", TokenKind::Plus }, { "-", TokenKind::Minus }, { "~", TokenKind::Tilde },
			{ "!", TokenKind::Bang }, { "/", TokenKind::Slash }, { "%", TokenKind::Percent },
			{ "<", TokenKind::Less }, { ">", TokenKind::Greater }, { "^", TokenKind::Caret },
			{ "|", TokenKind::Pipe }, { "?", TokenKind::Question }, { ":", TokenKind::Colon },
			{ ";", TokenKind::Semicolon }, { "=", TokenKind::Assign }, { ",", TokenKind::Comma },
			{ "#", TokenKind::Hash }
		};

		[[nodiscard]] bool isDigit(char value) noexcept
		{
			return value >= '0' && value <= '9';
		}

		[[nodiscard]] bool isHexDigit(char value) noexcept
		{
			return isDigit(value) || (value >= 'a' && value <= 'f') || (value >= 'A' && value <= 'F');
		}
	}

	Lexer::Lexer(const MappedSource& source, DiagnosticEngine& diagnostics)
		: source_(source), diagnostics_(diagnostics)
	{
	}

	std::vector<Token> Lexer::lex()
	{
		std::vector<Token> tokens;
		while (offset_ < source_.text.size())
		{
			skipTrivia();
			if (offset_ >= source_.text.size())
			{
				break;
			}

			const auto start = offset_;
			const auto value = source_.text[offset_];
			Token token;
			if (isIdentifierStart(value))
			{
				if (hasPrefix('L', '"') || hasPrefix('L', '\''))
				{
					token = lexQuotedLiteral(1, source_.text[offset_ + 1]);
				}
				else
				{
					token = lexIdentifierOrKeyword();
				}
			}
			else if (value == '"' || value == '\'')
			{
				token = lexQuotedLiteral(0, value);
			}
			else if ((value >= '0' && value <= '9') ||
				(value == '.' && offset_ + 1 < source_.text.size() && isDigit(source_.text[offset_ + 1])))
			{
				token = lexNumber();
			}
			else
			{
				token = lexPunctuator();
			}

			if (offset_ == start)
			{
				++offset_;
			}
			if (token.kind != TokenKind::EndOfFile)
			{
				tokens.push_back(token);
			}
		}
		tokens.push_back({ TokenKind::EndOfFile, {}, source_.locationAt(source_.text.size()) });
		return tokens;
	}

	void Lexer::skipTrivia()
	{
		for (;;)
		{
			while (offset_ < source_.text.size() &&
				(source_.text[offset_] == ' ' || source_.text[offset_] == '\t' || source_.text[offset_] == '\r' ||
					source_.text[offset_] == '\n' || source_.text[offset_] == '\v' || source_.text[offset_] == '\f'))
			{
				++offset_;
			}

			if (offset_ + 1 >= source_.text.size() || source_.text[offset_] != '/')
			{
				return;
			}
			if (source_.text[offset_ + 1] == '/')
			{
				offset_ += 2;
				while (offset_ < source_.text.size() && source_.text[offset_] != '\n')
				{
					++offset_;
				}
				continue;
			}
			if (source_.text[offset_ + 1] == '*')
			{
				const auto commentStart = offset_;
				offset_ += 2;
				while (offset_ + 1 < source_.text.size() &&
					!(source_.text[offset_] == '*' && source_.text[offset_ + 1] == '/'))
				{
					++offset_;
				}
				if (offset_ + 1 < source_.text.size())
				{
					offset_ += 2;
				}
				else
				{
					static_cast<void>(diagnostics_.report(DiagId::UnterminatedComment,
						source_.locationAt(commentStart)));
					offset_ = source_.text.size();
				}
				continue;
			}
			return;
		}
	}

	Token Lexer::lexIdentifierOrKeyword()
	{
		const auto start = offset_++;
		while (offset_ < source_.text.size() && isIdentifierContinue(source_.text[offset_]))
		{
			++offset_;
		}
		const auto text = std::string_view(source_.text).substr(start, offset_ - start);
		for (const auto& [keyword, kind] : keywords)
		{
			if (text == keyword)
			{
				return { kind, text, source_.locationAt(start) };
			}
		}
		return { TokenKind::Identifier, text, source_.locationAt(start) };
	}

	Token Lexer::lexNumber()
	{
		const auto start = offset_;
		while (offset_ < source_.text.size())
		{
			const auto value = source_.text[offset_];
			if (isIdentifierContinue(value) || value == '.')
			{
				++offset_;
				continue;
			}
			if ((value == '+' || value == '-') && offset_ > start &&
				(source_.text[offset_ - 1] == 'e' || source_.text[offset_ - 1] == 'E' ||
					source_.text[offset_ - 1] == 'p' || source_.text[offset_ - 1] == 'P'))
			{
				++offset_;
				continue;
			}
			break;
		}
		return { TokenKind::Number, std::string_view(source_.text).substr(start, offset_ - start),
			source_.locationAt(start) };
	}

	Token Lexer::lexQuotedLiteral(std::size_t prefixLength, char quote)
	{
		const auto start = offset_;
		offset_ += prefixLength + 1;
		bool terminated = false;
		while (offset_ < source_.text.size())
		{
			const auto value = source_.text[offset_];
			if (value == quote)
			{
				++offset_;
				terminated = true;
				break;
			}
			if (value == '\n' || value == '\r')
			{
				break;
			}
			if (value == '\\')
			{
				const auto escapeLocation = source_.locationAt(offset_);
				++offset_;
				if (offset_ >= source_.text.size())
				{
					break;
				}
				const auto escaped = source_.text[offset_++];
				if (escaped == 'x')
				{
					if (offset_ >= source_.text.size() || !isHexDigit(source_.text[offset_]))
					{
						static_cast<void>(diagnostics_.report(DiagId::UnterminatedStringLiteral, escapeLocation));
					}
					while (offset_ < source_.text.size() && isHexDigit(source_.text[offset_]))
					{
						++offset_;
					}
				}
				else if (escaped == 'u' || escaped == 'U')
				{
					const auto digits = escaped == 'u' ? 4u : 8u;
					for (unsigned index = 0; index < digits && offset_ < source_.text.size(); ++index, ++offset_)
					{
						if (!isHexDigit(source_.text[offset_]))
						{
							static_cast<void>(diagnostics_.report(DiagId::UnterminatedStringLiteral, escapeLocation));
							break;
						}
					}
				}
				else if (std::string_view("'\"?\\abfnrtv").find(escaped) == std::string_view::npos &&
					!(escaped >= '0' && escaped <= '7'))
				{
					static_cast<void>(diagnostics_.report(DiagId::UnknownEscapeSequence, escapeLocation,
						std::string_view(&source_.text[offset_ - 1], 1)));
				}
				continue;
			}
			++offset_;
		}

		if (!terminated)
		{
			static_cast<void>(diagnostics_.report(DiagId::UnterminatedStringLiteral, source_.locationAt(start)));
		}
		const auto kind = quote == '"' ? TokenKind::StringLiteral : TokenKind::CharacterLiteral;
		return { kind, std::string_view(source_.text).substr(start, offset_ - start), source_.locationAt(start) };
	}

	Token Lexer::lexPunctuator()
	{
		const auto start = offset_;
		for (const auto& punctuator : punctuators)
		{
			if (std::string_view(source_.text).substr(offset_).starts_with(punctuator.text))
			{
				offset_ += punctuator.text.size();
				return { punctuator.kind, std::string_view(source_.text).substr(start, offset_ - start),
					source_.locationAt(start) };
			}
		}

		static_cast<void>(diagnostics_.report(DiagId::InvalidCharacter, source_.locationAt(start),
			std::string_view(source_.text).substr(start, 1)));
		++offset_;
		return { TokenKind::EndOfFile, {}, source_.locationAt(start) };
	}

	bool Lexer::isIdentifierStart(char value) const noexcept
	{
		const auto byte = static_cast<unsigned char>(value);
		return value == '_' || (value >= 'a' && value <= 'z') || (value >= 'A' && value <= 'Z') || byte >= 0x80;
	}

	bool Lexer::isIdentifierContinue(char value) const noexcept
	{
		return isIdentifierStart(value) || isDigit(value);
	}

	bool Lexer::hasPrefix(char prefix, char quote) const noexcept
	{
		return offset_ + 1 < source_.text.size() && source_.text[offset_] == prefix &&
			source_.text[offset_ + 1] == quote;
	}
}
