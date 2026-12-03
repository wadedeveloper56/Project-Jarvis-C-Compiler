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
			std::uint64_t offset{};
			std::size_t size{};
			std::uint16_t relative_size{};
		};

		std::string upper(std::string_view text)
		{
			std::string result(text);
			for (auto& character : result)
				character = static_cast<char>(std::toupper(static_cast<unsigned char>(character)));
			return result;
		}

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

		std::optional<std::size_t> data_width(const AstNode& node)
		{
			auto directive = upper(node.directive);
			if (directive != "DB" && directive != "DW" && directive != "DD" && directive != "REAL4" &&
				directive != "DQ" && directive != "REAL8" && directive != "DT" && directive != "TBYTE" &&
				directive != "OWORD" && directive != "YWORD") directive = upper(node.name);
			if (directive == "DB") return 1;
			if (directive == "DW") return 2;
			if (directive == "DD" || directive == "REAL4") return 4;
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

		bool emit_data(const AstNode& node, std::vector<std::uint8_t>& bytes, const SymbolTable& symbols,
			DiagnosticEngine& diagnostics)
		{
			const auto width = data_width(node);
			if (!width) return false;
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

		std::optional<std::string> branch_target(const AstNode& node)
		{
			const auto mnemonic = upper(node.directive);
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

		bool define_label(SymbolTable& symbols, const AstNode& node, std::uint64_t offset, DiagnosticEngine& diagnostics)
		{
			if (offset > static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max()))
			{
				diagnostics.report(DiagCode::ValueOutOfRange, Severity::Error, "label offset exceeds the expression range", node.location);
				return false;
			}
			const auto name = upper(node.name);
			Symbol symbol{ name, SymbolKind::Label, "FLAT", offset, static_cast<std::int64_t>(offset), node.location };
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
		std::vector<LayoutItem> items;
		for (const auto& node : parse_result.nodes)
		{
			if (node.kind == AstKind::Label || node.kind == AstKind::Constant || node.kind == AstKind::Instruction ||
				node.kind == AstKind::Data || node.kind == AstKind::Alignment)
				items.push_back({ &node });
			else if (node.kind != AstKind::Directive && node.kind != AstKind::Declaration)
				diagnostics_.report(DiagCode::UnsupportedConstruct, Severity::Error,
					"nested or sectioned constructs are not supported by the flat assembler", node.location);
		}
		if (diagnostics_.has_errors()) return result;

		for (auto& item : items)
		{
			if (item.node->kind == AstKind::Instruction && branch_target(*item.node))
				item.relative_size = 8;
		}

		SymbolTable symbols;
		const auto maximum_iterations = items.size() + 2;
		bool converged = false;
		for (std::size_t iteration = 0; iteration < maximum_iterations; ++iteration)
		{
			symbols.clear();
			std::uint64_t offset = 0;
			for (auto& item : items)
			{
				item.offset = offset;
				const auto& node = *item.node;
				if (node.kind == AstKind::Label)
				{
					define_label(symbols, node, offset, diagnostics_);
					item.size = 0;
				}
				else if (node.kind == AstKind::Constant)
				{
					define_constant(symbols, node, diagnostics_);
					item.size = 0;
				}
				else if (node.kind == AstKind::Alignment)
				{
					const auto alignment = alignment_value(node, symbols);
					if (!alignment || *alignment <= 0 || (*alignment & (*alignment - 1)) != 0)
					{
						diagnostics_.report(DiagCode::InvalidExpression, Severity::Error, "alignment must be a positive power of two", node.location);
						return result;
					}
					item.size = static_cast<std::size_t>((*alignment - (offset % static_cast<std::uint64_t>(*alignment))) % static_cast<std::uint64_t>(*alignment));
				}
				else if (node.kind == AstKind::Data)
				{
					if (!data_size(node, item.size, symbols, diagnostics_)) return result;
				}
				else if (node.kind == AstKind::Instruction)
				{
					EncoderOptions encoder_options{ options_.bitness };
					encoder_options.symbols = symbols.label_values();
					encoder_options.instruction_address = offset;
					encoder_options.relative_size = item.relative_size;
					DiagnosticEngine trial_diagnostics;
					Encoder encoder(encoder_options, trial_diagnostics);
					std::vector<std::uint8_t> encoded;
					if (!encoder.encode_instruction(node, encoded))
					{
						if (branch_target(node))
						{
							item.size = item.relative_size == 8 ? 2u :
							(upper(node.directive) == "JMP" ? 1u + item.relative_size / 8u : 2u + item.relative_size / 8u);
						}
						else
						{
							for (const auto& diagnostic : trial_diagnostics.diagnostics())
								diagnostics_.report(diagnostic.code, diagnostic.severity, diagnostic.message, node.location);
							return result;
						}
				}
					else
						item.size = encoded.size();
			}
				if (offset > std::numeric_limits<std::uint64_t>::max() - item.size)
				{
					diagnostics_.report(DiagCode::ValueOutOfRange, Severity::Error, "assembled image size overflow", node.location);
					return result;
				}
				offset += item.size;
			}
			if (diagnostics_.has_errors()) return result;

			bool promoted = false;
			for (auto& item : items)
			{
				if (item.node->kind != AstKind::Instruction || item.relative_size != 8) continue;
				const auto branch_symbol = branch_target(*item.node);
				if (!branch_symbol) continue;
				const auto* target = symbols.find(*branch_symbol);
				if (!target || target->kind != SymbolKind::Label)
				{
					diagnostics_.report(DiagCode::UndefinedSymbol, Severity::Error,
						"undefined branch target " + *branch_symbol, item.node->location);
					return result;
				}
				EncoderOptions short_options{ options_.bitness };
				short_options.symbols = symbols.label_values();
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
			if (!promoted)
			{
				converged = true;
				break;
			}
		}
		if (!converged)
		{
			diagnostics_.report(DiagCode::InternalFailure, Severity::Error, "branch relaxation did not converge");
			return result;
		}

		symbols.clear();
		std::uint64_t offset = 0;
		for (auto& item : items)
		{
			item.offset = offset;
			if (item.node->kind == AstKind::Label)
			{
				define_label(symbols, *item.node, offset, diagnostics_);
			}
			else if (item.node->kind == AstKind::Constant)
			{
				define_constant(symbols, *item.node, diagnostics_);
			}
			else if (item.node->kind == AstKind::Alignment)
			{
				const auto alignment = alignment_value(*item.node, symbols);
				item.size = alignment && *alignment > 0 ? static_cast<std::size_t>((*alignment - (offset % static_cast<std::uint64_t>(*alignment))) % static_cast<std::uint64_t>(*alignment)) : 0;
			}
			if (item.node->kind != AstKind::Label) offset += item.size;
		}
		if (diagnostics_.has_errors()) return result;

		result.symbols = symbols.label_values();
		result.symbol_table = symbols;
		result.bytes.reserve(static_cast<std::size_t>(offset));
		for (const auto& item : items)
		{
			const auto& node = *item.node;
			if (node.kind == AstKind::Label) continue;
			if (node.kind == AstKind::Alignment)
			{
				result.bytes.insert(result.bytes.end(), item.size, 0x90);
				continue;
			}
			if (node.kind == AstKind::Data)
			{
				if (!emit_data(node, result.bytes, symbols, diagnostics_)) return result;
				continue;
			}
			if (node.kind == AstKind::Constant) continue;
			EncoderOptions encoder_options{ options_.bitness };
			encoder_options.symbols = symbols.label_values();
			encoder_options.instruction_address = item.offset;
			encoder_options.relative_size = item.relative_size;
			Encoder encoder(encoder_options, diagnostics_);
			if (!encoder.encode_instruction(node, result.bytes)) return result;
		}
		return result;
	}
}
