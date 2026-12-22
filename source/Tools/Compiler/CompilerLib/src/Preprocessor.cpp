#include "compiler/Preprocessor.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <cctype>
#include <format>
#include <limits>
#include <string_view>
#include <system_error>
#include <utility>

namespace compiler
{
	namespace
	{
		constexpr std::size_t maximumIncludeDepth = 64;
		constexpr std::size_t maximumMacroDepth = 100;

		[[nodiscard]] bool isSpace(char value) noexcept
		{
			return value == ' ' || value == '\t' || value == '\r' || value == '\n' || value == '\f' || value == '\v';
		}

		[[nodiscard]] bool isIdentifierStart(char value) noexcept
		{
			const auto byte = static_cast<unsigned char>(value);
			return value == '_' || (value >= 'a' && value <= 'z') || (value >= 'A' && value <= 'Z') || byte >= 0x80;
		}

		[[nodiscard]] bool isIdentifierContinue(char value) noexcept
		{
			return isIdentifierStart(value) || (value >= '0' && value <= '9');
		}

		[[nodiscard]] std::string_view trim(std::string_view text) noexcept
		{
			while (!text.empty() && isSpace(text.front()))
			{
				text.remove_prefix(1);
			}
			while (!text.empty() && isSpace(text.back()))
			{
				text.remove_suffix(1);
			}
			return text;
		}

		[[nodiscard]] bool sameMacro(const MacroDefinition& left, const MacroDefinition& right)
		{
			return left.parameters == right.parameters && left.replacement == right.replacement &&
				left.functionLike == right.functionLike && left.variadic == right.variadic;
		}

		class IntegerExpression
		{
		public:
			IntegerExpression(std::string_view text, const std::unordered_map<std::string, MacroDefinition>& macros)
				: text_(text), macros_(macros)
			{
				tokenize();
			}

			[[nodiscard]] bool evaluate(std::int64_t& value)
			{
				if (!valid_)
				{
					return false;
				}
				value = parseConditional();
				return valid_ && index_ == tokens_.size();
			}

		private:
			void tokenize()
			{
				std::size_t offset = 0;
				constexpr std::array<std::string_view, 8> operators{ "||", "&&", "<<", ">>", "<=", ">=", "==", "!=" };
				while (offset < text_.size())
				{
					if (isSpace(text_[offset]))
					{
						++offset;
						continue;
					}
					const auto begin = offset;
					if (isIdentifierStart(text_[offset]))
					{
						++offset;
						while (offset < text_.size() && isIdentifierContinue(text_[offset]))
						{
							++offset;
						}
					}
					else if ((text_[offset] >= '0' && text_[offset] <= '9') || text_[offset] == '\'')
					{
						const auto quote = text_[offset] == '\'';
						++offset;
						if (quote)
						{
							while (offset < text_.size() && text_[offset] != '\'')
							{
								if (text_[offset] == '\\' && offset + 1 < text_.size())
								{
									offset += 2;
								}
								else
								{
									++offset;
								}
							}
							if (offset >= text_.size())
							{
								valid_ = false;
								return;
							}
							++offset;
						}
						else
						{
							while (offset < text_.size() &&
								(isIdentifierContinue(text_[offset]) || text_[offset] == '.'))
							{
								++offset;
							}
						}
					}
					else
					{
						bool matched = false;
						for (const auto op : operators)
						{
							if (text_.substr(offset).starts_with(op))
							{
								offset += op.size();
								matched = true;
								break;
							}
						}
						if (!matched)
						{
							if (std::string_view("()?:+-~!*/%<>&^|").find(text_[offset]) == std::string_view::npos)
							{
								valid_ = false;
								return;
							}
							++offset;
						}
					}
					tokens_.push_back(text_.substr(begin, offset - begin));
				}
			}

			[[nodiscard]] int precedence(std::string_view op) const noexcept
			{
				if (op == "||") return 1;
				if (op == "&&") return 2;
				if (op == "|") return 3;
				if (op == "^") return 4;
				if (op == "&") return 5;
				if (op == "==" || op == "!=") return 6;
				if (op == "<" || op == ">" || op == "<=" || op == ">=") return 7;
				if (op == "<<" || op == ">>") return 8;
				if (op == "+" || op == "-") return 9;
				if (op == "*" || op == "/" || op == "%") return 10;
				return 0;
			}

			[[nodiscard]] std::int64_t parseConditional()
			{
				auto condition = parseBinary(1);
				if (consume("?"))
				{
					const auto whenTrue = parseConditional();
					if (!consume(":"))
					{
						valid_ = false;
						return 0;
					}
					const auto whenFalse = parseConditional();
					return condition != 0 ? whenTrue : whenFalse;
				}
				return condition;
			}

			[[nodiscard]] std::int64_t parseBinary(int minimumPrecedence)
			{
				auto left = parseUnary();
				while (index_ < tokens_.size())
				{
					const auto op = tokens_[index_];
					const auto currentPrecedence = precedence(op);
					if (currentPrecedence < minimumPrecedence)
					{
						break;
					}
					++index_;
					const auto right = parseBinary(currentPrecedence + 1);
					left = apply(op, left, right);
				}
				return left;
			}

			[[nodiscard]] std::int64_t parseUnary()
			{
				if (index_ < tokens_.size())
				{
					const auto op = tokens_[index_];
					if (op == "+" || op == "-" || op == "!" || op == "~")
					{
						++index_;
						const auto value = parseUnary();
						if (op == "+") return value;
						if (op == "-") return -value;
						if (op == "!") return value == 0 ? 1 : 0;
						return ~value;
					}
				}
				return parsePrimary();
			}

			[[nodiscard]] std::int64_t parsePrimary()
			{
				if (index_ >= tokens_.size())
				{
					valid_ = false;
					return 0;
				}
				const auto token = tokens_[index_++];
				if (token == "(")
				{
					const auto value = parseConditional();
					if (!consume(")")) valid_ = false;
					return value;
				}
				if (token == "defined")
				{
					bool parenthesized = consume("(");
					if (index_ >= tokens_.size() || !isIdentifierStart(tokens_[index_].front()))
					{
						valid_ = false;
						return 0;
					}
					const auto name = std::string(tokens_[index_++]);
					if (parenthesized && !consume(")")) valid_ = false;
					return macros_.contains(name) ? 1 : 0;
				}
				if (token.front() == '\'')
				{
					if (token.size() >= 3)
					{
						if (token[1] == '\\' && token.size() >= 4)
						{
							switch (token[2])
							{
							case 'n': return '\n';
							case 't': return '\t';
							case 'r': return '\r';
							default: return static_cast<unsigned char>(token[2]);
							}
						}
						return static_cast<unsigned char>(token[1]);
					}
					valid_ = false;
					return 0;
				}
				if (token.empty() || !((token.front() >= '0' && token.front() <= '9')))
				{
					return 0;
				}

				auto number = token;
				while (!number.empty() && (number.back() == 'u' || number.back() == 'U' ||
					number.back() == 'l' || number.back() == 'L'))
				{
					number.remove_suffix(1);
				}
				int base = 10;
				if (number.size() > 2 && number[0] == '0' && (number[1] == 'x' || number[1] == 'X'))
				{
					number.remove_prefix(2);
					base = 16;
				}
				else if (number.size() > 1 && number[0] == '0')
				{
					number.remove_prefix(1);
					base = 8;
				}
				if (number.empty()) return 0;
				std::uint64_t parsed{};
				const auto result = std::from_chars(number.data(), number.data() + number.size(), parsed, base);
				if (result.ec != std::errc{} || result.ptr != number.data() + number.size())
				{
					valid_ = false;
					return 0;
				}
				return static_cast<std::int64_t>(parsed);
			}

			[[nodiscard]] std::int64_t apply(std::string_view op, std::int64_t left, std::int64_t right)
			{
				if (op == "||") return left != 0 || right != 0;
				if (op == "&&") return left != 0 && right != 0;
				if (op == "|") return left | right;
				if (op == "^") return left ^ right;
				if (op == "&") return left & right;
				if (op == "==") return left == right;
				if (op == "!=") return left != right;
				if (op == "<") return left < right;
				if (op == ">") return left > right;
				if (op == "<=") return left <= right;
				if (op == ">=") return left >= right;
				if (op == "+") return left + right;
				if (op == "-") return left - right;
				if (op == "*") return left * right;
				if (op == "/" || op == "%")
				{
					if (right == 0)
					{
						valid_ = false;
						return 0;
					}
					return op == "/" ? left / right : left % right;
				}
				if (op == "<<" || op == ">>")
				{
					if (right < 0 || right >= 63)
					{
						valid_ = false;
						return 0;
					}
					return op == "<<" ? static_cast<std::int64_t>(static_cast<std::uint64_t>(left) << right) : left >> right;
				}
				valid_ = false;
				return 0;
			}

			[[nodiscard]] bool consume(std::string_view expected)
			{
				if (index_ < tokens_.size() && tokens_[index_] == expected)
				{
					++index_;
					return true;
				}
				return false;
			}

			std::string_view text_;
			const std::unordered_map<std::string, MacroDefinition>& macros_;
			std::vector<std::string_view> tokens_;
			std::size_t index_{};
			bool valid_{ true };
		};

		[[nodiscard]] bool isParameter(const MacroDefinition& macro, std::string_view name, std::size_t& index)
		{
			for (std::size_t current = 0; current < macro.parameters.size(); ++current)
			{
				if (macro.parameters[current] == name)
				{
					index = current;
					return true;
				}
			}
			return false;
		}
	}

	Preprocessor::Preprocessor(SourceManager& sources, DiagnosticEngine& diagnostics, const CompilerOptions& options)
		: sources_(sources), diagnostics_(diagnostics), options_(options)
	{
		definePredefinedMacros();
		defineCommandLineMacros();
	}

	MappedSource Preprocessor::preprocess(SourceFileId input)
	{
		return processFile(input, 0);
	}

	void Preprocessor::definePredefinedMacros()
	{
		auto define = [this](std::string name, std::string value)
		{
			MacroDefinition macro;
			macro.replacement = std::move(value);
			macros_.insert_or_assign(std::move(name), std::move(macro));
		};
		define("__STDC__", "1");
		define("__STDC_VERSION__", "199901L");
		define("__JWCC2__", "1");
		switch (options_.target)
		{
		case TargetArch::Masm16:
			define("__MSDOS__", "1");
			define("__i86__", "1");
			define("__JWCC2_M16__", "1");
			break;
		case TargetArch::Masm32:
			define("__i386__", "1");
			define("i386", "1");
			define("_WIN32", "1");
			define("__JWCC2_M32__", "1");
			break;
		case TargetArch::Masm64:
			define("__x86_64__", "1");
			define("_M_X64", "100");
			define("_WIN32", "1");
			define("_WIN64", "1");
			define("__JWCC2_M64__", "1");
			break;
		}
	}

	void Preprocessor::defineCommandLineMacros()
	{
		for (const auto& define : options_.defines)
		{
			const auto equals = define.find('=');
			const auto name = std::string_view(define).substr(0, equals);
			if (name.empty() || !isIdentifierStart(name.front()))
			{
				static_cast<void>(diagnostics_.report(DiagId::InvalidCommandLine, {}, define));
				continue;
			}
			bool validName = true;
			for (const auto value : name)
			{
				if (!isIdentifierContinue(value))
				{
					validName = false;
					break;
				}
			}
			if (!validName)
			{
				static_cast<void>(diagnostics_.report(DiagId::InvalidCommandLine, {}, define));
				continue;
			}
			MacroDefinition macro;
			if (equals != std::string::npos)
			{
				macro.replacement = define.substr(equals + 1);
			}
			else
			{
				macro.replacement = "1";
			}
			macros_.insert_or_assign(std::string(name), std::move(macro));
		}
	}

	MappedSource Preprocessor::processFile(SourceFileId file, std::size_t depth)
	{
		MappedSource output;
		if (depth > maximumIncludeDepth)
		{
			static_cast<void>(diagnostics_.report(DiagId::IncludeDepthExceeded, { file, 0 }, "nested include"));
			return output;
		}

		const auto* filePath = sources_.path(file);
		const auto pathKey = filePath == nullptr ? std::string{} : filePath->lexically_normal().generic_string();
		if (!pathKey.empty() && std::find(activeIncludes_.begin(), activeIncludes_.end(), pathKey) != activeIncludes_.end())
		{
			static_cast<void>(diagnostics_.report(DiagId::IncludeDepthExceeded, { file, 0 }, pathKey));
			return output;
		}
		if (!pathKey.empty())
		{
			activeIncludes_.push_back(pathKey);
		}

		const auto text = sources_.contents(file);
		std::size_t offset = 0;
		bool inBlockComment = false;
		std::vector<ConditionalFrame> conditionals;
		while (offset < text.size() && !diagnostics_.shouldHalt())
		{
			const auto firstOffset = offset;
			std::string logicalLine;
			std::vector<SourceLocation> origins;
			std::size_t newlineOffset = offset;
			bool hasNewline = false;
			bool splice = false;
			do
			{
				const auto lineEnd = text.find('\n', offset);
				const auto contentEnd = lineEnd == std::string_view::npos ? text.size() : lineEnd;
				hasNewline = lineEnd != std::string_view::npos;
				newlineOffset = hasNewline ? lineEnd : contentEnd;
				auto pieceEnd = contentEnd;
				if (pieceEnd > offset && text[pieceEnd - 1] == '\r')
				{
					--pieceEnd;
				}
				splice = hasNewline && pieceEnd > offset && text[pieceEnd - 1] == '\\';
				if (splice)
				{
					--pieceEnd;
				}
				logicalLine.append(text.substr(offset, pieceEnd - offset));
				for (std::size_t current = offset; current < pieceEnd; ++current)
				{
					origins.push_back({ file, static_cast<std::uint32_t>(current) });
				}
				offset = hasNewline ? lineEnd + 1 : text.size();
			} while (splice && offset < text.size());

			const auto location = SourceLocation{ file, static_cast<std::uint32_t>(firstOffset) };
			const auto cleaned = stripComments(logicalLine, inBlockComment);
			auto view = trim(cleaned);
			bool isDirective = false;
			if (!view.empty())
			{
				const auto leading = static_cast<std::size_t>(view.data() - cleaned.data());
				if (view.front() == '#' || view.starts_with("%:"))
				{
					isDirective = true;
					view.remove_prefix(view.front() == '#' ? 1 : 2);
					view = trim(view);
					std::size_t nameLength = 0;
					while (nameLength < view.size() && isIdentifierContinue(view[nameLength]))
					{
						++nameLength;
					}
					const auto directive = view.substr(0, nameLength);
					const auto argument = trim(view.substr(nameLength));
					const auto directiveLocation = origins.empty() ? location : origins[leading];
					processDirective(directive, argument, directiveLocation, file, depth, conditionals, output);
				}
			}

			if (!isDirective && isActive(conditionals))
			{
				const auto expanded = expandMacros(cleaned, origins, location, 0, *new std::vector<std::string>());
				appendOriginal(output, expanded.text, expanded.origins);
			}
			if (hasNewline)
			{
				appendMapped(output, "\n", { file, static_cast<std::uint32_t>(newlineOffset) });
			}
		}

		if (!conditionals.empty())
		{
			static_cast<void>(diagnostics_.report(DiagId::ConditionalDirectiveMismatch,
				conditionals.back().location, "#if"));
		}
		if (!pathKey.empty())
		{
			activeIncludes_.pop_back();
		}
		return output;
	}

	void Preprocessor::processDirective(std::string_view directive, std::string_view argument,
		SourceLocation location, SourceFileId file, std::size_t depth,
		std::vector<ConditionalFrame>& conditionals, MappedSource& output)
	{
		if (directive == "if" || directive == "ifdef" || directive == "ifndef" || directive == "elif" ||
			directive == "else" || directive == "endif")
		{
			processConditional(directive, argument, location, conditionals);
			return;
		}
		if (!isActive(conditionals))
		{
			return;
		}
		if (directive == "define")
		{
			auto rest = argument;
			if (rest.empty() || !isIdentifierStart(rest.front()))
			{
				static_cast<void>(diagnostics_.report(DiagId::InvalidPreprocessorDirective, location, "#define"));
				return;
			}
			std::size_t nameEnd = 1;
			while (nameEnd < rest.size() && isIdentifierContinue(rest[nameEnd])) ++nameEnd;
			const std::string name(rest.substr(0, nameEnd));
			MacroDefinition macro;
			macro.location = location;
			std::size_t replacementStart = nameEnd;
			if (replacementStart < rest.size() && rest[replacementStart] == '(')
			{
				macro.functionLike = true;
				++replacementStart;
				bool expectParameter = true;
				while (replacementStart < rest.size())
				{
					while (replacementStart < rest.size() && isSpace(rest[replacementStart])) ++replacementStart;
					if (replacementStart < rest.size() && rest[replacementStart] == ')')
					{
						++replacementStart;
						break;
					}
					if (rest.substr(replacementStart).starts_with("..."))
					{
						macro.variadic = true;
						macro.parameters.emplace_back("__VA_ARGS__");
						replacementStart += 3;
						while (replacementStart < rest.size() && isSpace(rest[replacementStart])) ++replacementStart;
						if (replacementStart >= rest.size() || rest[replacementStart] != ')')
						{
							static_cast<void>(diagnostics_.report(DiagId::InvalidPreprocessorDirective, location, "#define"));
							return;
						}
						++replacementStart;
						break;
					}
					if (!expectParameter || replacementStart >= rest.size() || !isIdentifierStart(rest[replacementStart]))
					{
						static_cast<void>(diagnostics_.report(DiagId::InvalidPreprocessorDirective, location, "#define"));
						return;
					}
					const auto parameterStart = replacementStart++;
					while (replacementStart < rest.size() && isIdentifierContinue(rest[replacementStart])) ++replacementStart;
					macro.parameters.emplace_back(rest.substr(parameterStart, replacementStart - parameterStart));
					while (replacementStart < rest.size() && isSpace(rest[replacementStart])) ++replacementStart;
					if (replacementStart < rest.size() && rest[replacementStart] == ',')
					{
						++replacementStart;
						expectParameter = true;
					}
					else if (replacementStart < rest.size() && rest[replacementStart] == ')')
					{
						++replacementStart;
						break;
					}
					else
					{
						static_cast<void>(diagnostics_.report(DiagId::InvalidPreprocessorDirective, location, "#define"));
						return;
					}
				}
			}
			macro.replacement = std::string(trim(rest.substr(replacementStart)));
			if (const auto found = macros_.find(name); found != macros_.end() && !sameMacro(found->second, macro))
			{
				static_cast<void>(diagnostics_.report(DiagId::MacroRedefined, location, name));
			}
			macros_.insert_or_assign(name, std::move(macro));
			return;
		}
		if (directive == "undef")
		{
			macros_.erase(std::string(trim(argument)));
			return;
		}
		if (directive == "include")
		{
			std::vector<SourceLocation> argumentOrigins(argument.size(), location);
			std::vector<std::string> disabled;
			const auto expanded = expandMacros(argument, argumentOrigins, location, 0, disabled);
			if (const auto included = resolveInclude(expanded.text, file, location))
			{
				auto includedText = processFile(*included, depth + 1);
				appendOriginal(output, includedText.text, includedText.origins);
			}
			return;
		}
		if (directive == "error")
		{
			static_cast<void>(diagnostics_.report(DiagId::PreprocessorError, location, argument));
			return;
		}
		if (directive == "pragma" || directive == "line" || directive.empty())
		{
			return;
		}
		static_cast<void>(diagnostics_.report(DiagId::InvalidPreprocessorDirective, location,
			std::format("#{} {}", directive, argument)));
	}

	void Preprocessor::processConditional(std::string_view directive, std::string_view argument,
		SourceLocation location, std::vector<ConditionalFrame>& conditionals)
	{
		if (directive == "if" || directive == "ifdef" || directive == "ifndef")
		{
			const bool parentActive = isActive(conditionals);
			bool condition = false;
			if (parentActive)
			{
				if (directive == "if")
				{
					condition = evaluateCondition(argument, location);
				}
				else
				{
					const auto name = trim(argument);
					const bool defined = macros_.contains(std::string(name));
					condition = directive == "ifdef" ? defined : !defined;
				}
			}
			conditionals.push_back({ parentActive, condition, parentActive && condition, false, location });
			return;
		}
		if (conditionals.empty())
		{
			static_cast<void>(diagnostics_.report(DiagId::ConditionalDirectiveMismatch, location,
				std::format("#{}", directive)));
			return;
		}
		auto& current = conditionals.back();
		if (directive == "elif")
		{
			if (current.sawElse)
			{
				static_cast<void>(diagnostics_.report(DiagId::ConditionalDirectiveMismatch, location, "#elif after #else"));
				current.active = false;
				return;
			}
			const bool condition = current.parentActive && !current.branchTaken && evaluateCondition(argument, location);
			current.active = condition;
			current.branchTaken = current.branchTaken || condition;
			return;
		}
		if (directive == "else")
		{
			if (current.sawElse)
			{
				static_cast<void>(diagnostics_.report(DiagId::ConditionalDirectiveMismatch, location, "duplicate #else"));
				current.active = false;
				return;
			}
			current.sawElse = true;
			current.active = current.parentActive && !current.branchTaken;
			current.branchTaken = true;
			return;
		}
		if (directive == "endif")
		{
			conditionals.pop_back();
		}
	}

	bool Preprocessor::isActive(const std::vector<ConditionalFrame>& conditionals) const noexcept
	{
		return conditionals.empty() || conditionals.back().active;
	}

	bool Preprocessor::evaluateCondition(std::string_view expression, SourceLocation location)
	{
		std::string definedReplaced;
		std::size_t offset = 0;
		while (offset < expression.size())
		{
			if (isIdentifierStart(expression[offset]))
			{
				const auto begin = offset++;
				while (offset < expression.size() && isIdentifierContinue(expression[offset])) ++offset;
				const auto word = expression.substr(begin, offset - begin);
				if (word == "defined")
				{
					while (offset < expression.size() && isSpace(expression[offset])) ++offset;
					const bool parenthesized = offset < expression.size() && expression[offset] == '(';
					if (parenthesized)
					{
						++offset;
						while (offset < expression.size() && isSpace(expression[offset])) ++offset;
					}
					if (offset >= expression.size() || !isIdentifierStart(expression[offset]))
					{
						static_cast<void>(diagnostics_.report(DiagId::InvalidPreprocessorDirective, location, "defined"));
						return false;
					}
					const auto nameStart = offset++;
					while (offset < expression.size() && isIdentifierContinue(expression[offset])) ++offset;
					const auto isDefined = macros_.contains(std::string(expression.substr(nameStart, offset - nameStart)));
					if (parenthesized)
					{
						while (offset < expression.size() && isSpace(expression[offset])) ++offset;
						if (offset >= expression.size() || expression[offset] != ')')
						{
							static_cast<void>(diagnostics_.report(DiagId::InvalidPreprocessorDirective, location, "defined"));
							return false;
						}
						++offset;
					}
					definedReplaced += isDefined ? "1" : "0";
				}
				else
				{
					definedReplaced.append(word);
				}
			}
			else
			{
				definedReplaced.push_back(expression[offset++]);
			}
		}
		std::vector<SourceLocation> origins(definedReplaced.size(), location);
		std::vector<std::string> disabled;
		const auto expanded = expandMacros(definedReplaced, origins, location, 0, disabled);
		IntegerExpression parser(expanded.text, macros_);
		std::int64_t value{};
		if (!parser.evaluate(value))
		{
			static_cast<void>(diagnostics_.report(DiagId::InvalidPreprocessorDirective, location, "invalid #if expression"));
			return false;
		}
		return value != 0;
	}

	MappedSource Preprocessor::expandMacros(std::string_view text, std::span<const SourceLocation> origins,
		SourceLocation fallback, std::size_t depth, std::vector<std::string>& disabled)
	{
		MappedSource output;
		if (depth > maximumMacroDepth)
		{
			static_cast<void>(diagnostics_.report(DiagId::MacroExpansionDepthExceeded, fallback, "macro"));
			appendMapped(output, text, fallback);
			return output;
		}

		std::size_t offset = 0;
		while (offset < text.size())
		{
			const auto start = offset;
			const auto value = text[offset];
			if (value == '\'' || value == '"')
			{
				const auto quote = value;
				++offset;
				while (offset < text.size())
				{
					if (text[offset] == '\\' && offset + 1 < text.size())
					{
						offset += 2;
					}
					else if (text[offset++] == quote)
					{
						break;
					}
				}
				appendOriginal(output, text.substr(start, offset - start), origins.subspan(start, offset - start));
				continue;
			}
			if (!isIdentifierStart(value))
			{
				++offset;
				appendOriginal(output, text.substr(start, 1), origins.subspan(start, 1));
				continue;
			}
			++offset;
			while (offset < text.size() && isIdentifierContinue(text[offset])) ++offset;
			const auto nameView = text.substr(start, offset - start);
			const std::string name(nameView);
			const auto found = macros_.find(name);
			if (found == macros_.end() || std::find(disabled.begin(), disabled.end(), name) != disabled.end())
			{
				appendOriginal(output, nameView, origins.subspan(start, offset - start));
				continue;
			}

			const auto invocationLocation = start < origins.size() ? origins[start] : fallback;
			const auto& macro = found->second;
			std::string replacement;
			if (macro.functionLike)
			{
				auto open = offset;
				while (open < text.size() && isSpace(text[open])) ++open;
				if (open >= text.size() || text[open] != '(')
				{
					appendOriginal(output, nameView, origins.subspan(start, offset - start));
					continue;
				}
				++open;
				std::vector<std::string> arguments;
				std::string argument;
				std::size_t nesting = 0;
				char quote = 0;
				bool closed = false;
				for (; open < text.size(); ++open)
				{
					const auto current = text[open];
					if (quote != 0)
					{
						argument.push_back(current);
						if (current == '\\' && open + 1 < text.size())
						{
							argument.push_back(text[++open]);
						}
						else if (current == quote)
						{
							quote = 0;
						}
						continue;
					}
					if (current == '\'' || current == '"')
					{
						quote = current;
						argument.push_back(current);
					}
					else if (current == '(')
					{
						++nesting;
						argument.push_back(current);
					}
					else if (current == ')' && nesting != 0)
					{
						--nesting;
						argument.push_back(current);
					}
					else if (current == ')' && nesting == 0)
					{
						if (!argument.empty() || !arguments.empty() || !macro.parameters.empty())
						{
							arguments.emplace_back(trim(argument));
						}
						offset = open + 1;
						closed = true;
						break;
					}
					else if (current == ',' && nesting == 0)
					{
						arguments.emplace_back(trim(argument));
						argument.clear();
					}
					else
					{
						argument.push_back(current);
					}
				}
				if (!closed)
				{
					appendOriginal(output, nameView, origins.subspan(start, offset - start));
					continue;
				}
				if (macro.variadic)
				{
					const auto fixedCount = macro.parameters.size() - 1;
					if (arguments.size() < fixedCount)
					{
						static_cast<void>(diagnostics_.report(DiagId::InvalidPreprocessorDirective,
							invocationLocation, std::format("wrong number of arguments for {}", name)));
						appendMapped(output, text.substr(start, offset - start), invocationLocation);
						continue;
					}
					std::string variadic;
					for (std::size_t index = fixedCount; index < arguments.size(); ++index)
					{
						if (!variadic.empty()) variadic.push_back(',');
						variadic += arguments[index];
					}
					arguments.resize(fixedCount);
					arguments.push_back(std::move(variadic));
				}
				if (arguments.size() != macro.parameters.size())
				{
					static_cast<void>(diagnostics_.report(DiagId::InvalidPreprocessorDirective,
						invocationLocation, std::format("wrong number of arguments for {}", name)));
					appendMapped(output, text.substr(start, offset - start), invocationLocation);
					continue;
				}
				replacement = substituteMacro(macro, arguments, invocationLocation);
			}
			else
			{
				replacement = macro.replacement;
			}

			std::vector<SourceLocation> replacementOrigins(replacement.size(), invocationLocation);
			disabled.push_back(name);
			auto expanded = expandMacros(replacement, replacementOrigins, invocationLocation, depth + 1, disabled);
			disabled.pop_back();
			appendOriginal(output, expanded.text, expanded.origins);
		}
		return output;
	}

	std::string Preprocessor::substituteMacro(const MacroDefinition& macro,
		const std::vector<std::string>& arguments, SourceLocation)
	{
		std::string output;
		std::size_t offset = 0;
		while (offset < macro.replacement.size())
		{
			if (macro.replacement[offset] == '#')
			{
				const bool paste = offset + 1 < macro.replacement.size() && macro.replacement[offset + 1] == '#';
				if (paste)
				{
					offset += 2;
					while (offset < macro.replacement.size() && isSpace(macro.replacement[offset])) ++offset;
					while (!output.empty() && isSpace(output.back())) output.pop_back();
					continue;
				}
				++offset;
				while (offset < macro.replacement.size() && isSpace(macro.replacement[offset])) ++offset;
				const auto parameterStart = offset;
				if (offset < macro.replacement.size() && isIdentifierStart(macro.replacement[offset]))
				{
					++offset;
					while (offset < macro.replacement.size() && isIdentifierContinue(macro.replacement[offset])) ++offset;
					const auto parameter = std::string_view(macro.replacement).substr(parameterStart, offset - parameterStart);
					std::size_t parameterIndex{};
					if (isParameter(macro, parameter, parameterIndex) && parameterIndex < arguments.size())
					{
						std::string stringized;
						bool previousSpace = false;
						for (const auto character : trim(arguments[parameterIndex]))
						{
							if (isSpace(character))
							{
								if (!previousSpace) stringized.push_back(' ');
								previousSpace = true;
							}
							else
							{
								if (character == '\\' || character == '"') stringized.push_back('\\');
								stringized.push_back(character);
								previousSpace = false;
							}
						}
						output.push_back('"');
						output += stringized;
						output.push_back('"');
						continue;
					}
					output.push_back('#');
					output.append(parameter);
					continue;
				}
				output.push_back('#');
				continue;
			}
			if (isIdentifierStart(macro.replacement[offset]))
			{
				const auto start = offset++;
				while (offset < macro.replacement.size() && isIdentifierContinue(macro.replacement[offset])) ++offset;
				const auto name = std::string_view(macro.replacement).substr(start, offset - start);
				std::size_t parameterIndex{};
				if (isParameter(macro, name, parameterIndex) && parameterIndex < arguments.size())
				{
					output += arguments[parameterIndex];
				}
				else
				{
					output.append(name);
				}
				continue;
			}
			output.push_back(macro.replacement[offset++]);
		}
		return output;
	}

	std::optional<SourceFileId> Preprocessor::resolveInclude(std::string_view argument,
		SourceFileId includingFile, SourceLocation location)
	{
		auto pathText = trim(argument);
		if (pathText.size() >= 2 && pathText.front() == '"' && pathText.back() == '"')
		{
			pathText = pathText.substr(1, pathText.size() - 2);
		}
		else if (pathText.size() >= 2 && pathText.front() == '<' && pathText.back() == '>')
		{
			pathText = pathText.substr(1, pathText.size() - 2);
		}
		else
		{
			static_cast<void>(diagnostics_.report(DiagId::InvalidPreprocessorDirective, location, "#include"));
			return std::nullopt;
		}

		std::vector<std::filesystem::path> candidates;
		if (const auto* includingPath = sources_.path(includingFile); includingPath != nullptr)
		{
			candidates.push_back(includingPath->parent_path() / std::string(pathText));
		}
		for (const auto& includePath : options_.includePaths)
		{
			candidates.push_back(includePath / std::string(pathText));
		}
		for (const auto& candidate : candidates)
		{
			std::error_code error;
			if (std::filesystem::is_regular_file(candidate, error))
			{
				if (const auto loaded = sources_.loadFile(candidate))
				{
					return loaded;
				}
			}
		}
		static_cast<void>(diagnostics_.report(DiagId::IncludeNotFound, location, pathText));
		return std::nullopt;
	}

	void Preprocessor::appendMapped(MappedSource& output, std::string_view text, SourceLocation location) const
	{
		output.text.append(text);
		output.origins.insert(output.origins.end(), text.size(), location);
	}

	void Preprocessor::appendOriginal(MappedSource& output, std::string_view text,
		std::span<const SourceLocation> origins) const
	{
		output.text.append(text);
		if (origins.size() >= text.size())
		{
			output.origins.insert(output.origins.end(), origins.begin(), origins.begin() + static_cast<std::ptrdiff_t>(text.size()));
		}
		else
		{
			output.origins.insert(output.origins.end(), origins.begin(), origins.end());
			output.origins.insert(output.origins.end(), text.size() - origins.size(), SourceLocation{});
		}
	}

	std::string Preprocessor::stripComments(std::string_view text, bool& inBlockComment) const
	{
		std::string result(text);
		char quote = 0;
		for (std::size_t offset = 0; offset < text.size(); ++offset)
		{
			if (inBlockComment)
			{
				result[offset] = ' ';
				if (text[offset] == '*' && offset + 1 < text.size() && text[offset + 1] == '/')
				{
					result[offset + 1] = ' ';
					++offset;
					inBlockComment = false;
				}
				continue;
			}
			if (quote != 0)
			{
				if (text[offset] == '\\' && offset + 1 < text.size())
				{
					++offset;
				}
				else if (text[offset] == quote)
				{
					quote = 0;
				}
				continue;
			}
			if (text[offset] == '"' || text[offset] == '\'')
			{
				quote = text[offset];
				continue;
			}
			if (text[offset] == '/' && offset + 1 < text.size() && text[offset + 1] == '*')
			{
				result[offset] = ' ';
				result[offset + 1] = ' ';
				++offset;
				inBlockComment = true;
			}
			else if (text[offset] == '/' && offset + 1 < text.size() && text[offset + 1] == '/')
			{
				for (; offset < text.size(); ++offset) result[offset] = ' ';
				break;
			}
		}
		return result;
	}
}
