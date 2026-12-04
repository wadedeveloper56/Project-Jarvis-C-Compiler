#include "pch.h"
#include "assembler.hpp"

#include "encoder.hpp"

#include <functional>

namespace jwasm2lib
{
	namespace
	{
		struct LayoutItem
		{
			const AstNode* node{};
			std::size_t section_index{};
			std::uint64_t offset{};
			std::size_t size{};
			std::uint16_t relative_size{};
		};

		struct LayoutSection
		{
			std::string name;
			std::string group;
			std::uint32_t alignment{ 1 };
			std::string class_name;
			bool has_reservation{};
			bool has_initialized_data{};
		};

		struct SegmentMetadata
		{
			std::uint32_t alignment{ 1 };
			std::string class_name;
		};

		struct PendingSymbolDeclaration
		{
			std::string directive;
			std::string name;
			std::string type;
			SourceLocation location;
		};

		struct PendingGroup
		{
			std::string name;
			std::vector<std::string> sections;
			SourceLocation location;
		};

		std::string upper(std::string_view text)
		{
			std::string result(text);
			for (auto& character : result)
				character = static_cast<char>(std::toupper(static_cast<unsigned char>(character)));
			return result;
		}

		std::string trim(std::string_view text);

		std::vector<std::string> split_values(std::string_view text)
		{
			std::vector<std::string> values;
			std::size_t begin = 0;
			int nesting = 0;
			char quote = '\0';
			for (std::size_t i = 0; i < text.size(); ++i)
			{
				const char character = text[i];
				if (quote != '\0')
				{
					if (character == quote) quote = '\0';
					continue;
				}
				if (character == '\'' || character == '"') quote = character;
				else if (character == '(' || character == '[') ++nesting;
				else if (character == ')' || character == ']') --nesting;
				else if (character == ',' && nesting == 0)
				{
					values.emplace_back(text.substr(begin, i - begin));
					begin = i + 1;
				}
			}
			if (begin < text.size()) values.emplace_back(text.substr(begin));
			return values;
		}

		std::vector<std::string> split_segment_attributes(std::string_view text)
		{
			std::vector<std::string> attributes;
			std::size_t begin = 0;
			int nesting = 0;
			char quote = '\0';
			for (std::size_t index = 0; index < text.size(); ++index)
			{
				const auto character = text[index];
				if (quote != '\0')
				{
					if (character == quote) quote = '\0';
					continue;
				}
				if (character == '\'' || character == '"') quote = character;
				else if (character == '(') ++nesting;
				else if (character == ')') --nesting;
				else if (nesting == 0 && (character == ',' || std::isspace(static_cast<unsigned char>(character))))
				{
					if (index > begin)
						attributes.push_back(trim(text.substr(begin, index - begin)));
					begin = index + 1;
				}
			}
			if (begin < text.size()) attributes.push_back(trim(text.substr(begin)));
			return attributes;
		}

		std::string trim(std::string_view text)
		{
			const auto begin = text.find_first_not_of(" \t\r\n");
			if (begin == std::string_view::npos) return {};
			const auto end = text.find_last_not_of(" \t\r\n");
			return std::string(text.substr(begin, end - begin + 1));
		}

		bool valid_identifier(std::string_view value)
		{
			if (value.empty() || !(std::isalpha(static_cast<unsigned char>(value.front())) || value.front() == '_' || value.front() == '@' || value.front() == '?'))
				return false;
			return std::all_of(value.begin() + 1, value.end(), [](unsigned char character)
			{
				return std::isalnum(character) != 0 || character == '_' || character == '@' || character == '?';
			});
		}

		std::optional<std::pair<std::string, std::string>> external_declaration(std::string_view item)
		{
			const auto colon = item.find(':');
			if (colon == std::string_view::npos) return std::nullopt;
			const auto name = trim(item.substr(0, colon));
			const auto type = upper(trim(item.substr(colon + 1)));
			static const std::unordered_set<std::string> supported_types{
				"ABS", "BYTE", "WORD", "DWORD", "QWORD", "TBYTE", "NEAR", "FAR", "PROC"
			};
			if (!valid_identifier(name) || !supported_types.contains(type)) return std::nullopt;
			return std::pair{ upper(name), type };
		}

		std::optional<std::int64_t> integer(std::string_view text)
		{
			while (!text.empty() && std::isspace(static_cast<unsigned char>(text.front()))) text.remove_prefix(1);
			while (!text.empty() && std::isspace(static_cast<unsigned char>(text.back()))) text.remove_suffix(1);
			if (text.empty()) return std::nullopt;
			bool negative = false;
			if (text.front() == '+' || text.front() == '-')
			{
				negative = text.front() == '-';
				text.remove_prefix(1);
			}
			int base = 10;
			if (text.size() > 1 && (text.back() == 'h' || text.back() == 'H' || text.back() == 'b' || text.back() == 'B' || text.back() == 'o' || text.back() == 'O' || text.back() == 'q' || text.back() == 'Q' || text.back() == 'd' || text.back() == 'D'))
			{
				const auto suffix = static_cast<char>(std::toupper(static_cast<unsigned char>(text.back())));
				base = suffix == 'H' ? 16 : suffix == 'B' ? 2 : suffix == 'O' || suffix == 'Q' ? 8 : 10;
				text.remove_suffix(1);
			}
			if (text.size() > 2 && text[0] == '0' && (text[1] == 'x' || text[1] == 'X'))
			{
				base = 16;
				text.remove_prefix(2);
			}
			std::uint64_t parsed{};
			const auto result = std::from_chars(text.data(), text.data() + text.size(), parsed, base);
			if (result.ec != std::errc{} || result.ptr != text.data() + text.size() || parsed > static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max())) return std::nullopt;
			return negative ? -static_cast<std::int64_t>(parsed) : static_cast<std::int64_t>(parsed);
		}

		class IntegerExpression
		{
		public:
			IntegerExpression(std::string_view text, const SymbolTable& symbols)
				: text_(text), symbols_(symbols)
			{
			}

			std::optional<std::int64_t> evaluate()
			{
				const auto value = parse_expression();
				skip_spaces();
				return value && position_ == text_.size() ? value : std::nullopt;
			}

		private:
			std::string_view text_;
			const SymbolTable& symbols_;
			std::size_t position_{};

			void skip_spaces()
			{
				while (position_ < text_.size() && std::isspace(static_cast<unsigned char>(text_[position_]))) ++position_;
			}

			std::optional<std::int64_t> parse_expression()
			{
				return parse_bit_or();
			}

			std::optional<std::int64_t> parse_bit_or()
			{
				auto left = parse_bit_xor();
				while (left)
				{
					skip_spaces();
					if (position_ == text_.size() || text_[position_] != '|') break;
					++position_;
					const auto right = parse_bit_xor();
					if (!right) return std::nullopt;
					*left |= *right;
				}
				return left;
			}

			std::optional<std::int64_t> parse_bit_xor()
			{
				auto left = parse_bit_and();
				while (left)
				{
					skip_spaces();
					if (position_ == text_.size() || text_[position_] != '^') break;
					++position_;
					const auto right = parse_bit_and();
					if (!right) return std::nullopt;
					*left ^= *right;
				}
				return left;
			}

			std::optional<std::int64_t> parse_bit_and()
			{
				auto left = parse_shift();
				while (left)
				{
					skip_spaces();
					if (position_ == text_.size() || text_[position_] != '&') break;
					++position_;
					const auto right = parse_shift();
					if (!right) return std::nullopt;
					*left &= *right;
				}
				return left;
			}

			std::optional<std::int64_t> parse_shift()
			{
				auto left = parse_additive();
				while (left)
				{
					skip_spaces();
					if (position_ + 1 >= text_.size() || text_[position_] != '<' || text_[position_ + 1] != '<') break;
					position_ += 2;
					const auto right = parse_additive();
					if (!right || *right < 0 || *right > 63) return std::nullopt;
					if (*right != 0 && (*left < 0 || *left > (std::numeric_limits<std::int64_t>::max() >> *right))) return std::nullopt;
					*left <<= *right;
				}
				return left;
			}

			std::optional<std::int64_t> parse_additive()
			{
				auto left = parse_term();
				while (left)
				{
					skip_spaces();
					if (position_ == text_.size() || (text_[position_] != '+' && text_[position_] != '-')) break;
					const auto operation = text_[position_++];
					const auto right = parse_term();
					if (!right) return std::nullopt;
					if (operation == '+')
					{
						if ((*right > 0 && *left > std::numeric_limits<std::int64_t>::max() - *right) ||
							(*right < 0 && *left < std::numeric_limits<std::int64_t>::min() - *right)) return std::nullopt;
						*left += *right;
					}
					else
					{
						if ((*right < 0 && *left > std::numeric_limits<std::int64_t>::max() + *right) ||
							(*right > 0 && *left < std::numeric_limits<std::int64_t>::min() + *right)) return std::nullopt;
						*left -= *right;
					}
				}
				return left;
			}

			std::optional<std::int64_t> parse_term()
			{
				auto left = parse_unary();
				while (left)
				{
					skip_spaces();
					if (position_ == text_.size() || (text_[position_] != '*' && text_[position_] != '/')) break;
					const auto operation = text_[position_++];
					const auto right = parse_unary();
					if (!right) return std::nullopt;
					if (operation == '/')
					{
						if (*right == 0 || (*left == std::numeric_limits<std::int64_t>::min() && *right == -1)) return std::nullopt;
						*left /= *right;
					}
					else
					{
						const auto maximum = std::numeric_limits<std::int64_t>::max();
						const auto minimum = std::numeric_limits<std::int64_t>::min();
						if ((*left > 0 && ((*right > 0 && *left > maximum / *right) ||
							(*right < 0 && *right < minimum / *left))) ||
							(*left < 0 && ((*right > 0 && *left < minimum / *right) ||
							(*right < 0 && *left < maximum / *right)))) return std::nullopt;
						*left *= *right;
					}
				}
				return left;
			}

			std::optional<std::int64_t> parse_unary()
			{
				skip_spaces();
				if (position_ < text_.size() && (text_[position_] == '+' || text_[position_] == '-' || text_[position_] == '~'))
				{
					const auto operation = text_[position_++];
					auto value = parse_unary();
					if (!value || (operation == '-' && *value == std::numeric_limits<std::int64_t>::min())) return std::nullopt;
					return operation == '~' ? ~*value : operation == '-' ? -*value : *value;
				}
				if (position_ < text_.size() && text_[position_] == '(')
				{
					++position_;
					auto value = parse_expression();
					skip_spaces();
					if (!value || position_ == text_.size() || text_[position_++] != ')') return std::nullopt;
					return value;
				}
				return parse_value();
			}

			std::optional<std::int64_t> parse_value()
			{
				skip_spaces();
				const auto begin = position_;
				while (position_ < text_.size())
				{
					const auto character = static_cast<unsigned char>(text_[position_]);
					if (std::isalnum(character) == 0 && character != '_' && character != '@' && character != '?') break;
					++position_;
				}
				if (begin == position_) return std::nullopt;
				const auto token = text_.substr(begin, position_ - begin);
				if (const auto value = integer(token)) return value;
				const auto* symbol = symbols_.find(token);
				return symbol ? std::optional<std::int64_t>(symbol->value) : std::nullopt;
			}
		};

		std::optional<std::int64_t> evaluate_expression(std::string_view text,
			const SymbolTable& symbols)
		{
			return IntegerExpression(text, symbols).evaluate();
		}

		std::optional<std::int64_t> alignment_value(const AstNode& node, const SymbolTable& symbols)
		{
			if (upper(node.directive) == "EVEN") return 2;
			return evaluate_expression(node.operands, symbols);
		}

		std::optional<SegmentMetadata> segment_metadata(std::string_view operands)
		{
			SegmentMetadata metadata;
			const auto attributes = split_segment_attributes(operands);
			if (attributes.empty()) return metadata;
			static const std::unordered_map<std::string, std::uint32_t> alignments{
				{ "BYTE", 1 }, { "WORD", 2 }, { "DWORD", 4 }, { "PARA", 16 }, { "PAGE", 256 }
			};
			bool alignment_seen = false;
			bool class_seen = false;
			for (const auto& attribute : attributes)
			{
				auto value = trim(attribute);
				if (value.size() >= 2 && (value.front() == '\'' || value.front() == '"') && value.back() == value.front())
					value = value.substr(1, value.size() - 2);
				value = upper(value);
				const auto alignment = alignments.find(value);
				if (alignment != alignments.end())
				{
					if (alignment_seen) return std::nullopt;
					metadata.alignment = alignment->second;
					alignment_seen = true;
				}
				else if (value == "USE16" || value == "USE32" || value == "USE64" || value == "PUBLIC" ||
					value == "PRIVATE" || value == "STACK" || value == "COMMON" || value == "READONLY" ||
					value == "EXECUTE" || value == "READ" || value == "WRITE")
				{
					continue;
				}
				else if (!value.empty() && !class_seen)
				{
					metadata.class_name = value;
					class_seen = true;
				}
				else return std::nullopt;
			}
			return metadata;
		}

		std::optional<std::size_t> reservation_size(const AstNode& node, const SymbolTable& symbols,
			DiagnosticEngine& diagnostics)
		{
			const auto count = evaluate_expression(node.operands, symbols);
			if (!count || *count < 0)
			{
				diagnostics.report(DiagCode::InvalidExpression, Severity::Error,
					"reservation count must be a nonnegative integer", node.location);
				return std::nullopt;
			}
			const auto directive = node.directive.empty() ? node.name : node.directive;
			const auto width = directive == "RESB" ? 1u : directive == "RESW" ? 2u : directive == "RESD" ? 4u : 8u;
			const auto unsigned_count = static_cast<std::uint64_t>(*count);
			if (unsigned_count > std::numeric_limits<std::size_t>::max() / width)
			{
				diagnostics.report(DiagCode::ValueOutOfRange, Severity::Error,
					"reservation size exceeds supported range", node.location);
				return std::nullopt;
			}
			return static_cast<std::size_t>(unsigned_count) * width;
		}

		std::optional<std::size_t> data_width(const AstNode& node)
		{
			auto directive = upper(node.directive);
			if (directive != "DB" && directive != "DW" && directive != "DD" && directive != "FARPTR" && directive != "REAL4" &&
				directive != "DQ" && directive != "REAL8" && directive != "DT" && directive != "TBYTE" &&
				directive != "OWORD" && directive != "YWORD") directive = upper(node.name);
			if (directive == "DB") return 1;
			if (directive == "DW") return 2;
			if (directive == "DD" || directive == "FARPTR" || directive == "REAL4") return 4;
			if (directive == "DQ" || directive == "REAL8") return 8;
			if (directive == "DT" || directive == "TBYTE") return 10;
			if (directive == "OWORD") return 16;
			if (directive == "YWORD") return 32;
			return std::nullopt;
		}

		struct DupInitializer
		{
			bool valid{};
			std::size_t count{};
			std::string values;
		};

		std::optional<DupInitializer> parse_dup_initializer(std::string_view text, const SymbolTable& symbols)
		{
			int nesting = 0;
			char quote = '\0';
			for (std::size_t index = 0; index + 3 <= text.size(); ++index)
			{
				const char character = text[index];
				if (quote != '\0')
				{
					if (character == quote) quote = '\0';
					continue;
				}
				if (character == '\'' || character == '"') quote = character;
				else if (character == '(') ++nesting;
				else if (character == ')') --nesting;
				if (nesting != 0 || index + 3 > text.size() || upper(text.substr(index, 3)) != "DUP") continue;
				const bool left_boundary = index == 0 ||
					!std::isalnum(static_cast<unsigned char>(text[index - 1])) && text[index - 1] != '_';
				const bool right_boundary = index + 3 == text.size() ||
					!std::isalnum(static_cast<unsigned char>(text[index + 3])) && text[index + 3] != '_';
				if (!left_boundary || !right_boundary) continue;

				const auto count_value = evaluate_expression(text.substr(0, index), symbols);
				std::size_t suffix = index + 3;
				while (suffix < text.size() && std::isspace(static_cast<unsigned char>(text[suffix]))) ++suffix;
				if (!count_value || *count_value < 0 ||
					suffix == text.size() || text[suffix] != '(')
					return DupInitializer{};

				const auto unsigned_count = static_cast<std::uint64_t>(*count_value);
				const auto size_count = static_cast<std::size_t>(unsigned_count);
				if (static_cast<std::uint64_t>(size_count) != unsigned_count) return DupInitializer{};
				const auto values_begin = ++suffix;
				int parentheses = 1;
				quote = '\0';
				for (; suffix < text.size(); ++suffix)
				{
					const char value = text[suffix];
					if (quote != '\0')
					{
						if (value == quote) quote = '\0';
						continue;
					}
					if (value == '\'' || value == '"') quote = value;
					else if (value == '(') ++parentheses;
					else if (value == ')' && --parentheses == 0) break;
				}
				if (parentheses != 0) return DupInitializer{};
				const auto close = suffix;
				auto trailing = close + 1;
				while (trailing < text.size() && std::isspace(static_cast<unsigned char>(text[trailing]))) ++trailing;
				if (trailing != text.size()) return DupInitializer{};
				return DupInitializer{ true, size_count, std::string(text.substr(values_begin, close - values_begin)) };
			}
			return std::nullopt;
		}

		bool contains_uninitialized_initializer(std::string_view value, const SymbolTable& symbols)
		{
			if (value == "?") return true;
			if (const auto duplicate = parse_dup_initializer(value, symbols))
			{
				if (!duplicate->valid) return false;
				const auto initializers = split_values(duplicate->values);
				return std::all_of(initializers.begin(), initializers.end(),
					[&](const std::string& initializer) { return contains_uninitialized_initializer(initializer, symbols); });
			}
			return false;
		}

		std::optional<std::size_t> initializer_size(std::string_view value, std::size_t width,
			const AstNode& node, const SymbolTable& symbols, DiagnosticEngine& diagnostics)
		{
			if (const auto duplicate = parse_dup_initializer(value, symbols))
			{
				if (!duplicate->valid)
				{
					diagnostics.report(DiagCode::InvalidExpression, Severity::Error,
						"invalid DUP count or initializer", node.location);
					return std::nullopt;
				}
				std::size_t repeated_size = 0;
				const auto values = split_values(duplicate->values);
				if (duplicate->count != 0 && values.empty())
				{
					diagnostics.report(DiagCode::InvalidExpression, Severity::Error,
						"DUP requires an initializer when its count is nonzero", node.location);
					return std::nullopt;
				}
				for (const auto& item : values)
				{
					const auto item_size = initializer_size(item, width, node, symbols, diagnostics);
					if (!item_size) return std::nullopt;
					if (repeated_size > std::numeric_limits<std::size_t>::max() - *item_size)
					{
						diagnostics.report(DiagCode::ValueOutOfRange, Severity::Error,
							"DUP initializer size overflows the flat image", node.location);
						return std::nullopt;
					}
					repeated_size += *item_size;
				}
				if (duplicate->count != 0 && repeated_size > std::numeric_limits<std::size_t>::max() / duplicate->count)
				{
					diagnostics.report(DiagCode::ValueOutOfRange, Severity::Error,
						"DUP initializer size overflows the flat image", node.location);
					return std::nullopt;
				}
				return repeated_size * duplicate->count;
			}
			if (value == "?") return width;
			if (value.size() >= 2 && (value.front() == '\'' || value.front() == '"') && value.back() == value.front())
				return value.size() - 2;
			return width;
		}

		bool data_size(const AstNode& node, std::size_t& size, const SymbolTable& symbols, DiagnosticEngine& diagnostics)
		{
			const auto width = data_width(node);
			if (!width)
			{
				diagnostics.report(DiagCode::UnsupportedConstruct, Severity::Error,
					"data directive is not supported by the flat assembler", node.location);
				return false;
			}
			size = 0;
			for (const auto& value : split_values(node.operands))
			{
				if (value.empty()) continue;
				const auto value_size = initializer_size(value, *width, node, symbols, diagnostics);
				if (!value_size || size > std::numeric_limits<std::size_t>::max() - *value_size)
				{
					if (value_size)
						diagnostics.report(DiagCode::ValueOutOfRange, Severity::Error,
							"data initializer size overflows the flat image", node.location);
					return false;
				}
				size += *value_size;
			}
			return true;
		}

		void append_integer(std::vector<std::uint8_t>& bytes, std::uint64_t value, std::size_t width)
		{
			for (std::size_t i = 0; i < width; ++i)
				bytes.push_back(static_cast<std::uint8_t>(value >> (i * 8)));
		}

		struct SymbolAddend
		{
			std::string symbol;
			std::int64_t addend{};
		};

		std::optional<SymbolAddend> simple_relocation_expression(std::string_view value, const SymbolTable& symbols)
		{
			const auto operand = trim(value);
			std::size_t name_end = 0;
			while (name_end < operand.size())
			{
				const auto character = static_cast<unsigned char>(operand[name_end]);
				if (std::isalnum(character) == 0 && character != '_' && character != '@' && character != '?') break;
				++name_end;
			}
			const auto name_view = std::string_view(operand).substr(0, name_end);
			if (!valid_identifier(name_view)) return std::nullopt;
			const auto name = upper(name_view);
			const auto* symbol = symbols.find(name);
			if (!symbol || (symbol->kind != SymbolKind::Label && symbol->kind != SymbolKind::External))
				return std::nullopt;
			const auto suffix = trim(std::string_view(operand).substr(name_end));
			if (suffix.empty()) return SymbolAddend{ name, 0 };
			if ((suffix.front() != '+' && suffix.front() != '-') || suffix.size() == 1) return std::nullopt;
			const auto magnitude = integer(trim(std::string_view(suffix).substr(1)));
			if (!magnitude || *magnitude < 0) return std::nullopt;
			return SymbolAddend{ name, suffix.front() == '-' ? -*magnitude : *magnitude };
		}

		bool contains_relocatable_symbol(std::string_view value, const SymbolTable& symbols)
		{
			for (std::size_t position = 0; position < value.size();)
			{
				const auto character = static_cast<unsigned char>(value[position]);
				if (std::isalnum(character) == 0 && character != '_' && character != '@' && character != '?')
				{
					++position;
					continue;
				}
				const auto begin = position++;
				while (position < value.size())
				{
					const auto next = static_cast<unsigned char>(value[position]);
					if (std::isalnum(next) == 0 && next != '_' && next != '@' && next != '?') break;
					++position;
				}
				const auto token = value.substr(begin, position - begin);
				if (integer(token)) continue;
				const auto* symbol = symbols.find(upper(token));
				if (symbol && (symbol->kind == SymbolKind::Label || symbol->kind == SymbolKind::External)) return true;
			}
			return false;
		}

		bool emit_data(const AstNode& node, std::vector<std::uint8_t>& bytes, const SymbolTable& symbols,
			const AssemblerOptions& options, std::size_t section_index, std::vector<Relocation>& relocations,
			DiagnosticEngine& diagnostics)
		{
			const auto width = data_width(node);
			if (!width) return false;
			if (upper(node.directive) == "FARPTR" || upper(node.name) == "FARPTR")
			{
				if (options.bitness != 16 || !options.preserve_symbolic_fixups)
				{
					diagnostics.report(DiagCode::UnsupportedConstruct, Severity::Error,
						"FARPTR requires 16-bit object output", node.location);
					return false;
				}
				const auto values = split_values(node.operands);
				if (values.size() != 1 || parse_dup_initializer(values.front(), symbols))
				{
					diagnostics.report(DiagCode::UnsupportedConstruct, Severity::Error,
						"FARPTR requires one plain symbol operand", node.location);
					return false;
				}
				const auto target = simple_relocation_expression(values.front(), symbols);
				if (!target)
				{
					diagnostics.report(DiagCode::UnsupportedConstruct, Severity::Error,
						"FARPTR requires one plain label or external symbol", node.location);
					return false;
				}
				const auto offset = bytes.size();
				append_integer(bytes, 0, *width);
				relocations.push_back({ section_index, offset, RelocationKind::Pointer16_16, 4, 0,
					target->symbol, target->addend, node.location });
				return true;
			}
			std::function<bool(std::string_view)> emit_initializer = [&](std::string_view value)
			{
				if (value.empty()) return true;
				if (const auto duplicate = parse_dup_initializer(value, symbols))
				{
					if (!duplicate->valid)
					{
						diagnostics.report(DiagCode::InvalidExpression, Severity::Error,
							"invalid DUP count or initializer", node.location);
						return false;
					}
					const auto repeated_values = split_values(duplicate->values);
					for (std::size_t repetition = 0; repetition < duplicate->count; ++repetition)
						for (const auto& repeated_value : repeated_values)
							if (!emit_initializer(repeated_value)) return false;
					return true;
				}
				if (value == "?")
				{
					bytes.insert(bytes.end(), *width, 0);
					return true;
				}
				if ((value.front() == '\'' || value.front() == '"') && value.size() >= 2 && value.back() == value.front())
				{
					for (std::size_t i = 1; i + 1 < value.size(); ++i) bytes.push_back(static_cast<std::uint8_t>(value[i]));
					return true;
				}
				if (options.preserve_symbolic_fixups)
				{
					if (const auto target = simple_relocation_expression(value, symbols))
					{
						if (options.bitness != 16 && *width != 4)
						{
							diagnostics.report(DiagCode::UnsupportedConstruct, Severity::Error,
								"32-bit and 64-bit object data fixups support DD only", node.location);
							return false;
						}
						RelocationKind kind{};
						switch (*width)
						{
						case 1: kind = RelocationKind::Absolute8; break;
						case 2: kind = RelocationKind::Absolute16; break;
						case 4: kind = RelocationKind::Absolute32; break;
						default:
							diagnostics.report(DiagCode::UnsupportedConstruct, Severity::Error,
								"symbolic object data fixups support DD outside 16-bit mode", node.location);
							return false;
						}
						const auto offset = bytes.size();
						append_integer(bytes, 0, *width);
						relocations.push_back({ section_index, offset, kind, static_cast<std::uint8_t>(*width), 0,
							target->symbol, target->addend, node.location });
						return true;
					}
					if (contains_relocatable_symbol(value, symbols))
					{
						diagnostics.report(DiagCode::UnsupportedConstruct, Severity::Error,
							"16-bit object data fixups require one symbol plus an integer addend", node.location);
						return false;
					}
				}
				const auto parsed = evaluate_expression(value, symbols);
				if (!parsed)
				{
					diagnostics.report(DiagCode::InvalidExpression, Severity::Error, "invalid integer data initializer", node.location);
					return false;
				}
				append_integer(bytes, static_cast<std::uint64_t>(*parsed), *width);
				return true;
			};

			std::size_t size = 0;
			if (!data_size(node, size, symbols, diagnostics)) return false;
			if (size > bytes.max_size() - bytes.size())
			{
				diagnostics.report(DiagCode::ValueOutOfRange, Severity::Error,
					"data initializer exceeds the flat image limit", node.location);
				return false;
			}
			bytes.reserve(bytes.size() + size);
			for (const auto& value : split_values(node.operands))
				if (!emit_initializer(value)) return false;
			return true;
		}

		std::optional<std::string> branch_target(const AstNode& node, bool include_call = false)
		{
			const auto mnemonic = upper(node.directive);
			if (include_call && mnemonic == "CALL")
			{
				auto text = std::string_view(node.operands);
				while (!text.empty() && std::isspace(static_cast<unsigned char>(text.front()))) text.remove_prefix(1);
				while (!text.empty() && std::isspace(static_cast<unsigned char>(text.back()))) text.remove_suffix(1);
				if (text.empty() || text.find_first_of(",[]") != std::string_view::npos || integer(text)) return std::nullopt;
				return upper(text);
			}
			const bool conditional = mnemonic.size() > 1 && mnemonic[0] == 'J' && mnemonic != "JMP" &&
				mnemonic != "JCXZ" && mnemonic != "JECXZ" && mnemonic != "JRCXZ";
			if (mnemonic != "JMP" && !conditional) return std::nullopt;
			auto text = std::string_view(node.operands);
			while (!text.empty() && std::isspace(static_cast<unsigned char>(text.front()))) text.remove_prefix(1);
			while (!text.empty() && std::isspace(static_cast<unsigned char>(text.back()))) text.remove_suffix(1);
			if (text.empty() || text.find_first_of(",[]") != std::string_view::npos || integer(text)) return std::nullopt;
			return upper(text);
		}

		std::uint16_t near_width(std::uint8_t bitness)
		{
			return bitness == 16 ? 16 : 32;
		}

		bool define_label(SymbolTable& symbols, const AstNode& node, std::string_view section,
			std::uint64_t offset, DiagnosticEngine& diagnostics)
		{
			if (offset > static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max()))
			{
				diagnostics.report(DiagCode::ValueOutOfRange, Severity::Error, "label offset exceeds the expression range", node.location);
				return false;
			}
			const auto name = upper(node.name);
			Symbol symbol{ name, SymbolKind::Label, std::string(section), offset, static_cast<std::int64_t>(offset), node.location };
			if (symbols.define(std::move(symbol))) return true;
			diagnostics.report(DiagCode::RedefinedSymbol, Severity::Error, "duplicate symbol " + name, node.location);
			return false;
		}

		bool define_constant(SymbolTable& symbols, const AstNode& node, DiagnosticEngine& diagnostics)
		{
			const auto value = symbols.evaluate(node.operands);
			if (!value)
			{
				diagnostics.report(DiagCode::InvalidExpression, Severity::Error,
					"constant expression is invalid or references a symbol not yet defined", node.location);
				return false;
			}
			const auto name = upper(node.name);
			Symbol symbol{ name, SymbolKind::Constant, {}, 0, *value, node.location };
			if (symbols.define(std::move(symbol))) return true;
			diagnostics.report(DiagCode::RedefinedSymbol, Severity::Error, "duplicate symbol " + name, node.location);
			return false;
		}
	}

	bool SymbolTable::define(Symbol symbol)
	{
		const auto key = upper(symbol.name);
		symbol.name = key;
		return entries_.emplace(key, std::move(symbol)).second;
	}

	const Symbol* SymbolTable::find(std::string_view name) const
	{
		const auto found = entries_.find(upper(name));
		return found == entries_.end() ? nullptr : &found->second;
	}

	std::optional<std::int64_t> SymbolTable::evaluate(std::string_view expression) const
	{
		return IntegerExpression(expression, *this).evaluate();
	}

	std::unordered_map<std::string, std::uint64_t> SymbolTable::label_values() const
	{
		std::unordered_map<std::string, std::uint64_t> values;
		for (const auto& [name, symbol] : entries_)
			if (symbol.kind == SymbolKind::Label) values.emplace(name, symbol.offset);
		return values;
	}

	const std::unordered_map<std::string, Symbol>& SymbolTable::entries() const noexcept
	{
		return entries_;
	}

	void SymbolTable::clear() noexcept
	{
		entries_.clear();
	}

	Assembler::Assembler(AssemblerOptions options, DiagnosticEngine& diagnostics)
		: options_(options), diagnostics_(diagnostics)
	{
	}

	AssemblyResult Assembler::assemble(const ParseResult& parse_result)
	{
		AssemblyResult result;
		std::vector<LayoutSection> sections;
		std::unordered_map<std::string, std::size_t> section_indices;
		std::vector<LayoutItem> items;
		std::vector<PendingSymbolDeclaration> symbol_declarations;
		std::vector<PendingGroup> group_declarations;
		std::optional<std::string> start_address_symbol;
		std::optional<std::size_t> active_section;
		auto get_section = [&](std::string_view name)
		{
			const auto key = upper(name);
			const auto found = section_indices.find(key);
			if (found != section_indices.end()) return found->second;
			const auto index = sections.size();
			section_indices.emplace(key, index);
			sections.push_back({ std::string(name) });
			return index;
		};
		auto append_item = [&](const AstNode& node, std::size_t section_index)
		{
			if (node.kind == AstKind::Directive && upper(node.directive) == "END")
			{
				const auto entry = trim(node.operands);
				if (!entry.empty())
				{
					if (start_address_symbol)
						diagnostics_.report(DiagCode::InvalidDeclaration, Severity::Error,
							"multiple END entry symbols are not supported", node.location);
					else
						start_address_symbol = upper(entry);
				}
				return items.size();
			}
			if (node.kind == AstKind::Label || node.kind == AstKind::Constant || node.kind == AstKind::Instruction ||
				node.kind == AstKind::Data || node.kind == AstKind::Reservation || node.kind == AstKind::Alignment)
			{
				const auto item_index = items.size();
				items.push_back({ &node, section_index });
				return item_index;
			}
			if (node.kind == AstKind::Directive && (upper(node.directive) == "ENDS" || upper(node.directive) == "ENDP")) return items.size();
			if (node.kind == AstKind::Declaration)
			{
				const auto directive = upper(node.directive);
				if (directive != "PUBLIC" && directive != "PRIVATE" && directive != "EXTERN" && directive != "EXTRN")
				{
					diagnostics_.report(DiagCode::UnsupportedConstruct, Severity::Error,
						"declaration is not supported by Phase 6 symbol semantics", node.location);
					return items.size();
				}
				for (const auto& entry : split_values(node.operands))
				{
					if (entry.empty())
					{
						diagnostics_.report(DiagCode::InvalidDeclaration, Severity::Error,
							"empty symbol in declaration", node.location);
						continue;
					}
					if (directive == "EXTERN" || directive == "EXTRN")
					{
						const auto external = external_declaration(entry);
						if (!external)
						{
							diagnostics_.report(DiagCode::InvalidDeclaration, Severity::Error,
								"external declaration must use a supported name:type form", node.location);
							continue;
						}
						symbol_declarations.push_back({ directive, external->first, external->second, node.location });
					}
					else
					{
						const auto name = trim(entry);
						if (!valid_identifier(name))
						{
							diagnostics_.report(DiagCode::InvalidDeclaration, Severity::Error,
								"invalid symbol name in visibility declaration", node.location);
							continue;
						}
						symbol_declarations.push_back({ directive, upper(name), {}, node.location });
					}
				}
				return items.size();
			}
			if (node.kind == AstKind::Group || node.kind == AstKind::Directive)
			{
				if (node.kind == AstKind::Directive && (upper(node.directive) == "END" || upper(node.directive) == "ENDP")) return items.size();
				if (node.kind == AstKind::Directive && (upper(node.directive) == ".MODEL" || upper(node.directive) == ".DATA" ||
					upper(node.directive) == ".DATA?" || upper(node.directive) == ".CONST" || upper(node.directive) == ".CODE" ||
					upper(node.directive) == "ASSUME" || upper(node.directive) == "OPTION" || upper(node.directive).starts_with(".")))
				{
					diagnostics_.report(DiagCode::UnsupportedConstruct, Severity::Error,
						"directive has no Phase 6 layout semantics", node.location);
					return items.size();
				}
				if (node.kind == AstKind::Group)
				{
					diagnostics_.report(DiagCode::UnsupportedConstruct, Severity::Error,
						"declaration has no Phase 6 layout semantics", node.location);
				}
				return items.size();
			}
			diagnostics_.report(DiagCode::UnsupportedConstruct, Severity::Error,
				"construct is not supported by Phase 6 layout", node.location);
			return items.size();
		};

		for (const auto& node : parse_result.nodes)
		{
			if (node.kind == AstKind::Segment)
			{
				const auto section_index = get_section(node.name);
				const auto metadata = segment_metadata(node.operands);
				if (!metadata)
				{
					diagnostics_.report(DiagCode::UnsupportedConstruct, Severity::Error,
						"unsupported or conflicting SEGMENT attributes", node.location);
					continue;
				}
				auto& section = sections[section_index];
				if ((!section.class_name.empty() && section.class_name != metadata->class_name) ||
					(section.alignment != 1 && section.alignment != metadata->alignment))
				{
					diagnostics_.report(DiagCode::InvalidDeclaration, Severity::Error,
						"conflicting SEGMENT metadata for " + section.name, node.location);
					continue;
				}
				section.alignment = metadata->alignment;
				section.class_name = metadata->class_name;
				active_section = section_index;
				for (const auto& child : node.children) append_item(child, section_index);
				active_section.reset();
				continue;
			}
			if (node.kind == AstKind::Group)
			{
				if (!valid_identifier(node.name) || node.operands.empty())
				{
					diagnostics_.report(DiagCode::InvalidDeclaration, Severity::Error,
						"GROUP requires a name and at least one section", node.location);
					continue;
				}
				PendingGroup group{ upper(node.name), {}, node.location };
				for (const auto& member : split_values(node.operands))
				{
					const auto section_name = trim(member);
					if (!valid_identifier(section_name))
					{
						diagnostics_.report(DiagCode::InvalidDeclaration, Severity::Error,
							"invalid section name in GROUP declaration", node.location);
						continue;
					}
					group.sections.push_back(upper(section_name));
				}
				group_declarations.push_back(std::move(group));
				continue;
			}
			if (node.kind == AstKind::Directive && upper(node.directive) == "ENDS") continue;
			if (active_section)
			{
				append_item(node, *active_section);
				continue;
			}
			append_item(node, get_section("FLAT"));
		}
		if (diagnostics_.has_errors()) return {};
		if (sections.empty()) get_section("FLAT");
		std::unordered_map<std::string, std::size_t> group_indices;
		for (std::size_t index = 0; index < group_declarations.size(); ++index)
		{
			const auto& group = group_declarations[index];
			if (!group_indices.emplace(group.name, index).second)
			{
				diagnostics_.report(DiagCode::RedefinedSymbol, Severity::Error,
					"duplicate GROUP declaration " + group.name, group.location);
				continue;
			}
			std::unordered_set<std::string> seen_members;
			for (const auto& member : group.sections)
			{
				const auto section = section_indices.find(member);
				if (section == section_indices.end())
				{
					diagnostics_.report(DiagCode::InvalidDeclaration, Severity::Error,
						"GROUP member section is not declared: " + member, group.location);
					continue;
				}
				if (!seen_members.insert(member).second)
				{
					diagnostics_.report(DiagCode::InvalidDeclaration, Severity::Error,
						"duplicate section in GROUP declaration: " + member, group.location);
					continue;
				}
				auto& section_layout = sections[section->second];
				if (!section_layout.group.empty())
				{
					diagnostics_.report(DiagCode::InvalidDeclaration, Severity::Error,
						"section belongs to more than one GROUP: " + member, group.location);
					continue;
				}
				section_layout.group = group.name;
			}
		}
		if (diagnostics_.has_errors()) return {};
		std::unordered_set<std::string> relocation_symbols;
		if (options_.preserve_symbolic_fixups)
		{
			for (const auto& item : items)
				if (item.node->kind == AstKind::Label)
					relocation_symbols.insert(upper(item.node->name));
			for (const auto& declaration : symbol_declarations)
				if (declaration.directive == "EXTERN" || declaration.directive == "EXTRN")
					relocation_symbols.insert(declaration.name);
		}
		for (auto& item : items)
			if (item.node->kind == AstKind::Instruction && branch_target(*item.node, options_.preserve_symbolic_fixups))
				item.relative_size = options_.preserve_symbolic_fixups ? near_width(options_.bitness) : 8;

		SymbolTable symbols;
		const auto maximum_iterations = items.size() + 1;
		bool converged = false;
		for (std::size_t iteration = 0; iteration < maximum_iterations; ++iteration)
		{
			symbols.clear();
			std::vector<std::uint64_t> offsets(sections.size());
			for (auto& item : items)
			{
				auto& offset = offsets[item.section_index];
				item.offset = offset;
				const auto& node = *item.node;
				if (node.kind == AstKind::Label)
				{
					if (!define_label(symbols, node, sections[item.section_index].name, offset, diagnostics_)) return {};
					item.size = 0;
				}
				else if (node.kind == AstKind::Constant)
				{
					if (!define_constant(symbols, node, diagnostics_)) return {};
					item.size = 0;
				}
				else if (node.kind == AstKind::Alignment)
				{
					const auto alignment = alignment_value(node, symbols);
					if (!alignment || *alignment <= 0 || (*alignment & (*alignment - 1)) != 0)
					{
						diagnostics_.report(DiagCode::InvalidExpression, Severity::Error,
							"alignment must be a positive power of two", node.location);
						return {};
					}
					item.size = static_cast<std::size_t>((*alignment - (offset % static_cast<std::uint64_t>(*alignment))) % static_cast<std::uint64_t>(*alignment));
				}
				else if (node.kind == AstKind::Data)
				{
					if (!data_size(node, item.size, symbols, diagnostics_)) return {};
					const auto initializers = split_values(node.operands);
					const bool uninitialized = !initializers.empty() && std::all_of(initializers.begin(), initializers.end(),
						[&](const std::string& initializer) { return contains_uninitialized_initializer(initializer, symbols); });
					if (options_.preserve_symbolic_fixups && uninitialized)
						sections[item.section_index].has_reservation = true;
					else if (!uninitialized)
						sections[item.section_index].has_initialized_data = true;
				}
				else if (node.kind == AstKind::Reservation)
				{
					const auto size = reservation_size(node, symbols, diagnostics_);
					if (!size) return {};
					item.size = *size;
					sections[item.section_index].has_reservation = true;
				}
				else if (node.kind == AstKind::Instruction)
				{
					sections[item.section_index].has_initialized_data = true;
					EncoderOptions encoder_options{ options_.bitness };
					encoder_options.symbols = symbols.label_values();
					encoder_options.relocation_symbols = relocation_symbols;
					encoder_options.instruction_address = offset;
					encoder_options.relative_size = item.relative_size;
					encoder_options.preserve_symbolic_fixups = options_.preserve_symbolic_fixups;
					DiagnosticEngine trial_diagnostics;
					Encoder encoder(encoder_options, trial_diagnostics);
					std::vector<std::uint8_t> encoded;
					if (!encoder.encode_instruction(node, encoded))
					{
						if (!branch_target(node, true))
						{
							for (const auto& diagnostic : trial_diagnostics.diagnostics())
								diagnostics_.report(diagnostic.code, diagnostic.severity, diagnostic.message, node.location);
							return {};
						}
						item.size = item.relative_size == 8 ? 2u : upper(node.directive) == "CALL" ?
							1u + near_width(options_.bitness) / 8u :
							(upper(node.directive) == "JMP" ? 1u + item.relative_size / 8u : 2u + item.relative_size / 8u);
					}
					else item.size = encoded.size();
				}
				if (offset > std::numeric_limits<std::uint64_t>::max() - item.size)
				{
					diagnostics_.report(DiagCode::ValueOutOfRange, Severity::Error, "section layout size overflow", node.location);
					return {};
				}
				offset += item.size;
			}
			if (diagnostics_.has_errors()) return {};
		for (const auto& section : sections)
			if (options_.preserve_symbolic_fixups && section.has_reservation && section.has_initialized_data)
			{
				diagnostics_.report(DiagCode::UnsupportedConstruct, Severity::Error,
					"sections cannot mix initialized data and uninitialized reservations", {});
				return {};
			}

			bool promoted = false;
			for (auto& item : items)
			{
				if (item.node->kind != AstKind::Instruction || item.relative_size != 8) continue;
				const auto branch_symbol = branch_target(*item.node, options_.preserve_symbolic_fixups);
				if (!branch_symbol) continue;
				const auto* target = symbols.find(*branch_symbol);
				if (!target || target->kind != SymbolKind::Label)
				{
					diagnostics_.report(DiagCode::UndefinedSymbol, Severity::Error,
						"undefined branch target " + *branch_symbol, item.node->location);
					return {};
				}
				if (target->section != sections[item.section_index].name)
				{
					diagnostics_.report(DiagCode::UnsupportedConstruct, Severity::Error,
						"relative branch target is in a different section", item.node->location);
					return {};
				}
				EncoderOptions short_options{ options_.bitness };
				short_options.symbols = symbols.label_values();
				short_options.relocation_symbols = relocation_symbols;
				short_options.instruction_address = item.offset;
				short_options.relative_size = 8;
				DiagnosticEngine short_diagnostics;
				Encoder short_encoder(short_options, short_diagnostics);
				std::vector<std::uint8_t> short_bytes;
				if (!short_encoder.encode_instruction(*item.node, short_bytes))
				{
					item.relative_size = near_width(options_.bitness);
					promoted = true;
				}
			}
			if (!promoted) { converged = true; break; }
		}
		if (!converged)
		{
			diagnostics_.report(DiagCode::InternalFailure, Severity::Error, "branch relaxation exceeded the monotonic promotion pass limit");
			return {};
		}

		std::vector<std::uint64_t> final_offsets(sections.size());
		symbols.clear();
		for (auto& item : items)
		{
			auto& offset = final_offsets[item.section_index];
			item.offset = offset;
			if (item.node->kind == AstKind::Label)
			{
				if (!define_label(symbols, *item.node, sections[item.section_index].name, offset, diagnostics_)) return {};
			}
			else if (item.node->kind == AstKind::Constant && !define_constant(symbols, *item.node, diagnostics_)) return {};
			if (item.node->kind == AstKind::Alignment)
			{
				const auto alignment = alignment_value(*item.node, symbols);
				if (!alignment || *alignment <= 0 || (*alignment & (*alignment - 1)) != 0)
				{
					diagnostics_.report(DiagCode::InvalidExpression, Severity::Error,
						"alignment must be a positive power of two", item.node->location);
					return {};
				}
				item.size = static_cast<std::size_t>((*alignment - (offset % static_cast<std::uint64_t>(*alignment))) % static_cast<std::uint64_t>(*alignment));
			}
			else if (item.node->kind == AstKind::Reservation)
			{
				const auto size = reservation_size(*item.node, symbols, diagnostics_);
				if (!size) return {};
				item.size = *size;
			}
			else if (item.node->kind == AstKind::Data)
			{
				const auto initializers = split_values(item.node->operands);
				if (!initializers.empty() && std::all_of(initializers.begin(), initializers.end(),
					[&](const std::string& initializer) { return contains_uninitialized_initializer(initializer, symbols); }))
					sections[item.section_index].has_reservation = true;
			}
			offset += item.size;
		}
		if (diagnostics_.has_errors()) return {};
		for (const auto& group : group_declarations)
			if (symbols.find(group.name))
				diagnostics_.report(DiagCode::InvalidDeclaration, Severity::Error,
					"GROUP name conflicts with a symbol: " + group.name, group.location);

		std::unordered_map<std::string, SymbolBinding> bindings;
		std::unordered_map<std::string, PendingSymbolDeclaration> external_symbols;
		for (const auto& declaration : symbol_declarations)
		{
			if (declaration.directive == "EXTERN" || declaration.directive == "EXTRN")
			{
				const auto existing = external_symbols.find(declaration.name);
				if (existing != external_symbols.end() && existing->second.type != declaration.type)
				{
					diagnostics_.report(DiagCode::InvalidDeclaration, Severity::Error,
						"conflicting external type for " + declaration.name, declaration.location);
					continue;
				}
				if (symbols.find(declaration.name))
				{
					diagnostics_.report(DiagCode::InvalidDeclaration, Severity::Error,
						"external symbol is also defined locally: " + declaration.name, declaration.location);
					continue;
				}
				external_symbols.emplace(declaration.name, declaration);
				continue;
			}
			const auto binding = declaration.directive == "PUBLIC" ? SymbolBinding::Public : SymbolBinding::Private;
			if (external_symbols.contains(declaration.name))
			{
				diagnostics_.report(DiagCode::InvalidDeclaration, Severity::Error,
					"visibility declaration conflicts with EXTERN symbol " + declaration.name, declaration.location);
				continue;
			}
			const auto existing = bindings.find(declaration.name);
			if (existing != bindings.end() && existing->second != binding)
			{
				diagnostics_.report(DiagCode::InvalidDeclaration, Severity::Error,
					"conflicting PUBLIC/PRIVATE declarations for " + declaration.name, declaration.location);
				continue;
			}
			bindings[declaration.name] = binding;
		}
		for (const auto& declaration : symbol_declarations)
		{
			if ((declaration.directive == "PUBLIC" || declaration.directive == "PRIVATE") && !symbols.find(declaration.name))
			{
				diagnostics_.report(DiagCode::UndefinedSymbol, Severity::Error,
					"visibility declaration references undefined symbol " + declaration.name, declaration.location);
				continue;
			}
		}
		if (diagnostics_.has_errors()) return {};
		SymbolTable final_symbols;
		for (const auto& [name, existing] : symbols.entries())
		{
			auto symbol = existing;
			const auto binding = bindings.find(name);
			if (binding != bindings.end()) symbol.binding = binding->second;
			final_symbols.define(std::move(symbol));
		}
		for (const auto& [name, declaration] : external_symbols)
		{
			Symbol symbol{ name, SymbolKind::External, {}, 0, 0, declaration.location };
			symbol.binding = SymbolBinding::External;
			symbol.declared_type = declaration.type;
			symbol.defined = false;
			if (!final_symbols.define(std::move(symbol)))
			{
				diagnostics_.report(DiagCode::InvalidDeclaration, Severity::Error,
					"duplicate external symbol " + name, declaration.location);
			}
		}
		if (diagnostics_.has_errors()) return {};

		AssemblyResult completed;
		completed.bitness = options_.bitness;
		completed.start_address_symbol = start_address_symbol;
		completed.AssemblyResult::symbols = final_symbols.label_values();
		completed.symbol_table = final_symbols;
		std::vector<std::string> symbol_names;
		symbol_names.reserve(final_symbols.entries().size());
		for (const auto& [name, symbol] : final_symbols.entries()) symbol_names.push_back(name);
		std::sort(symbol_names.begin(), symbol_names.end());
		for (const auto& name : symbol_names)
			completed.symbol_records.push_back(*final_symbols.find(name));
		for (const auto& group : group_declarations)
			completed.groups.push_back({ group.name, group.sections, group.location });
		for (std::size_t index = 0; index < sections.size(); ++index)
		{
			ObjectSection section{ sections[index].name, sections[index].group, {}, final_offsets[index] };
			section.alignment = sections[index].alignment;
			section.class_name = sections[index].class_name;
			section.uninitialized_size = options_.preserve_symbolic_fixups && sections[index].has_reservation ?
				final_offsets[index] : 0;
			completed.sections.push_back(std::move(section));
		}
		for (const auto& item : items)
		{
			const auto& node = *item.node;
			auto& bytes = completed.sections[item.section_index].bytes;
			if (node.kind == AstKind::Label || node.kind == AstKind::Constant) continue;
			if (node.kind == AstKind::Reservation)
			{
				if (options_.emit_flat_image) bytes.insert(bytes.end(), item.size, 0);
				continue;
			}
			if (node.kind == AstKind::Alignment && completed.sections[item.section_index].uninitialized_size != 0) continue;
			if (node.kind == AstKind::Alignment) { bytes.insert(bytes.end(), item.size, 0x90); continue; }
			if (node.kind == AstKind::Data)
			{
				const auto initializers = split_values(node.operands);
				if (options_.preserve_symbolic_fixups && completed.sections[item.section_index].uninitialized_size != 0 && !initializers.empty() &&
					std::all_of(initializers.begin(), initializers.end(),
						[&](const std::string& initializer) { return contains_uninitialized_initializer(initializer, final_symbols); }))
					continue;
				if (!emit_data(node, bytes, final_symbols, options_, item.section_index,
					completed.relocations, diagnostics_)) return {};
				continue;
			}
			EncoderOptions encoder_options{ options_.bitness };
			encoder_options.symbols = final_symbols.label_values();
			encoder_options.relocation_symbols = relocation_symbols;
			encoder_options.instruction_address = item.offset;
			encoder_options.relative_size = item.relative_size;
			encoder_options.preserve_symbolic_fixups = options_.preserve_symbolic_fixups;
			Encoder encoder(encoder_options, diagnostics_);
			std::vector<EncodedFixup> instruction_fixups;
			if (!encoder.encode_instruction(node, bytes, instruction_fixups)) return {};
			for (const auto& fixup : instruction_fixups)
			{
				if (!final_symbols.find(fixup.target_symbol))
				{
					diagnostics_.report(DiagCode::UndefinedSymbol, Severity::Error,
						"undefined relocation target " + fixup.target_symbol, fixup.location);
					return {};
				}
				completed.relocations.push_back({ item.section_index, item.offset + fixup.offset,
					static_cast<RelocationKind>(fixup.kind), fixup.width, fixup.pc_bias,
					fixup.target_symbol, fixup.addend, fixup.location });
			}
		}
		if (diagnostics_.has_errors()) return {};
		if (options_.emit_flat_image)
			for (const auto& section : completed.sections)
				completed.bytes.insert(completed.bytes.end(), section.bytes.begin(), section.bytes.end());
		return completed;
	}
}
