#include "pch.h"
#include "Preprocessor.h"

#include <unordered_set>

namespace jwrc2
{
	namespace
	{
		constexpr std::size_t maximum_include_depth = 64;
		constexpr std::size_t maximum_macro_depth = 64;

		struct Macro
		{
			bool function_like = false;
			std::vector<std::string> parameters;
			std::string replacement;
		};

		struct Conditional
		{
			bool parent_active = true;
			bool condition = false;
			bool saw_else = false;
			SourceLocation location;
		};

		bool is_identifier_start(unsigned char character)
		{
			return std::isalpha(character) != 0 || character == '_';
		}

		bool is_identifier_continue(unsigned char character)
		{
			return is_identifier_start(character) || std::isdigit(character) != 0;
		}

		std::string_view trim(std::string_view text)
		{
			while (!text.empty() && std::isspace(static_cast<unsigned char>(text.front())) != 0)
			{
				text.remove_prefix(1);
			}
			while (!text.empty() && std::isspace(static_cast<unsigned char>(text.back())) != 0)
			{
				text.remove_suffix(1);
			}
			return text;
		}

		std::unordered_map<std::string, std::string> builtin_definitions()
		{
			return {
				{ "WS_OVERLAPPED", "0x00000000L" },
				{ "WS_POPUP", "0x80000000L" },
				{ "WS_CHILD", "0x40000000L" },
				{ "WS_MINIMIZE", "0x20000000L" },
				{ "WS_VISIBLE", "0x10000000L" },
				{ "WS_DISABLED", "0x08000000L" },
				{ "WS_CLIPSIBLINGS", "0x04000000L" },
				{ "WS_CLIPCHILDREN", "0x02000000L" },
				{ "WS_MAXIMIZE", "0x01000000L" },
				{ "WS_CAPTION", "0x00C00000L" },
				{ "WS_BORDER", "0x00800000L" },
				{ "WS_DLGFRAME", "0x00400000L" },
				{ "WS_VSCROLL", "0x00200000L" },
				{ "WS_HSCROLL", "0x00100000L" },
				{ "WS_SYSMENU", "0x00080000L" },
				{ "WS_THICKFRAME", "0x00040000L" },
				{ "WS_GROUP", "0x00020000L" },
				{ "WS_TABSTOP", "0x00010000L" },
				{ "WS_MINIMIZEBOX", "0x00020000L" },
				{ "WS_MAXIMIZEBOX", "0x00010000L" },
				{ "WS_OVERLAPPEDWINDOW", "(WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_THICKFRAME | WS_MINIMIZEBOX | WS_MAXIMIZEBOX)" },
				{ "WS_POPUPWINDOW", "(WS_POPUP | WS_BORDER | WS_SYSMENU)" },
				{ "WS_CHILDWINDOW", "WS_CHILD" },
				{ "DS_ABSALIGN", "0x0001L" },
				{ "DS_SYSMODAL", "0x0002L" },
				{ "DS_LOCALEDIT", "0x0020L" },
				{ "DS_SETFONT", "0x0040L" },
				{ "DS_MODALFRAME", "0x0080L" },
				{ "DS_NOIDLEMSG", "0x0100L" },
				{ "DS_SETFOREGROUND", "0x0200L" },
				{ "DS_3DLOOK", "0x0004L" },
				{ "DS_FIXEDSYS", "0x0008L" },
				{ "DS_NOFAILCREATE", "0x0010L" },
				{ "DS_CONTROL", "0x0400L" },
				{ "DS_CENTER", "0x0800L" },
				{ "DS_CENTERMOUSE", "0x1000L" },
				{ "DS_CONTEXTHELP", "0x2000L" },
				{ "IDOK", "1" },
				{ "IDCANCEL", "2" },
				{ "RT_CURSOR", "1" },
				{ "RT_BITMAP", "2" },
				{ "RT_ICON", "3" },
				{ "RT_MENU", "4" },
				{ "RT_DIALOG", "5" },
				{ "RT_STRING", "6" },
				{ "RT_FONTDIR", "7" },
				{ "RT_FONT", "8" },
				{ "RT_ACCELERATOR", "9" },
				{ "RT_RCDATA", "10" },
				{ "RT_MESSAGETABLE", "11" },
				{ "RT_GROUP_CURSOR", "12" },
				{ "RT_GROUP_ICON", "14" },
				{ "RT_VERSION", "16" },
				{ "RT_DLGINCLUDE", "17" },
				{ "RT_PLUGPLAY", "19" },
				{ "RT_VXD", "20" },
				{ "RT_ANICURSOR", "21" },
				{ "RT_ANIICON", "22" },
				{ "RT_HTML", "23" },
				{ "RT_MANIFEST", "24" }
			};
		}

		std::string remove_comments(std::string_view source, const std::filesystem::path& path, std::vector<Diagnostic>& diagnostics)
		{
			enum class State { normal, block_comment, line_comment, string_literal, character_literal };
			State state = State::normal;
			std::string result(source);
			std::size_t line = 1;
			std::size_t column = 1;
			std::size_t comment_line = 1;
			std::size_t comment_column = 1;

			for (std::size_t index = 0; index < source.size(); ++index)
			{
				const char character = source[index];
				const char next = index + 1 < source.size() ? source[index + 1] : '\0';

				if (state == State::block_comment)
				{
					if (character == '*' && next == '/')
					{
						result[index] = ' ';
						result[index + 1] = ' ';
						++index;
						++column;
						state = State::normal;
					}
					else if (character != '\n')
					{
						result[index] = ' ';
					}
				}
				else if (state == State::line_comment)
				{
					if (character == '\n')
					{
						state = State::normal;
					}
					else
					{
						result[index] = ' ';
					}
				}
				else if (state == State::string_literal || state == State::character_literal)
				{
					if (character == '\\' && index + 1 < source.size())
					{
						++index;
						++column;
					}
					else if ((state == State::string_literal && character == '"') ||
						(state == State::character_literal && character == '\''))
					{
						state = State::normal;
					}
				}
				else if (character == '/' && next == '*')
				{
					comment_line = line;
					comment_column = column;
					result[index] = ' ';
					result[index + 1] = ' ';
					++index;
					++column;
					state = State::block_comment;
				}
				else if (character == '/' && next == '/')
				{
					result[index] = ' ';
					result[index + 1] = ' ';
					++index;
					++column;
					state = State::line_comment;
				}
				else if (character == '"')
				{
					state = State::string_literal;
				}
				else if (character == '\'')
				{
					state = State::character_literal;
				}

				if (character == '\n')
				{
					++line;
					column = 1;
				}
				else
				{
					++column;
				}
			}

			if (state == State::block_comment)
			{
				diagnostics.push_back({ { path, comment_line, comment_column }, "unterminated block comment" });
			}
			return result;
		}

		bool parse_macro_arguments(
			std::string_view text,
			std::size_t open_paren,
			std::vector<std::string>& arguments,
			std::size_t& after_call)
		{
			if (open_paren >= text.size() || text[open_paren] != '(')
			{
				return false;
			}

			std::size_t start = open_paren + 1;
			std::size_t depth = 1;
			char quote = '\0';
			bool escaped = false;
			for (std::size_t index = start; index < text.size(); ++index)
			{
				const char character = text[index];
				if (quote != '\0')
				{
					if (escaped)
					{
						escaped = false;
					}
					else if (character == '\\')
					{
						escaped = true;
					}
					else if (character == quote)
					{
						quote = '\0';
					}
					continue;
				}

				if (character == '"' || character == '\'')
				{
					quote = character;
				}
				else if (character == '(')
				{
					++depth;
				}
				else if (character == ')')
				{
					--depth;
					if (depth == 0)
					{
						const std::string_view final_argument = trim(text.substr(start, index - start));
						if (!final_argument.empty() || !arguments.empty())
						{
							arguments.emplace_back(final_argument);
						}
						after_call = index + 1;
						return true;
					}
				}
				else if (character == ',' && depth == 1)
				{
					arguments.emplace_back(trim(text.substr(start, index - start)));
					start = index + 1;
				}
			}
			return false;
		}

		std::string substitute_parameters(
			std::string_view replacement,
			const std::vector<std::string>& parameters,
			const std::vector<std::string>& arguments)
		{
			std::unordered_map<std::string, std::string_view> substitutions;
			for (std::size_t index = 0; index < parameters.size(); ++index)
			{
				substitutions.emplace(parameters[index], arguments[index]);
			}

			std::string output;
			char quote = '\0';
			bool escaped = false;
			for (std::size_t index = 0; index < replacement.size();)
			{
				const char character = replacement[index];
				if (quote != '\0')
				{
					output.push_back(character);
					++index;
					if (escaped)
					{
						escaped = false;
					}
					else if (character == '\\')
					{
						escaped = true;
					}
					else if (character == quote)
					{
						quote = '\0';
					}
					continue;
				}

				if (character == '"' || character == '\'')
				{
					quote = character;
					output.push_back(character);
					++index;
					continue;
				}
				if (is_identifier_start(static_cast<unsigned char>(character)))
				{
					const std::size_t start = index++;
					while (index < replacement.size() && is_identifier_continue(static_cast<unsigned char>(replacement[index])))
					{
						++index;
					}
					const std::string name(replacement.substr(start, index - start));
					const auto found = substitutions.find(name);
					if (found != substitutions.end())
					{
						output.append(found->second);
					}
					else
					{
						output.append(name);
					}
					continue;
				}
				output.push_back(character);
				++index;
			}
			return output;
		}

		bool expand_text(
			std::string_view text,
			const std::unordered_map<std::string, Macro>& macros,
			std::unordered_set<std::string> disabled,
			std::size_t depth,
			std::string& output,
			std::string& error)
		{
			if (depth > maximum_macro_depth)
			{
				error = "macro expansion depth exceeded";
				return false;
			}

			char quote = '\0';
			bool escaped = false;
			for (std::size_t index = 0; index < text.size();)
			{
				const char character = text[index];
				if (quote != '\0')
				{
					output.push_back(character);
					++index;
					if (escaped)
					{
						escaped = false;
					}
					else if (character == '\\')
					{
						escaped = true;
					}
					else if (character == quote)
					{
						quote = '\0';
					}
					continue;
				}

				if (character == '"' || character == '\'')
				{
					quote = character;
					output.push_back(character);
					++index;
					continue;
				}
				if (!is_identifier_start(static_cast<unsigned char>(character)))
				{
					output.push_back(character);
					++index;
					continue;
				}

				const std::size_t token_start = index++;
				while (index < text.size() && is_identifier_continue(static_cast<unsigned char>(text[index])))
				{
					++index;
				}
				const std::string name(text.substr(token_start, index - token_start));
				const auto found = macros.find(name);
				if (found == macros.end() || disabled.contains(name))
				{
					output.append(name);
					continue;
				}

				Macro macro = found->second;
				if (macro.function_like)
				{
					if (index >= text.size() || text[index] != '(')
					{
						output.append(name);
						continue;
					}

					std::vector<std::string> arguments;
					std::size_t after_call = index;
					if (!parse_macro_arguments(text, index, arguments, after_call))
					{
						error = "unterminated invocation of macro " + name;
						return false;
					}
					if (arguments.size() != macro.parameters.size())
					{
						error = "macro " + name + " expects " + std::to_string(macro.parameters.size()) + " arguments";
						return false;
					}
					macro.replacement = substitute_parameters(macro.replacement, macro.parameters, arguments);
					index = after_call;
				}

				disabled.insert(name);
				if (!expand_text(macro.replacement, macros, disabled, depth + 1, output, error))
				{
					return false;
				}
			}
			return true;
		}

		class Processor
		{
		public:
			explicit Processor(const PreprocessorOptions& options)
				: options_(options), macros_(make_macros(options))
			{
			}

			PreprocessOutput run(std::string_view source, const std::filesystem::path& path)
			{
				process_source(source, path, 0);
				return std::move(output_);
			}

			PreprocessOutput run_file(const std::filesystem::path& path)
			{
				process_file(path, 0, {});
				return std::move(output_);
			}

		private:
			static std::unordered_map<std::string, Macro> make_macros(const PreprocessorOptions& options)
			{
				std::unordered_map<std::string, Macro> macros;
				for (auto& [name, value] : builtin_definitions())
				{
					macros.emplace(name, Macro{ false, {}, std::move(value) });
				}
				for (const auto& [name, value] : options.definitions)
				{
					macros[name] = Macro{ false, {}, value };
				}
				return macros;
			}

			void add_diagnostic(const std::filesystem::path& path, std::size_t line, std::size_t column, std::string message)
			{
				output_.diagnostics.push_back({ { path, line, column }, std::move(message) });
			}

			void emit_line(std::string_view line, const std::filesystem::path& path, std::size_t source_line)
			{
				output_.text.append(line);
				output_.text.push_back('\n');
				output_.line_locations.push_back({ path, source_line, 1 });
			}

			bool define_macro(std::string_view definition, const std::filesystem::path& path, std::size_t line)
			{
				definition = trim(definition);
				std::size_t length = 0;
				while (length < definition.size() && is_identifier_continue(static_cast<unsigned char>(definition[length])))
				{
					++length;
				}
				if (length == 0 || !is_identifier_start(static_cast<unsigned char>(definition.front())))
				{
					add_diagnostic(path, line, 1, "#define requires an identifier");
					return false;
				}

				const std::string name(definition.substr(0, length));
				std::size_t cursor = length;
				Macro macro;
				if (cursor < definition.size() && definition[cursor] == '(')
				{
					macro.function_like = true;
					++cursor;
					while (cursor < definition.size())
					{
						while (cursor < definition.size() && std::isspace(static_cast<unsigned char>(definition[cursor])) != 0)
						{
							++cursor;
						}
						if (cursor < definition.size() && definition[cursor] == ')')
						{
							++cursor;
						break;
						}

						const std::size_t parameter_start = cursor;
						while (cursor < definition.size() && is_identifier_continue(static_cast<unsigned char>(definition[cursor])))
						{
							++cursor;
						}
						if (parameter_start == cursor || !is_identifier_start(static_cast<unsigned char>(definition[parameter_start])))
						{
							add_diagnostic(path, line, cursor + 1, "invalid #define parameter list");
						return false;
						}
						macro.parameters.emplace_back(definition.substr(parameter_start, cursor - parameter_start));
						while (cursor < definition.size() && std::isspace(static_cast<unsigned char>(definition[cursor])) != 0)
						{
							++cursor;
						}
						if (cursor < definition.size() && definition[cursor] == ',')
						{
							++cursor;
						continue;
						}
						if (cursor < definition.size() && definition[cursor] == ')')
						{
							++cursor;
							break;
						}
						add_diagnostic(path, line, cursor + 1, "expected ',' or ')' in #define parameter list");
						return false;
					}
					if (cursor > definition.size() || (cursor == definition.size() && (definition.empty() || definition.back() != ')')))
					{
						add_diagnostic(path, line, definition.size() + 1, "unterminated #define parameter list");
						return false;
					}
				}

				macro.replacement = std::string(trim(definition.substr(cursor)));
				macros_[name] = std::move(macro);
				return true;
			}

			std::optional<std::filesystem::path> resolve_include(
				std::string_view requested,
				bool quoted,
				const std::filesystem::path& parent) const
			{
				const std::filesystem::path include_path(requested);
				std::vector<std::filesystem::path> candidates;
				if (include_path.is_absolute())
				{
					candidates.push_back(include_path);
				}
				else
				{
				if (quoted)
				{
					candidates.push_back(parent / include_path);
				}
				for (const std::filesystem::path& directory : options_.include_paths)
				{
					candidates.push_back(directory / include_path);
				}
				if (candidates.empty())
				{
					candidates.push_back(include_path);
				}
				}

				for (const auto& candidate : candidates)
				{
					std::error_code error_code;
					if (std::filesystem::is_regular_file(candidate, error_code))
					{
						return std::filesystem::absolute(candidate, error_code).lexically_normal();
					}
				}
				return std::nullopt;
			}

			void process_file(const std::filesystem::path& path, std::size_t depth, const SourceLocation& include_location)
			{
				if (depth > maximum_include_depth)
				{
					add_diagnostic(include_location.file.empty() ? path : include_location.file,
						include_location.line, include_location.column, "include nesting limit exceeded");
					return;
				}

				std::error_code error_code;
				const std::filesystem::path normalized = std::filesystem::absolute(path, error_code).lexically_normal();
				const std::string key = (error_code ? path : normalized).string();
				if (include_stack_.contains(key))
				{
					add_diagnostic(include_location.file.empty() ? path : include_location.file,
						include_location.line, include_location.column, "recursive include detected: " + path.string());
					return;
				}

				std::ifstream input(path, std::ios::binary);
				if (!input)
				{
					add_diagnostic(include_location.file.empty() ? path : include_location.file,
						include_location.line, include_location.column, "unable to open include file: " + path.string());
					return;
				}
				std::string contents((std::istreambuf_iterator<char>(input)), std::istreambuf_iterator<char>());
				include_stack_.insert(key);
				process_source(contents, path, depth);
				include_stack_.erase(key);
			}

			void process_source(std::string_view source, const std::filesystem::path& path, std::size_t depth)
			{
				std::vector<Diagnostic> comment_diagnostics;
				const std::string uncommented = remove_comments(source, path, comment_diagnostics);
				output_.diagnostics.insert(output_.diagnostics.end(), comment_diagnostics.begin(), comment_diagnostics.end());

				std::vector<Conditional> conditionals;
				bool active = true;
				std::size_t line_number = 1;
				std::size_t start = 0;
				while (start < uncommented.size())
				{
					const std::size_t newline = uncommented.find('\n', start);
					const std::size_t end = newline == std::string::npos ? uncommented.size() : newline;
					std::string_view line(uncommented.data() + start, end - start);
					if (!line.empty() && line.back() == '\r')
					{
						line.remove_suffix(1);
					}
					const std::string_view content = trim(line);
					if (content.empty() || content.front() != '#')
					{
						if (active)
						{
						std::string expanded;
						std::string error;
						if (expand_text(line, macros_, {}, 0, expanded, error))
						{
							emit_line(expanded, path, line_number);
						}
						else
						{
							add_diagnostic(path, line_number, 1, std::move(error));
							emit_line({}, path, line_number);
						}
					}
					else
					{
						emit_line({}, path, line_number);
					}
				}
					else
					{
						std::string_view directive_text = trim(content.substr(1));
						std::size_t directive_length = 0;
						while (directive_length < directive_text.size() && is_identifier_continue(static_cast<unsigned char>(directive_text[directive_length])))
						{
							++directive_length;
						}
						const std::string_view directive = directive_text.substr(0, directive_length);
						const std::string_view rest = trim(directive_text.substr(directive_length));
						const SourceLocation location{ path, line_number, 1 };

						if (directive == "ifdef" || directive == "ifndef")
						{
							const bool defined = macros_.contains(std::string(rest));
						const bool condition = directive == "ifdef" ? defined : !defined;
						conditionals.push_back({ active, condition, false, location });
						active = active && condition;
					}
						else if (directive == "else")
						{
							if (conditionals.empty())
							{
								add_diagnostic(path, line_number, 1, "#else without matching #ifdef or #ifndef");
							}
							else if (conditionals.back().saw_else)
							{
								add_diagnostic(path, line_number, 1, "duplicate #else");
							}
							else
							{
								conditionals.back().saw_else = true;
								active = conditionals.back().parent_active && !conditionals.back().condition;
							}
						}
						else if (directive == "endif")
						{
							if (conditionals.empty())
							{
								add_diagnostic(path, line_number, 1, "#endif without matching #ifdef or #ifndef");
							}
							else
							{
								active = conditionals.back().parent_active;
								conditionals.pop_back();
							}
						}
						else if (!active)
						{
						}
						else if (directive == "define")
						{
							define_macro(rest, path, line_number);
						}
						else if (directive == "undef")
						{
							macros_.erase(std::string(rest));
						}
						else if (directive == "include")
						{
							std::string expanded;
						std::string error;
						if (!expand_text(rest, macros_, {}, 0, expanded, error))
							{
							add_diagnostic(path, line_number, 1, std::move(error));
							}
							else
							{
								const std::string_view include = trim(expanded);
								if (include.size() < 2 || (include.front() != '"' && include.front() != '<'))
								{
									add_diagnostic(path, line_number, 1, "invalid #include path");
								}
								else
								{
									const char closing = include.front() == '"' ? '"' : '>';
									const std::size_t close = include.find(closing, 1);
									if (close == std::string_view::npos || !trim(include.substr(close + 1)).empty())
									{
										add_diagnostic(path, line_number, 1, "invalid #include path");
									}
									else
									{
										const auto resolved = resolve_include(include.substr(1, close - 1), include.front() == '"', path.parent_path());
										if (!resolved)
										{
											add_diagnostic(path, line_number, 1, "include file not found: " + std::string(include.substr(1, close - 1)));
										}
										else
										{
											emit_line({}, path, line_number);
											process_file(*resolved, depth + 1, location);
										}
									}
								}
							}
						}
						else if (directive != "pragma")
						{
							add_diagnostic(path, line_number, 1, "unsupported preprocessor directive: #" + std::string(directive));
						}
						emit_line({}, path, line_number);
					}

					if (newline == std::string::npos)
					{
						break;
					}
					start = newline + 1;
					++line_number;
				}

				for (const Conditional& conditional : conditionals)
				{
					add_diagnostic(conditional.location.file, conditional.location.line, conditional.location.column,
						"unterminated conditional directive");
				}
			}

			const PreprocessorOptions& options_;
			std::unordered_map<std::string, Macro> macros_;
			std::unordered_set<std::string> include_stack_;
			PreprocessOutput output_;
		};
	}

	PreprocessOutput preprocess_source(
		std::string_view source,
		const std::filesystem::path& source_path,
		const PreprocessorOptions& options)
	{
		Processor processor(options);
		return processor.run(source, source_path);
	}

	PreprocessOutput preprocess_file(
		const std::filesystem::path& source_path,
		const PreprocessorOptions& options)
	{
		Processor processor(options);
		return processor.run_file(source_path);
	}
}
