#include "pch.h"
#include "parser.hpp"

#include "lexer.hpp"

#include <sstream>

namespace assemblerlib
{
	namespace
	{
		std::string trim_line(std::string_view text)
		{
			const auto begin = text.find_first_not_of(" \t\r\n");
			if (begin == std::string_view::npos) return {};
			const auto end = text.find_last_not_of(" \t\r\n");
			return std::string(text.substr(begin, end - begin + 1));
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
					return trim_line(text.substr(0, index));
			}
			return trim_line(text);
		}

		bool is_reservation_directive(const std::string& word)
		{
			return word == "RESB" || word == "RESW" || word == "RESD" || word == "RESQ";
		}

		std::string upper(std::string_view text)
		{
			return uppercase_identifier(text);
		}

		std::string first_word(std::string_view text)
		{
			const auto value = trim_line(text);
			const auto end = value.find_first_of(" \t,");
			return upper(std::string_view(value).substr(0, end));
		}

		std::string tail(std::string_view text)
		{
			const auto value = trim_line(text);
			const auto end = value.find_first_of(" \t");
			return end == std::string::npos ? std::string{} : trim_line(std::string_view(value).substr(end));
		}

		bool is_data_directive(const std::string& word)
		{
			return word == "DB" || word == "DW" || word == "DD" || word == "DQ" ||
				word == "DT" || word == "TBYTE" || word == "OWORD" || word == "YWORD" || word == "FARPTR" ||
				word == "REAL4" || word == "REAL8";
		}

		bool is_cpu_directive(const std::string& word)
		{
			static const std::vector<std::string> directives{
				".8086", ".186", ".286", ".286P", ".386", ".386P", ".486", ".486P",
				".586", ".586P", ".686", ".686P", ".MMX", ".K3D", ".XMM"
			};
			return std::find(directives.begin(), directives.end(), word) != directives.end();
		}

		bool is_high_level_start(const std::string& word)
		{
			return word == ".IF" || word == ".WHILE" || word == ".REPEAT";
		}

		bool is_high_level_end(const std::string& word)
		{
			return word == ".ENDIF" || word == ".ENDW" || word == ".UNTIL";
		}

		std::string matching_closer(const AstNode& node)
		{
			if (node.kind == AstKind::Procedure) return "ENDP";
			if (node.kind == AstKind::Structure || node.kind == AstKind::Union || node.kind == AstKind::Segment) return "ENDS";
			if (node.directive == ".IF") return ".ENDIF";
			if (node.directive == ".WHILE") return ".ENDW";
			if (node.directive == ".REPEAT") return ".UNTIL";
			return {};
		}

		std::vector<std::string> split_top_level(std::string_view value)
		{
			std::vector<std::string> parts;
			std::size_t begin = 0;
			int nesting = 0;
			char quote = '\0';
			for (std::size_t index = 0; index < value.size(); ++index)
			{
				const char character = value[index];
				if (quote != '\0')
				{
					if (character == quote)
					{
						if (index + 1 < value.size() && value[index + 1] == quote)
							++index;
						else
							quote = '\0';
					}
					continue;
				}
				if (character == '\'' || character == '"') quote = character;
				else if (character == '(' || character == '[' || character == '<') ++nesting;
				else if (character == ')' || character == ']' || character == '>') --nesting;
				else if (character == ',' && nesting == 0)
				{
					parts.push_back(trim_line(value.substr(begin, index - begin)));
					begin = index + 1;
				}
			}
			if (begin < value.size()) parts.push_back(trim_line(value.substr(begin)));
			return parts;
		}

		AstKind classify(std::string_view line, const std::string& word, std::string& name, std::string& operands)
		{
			const auto text = trim_line(line);
			const auto first_end = text.find_first_of(" \t");
			const auto first = first_end == std::string::npos ? text : text.substr(0, first_end);
			auto rest = first_end == std::string::npos ? std::string{} : trim_line(std::string_view(text).substr(first_end));
			std::string directive = word;
			if (is_reservation_directive(word))
			{
				operands = rest;
				return AstKind::Reservation;
			}
			if (!rest.empty())
			{
				const auto second = first_word(rest);
				if (second == "EQU" || second == "=")
				{
					name = first;
					directive = second;
					operands = tail(rest);
					return AstKind::Constant;
				}
				if (second == "SEGMENT" || second == "GROUP" || second == "PROC" || second == "PROTO" ||
					second == "STRUCT" || second == "UNION" || second == "RECORD" || second == "TYPEDEF" ||
					second == "DB" || second == "DW" || second == "DD" || second == "DQ" || second == "DT" ||
					second == "TBYTE" || second == "OWORD" || second == "YWORD" || second == "FARPTR" ||
					second == "REAL4" || second == "REAL8" || is_reservation_directive(second))
				{
					name = first;
					directive = second;
					rest = tail(rest);
				}
			}
			const auto colon = first.find(':');
			if (colon != std::string::npos && colon != 0)
			{
				name = first.substr(0, colon);
				if (colon + 1 == first.size())
					return AstKind::Label;
				operands = first.substr(colon + 1) + (rest.empty() ? "" : " " + rest);
				return AstKind::Instruction;
			}
			if (!first.empty() && first.back() == ':')
			{
				name = first.substr(0, first.size() - 1);
				return AstKind::Label;
			}
			if (directive == ".MODEL" || directive == ".DATA" || directive == ".DATA?" || directive == ".CONST" ||
				directive == ".CODE" || directive == "ASSUME" || directive == "OPTION" || is_cpu_directive(directive))
			{
				operands = rest;
				return AstKind::Directive;
			}
			if (directive == "SEGMENT") { name = first; operands = rest; return AstKind::Segment; }
			if (directive == "ENDS") { name = first; operands = rest; return AstKind::Directive; }
			if (directive == "GROUP") { name = first; operands = rest; return AstKind::Group; }
			if (directive == "PROC") { name = first; operands = rest; return AstKind::Procedure; }
			if (directive == "ENDP") { name = first; operands = rest; return AstKind::Directive; }
			if (directive == ".PUSHREG" || directive == ".ALLOCSTACK" || directive == ".SETFRAME" ||
				directive == ".ENDPROLOG") { operands = rest; return AstKind::UnwindDirective; }
			if (directive == "PROTO") { name = first; operands = rest; return AstKind::Prototype; }
			if (directive == "INVOKE") { operands = rest; const auto args = split_top_level(rest); if (!args.empty()) name = args.front(); return AstKind::Invoke; }
			if (directive == "STRUCT") { name = first; operands = rest; return AstKind::Structure; }
			if (directive == "UNION") { name = first; operands = rest; return AstKind::Union; }
			if (directive == "RECORD") { name = first; operands = rest; return AstKind::Record; }
			if (directive == "TYPEDEF") { name = first; operands = rest; return AstKind::Typedef; }
			if (is_data_directive(directive)) { name = first; operands = rest; return AstKind::Data; }
			if (directive == "ALIGN" || directive == "EVEN") { operands = rest; return AstKind::Alignment; }
			if (is_reservation_directive(directive)) { operands = rest; return AstKind::Reservation; }
			if (directive == "PUBLIC" || directive == "PRIVATE" || directive == "EXTERN" || directive == "EXTRN" || directive == "LOCAL")
				{ operands = rest; return AstKind::Declaration; }
			if (directive == ".IF" || directive == ".ELSEIF" || directive == ".ELSE" || directive == ".ENDIF")
				{ operands = rest; return AstKind::Conditional; }
			if (directive == ".WHILE" || directive == ".ENDW" || directive == ".REPEAT" || directive == ".UNTIL")
				{ operands = rest; return AstKind::Loop; }
			if (directive == "END") { operands = rest; return AstKind::Directive; }
			operands = rest;
			return AstKind::Instruction;
		}

		struct ParserLine
		{
			std::string text;
			SourceLocation location;
		};

		std::vector<ParserLine> source_lines(std::string_view source, const std::string& file)
		{
			std::vector<ParserLine> lines;
			std::size_t begin = 0;
			std::uint32_t line_number = 1;
			while (begin < source.size())
			{
				const auto end = source.find_first_of("\r\n", begin);
				const auto length = end == std::string_view::npos ? source.size() - begin : end - begin;
				lines.push_back({ std::string(source.substr(begin, length)), { file, line_number, 1, {} } });
				if (end == std::string_view::npos) break;
				begin = end + 1;
				if (source[end] == '\r' && begin < source.size() && source[begin] == '\n') ++begin;
				++line_number;
			}
			return lines;
		}
	}

	class ParserImpl
	{
	public:
		ParserImpl(const ParserOptions& options, DiagnosticEngine& diagnostics)
			: options_(options), diagnostics_(diagnostics)
		{
		}

		ParseResult parse(const std::vector<ParserLine>& lines)
		{
			ParseResult result;
			std::vector<AstNode*> parents;
			std::vector<std::string> expected_closers;
		std::vector<bool> conditional_else_seen;
			for (const auto& source_line : lines)
			{
				const auto text = strip_comment(source_line.text);
				if (text.empty()) continue;
				const auto word = first_word(text);
				const auto second_word = first_word(tail(text));
				const auto closing_word = second_word == "ENDS" || second_word == "ENDP" ? second_word : word;
				const auto closing_name = closing_word == word ? std::string{} : word;
				if (word == "ENDM") continue;
			if (word == ".ELSE" || word == ".ELSEIF")
			{
				if (parents.empty() || parents.back()->kind != AstKind::Conditional || parents.back()->directive != ".IF")
				{
					diagnostics_.report(DiagCode::InvalidDirective, Severity::Error,
						word + " without matching .IF", source_line.location);
					continue;
				}
				const auto conditional_index = parents.size() - 1;
				if (conditional_else_seen[conditional_index])
				{
					diagnostics_.report(DiagCode::InvalidDirective, Severity::Error,
						word == ".ELSE" ? "duplicate .ELSE in .IF block" : ".ELSEIF after .ELSE in .IF block",
						source_line.location);
					continue;
				}
				if (word == ".ELSE")
					conditional_else_seen[conditional_index] = true;
			}
				if (closing_word == "ENDS" || closing_word == "ENDP" || is_high_level_end(closing_word))
				{
					if (!parents.empty())
					{
						if (expected_closers.back() != closing_word)
						{
						const auto& opening = *parents.back();
						diagnostics_.report(DiagCode::InvalidDirective, Severity::Error,
							"closing directive " + closing_word + " does not match " + opening.directive +
							"; expected " + expected_closers.back(), source_line.location);
						continue;
					}
						const auto& opening = *parents.back();
						if (!closing_name.empty() && !opening.name.empty() && upper(closing_name) != upper(opening.name))
						{
							diagnostics_.report(DiagCode::InvalidDirective, Severity::Error,
								"closing directive name " + closing_name + " does not match " + opening.name,
								source_line.location);
							continue;
						}
						if (closing_word == "ENDP" && parents.back()->kind == AstKind::Procedure)
							parents.back()->children.push_back({ AstKind::ProcedureEnd, parents.back()->name, "ENDP", {}, {}, {}, source_line.location });
						parents.pop_back();
						expected_closers.pop_back();
						conditional_else_seen.pop_back();
					}
					else
						diagnostics_.report(DiagCode::UnterminatedConstruct, Severity::Error,
							"closing directive has no matching block", source_line.location);
					continue;
				}
				std::string name;
				std::string operands;
				const auto kind = classify(text, word, name, operands);
				const auto directive = (kind == AstKind::Procedure || kind == AstKind::Structure || kind == AstKind::Union ||
					kind == AstKind::Prototype || kind == AstKind::Data || kind == AstKind::Reservation || kind == AstKind::Segment || kind == AstKind::Group ||
					kind == AstKind::Record || kind == AstKind::Typedef || kind == AstKind::Constant) && !name.empty() ?
						first_word(tail(text)) : word;
				AstNode node{ kind, std::move(name), directive, std::move(operands), {}, {}, source_line.location };
				if (kind == AstKind::Procedure)
				{
					std::istringstream attributes(node.operands);
					for (std::string attribute; attributes >> attribute;)
						node.attributes.push_back(upper(attribute));
				}
				if (kind == AstKind::Invoke)
					node.attributes = split_top_level(node.operands);
				if (parents.empty())
				{
					result.nodes.push_back(std::move(node));
					if (kind == AstKind::Structure || kind == AstKind::Union || kind == AstKind::Procedure ||
						kind == AstKind::Segment || is_high_level_start(directive))
					{
						parents.push_back(&result.nodes.back());
						expected_closers.push_back(matching_closer(result.nodes.back()));
						conditional_else_seen.push_back(false);
					}
				}
				else
				{
					parents.back()->children.push_back(std::move(node));
					auto& child = parents.back()->children.back();
					if (kind == AstKind::Structure || kind == AstKind::Union || kind == AstKind::Procedure ||
						kind == AstKind::Segment || is_high_level_start(directive))
					{
						parents.push_back(&child);
						expected_closers.push_back(matching_closer(child));
						conditional_else_seen.push_back(false);
					}
				}
			}
			for (auto parent = parents.rbegin(); parent != parents.rend(); ++parent)
				diagnostics_.report(DiagCode::UnterminatedConstruct, Severity::Error,
					"block is missing its closing directive", (*parent)->location);
			return result;
		}

	private:
		const ParserOptions& options_;
		DiagnosticEngine& diagnostics_;
	};

	Parser::Parser(ParserOptions options, DiagnosticEngine& diagnostics)
		: options_(options), diagnostics_(diagnostics)
	{
	}

	ParseResult Parser::parse(std::string_view source, std::string file_name)
	{
		return ParserImpl(options_, diagnostics_).parse(source_lines(source, file_name));
	}

	ParseResult Parser::parse(const PreprocessedSource& source)
	{
		auto lines = source_lines(source.text, {});
		for (std::size_t index = 0; index < lines.size() && index < source.line_locations.size(); ++index)
			lines[index].location = source.line_locations[index];
		return ParserImpl(options_, diagnostics_).parse(lines);
	}
}
