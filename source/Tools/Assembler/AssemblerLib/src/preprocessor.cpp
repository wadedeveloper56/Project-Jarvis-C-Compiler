#include "pch.h"
#include "preprocessor.hpp"

#include "lexer.hpp"

#include <unordered_set>

namespace assemblerlib
{
	namespace
	{
		struct SourceLine
		{
			std::string text;
			SourceLocation location;
		};

		struct Macro
		{
			struct Parameter
			{
				std::string name;
				std::string default_value;
				bool required{};
				bool has_default{};
			};

			std::vector<Parameter> parameters;
			std::vector<SourceLine> body;
			std::vector<std::string> local_names;
		};

		struct ConditionalFrame
		{
			bool parent_active{};
			bool branch_taken{};
			bool else_seen{};
			SourceLocation location;
		};

		std::string trim(std::string_view text)
		{
			const auto first = text.find_first_not_of(" \t\r\n");
			if (first == std::string_view::npos)
				return {};
			const auto last = text.find_last_not_of(" \t\r\n");
			return std::string(text.substr(first, last - first + 1));
		}

		std::string strip_comment(std::string_view text)
		{
			char quote = '\0';
			for (std::size_t index = 0; index < text.size(); ++index)
			{
				const char character = text[index];
				if (quote != '\0')
				{
					if (character == quote)
					{
						if (index + 1 < text.size() && text[index + 1] == quote)
							++index;
						else
							quote = '\0';
					}
				}
				else if (character == '\'' || character == '"')
					quote = character;
				else if (character == ';')
					return trim(text.substr(0, index));
			}
			return trim(text);
		}

		std::string canonical(std::string_view text)
		{
			return uppercase_identifier(trim(text));
		}

		bool valid_identifier(std::string_view text)
		{
			const auto value = trim(text);
			if (value.empty()) return false;
			const auto first = static_cast<unsigned char>(value.front());
			if (std::isalpha(first) == 0 && value.front() != '_' && value.front() != '@' &&
				value.front() != '$' && value.front() != '?')
				return false;
			return std::all_of(value.begin() + 1, value.end(), [](unsigned char character)
			{
				return std::isalnum(character) != 0 || character == '_' || character == '@' ||
					character == '$' || character == '?';
			});
		}

		std::string first_word(std::string_view line)
		{
			const auto content = trim(line);
			const auto end = content.find_first_of(" \t,");
			return uppercase_identifier(std::string_view(content).substr(0, end));
		}

		std::string rest_after_first(std::string_view line)
		{
			const auto content = trim(line);
			const auto end = content.find_first_of(" \t");
			return end == std::string::npos ? std::string{} : trim(std::string_view(content).substr(end));
		}

		std::vector<std::string> split_arguments(std::string_view text)
		{
			std::vector<std::string> result;
			std::size_t begin = 0;
			int nesting = 0;
			char quote = '\0';
			for (std::size_t index = 0; index < text.size(); ++index)
			{
				const char character = text[index];
				if (quote != '\0')
				{
					if (character == quote)
						quote = '\0';
					continue;
				}
				if (character == '\'' || character == '"')
					quote = character;
				else if (character == '(' || character == '[' || character == '<')
					++nesting;
				else if (character == ')' || character == ']' || character == '>')
					--nesting;
				else if (character == ',' && nesting == 0)
				{
					result.push_back(trim(text.substr(begin, index - begin)));
					begin = index + 1;
				}
			}
			if (begin < text.size() || !text.empty())
				result.push_back(trim(text.substr(begin)));
			return result;
		}

		std::string substitute_identifiers(std::string_view text,
			const std::unordered_map<std::string, std::string>& substitutions)
		{
			const auto resolve = [&](std::string value)
			{
				std::unordered_set<std::string> visited;
				while (visited.insert(canonical(value)).second)
				{
					const auto found = substitutions.find(canonical(value));
					if (found == substitutions.end()) break;
					value = found->second;
				}
				return value;
			};
			std::string result;
			for (std::size_t index = 0; index < text.size();)
			{
				const char character = text[index];
				if (character == '\'' || character == '"')
				{
					const char quote = character;
					result.push_back(text[index++]);
					while (index < text.size())
					{
						const char current = text[index++];
						result.push_back(current);
						if (current == quote)
						{
							if (index < text.size() && text[index] == quote)
								result.push_back(text[index++]);
							else break;
						}
					}
					continue;
				}
				const auto first = static_cast<unsigned char>(character);
				if (std::isalpha(first) != 0 || character == '_' || character == '@' || character == '$' || character == '?')
				{
					const auto begin = index++;
					while (index < text.size())
					{
						const auto next = static_cast<unsigned char>(text[index]);
						if (std::isalnum(next) == 0 && text[index] != '_' && text[index] != '@' && text[index] != '$' && text[index] != '?')
							break;
						++index;
					}
					const auto identifier = text.substr(begin, index - begin);
					result += resolve(std::string(identifier));
					continue;
				}
				result.push_back(character);
				++index;
			}
			return result;
		}

		std::vector<SourceLine> make_lines(std::string_view source, const std::string& file)
		{
			std::vector<SourceLine> lines;
			std::size_t begin = 0;
			std::uint32_t line_number = 1;
			while (begin < source.size())
			{
				const auto end = source.find_first_of("\r\n", begin);
				const auto length = end == std::string_view::npos ? source.size() - begin : end - begin;
				lines.push_back({ std::string(source.substr(begin, length)), { file, line_number, 1, {} } });
				if (end == std::string_view::npos)
					break;
				begin = end + 1;
				if (source[end] == '\r' && begin < source.size() && source[begin] == '\n')
					++begin;
				++line_number;
			}
			return lines;
		}

		std::string unquote(std::string value)
		{
			if (value.size() >= 2 && (value.front() == '\'' || value.front() == '"') &&
				value.back() == value.front())
				return value.substr(1, value.size() - 2);
			if (value.size() >= 2 && value.front() == '<' && value.back() == '>')
				return value.substr(1, value.size() - 2);
			return value;
		}

		Macro::Parameter parse_parameter(std::string declaration)
		{
			Macro::Parameter parameter;
			const auto default_separator = declaration.find(":=");
			if (default_separator != std::string::npos)
			{
				parameter.name = trim(std::string_view(declaration).substr(0, default_separator));
				parameter.default_value = trim(std::string_view(declaration).substr(default_separator + 2));
				if (parameter.default_value.size() >= 2 && parameter.default_value.front() == '<' &&
					parameter.default_value.back() == '>')
					parameter.default_value = parameter.default_value.substr(1, parameter.default_value.size() - 2);
				parameter.has_default = true;
				return parameter;
			}

			const auto required_separator = declaration.find(':');
			if (required_separator != std::string::npos)
			{
				parameter.name = trim(std::string_view(declaration).substr(0, required_separator));
				parameter.required = canonical(std::string_view(declaration).substr(required_separator + 1)) == "REQ";
				return parameter;
			}
			parameter.name = trim(declaration);
			return parameter;
		}

		bool is_block_opener(std::string_view line)
		{
			const auto word = first_word(line);
			return word == "MACRO" || word == "REPEAT" || word == "FOR" || word == "FORC" ||
				first_word(rest_after_first(line)) == "MACRO";
		}

		std::size_t collect_endm_block(const std::vector<SourceLine>& input, std::size_t begin,
			std::vector<SourceLine>& body)
		{
			std::size_t nested_blocks = 0;
			for (std::size_t index = begin; index < input.size(); ++index)
			{
				const auto word = first_word(input[index].text);
				if (word == "ENDM")
				{
					if (nested_blocks == 0)
						return index;
					--nested_blocks;
					body.push_back(input[index]);
				}
				else
				{
					if (is_block_opener(input[index].text))
						++nested_blocks;
					body.push_back(input[index]);
				}
			}
			return input.size();
		}

		bool parse_integer(std::string text, long long& value)
		{
			text = trim(text);
			int base = 10;
			if (text.size() > 2 && text[0] == '0' && (text[1] == 'x' || text[1] == 'X'))
			{
				text.erase(0, 2);
				base = 16;
			}
			else if (text.size() > 1 && (text.back() == 'h' || text.back() == 'H' || text.back() == 'b' ||
				text.back() == 'B' || text.back() == 'o' || text.back() == 'O' || text.back() == 'q' || text.back() == 'Q' ||
				text.back() == 'd' || text.back() == 'D'))
			{
				const char suffix = static_cast<char>(std::toupper(static_cast<unsigned char>(text.back())));
				base = suffix == 'H' ? 16 : suffix == 'B' ? 2 : suffix == 'D' ? 10 : 8;
				text.pop_back();
			}
			try
			{
				std::size_t consumed = 0;
				value = std::stoll(text, &consumed, base);
				return consumed == text.size();
			}
			catch (...)
			{
				return false;
			}
		}

		class Processor
		{
		public:
			Processor(const PreprocessorOptions& options, DiagnosticEngine& diagnostics)
				: options_(options), diagnostics_(diagnostics)
			{
				for (const auto& [name, value] : options.predefined_symbols)
					constants_[uppercase_identifier(name)] = value;
			}

			PreprocessedSource run(std::string_view source, std::string file_name)
			{
				std::vector<SourceLine> lines = make_lines(source, file_name);
				std::vector<SourceLine> expanded;
				expand_lines(lines, expanded, 0, file_name);
				return make_result(expanded);
			}

			PreprocessedSource run(std::span<const PreprocessorInput> inputs)
			{
				std::vector<SourceLine> expanded;
				for (const auto& input : inputs)
				{
					const auto lines = make_lines(input.source, input.file_name);
					expand_lines(lines, expanded, 0, input.file_name);
				}
				return make_result(expanded);
			}

		private:
			PreprocessedSource make_result(const std::vector<SourceLine>& expanded) const
			{
				PreprocessedSource result;
				for (const auto& line : expanded)
				{
					result.text += line.text;
					result.text.push_back('\n');
					result.line_locations.push_back(line.location);
				}
				return result;
			}

			const PreprocessorOptions& options_;
			DiagnosticEngine& diagnostics_;
			std::unordered_map<std::string, std::string> constants_;
			std::unordered_map<std::string, Macro> macros_;
			std::uint64_t expansion_id_{ 0 };

			bool evaluate(std::string expression, const SourceLocation& location)
			{
				expression = trim(expression);
				const auto resolve_constant = [&](std::string value)
				{
					std::unordered_set<std::string> visited;
					while (visited.insert(canonical(value)).second)
					{
						const auto symbol = constants_.find(canonical(value));
						if (symbol == constants_.end()) break;
						value = trim(symbol->second);
					}
					return value;
				};
				expression = resolve_constant(std::move(expression));
				std::size_t operation = expression.find_first_of("=<>!");
				std::size_t operation_length = operation == std::string::npos ? 0 :
					(expression.size() > operation + 1 && expression[operation + 1] == '=' ? 2 : 1);
				std::string op = operation == std::string::npos ? std::string{} :
					expression.substr(operation, operation_length);
				if (operation == std::string::npos)
				{
					static constexpr std::array<std::string_view, 6> word_operators{ "EQ", "NE", "LT", "LE", "GT", "GE" };
					for (std::size_t index = 0; index < expression.size() && operation == std::string::npos;)
					{
						if (std::isalpha(static_cast<unsigned char>(expression[index])) == 0)
						{
							++index;
							continue;
						}
						const auto begin = index++;
						while (index < expression.size() &&
							(std::isalnum(static_cast<unsigned char>(expression[index])) != 0 || expression[index] == '_'))
							++index;
						const auto token = uppercase_identifier(std::string_view(expression).substr(begin, index - begin));
						if (std::find(word_operators.begin(), word_operators.end(), token) != word_operators.end())
						{
							operation = begin;
							operation_length = index - begin;
							op = token;
						}
					}
				}
				if (operation != std::string::npos)
				{
					auto left_text = trim(std::string_view(expression).substr(0, operation));
					auto right_text = trim(std::string_view(expression).substr(operation + operation_length));
					left_text = resolve_constant(std::move(left_text));
					right_text = resolve_constant(std::move(right_text));
					long long left = 0;
					long long right = 0;
					if (!parse_integer(left_text, left) || !parse_integer(right_text, right))
					{
						diagnostics_.report(DiagCode::InvalidConditional, Severity::Error,
							"conditional expression must contain integer operands", location);
						return false;
					}
					if (op == "=" || op == "==" || op == "EQ") return left == right;
					if (op == "!=" || op == "NE") return left != right;
					if (op == "<" || op == "LT") return left < right;
					if (op == ">" || op == "GT") return left > right;
					if (op == "<=" || op == "LE") return left <= right;
					if (op == ">=" || op == "GE") return left >= right;
				}
				long long value = 0;
				if (!parse_integer(expression, value))
				{
					diagnostics_.report(DiagCode::InvalidConditional, Severity::Error,
						"invalid conditional expression", location);
					return false;
				}
				return value != 0;
			}

			bool condition(const std::string& directive, const std::string& argument, const SourceLocation& location)
			{
				const auto value = trim(argument);
				if (directive == "IF" || directive == "IFE")
				{
					const bool result = evaluate(value, location);
					return directive == "IFE" ? !result : result;
				}
				if (directive == "IFDEF")
					return constants_.contains(canonical(value)) || macros_.contains(canonical(value));
				if (directive == "IFNDEF")
					return !constants_.contains(canonical(value)) && !macros_.contains(canonical(value));
				if (directive == "IFB") return value.empty() || value == "<>";
				if (directive == "IFNB") return !value.empty() && value != "<>";
				if (directive == "IFIDNI")
				{
					const auto args = split_arguments(value);
					return args.size() == 2 && canonical(unquote(args[0])) == canonical(unquote(args[1]));
				}
				return false;
			}

			std::filesystem::path resolve_include(const std::string& name, const std::string& parent)
			{
				std::filesystem::path requested(unquote(name));
				if (requested.is_relative() && !parent.empty())
				{
					auto candidate = std::filesystem::path(parent).parent_path() / requested;
					if (std::filesystem::exists(candidate)) return candidate;
				}
				if (std::filesystem::exists(requested)) return requested;
				for (const auto& directory : options_.include_directories)
				{
					auto candidate = directory / requested;
					if (std::filesystem::exists(candidate)) return candidate;
				}
				return {};
			}

			void append_expansion(const std::vector<SourceLine>& body, const std::vector<Macro::Parameter>& parameters,
				const std::vector<std::string>& arguments, const SourceLocation& call_location,
				const std::string& macro_name, std::vector<SourceLine>& result, std::uint32_t depth,
				const std::string& current_file)
			{
				if (depth > options_.maximum_expansion_depth)
				{
					diagnostics_.report(DiagCode::UnterminatedConstruct, Severity::Error,
						"macro expansion depth limit exceeded", call_location);
					return;
				}
				const auto expansion = ++expansion_id_;
				if (arguments.size() > parameters.size())
				{
					diagnostics_.report(DiagCode::InvalidMacroArguments, Severity::Error,
						"too many arguments for macro " + macro_name, call_location);
					return;
				}
				std::unordered_map<std::string, std::string> substitutions;
				for (std::size_t index = 0; index < parameters.size(); ++index)
				{
					const auto& parameter = parameters[index];
					const bool has_argument = index < arguments.size() && !arguments[index].empty();
					if (!has_argument && parameter.required)
					{
						diagnostics_.report(DiagCode::InvalidMacroArguments, Severity::Error,
							"missing required argument " + parameter.name + " for macro " + macro_name, call_location);
						return;
					}
					const auto value = has_argument ? arguments[index] :
						(parameter.has_default ? parameter.default_value : std::string{});
					substitutions[canonical(parameter.name)] = value;
				}
				std::vector<SourceLine> expanded_body;
				for (const auto& line : body)
				{
					if (first_word(line.text) == "LOCAL")
					{
						for (const auto& local : split_arguments(rest_after_first(line.text)))
						substitutions[canonical(local)] = "__MLOCAL" + std::to_string(expansion) + "_" + canonical(local);
						continue;
					}
					auto replaced = substitute_identifiers(line.text, substitutions);
					auto expanded_line = line;
					expanded_line.text = std::move(replaced);
					expanded_line.location.macro_stack = call_location.macro_stack;
					expanded_line.location.macro_stack.push_back({ macro_name, call_location.file,
						call_location.line, call_location.column });
					expanded_body.push_back(std::move(expanded_line));
				}
				expand_lines(expanded_body, result, depth, current_file);
			}

			void expand_lines(const std::vector<SourceLine>& input, std::vector<SourceLine>& output,
				std::uint32_t depth, const std::string& current_file)
			{
				if (depth > options_.maximum_expansion_depth)
				{
					const auto location = input.empty() ? SourceLocation{ current_file, 1, 1, {} } : input.front().location;
					diagnostics_.report(DiagCode::UnterminatedConstruct, Severity::Error,
						"preprocessor expansion depth limit exceeded", location);
					return;
				}
				std::vector<SourceLine> uncommented;
				uncommented.reserve(input.size());
				for (const auto& source_line : input)
				{
					auto line = source_line;
					line.text = strip_comment(line.text);
					uncommented.push_back(std::move(line));
				}
				std::vector<ConditionalFrame> conditional_stack;
				bool active = true;
				for (std::size_t index = 0; index < uncommented.size(); ++index)
				{
					const auto& line = uncommented[index];
					const auto word = first_word(line.text);
					auto argument = rest_after_first(line.text);
					std::string declaration_name;
					const auto declaration_command = first_word(argument);
					if (declaration_command == "MACRO" || declaration_command == "EQU" || declaration_command == "TEXTEQU")
					{
						declaration_name = word;
						argument = rest_after_first(argument);
					}
					const auto command = declaration_name.empty() ? word : declaration_command;
					if (command == "IF" || command == "IFE" || command == "IFDEF" || command == "IFNDEF" ||
						command == "IFB" || command == "IFNB" || command == "IFIDNI")
					{
						const bool branch_condition = active && condition(command, argument, line.location);
						conditional_stack.push_back({ active, branch_condition, false, line.location });
						active = branch_condition;
						continue;
					}
					if (command == "ELSEIF")
					{
						if (conditional_stack.empty())
						{
							diagnostics_.report(DiagCode::InvalidConditional, Severity::Error,
								"ELSEIF without matching conditional", line.location);
							continue;
						}
						auto& frame = conditional_stack.back();
						if (frame.else_seen)
						{
							diagnostics_.report(DiagCode::InvalidConditional, Severity::Error,
								"ELSEIF after ELSE in conditional block", line.location);
							active = false;
							continue;
						}
						const bool branch_condition = frame.parent_active && !frame.branch_taken &&
							condition("IF", argument, line.location);
						frame.branch_taken = frame.branch_taken || branch_condition;
						active = branch_condition;
						continue;
					}
					if (command == "ELSE")
					{
						if (conditional_stack.empty())
						{
							diagnostics_.report(DiagCode::InvalidConditional, Severity::Error,
								"ELSE without matching conditional", line.location);
						}
						else
						{
							auto& frame = conditional_stack.back();
							if (frame.else_seen)
							{
								diagnostics_.report(DiagCode::InvalidConditional, Severity::Error,
									"duplicate ELSE in conditional block", line.location);
							}
							else
							{
								frame.else_seen = true;
								active = frame.parent_active && !frame.branch_taken;
								frame.branch_taken = true;
							}
						}
						continue;
					}
					if (command == "ENDIF")
					{
						if (conditional_stack.empty())
							diagnostics_.report(DiagCode::InvalidConditional, Severity::Error,
								"ENDIF without matching conditional", line.location);
						else
						{
							active = conditional_stack.back().parent_active;
							conditional_stack.pop_back();
						}
						continue;
					}
					if (!active)
						continue;

					if (command == "MACRO")
					{
						const auto header_name = declaration_name.empty() ? first_word(argument) : declaration_name;
						Macro macro;
						const auto parameters_text = declaration_name.empty() ? rest_after_first(argument) : argument;
						if (!parameters_text.empty())
							for (auto& parameter : split_arguments(parameters_text))
								macro.parameters.push_back(parse_parameter(std::move(parameter)));
					const auto end = collect_endm_block(uncommented, index + 1, macro.body);
						if (end == uncommented.size())
							diagnostics_.report(DiagCode::UnterminatedConstruct, Severity::Error,
								"macro is missing ENDM", line.location);
						else index = end;
						macros_[canonical(header_name)] = std::move(macro);
						continue;
					}
				if ((word == "REPEAT" || word == "FOR" || word == "FORC") && !word.empty())
				{
					std::vector<SourceLine> body;
					const auto end = collect_endm_block(uncommented, index + 1, body);
					if (end == uncommented.size())
					{
						diagnostics_.report(DiagCode::UnterminatedConstruct, Severity::Error,
							"iteration block is missing ENDM", line.location);
						continue;
					}
					index = end;
					if (word == "REPEAT")
					{
						long long count = 0;
						if (!parse_integer(argument, count) || count < 0 || count > 100000)
						{
							diagnostics_.report(DiagCode::InvalidMacroArguments, Severity::Error,
								"REPEAT requires a nonnegative bounded count", line.location);
						continue;
						}
						for (long long repeat = 0; repeat < count; ++repeat)
							expand_lines(body, output, depth + 1, current_file);
					}
					else
					{
						const auto equals = argument.find('=');
						std::string variable;
						std::string value_text;
						if (equals != std::string::npos)
						{
							if (argument.find('=', equals + 1) != std::string::npos)
							{
								diagnostics_.report(DiagCode::InvalidMacroArguments, Severity::Error,
									word + " requires a variable and one list/source expression", line.location);
								continue;
							}
							variable = trim(std::string_view(argument).substr(0, equals));
							value_text = trim(std::string_view(argument).substr(equals + 1));
						}
						else
						{
							const auto args = split_arguments(argument);
							if (args.size() != 2)
							{
								diagnostics_.report(DiagCode::InvalidMacroArguments, Severity::Error,
									word + " requires exactly two comma-separated operands", line.location);
								continue;
							}
							variable = args.front();
							value_text = args[1];
						}
						if (!valid_identifier(variable) || value_text.empty())
						{
							diagnostics_.report(DiagCode::InvalidMacroArguments, Severity::Error,
								word + " requires a valid variable and a nonempty list/source expression", line.location);
							continue;
						}
					if (value_text.size() >= 2 && value_text.front() == '<' && value_text.back() == '>')
						value_text = value_text.substr(1, value_text.size() - 2);
					const auto values = split_arguments(value_text);
						std::vector<std::string> iterations;
						if (word == "FORC")
						{
							const auto source_value = unquote(value_text);
						for (const char character : source_value) iterations.emplace_back(1, character);
						}
						else iterations = values;
						for (const auto& value : iterations)
						{
							Macro temporary{ { { variable, {}, false, false } }, body, {} };
							append_expansion(temporary.body, temporary.parameters, { value }, line.location, word,
								output, depth + 1, current_file);
						}
					}
					continue;
				}

				if (word == "INCLUDE")
				{
					const auto path = resolve_include(argument, current_file);
					std::ifstream stream(path, std::ios::binary);
					if (!path.empty() && stream)
					{
						std::ostringstream contents;
						contents << stream.rdbuf();
						const auto included = make_lines(contents.str(), path.string());
						expand_lines(included, output, depth + 1, path.string());
					}
					else
						diagnostics_.report(DiagCode::FileReadFailure, Severity::Error,
							"unable to open INCLUDE file " + unquote(argument), line.location);
					continue;
				}
				if (command == "EQU" || command == "TEXTEQU")
				{
					const auto separator = line.text.find_first_of(" \t");
					const auto name = declaration_name.empty() ? (separator == std::string::npos ? std::string{} : trim(std::string_view(line.text).substr(0, separator))) : declaration_name;
					constants_[canonical(name)] = command == "TEXTEQU" ? unquote(argument) : argument;
					continue;
				}
				const auto equal = line.text.find('=');
				if (equal != std::string::npos && line.text.find_first_not_of(" \t") == 0)
				{
					constants_[canonical(line.text.substr(0, equal))] = trim(std::string_view(line.text).substr(equal + 1));
					continue;
				}

				const auto macro = macros_.find(command);
				if (macro != macros_.end())
				{
					append_expansion(macro->second.body, macro->second.parameters,
						split_arguments(argument), line.location, command, output, depth + 1, current_file);
					continue;
				}

				auto substituted = substitute_identifiers(line.text, constants_);
				auto result = line;
				result.text = std::move(substituted);
				output.push_back(std::move(result));
			}
				for (const auto& frame : conditional_stack)
					diagnostics_.report(DiagCode::InvalidConditional, Severity::Error,
						"conditional block is missing ENDIF", frame.location);
		}
	};
	}

	Preprocessor::Preprocessor(PreprocessorOptions options, DiagnosticEngine& diagnostics)
		: options_(std::move(options)), diagnostics_(diagnostics)
	{
	}

	PreprocessedSource Preprocessor::process(std::string_view source, std::string file_name)
	{
		return Processor(options_, diagnostics_).run(source, std::move(file_name));
	}

	PreprocessedSource Preprocessor::process(std::span<const PreprocessorInput> inputs)
	{
		return Processor(options_, diagnostics_).run(inputs);
	}
}
