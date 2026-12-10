#include "pch.h"
#include "ResourceParser.h"

namespace jwrc2
{
	namespace
	{
		bool equals_ignore_case(std::string_view left, std::string_view right)
		{
			if (left.size() != right.size())
			{
				return false;
			}

			for (std::size_t index = 0; index < left.size(); ++index)
			{
				if (std::tolower(static_cast<unsigned char>(left[index])) !=
					std::tolower(static_cast<unsigned char>(right[index])))
				{
					return false;
				}
			}
			return true;
		}

		std::string decode_string(std::string_view text)
		{
			std::string decoded;
			for (std::size_t index = 0; index < text.size(); ++index)
			{
				if (text[index] != '\\' || index + 1 == text.size())
				{
					decoded.push_back(text[index]);
					continue;
				}
				const char escape = text[++index];
				switch (escape)
				{
				case 'n': decoded.push_back('\n'); break;
				case 'r': decoded.push_back('\r'); break;
				case 't': decoded.push_back('\t'); break;
				case 'b': decoded.push_back('\b'); break;
				case 'f': decoded.push_back('\f'); break;
				case '\\': decoded.push_back('\\'); break;
				case '"': decoded.push_back('"'); break;
			case '\'': decoded.push_back('\''); break;
			case 'x':
				{
					unsigned int value = 0;
					std::size_t digits = 0;
					while (index + 1 < text.size() && digits < 4)
					{
						const char digit = text[index + 1];
						unsigned int number = 0;
						if (digit >= '0' && digit <= '9') number = static_cast<unsigned int>(digit - '0');
						else if (digit >= 'a' && digit <= 'f') number = static_cast<unsigned int>(digit - 'a' + 10);
						else if (digit >= 'A' && digit <= 'F') number = static_cast<unsigned int>(digit - 'A' + 10);
						else break;
						value = value * 16U + number;
						++index;
						++digits;
					}
					decoded.push_back(static_cast<char>(value & 0xffU));
					break;
				}
			default:
				if (escape >= '0' && escape <= '7')
				{
					unsigned int value = static_cast<unsigned int>(escape - '0');
					for (std::size_t digits = 0; digits < 2 && index + 1 < text.size() && text[index + 1] >= '0' && text[index + 1] <= '7'; ++digits)
					{
						value = value * 8U + static_cast<unsigned int>(text[++index] - '0');
					}
					decoded.push_back(static_cast<char>(value & 0xffU));
				}
				else
				{
					decoded.push_back(escape);
				}
				break;
			}
			}
			return decoded;
		}

		std::optional<std::int64_t> parse_integer(std::string_view text)
		{
			while (!text.empty() && std::isalpha(static_cast<unsigned char>(text.back())) != 0)
			{
				const char suffix = static_cast<char>(std::tolower(static_cast<unsigned char>(text.back())));
				if (suffix != 'u' && suffix != 'l') break;
				text.remove_suffix(1);
			}
			int base = 10;
			if (text.size() > 2 && text[0] == '0' && (text[1] == 'x' || text[1] == 'X'))
			{
				base = 16;
				text.remove_prefix(2);
			}
			else if (text.size() > 1 && text[0] == '0')
			{
				base = 8;
				text.remove_prefix(1);
			}
			if (text.empty()) return 0;
			std::uint64_t value = 0;
			const auto result = std::from_chars(text.data(), text.data() + text.size(), value, base);
			if (result.ec != std::errc{} || result.ptr != text.data() + text.size()) return std::nullopt;
			return static_cast<std::int64_t>(value);
		}

		class Parser
		{
		public:
			explicit Parser(std::span<const Token> tokens) : tokens_(tokens)
			{
			}

			ResourceParseOutput run()
			{
				while (!at_end())
				{
					skip_separators();
					if (at_end()) break;
					if (accept_keyword("LANGUAGE"))
					{
						parse_language();
					continue;
					}
					if (accept_keyword("STRINGTABLE"))
					{
						parse_string_table();
					continue;
					}
					if (!parse_resource())
					{
						recover_line();
					}
				}
				return std::move(output_);
			}

		private:
			void define_constant(std::string name, std::int64_t value)
			{
				constants_[std::move(name)] = value;
			}

			void parse_resource_attributes(ResourceDefinition& resource)
			{
				if (current().kind == TokenKind::identifier &&
					(equals_ignore_case(current().text, "MOVEABLE") || equals_ignore_case(current().text, "FIXED") ||
					 equals_ignore_case(current().text, "PURE") || equals_ignore_case(current().text, "IMPURE") ||
					 equals_ignore_case(current().text, "PRELOAD") || equals_ignore_case(current().text, "LOADONCALL") ||
					 equals_ignore_case(current().text, "DISCARDABLE") || equals_ignore_case(current().text, "NONDISCARDABLE")))
				{
					resource.metadata.memory_flags = 0x0030;
				}
				while (!at_end() && current().kind == TokenKind::identifier)
				{
					if (accept_keyword("MOVEABLE")) resource.metadata.memory_flags |= 0x0010;
					else if (accept_keyword("FIXED")) resource.metadata.memory_flags &= static_cast<std::uint16_t>(~0x0010U);
					else if (accept_keyword("PURE")) resource.metadata.memory_flags |= 0x0020;
					else if (accept_keyword("IMPURE")) resource.metadata.memory_flags &= static_cast<std::uint16_t>(~0x0020U);
					else if (accept_keyword("PRELOAD")) resource.metadata.memory_flags |= 0x0040;
					else if (accept_keyword("LOADONCALL")) resource.metadata.memory_flags &= static_cast<std::uint16_t>(~0x0040U);
					else if (accept_keyword("DISCARDABLE")) resource.metadata.memory_flags |= 0x1000;
					else if (accept_keyword("NONDISCARDABLE")) resource.metadata.memory_flags &= static_cast<std::uint16_t>(~0x1000U);
					else if (accept_keyword("NOINTEGRALHEIGHT")) resource.metadata.memory_flags |= 0x0100;
					else if (accept_keyword("NOINTEGRALWIDTH")) resource.metadata.memory_flags |= 0x0200;
					else break;
				}
			}

			const Token& current() const
			{
				static const Token end_token{ TokenKind::end, {}, {}, false };
				if (tokens_.empty()) return end_token;
				return tokens_[std::min(index_, tokens_.size() - 1)];
			}

			const Token& peek(std::size_t distance = 1) const
			{
				static const Token end_token{ TokenKind::end, {}, {}, false };
				if (tokens_.empty()) return end_token;
				return tokens_[std::min(index_ + distance, tokens_.size() - 1)];
			}

			bool at_end() const { return current().kind == TokenKind::end; }

			bool is_keyword(std::string_view keyword) const
			{
				return current().kind == TokenKind::identifier && equals_ignore_case(current().text, keyword);
			}

			bool accept_keyword(std::string_view keyword)
			{
				if (!is_keyword(keyword)) return false;
				++index_;
				return true;
			}

			bool accept_punctuation(std::string_view punctuation)
			{
				if (current().kind != TokenKind::punctuation || current().text != punctuation) return false;
				++index_;
				return true;
			}

			void skip_newlines()
			{
				while (current().kind == TokenKind::newline) ++index_;
			}

			void skip_separators()
			{
				while (current().kind == TokenKind::newline ||
					(current().kind == TokenKind::punctuation && current().text == ";"))
				{
					++index_;
				}
			}

			void diagnostic(const SourceLocation& location, std::string message)
			{
				output_.diagnostics.push_back({ location, std::move(message) });
			}

			void recover_line()
			{
				while (!at_end() && current().kind != TokenKind::newline) ++index_;
				skip_newlines();
			}

			int precedence(std::string_view op) const
			{
				if (op == "||") return 1;
				if (op == "&&") return 2;
				if (op == "|") return 3;
				if (op == "^") return 4;
				if (op == "&") return 5;
				if (op == "==" || op == "!=") return 6;
				if (op == "<" || op == "<=" || op == ">" || op == ">=") return 7;
				if (op == "<<" || op == ">>") return 8;
				if (op == "+" || op == "-") return 9;
				if (op == "*" || op == "/" || op == "%") return 10;
				return 0;
			}

			std::optional<std::int64_t> expression(int minimum_precedence = 1)
			{
				auto left = unary();
				if (!left) return std::nullopt;
				while (current().kind == TokenKind::punctuation)
				{
					const std::string op = current().text;
					const int op_precedence = precedence(op);
					if (op_precedence < minimum_precedence || op_precedence == 0) break;
					++index_;
					auto right = expression(op_precedence + 1);
					if (!right) return std::nullopt;
					if ((op == "/" || op == "%") && *right == 0)
					{
						diagnostic(current().location, "division by zero in expression");
						return std::nullopt;
					}
					const std::uint64_t left_bits = static_cast<std::uint64_t>(*left);
					const std::uint64_t right_bits = static_cast<std::uint64_t>(*right);
					if (op == "||") *left = (*left != 0 || *right != 0) ? 1 : 0;
					else if (op == "&&") *left = (*left != 0 && *right != 0) ? 1 : 0;
					else if (op == "|") *left = static_cast<std::int64_t>(left_bits | right_bits);
					else if (op == "^") *left = static_cast<std::int64_t>(left_bits ^ right_bits);
					else if (op == "&") *left = static_cast<std::int64_t>(left_bits & right_bits);
					else if (op == "==") *left = *left == *right;
					else if (op == "!=") *left = *left != *right;
					else if (op == "<") *left = *left < *right;
					else if (op == "<=") *left = *left <= *right;
					else if (op == ">") *left = *left > *right;
					else if (op == ">=") *left = *left >= *right;
					else if (op == "<<") *left = static_cast<std::int64_t>(left_bits << (right_bits & 63U));
					else if (op == ">>") *left >>= (right_bits & 63U);
					else if (op == "+") *left += *right;
					else if (op == "-") *left -= *right;
					else if (op == "*") *left *= *right;
					else if (op == "/") *left /= *right;
					else if (op == "%") *left %= *right;
				}
				return left;
			}

			std::optional<std::int64_t> unary()
			{
				if (accept_punctuation("+")) return unary();
				if (accept_punctuation("-"))
				{
					auto value = unary();
					if (value) *value = -*value;
					return value;
				}
				if (accept_punctuation("~"))
				{
					auto value = unary();
					if (value) *value = ~*value;
					return value;
				}
				if (accept_punctuation("!"))
				{
					auto value = unary();
					if (value) *value = *value == 0;
					return value;
				}
				return primary();
			}

			std::optional<std::int64_t> primary()
			{
				if (accept_punctuation("("))
				{
					auto value = expression();
					if (!accept_punctuation(")")) diagnostic(current().location, "expected ')' in expression");
					return value;
				}
				if (current().kind == TokenKind::number)
				{
					const Token token = current();
					++index_;
					auto value = parse_integer(token.text);
					if (!value) diagnostic(token.location, "invalid integer literal: " + token.text);
					return value;
				}
				if (current().kind == TokenKind::character_literal)
				{
					const Token token = current();
					++index_;
					const std::string decoded = decode_string(token.text);
					if (decoded.empty()) return 0;
					return static_cast<unsigned char>(decoded.front());
				}
				if (current().kind == TokenKind::identifier)
				{
					const Token token = current();
					++index_;
					if (equals_ignore_case(token.text, "TRUE")) return 1;
					if (equals_ignore_case(token.text, "FALSE")) return 0;
					const auto constant = constants_.find(token.text);
					if (constant != constants_.end()) return constant->second;
					diagnostic(token.location, "undefined constant in expression: " + token.text);
					return std::nullopt;
				}
				diagnostic(current().location, "expected value in expression");
				return std::nullopt;
			}

			std::optional<std::int64_t> parse_number()
			{
				return expression();
			}

			std::optional<ResourceIdentifier> parse_identifier()
			{
				if (current().kind == TokenKind::string_literal)
				{
					const std::string value = decode_string(current().text);
					++index_;
					return ResourceIdentifier{ value };
				}
				if (current().kind == TokenKind::identifier)
				{
					const std::string value = current().text;
					++index_;
					return ResourceIdentifier{ value };
				}
				const SourceLocation location = current().location;
				if (current().kind == TokenKind::number && peek().kind == TokenKind::punctuation && peek().text == "<")
				{
					const Token token = current();
					++index_;
					auto value = parse_integer(token.text);
					if (!value || *value < 0 || *value > 0xffff)
					{
						diagnostic(location, "resource identifier must fit in 16 bits");
						return std::nullopt;
					}
					return ResourceIdentifier{ static_cast<std::uint16_t>(*value) };
				}
				auto value = parse_number();
				if (!value || *value < 0 || *value > 0xffff)
				{
					diagnostic(location, "resource identifier must fit in 16 bits");
					return std::nullopt;
				}
				return ResourceIdentifier{ static_cast<std::uint16_t>(*value) };
			}

			std::optional<std::string> parse_string()
			{
				if (current().kind != TokenKind::string_literal)
				{
					diagnostic(current().location, "expected string literal");
					return std::nullopt;
				}
				std::string value = decode_string(current().text);
				++index_;
				while (current().kind == TokenKind::string_literal)
				{
					value += decode_string(current().text);
					++index_;
				}
				return value;
			}

			bool parse_language()
			{
				if (current().kind == TokenKind::identifier && equals_ignore_case(peek().text, "LANGUAGE"))
				{
					const std::string name = current().text;
					++index_;
					accept_keyword("LANGUAGE");
					auto primary = parse_number();
					if (!primary || !accept_punctuation(","))
					{
						diagnostic(current().location, "named LANGUAGE requires primary and sublanguage values");
						recover_line();
						return false;
					}
					auto sub = parse_number();
					if (!sub || *primary < 0 || *primary > 0x3ff || *sub < 0 || *sub > 0x3f)
					{
						diagnostic(current().location, "invalid named LANGUAGE values");
						recover_line();
						return false;
					}
					const std::int64_t id = *primary | (*sub << 10);
					define_constant(name, id);
					metadata_.language_id = static_cast<std::uint16_t>(id);
					skip_newlines();
					return true;
				}
				auto primary_language = parse_number();
				if (!primary_language || !accept_punctuation(","))
				{
					diagnostic(current().location, "LANGUAGE requires primary and sublanguage values");
					recover_line();
					return false;
				}
				auto sub_language = parse_number();
				if (!sub_language || *primary_language < 0 || *primary_language > 0x3ff || *sub_language < 0 || *sub_language > 0x3f)
				{
					diagnostic(current().location, "invalid LANGUAGE values");
					recover_line();
					return false;
				}
				metadata_.language_id = static_cast<std::uint16_t>(*primary_language | (*sub_language << 10));
				skip_newlines();
				return true;
			}

			bool parse_user_type(ResourceDefinition& resource)
			{
				const SourceLocation location = current().location;
				if (current().kind == TokenKind::punctuation && current().text == "<")
				{
					++index_;
					if (current().kind != TokenKind::identifier && current().kind != TokenKind::string_literal)
					{
						diagnostic(current().location, "expected custom resource type name after '<'");
						return false;
					}
					const std::string type_name = current().kind == TokenKind::string_literal ?
						decode_string(current().text) : current().text;
					++index_;
					if (!accept_punctuation(">"))
					{
						diagnostic(current().location, "expected '>' after custom resource type name");
						return false;
					}
					resource.type = type_name;
					return true;
				}
				if (current().kind == TokenKind::number)
				{
					auto value = parse_number();
					if (!value || *value < 0 || *value > 0xffff)
					{
						diagnostic(location, "resource type ordinal must fit in 16 bits");
						return false;
					}
					resource.type = static_cast<std::uint16_t>(*value);
				}
				else if (current().kind == TokenKind::string_literal)
				{
					resource.type = decode_string(current().text);
					++index_;
				}
				else if (current().kind == TokenKind::identifier)
				{
					const std::string type_name = current().text;
					const auto constant = constants_.find(type_name);
					if (constant != constants_.end())
					{
						++index_;
						if (constant->second < 0 || constant->second > 0xffff)
						{
							diagnostic(location, "resource type ordinal must fit in 16 bits");
							return false;
						}
						resource.type = static_cast<std::uint16_t>(constant->second);
					}
					else
					{
						resource.type = ResourceIdentifier{ type_name };
					}
				}
				else
				{
					diagnostic(location, "expected custom resource type");
					return false;
				}
				return true;
			}

			bool parse_resource()
			{
				const SourceLocation location = current().location;
				const ResourceMetadata resource_metadata = metadata_;
				if (current().kind == TokenKind::identifier && peek().kind == TokenKind::identifier &&
					equals_ignore_case(peek().text, "EQU"))
				{
					const std::string name = current().text;
					index_ += 2;
					auto value = parse_number();
					if (value) define_constant(name, *value);
					skip_newlines();
					return true;
				}
				auto name = parse_identifier();
				if (!name) return false;
				if (accept_keyword("STRINGTABLE"))
				{
					parse_string_table_body(location, metadata_);
					return true;
				}
				if (current().kind != TokenKind::identifier &&
					current().kind != TokenKind::number &&
					current().kind != TokenKind::string_literal &&
					!(current().kind == TokenKind::punctuation && current().text == "<"))
				{
					diagnostic(current().location, "expected resource type");
					return false;
				}
				std::string type_name;
				if (current().kind == TokenKind::identifier)
				{
					type_name = current().text;
					++index_;
				}
				ResourceDefinition resource;
				resource.name = std::move(*name);
				resource.metadata = resource_metadata;
				resource.location = location;
				const bool has_resource_attributes = current().kind == TokenKind::identifier &&
					(equals_ignore_case(current().text, "MOVEABLE") || equals_ignore_case(current().text, "FIXED") ||
					 equals_ignore_case(current().text, "PURE") || equals_ignore_case(current().text, "IMPURE") ||
					 equals_ignore_case(current().text, "PRELOAD") || equals_ignore_case(current().text, "LOADONCALL") ||
					 equals_ignore_case(current().text, "DISCARDABLE") || equals_ignore_case(current().text, "NONDISCARDABLE"));
				if (type_name.empty() || (!equals_ignore_case(type_name, "RCDATA") && !equals_ignore_case(type_name, "MENU") &&
					!equals_ignore_case(type_name, "DIALOG") && !equals_ignore_case(type_name, "DIALOGEX") &&
					!equals_ignore_case(type_name, "ACCELERATORS") && !equals_ignore_case(type_name, "VERSIONINFO") &&
					!equals_ignore_case(type_name, "STRINGTABLE") && !equals_ignore_case(type_name, "BITMAP") &&
					!equals_ignore_case(type_name, "CURSOR") && !equals_ignore_case(type_name, "FONT") &&
					!equals_ignore_case(type_name, "ICON")))
				{
					if (type_name.empty())
					{
						if (!parse_user_type(resource)) return false;
					}
					else
					{
						const auto constant = constants_.find(type_name);
						if (constant != constants_.end())
						{
							if (constant->second < 0 || constant->second > 0xffff)
							{
								diagnostic(location, "resource type ordinal must fit in 16 bits");
								return false;
							}
							resource.type = static_cast<std::uint16_t>(constant->second);
						}
						else resource.type = ResourceIdentifier{ type_name };
					}
				{
					parse_resource_attributes(resource);
				}
					if (current().kind == TokenKind::string_literal)
					{
						auto file = parse_string();
						resource.payload = FileResource{ *file };
					}
					else resource.payload = parse_raw_resource();
					output_.document.resources.push_back(std::move(resource));
					skip_newlines();
					return true;
				}
				if (equals_ignore_case(type_name, "BITMAP") || equals_ignore_case(type_name, "CURSOR") ||
					equals_ignore_case(type_name, "FONT") || equals_ignore_case(type_name, "ICON"))
				{
					const std::uint16_t resource_type = equals_ignore_case(type_name, "BITMAP") ? std::uint16_t{ 2 } :
						(equals_ignore_case(type_name, "CURSOR") ? std::uint16_t{ 1 } :
							(equals_ignore_case(type_name, "ICON") ? std::uint16_t{ 3 } : std::uint16_t{ 8 }));
					return parse_file_resource(resource, resource_type);
				}
				if (equals_ignore_case(type_name, "MENU") || equals_ignore_case(type_name, "DIALOG") ||
					equals_ignore_case(type_name, "DIALOGEX") || equals_ignore_case(type_name, "RCDATA") ||
					equals_ignore_case(type_name, "ACCELERATORS") || equals_ignore_case(type_name, "VERSIONINFO") ||
					equals_ignore_case(type_name, "STRINGTABLE"))
				{
					parse_resource_attributes(resource);
				}
				if (equals_ignore_case(type_name, "RCDATA"))
				{
					resource.type = std::uint16_t{ 10 };
					resource.payload = parse_raw_resource();
				}
				else if (equals_ignore_case(type_name, "MENU"))
				{
					resource.type = std::uint16_t{ 4 };
					resource.payload = parse_menu(false);
				}
				else if (equals_ignore_case(type_name, "DIALOG") || equals_ignore_case(type_name, "DIALOGEX"))
				{
					const bool extended = equals_ignore_case(type_name, "DIALOGEX");
					resource.type = std::uint16_t{ 5 };
					resource.payload = parse_dialog(extended);
				}
				else if (equals_ignore_case(type_name, "ACCELERATORS"))
				{
					resource.type = std::uint16_t{ 9 };
					if (!has_resource_attributes) resource.metadata.memory_flags = 0x0030;
					resource.payload = parse_accelerators();
				}
				else if (equals_ignore_case(type_name, "VERSIONINFO"))
				{
					resource.type = std::uint16_t{ 16 };
					resource.payload = parse_version_info();
				}
				else if (equals_ignore_case(type_name, "STRINGTABLE"))
				{
					parse_string_table_body(location, resource.metadata);
					return true;
				}
				else return false;
				output_.document.resources.push_back(std::move(resource));
				skip_newlines();
				return true;
			}

			bool parse_file_resource(ResourceDefinition& resource, std::uint16_t type)
			{
				resource.type = type;
				if (type != 3) parse_resource_attributes(resource);
				std::optional<std::string> path;
				if (current().kind == TokenKind::string_literal) path = parse_string();
				else if (current().kind != TokenKind::newline && !at_end())
				{
					std::string unquoted_path;
					while (current().kind != TokenKind::newline && !at_end())
					{
						unquoted_path += current().text;
						++index_;
					}
					path = std::move(unquoted_path);
				}
				else
				{
					diagnostic(current().location, "expected resource file name");
					return false;
				}
				resource.payload = FileResource{ std::filesystem::path(*path) };
				output_.document.resources.push_back(std::move(resource));
				skip_newlines();
				return true;
			}

			bool begin_block()
			{
				skip_newlines();
				return accept_keyword("BEGIN") || accept_punctuation("{");
			}

			bool at_block_end() const
			{
				return is_keyword("END") || (current().kind == TokenKind::punctuation && current().text == "}");
			}

			void end_block()
			{
				if (!accept_keyword("END")) accept_punctuation("}");
			}

			RawResource parse_raw_resource()
			{
				RawResource raw;
				if (!begin_block())
				{
					diagnostic(current().location, "expected BEGIN or '{' for raw resource");
					return raw;
				}
				while (!at_end() && !at_block_end())
				{
					skip_separators();
					if (at_block_end() || at_end()) break;
					RawDataElement element;
					if (current().kind == TokenKind::string_literal)
					{
						element.value = decode_string(current().text);
						element.wide_string = current().wide;
						++index_;
					}
					else if (current().kind == TokenKind::character_literal)
					{
						const std::string decoded = decode_string(current().text);
						element.value = static_cast<std::int64_t>(decoded.empty() ? 0 : static_cast<unsigned char>(decoded.front()));
						++index_;
					}
					else
					{
						const bool dword = current().kind == TokenKind::number &&
							current().text.find_first_of("lL") != std::string::npos;
						auto number = parse_number();
						if (!number)
						{
							recover_line();
							continue;
						}
						element.value = *number;
						element.width = dword ? RawElementWidth::dword : RawElementWidth::word;
					}
					raw.elements.push_back(std::move(element));
					if (accept_punctuation(",")) continue;
					skip_newlines();
				}
				end_block();
				skip_newlines();
				return raw;
			}

			std::uint32_t parse_flags(const std::unordered_map<std::string, std::uint32_t>& known_flags)
			{
				std::uint32_t flags = 0;
				while (!at_end() && current().kind != TokenKind::newline && current().text != ",")
				{
					if (current().kind == TokenKind::identifier)
					{
						const auto found = known_flags.find(current().text);
						if (found != known_flags.end())
						{
							flags |= found->second;
							++index_;
							if (!accept_punctuation("|")) break;
							continue;
						}
					}
					auto value = parse_number();
					if (value) flags |= static_cast<std::uint32_t>(*value);
					if (!accept_punctuation("|")) break;
				}
				return flags;
			}

			MenuResource parse_menu(bool extended)
			{
				MenuResource menu;
				menu.extended = extended;
				if (!begin_block())
				{
					diagnostic(current().location, "expected BEGIN for MENU");
					return menu;
				}
				parse_menu_items(menu.items);
				end_block();
				skip_newlines();
				return menu;
			}

			void parse_menu_items(std::vector<MenuItem>& items)
			{
				static const std::unordered_map<std::string, std::uint32_t> menu_flags{
					{ "CHECKED", 0x0008 }, { "GRAYED", 0x0001 }, { "INACTIVE", 0x0002 },
					{ "MENUBREAK", 0x0040 }, { "MENUBARBREAK", 0x0020 }, { "HELP", 0x4000 },
					{ "OWNERDRAW", 0x0100 }, { "NOINHERIT", 0x1000 }
				};
				while (!at_end() && !at_block_end())
				{
					skip_separators();
					if (at_block_end() || at_end()) break;
					MenuItem item;
					if (accept_keyword("POPUP"))
					{
						item.kind = MenuItemKind::popup;
						auto text = parse_string();
						if (text) item.text = std::move(*text);
						if (accept_punctuation(",")) item.flags = parse_flags(menu_flags);
						if (begin_block())
						{
							parse_menu_items(item.children);
							end_block();
						}
						else diagnostic(current().location, "expected BEGIN for POPUP");
					}
					else if (accept_keyword("MENUITEM"))
					{
						if (accept_keyword("SEPARATOR"))
						{
							item.kind = MenuItemKind::separator;
							item.flags = 0x0800;
						}
						else
						{
							auto text = parse_string();
							if (text) item.text = std::move(*text);
							if (!accept_punctuation(",")) diagnostic(current().location, "expected ',' after MENUITEM text");
							auto id = parse_number();
							if (id) item.command_id = static_cast<std::uint32_t>(*id);
							if (accept_punctuation(",")) item.flags = parse_flags(menu_flags);
						}
					}
					else
					{
						diagnostic(current().location, "expected POPUP or MENUITEM");
						recover_line();
						continue;
					}
					items.push_back(std::move(item));
					skip_newlines();
				}
			}

			bool read_comma_number(std::int64_t& value)
			{
				if (!accept_punctuation(","))
				{
					diagnostic(current().location, "expected ',' in resource definition");
					return false;
				}
				auto parsed = parse_number();
				if (!parsed) return false;
				value = *parsed;
				return true;
			}

			DialogResource parse_dialog(bool extended)
			{
				DialogResource dialog;
				dialog.extended = extended;
				dialog.style = 0x80c80000;
				std::int64_t value = 0;
				auto x = parse_number();
				if (!x)
				{
					diagnostic(current().location, "expected dialog x coordinate");
				}
				else
				{
					dialog.x = static_cast<std::int32_t>(*x);
				}
				if (read_comma_number(value)) dialog.y = static_cast<std::int32_t>(value);
				if (read_comma_number(value)) dialog.width = static_cast<std::int32_t>(value);
				if (read_comma_number(value)) dialog.height = static_cast<std::int32_t>(value);
				skip_newlines();
				while (!at_end() && !is_keyword("BEGIN") &&
					!(current().kind == TokenKind::punctuation && current().text == "{") &&
					current().kind == TokenKind::identifier)
				{
					if (accept_keyword("STYLE"))
					{
						auto style = parse_number();
						if (style) dialog.style = static_cast<std::uint32_t>(*style);
					}
					else if (accept_keyword("EXSTYLE"))
					{
						auto style = parse_number();
						if (style) dialog.extended_style = static_cast<std::uint32_t>(*style);
					}
					else if (accept_keyword("CAPTION"))
					{
						auto caption = parse_string();
						if (caption) dialog.caption = std::move(*caption);
					}
					else if (accept_keyword("MENU"))
					{
						dialog.menu = parse_identifier();
					}
					else if (accept_keyword("CLASS"))
					{
						dialog.window_class = parse_identifier();
					}
					else if (extended && accept_keyword("HELPID"))
					{
						auto help_id = parse_number();
						if (help_id && *help_id >= 0) dialog.help_id = static_cast<std::uint32_t>(*help_id);
					}
					else if (accept_keyword("FONT"))
					{
						dialog.style |= 0x40;
						DialogFont font;
						auto size = parse_number();
						if (size) font.point_size = static_cast<std::uint16_t>(*size);
						if (accept_punctuation(","))
						{
							auto face = parse_string();
							if (face) font.face = std::move(*face);
						}
						if (accept_punctuation(","))
						{
							auto weight = parse_number();
							if (weight) font.weight = static_cast<std::uint16_t>(*weight);
						}
						if (accept_punctuation(","))
						{
							auto italic = parse_number();
							if (italic) font.italic = static_cast<std::uint8_t>(*italic);
						}
						if (accept_punctuation(","))
						{
							auto charset = parse_number();
							if (charset) font.character_set = static_cast<std::uint8_t>(*charset);
						}
						dialog.font = std::move(font);
					}
					else
					{
						break;
					}
					skip_newlines();
				}
				if (!begin_block())
				{
					diagnostic(current().location, "expected BEGIN for dialog controls");
					return dialog;
				}
				while (!at_end() && !at_block_end())
				{
					skip_separators();
					if (at_block_end() || at_end()) break;
					if (accept_keyword("STYLE"))
					{
						auto style = parse_number();
						if (style && !dialog.controls.empty()) dialog.controls.back().style = static_cast<std::uint32_t>(*style);
						skip_newlines();
						continue;
					}
					if (!parse_dialog_control(dialog.controls)) recover_line();
				}
				end_block();
				skip_newlines();
				return dialog;
			}

			bool parse_dialog_control(std::vector<DialogControl>& controls)
			{
				static const std::unordered_map<std::string, std::string> classes{
					{ "PUSHBUTTON", "BUTTON" }, { "DEFPUSHBUTTON", "BUTTON" }, { "CHECKBOX", "BUTTON" },
					{ "AUTOCHECKBOX", "BUTTON" }, { "RADIOBUTTON", "BUTTON" }, { "AUTORADIOBUTTON", "BUTTON" },
					{ "GROUPBOX", "BUTTON" }, { "STATE3", "BUTTON" }, { "EDITTEXT", "EDIT" },
					{ "LTEXT", "STATIC" }, { "RTEXT", "STATIC" }, { "CTEXT", "STATIC" },
					{ "ICON", "STATIC" }, { "LISTBOX", "LISTBOX" }, { "COMBOBOX", "COMBOBOX" },
					{ "SCROLLBAR", "SCROLLBAR" }
				};
				std::string normalized_type = current().text;
				std::transform(normalized_type.begin(), normalized_type.end(), normalized_type.begin(), [](unsigned char character)
				{
					return static_cast<char>(std::toupper(character));
				});
				const auto type = classes.find(normalized_type);
				const bool generic = is_keyword("CONTROL");
				if (!generic && type == classes.end())
				{
					diagnostic(current().location, "unsupported dialog control: " + current().text);
					return false;
				}
				DialogControl control;
				control.class_name = generic ? "" : type->second;
				const std::string control_type = current().text;
				++index_;
				if (generic)
				{
					auto text = parse_identifier();
					if (text)
					{
						if (const auto* string = std::get_if<std::string>(&*text)) control.text = *string;
						else control.text = std::to_string(std::get<std::uint16_t>(*text));
					}
					std::int64_t field = 0;
					if (!read_comma_number(field)) return false;
					control.id = static_cast<std::uint32_t>(field);
					if (!accept_punctuation(",")) return false;
					auto class_name = parse_identifier();
					if (class_name)
					{
						if (const auto* string = std::get_if<std::string>(&*class_name)) control.class_name = *string;
						else control.class_name = std::to_string(std::get<std::uint16_t>(*class_name));
					}
					if (!read_comma_number(field)) return false;
					control.style = static_cast<std::uint32_t>(field);
				}
				else if (equals_ignore_case(control_type, "EDITTEXT") || equals_ignore_case(control_type, "LISTBOX") ||
					equals_ignore_case(control_type, "COMBOBOX") || equals_ignore_case(control_type, "SCROLLBAR"))
				{
					auto id = parse_number();
					if (id) control.id = static_cast<std::uint32_t>(*id);
					if (equals_ignore_case(control_type, "EDITTEXT")) control.style = 0x50810000;
					else if (equals_ignore_case(control_type, "LISTBOX")) control.style = 0x50810000;
					else if (equals_ignore_case(control_type, "COMBOBOX")) control.style = 0x50810000;
					else control.style = 0x50000000;
				}
				else
				{
					auto text = parse_identifier();
					if (text)
					{
						if (const auto* string = std::get_if<std::string>(&*text)) control.text = *string;
						else control.text = std::to_string(std::get<std::uint16_t>(*text));
					}
					std::int64_t id = 0;
					if (!read_comma_number(id)) return false;
					control.id = static_cast<std::uint32_t>(id);
					if (equals_ignore_case(control_type, "PUSHBUTTON")) control.style = 0x50010000;
					else if (equals_ignore_case(control_type, "DEFPUSHBUTTON")) control.style = 0x50010001;
					else if (equals_ignore_case(control_type, "CHECKBOX")) control.style = 0x50010002;
					else if (equals_ignore_case(control_type, "AUTOCHECKBOX")) control.style = 0x50010003;
					else if (equals_ignore_case(control_type, "RADIOBUTTON")) control.style = 0x50010004;
					else if (equals_ignore_case(control_type, "AUTORADIOBUTTON")) control.style = 0x50010009;
					else if (equals_ignore_case(control_type, "GROUPBOX")) control.style = 0x50010007;
					else if (equals_ignore_case(control_type, "LTEXT")) control.style = 0x50000000;
					else if (equals_ignore_case(control_type, "CTEXT")) control.style = 0x50000001;
					else if (equals_ignore_case(control_type, "RTEXT")) control.style = 0x50000002;
					else if (equals_ignore_case(control_type, "ICON")) control.style = 0x50000003;
				}
				std::int64_t coordinate = 0;
				if (!read_comma_number(coordinate)) return false;
				control.x = static_cast<std::int32_t>(coordinate);
				if (!read_comma_number(coordinate)) return false;
				control.y = static_cast<std::int32_t>(coordinate);
				if (!read_comma_number(coordinate)) return false;
				control.width = static_cast<std::int32_t>(coordinate);
				if (!read_comma_number(coordinate)) return false;
				control.height = static_cast<std::int32_t>(coordinate);
				const std::size_t line = current().location.line;
				if (accept_punctuation(","))
				{
					auto style = parse_number();
					if (style) control.style = static_cast<std::uint32_t>(*style);
				}
				if (current().location.line == line && accept_punctuation(","))
				{
					auto exstyle = parse_number();
					if (exstyle) control.extended_style = static_cast<std::uint32_t>(*exstyle);
				}
				if (current().location.line == line && is_keyword("NOT"))
				{
					++index_;
					if (accept_punctuation("("))
					{
						while (!at_end() && !(current().kind == TokenKind::punctuation && current().text == ")"))
						{
							if (current().kind == TokenKind::string_literal)
							{
								control.creation_data.push_back({ decode_string(current().text), RawElementWidth::word, current().wide });
								++index_;
							}
							else
							{
								auto value = parse_number();
								if (!value) break;
								control.creation_data.push_back({ *value, RawElementWidth::word, false });
							}
							if (!accept_punctuation(",")) break;
						}
						if (!accept_punctuation(")")) diagnostic(current().location, "expected ')' after control creation data");
					}
				}
				controls.push_back(std::move(control));
				skip_newlines();
				return true;
			}

			void parse_string_table()
			{
				parse_string_table_body(current().location, metadata_);
			}

			void parse_string_table_body(const SourceLocation& location, const ResourceMetadata& metadata)
			{
				StringTableResource table;
				if (!begin_block())
				{
					diagnostic(current().location, "expected BEGIN for STRINGTABLE");
					return;
				}
				while (!at_end() && !at_block_end())
				{
					skip_separators();
					if (at_block_end() || at_end()) break;
					auto id = parse_number();
					auto text = parse_string();
					if (id && text && *id >= 0 && *id <= 0xffff)
					{
						table.entries.push_back({ static_cast<std::uint16_t>(*id), std::move(*text) });
					}
					else
					{
						diagnostic(current().location, "invalid STRINGTABLE entry");
						recover_line();
					}
				}
				end_block();
				ResourceDefinition resource;
				resource.type = std::uint16_t{ 6 };
				resource.name = std::uint16_t{ 0 };
				resource.metadata = metadata;
				resource.payload = std::move(table);
				resource.location = location;
				output_.document.resources.push_back(std::move(resource));
				skip_newlines();
			}

			AcceleratorTable parse_accelerators()
			{
				AcceleratorTable table;
				if (!begin_block())
				{
					diagnostic(current().location, "expected BEGIN for ACCELERATORS");
					return table;
				}
				while (!at_end() && !at_block_end())
				{
					skip_separators();
					if (at_block_end() || at_end()) break;
					AcceleratorEntry entry;
					if (current().kind == TokenKind::string_literal || current().kind == TokenKind::character_literal)
					{
						entry.key = decode_string(current().text);
						++index_;
					}
					else
					{
						auto key = parse_number();
						if (key) entry.key = static_cast<std::uint16_t>(*key);
					}
					if (!accept_punctuation(",")) diagnostic(current().location, "expected ',' in ACCELERATORS entry");
					auto command = parse_number();
					if (command) entry.command_id = static_cast<std::uint16_t>(*command);
					while (accept_punctuation(","))
					{
						if (accept_keyword("VIRTKEY")) entry.flags |= 0x01;
					else if (accept_keyword("NOINVERT")) entry.flags |= 0x02;
					else if (accept_keyword("SHIFT")) entry.flags |= 0x04;
					else if (accept_keyword("CONTROL")) entry.flags |= 0x08;
					else if (accept_keyword("ALT")) entry.flags |= 0x10;
					else break;
				}
				table.entries.push_back(std::move(entry));
				skip_newlines();
			}
			end_block();
			skip_newlines();
			return table;
		}

			VersionInfoResource parse_version_info()
			{
				VersionInfoResource info;
				info.fixed_file_info[0] = 0xFEEF04BD;
				info.fixed_file_info[1] = 0x00010000;
				std::array<std::uint32_t, 4> file_version{};
				std::array<std::uint32_t, 4> product_version{};
				while (!at_end() && !is_keyword("BEGIN"))
				{
					if (accept_keyword("FILEVERSION")) parse_version_numbers(file_version);
					else if (accept_keyword("PRODUCTVERSION")) parse_version_numbers(product_version);
					else if (accept_keyword("FILEFLAGSMASK")) parse_version_field(info.fixed_file_info[6]);
					else if (accept_keyword("FILEFLAGS")) parse_version_field(info.fixed_file_info[7]);
					else if (accept_keyword("FILEOS")) parse_version_field(info.fixed_file_info[8]);
					else if (accept_keyword("FILETYPE")) parse_version_field(info.fixed_file_info[9]);
					else if (accept_keyword("FILESUBTYPE")) parse_version_field(info.fixed_file_info[10]);
					else if (accept_keyword("FILEDATE"))
					{
						parse_version_field(info.fixed_file_info[11]);
						if (accept_punctuation(",")) parse_version_field(info.fixed_file_info[12]);
					}
					else
					{
						break;
					}
					skip_newlines();
				}
				info.fixed_file_info[2] = (file_version[0] << 16) | file_version[1];
				info.fixed_file_info[3] = (file_version[2] << 16) | file_version[3];
				info.fixed_file_info[4] = (product_version[0] << 16) | product_version[1];
				info.fixed_file_info[5] = (product_version[2] << 16) | product_version[3];
				if (begin_block())
				{
					parse_version_nodes(info.children);
					end_block();
				}
				else
				{
					diagnostic(current().location, "expected BEGIN for VERSIONINFO");
				}
				skip_newlines();
				return info;
			}

			void parse_version_numbers(std::array<std::uint32_t, 4>& values)
			{
				for (std::size_t index = 0; index < values.size(); ++index)
				{
					auto value = parse_number();
					if (value) values[index] = static_cast<std::uint32_t>(*value);
					if (index + 1 < values.size() && !accept_punctuation(","))
					{
						diagnostic(current().location, "expected ',' in version number");
						return;
					}
				}
			}

			void parse_version_field(std::uint32_t& field)
			{
				auto value = parse_number();
				if (value) field = static_cast<std::uint32_t>(*value);
			}

			void parse_version_nodes(std::vector<VersionNode>& nodes)
			{
				while (!at_end() && !at_block_end())
				{
					skip_separators();
					if (at_block_end() || at_end()) break;
					if (accept_keyword("BLOCK"))
					{
						VersionNode node;
						auto key = parse_string();
						if (key) node.key = std::move(*key);
						if (begin_block())
						{
							parse_version_nodes(node.children);
							end_block();
					}
						nodes.push_back(std::move(node));
					}
					else if (accept_keyword("VALUE"))
					{
						VersionNode node;
						auto key = parse_string();
						if (key) node.key = std::move(*key);
						if (!accept_punctuation(",")) diagnostic(current().location, "expected ',' after VERSIONINFO VALUE name");
						if (current().kind == TokenKind::string_literal)
						{
						auto value = parse_string();
						if (value) node.string_value = std::move(*value);
							node.text_value = true;
						}
						else
						{
							while (current().kind != TokenKind::newline && !at_end())
							{
								auto value = parse_number();
								if (!value) break;
								node.numeric_values.push_back(static_cast<std::uint32_t>(*value));
								if (!accept_punctuation(",")) break;
							}
						}
						nodes.push_back(std::move(node));
					}
					else
					{
						diagnostic(current().location, "expected BLOCK or VALUE in VERSIONINFO");
						recover_line();
					}
					skip_newlines();
				}
			}

			std::span<const Token> tokens_;
			std::size_t index_ = 0;
			ResourceParseOutput output_;
			ResourceMetadata metadata_;
			std::unordered_map<std::string, std::int64_t> constants_;
		};
	}

	ResourceParseOutput parse_resource_script(std::span<const Token> tokens)
	{
		Parser parser(tokens);
		return parser.run();
	}
}
