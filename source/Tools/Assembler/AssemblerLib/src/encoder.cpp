#include "pch.h"
#include "encoder.hpp"
#include "lexer.hpp"

namespace assemblerlib
{
	namespace
	{
		struct Register
		{
			std::string name;
			std::uint8_t code{};
			std::uint16_t size{};
			OperandKind kind{ OperandKind::Reg };
			bool high_byte{};
		};

		struct Operand
		{
			OperandKind kind{ OperandKind::None };
			std::uint16_t size{};
			std::uint16_t memory_size{};
			Register reg;
			std::string text;
			std::string segment;
			std::string base;
			std::string index;
			std::int64_t displacement{};
			std::uint64_t immediate{};
			bool has_displacement{};
			bool has_symbol{};
			bool rip_relative{};
			bool direct_address{};
			bool memory{};
			bool relative{};
			std::uint8_t scale{ 1 };
		};

		std::string trim(std::string_view value)
		{
			const auto first = value.find_first_not_of(" \t\r\n");
			if (first == std::string_view::npos) return {};
			const auto last = value.find_last_not_of(" \t\r\n");
			return std::string(value.substr(first, last - first + 1));
		}

		std::string upper(std::string_view value)
		{
			return uppercase_identifier(trim(value));
		}

		bool parse_integer(std::string text, std::int64_t& value)
		{
			text = trim(text);
			if (text.empty()) return false;
			bool negative = false;
			if (text.front() == '+' || text.front() == '-')
			{
				negative = text.front() == '-';
				text.erase(text.begin());
			}
			int base = 10;
			if (text.size() > 1 && (text.back() == 'H' || text.back() == 'h' || text.back() == 'B' || text.back() == 'b' ||
				text.back() == 'O' || text.back() == 'o' || text.back() == 'Q' || text.back() == 'q' || text.back() == 'D' || text.back() == 'd'))
			{
				const auto suffix = static_cast<char>(std::toupper(static_cast<unsigned char>(text.back())));
				base = suffix == 'H' ? 16 : suffix == 'B' ? 2 : suffix == 'D' ? 10 : 8;
				text.pop_back();
			}
			if (text.size() > 2 && text[0] == '0' && (text[1] == 'x' || text[1] == 'X'))
			{
				base = 16;
				text.erase(0, 2);
			}
			std::uint64_t parsed{};
			const auto result = std::from_chars(text.data(), text.data() + text.size(), parsed, base);
			if (result.ec != std::errc{} || result.ptr != text.data() + text.size() || parsed > static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max()))
				return false;
			value = negative ? -static_cast<std::int64_t>(parsed) : static_cast<std::int64_t>(parsed);
			return true;
		}

		std::optional<Register> parse_register(std::string_view text)
		{
			const auto name = upper(text);
			static constexpr std::array<std::string_view, 8> byte_low{ "AL", "CL", "DL", "BL", "SPL", "BPL", "SIL", "DIL" };
			static constexpr std::array<std::string_view, 4> byte_high{ "AH", "CH", "DH", "BH" };
			static constexpr std::array<std::string_view, 8> words{ "AX", "CX", "DX", "BX", "SP", "BP", "SI", "DI" };
			static constexpr std::array<std::string_view, 8> dwords{ "EAX", "ECX", "EDX", "EBX", "ESP", "EBP", "ESI", "EDI" };
			static constexpr std::array<std::string_view, 8> qwords{ "RAX", "RCX", "RDX", "RBX", "RSP", "RBP", "RSI", "RDI" };
			static constexpr std::array<std::string_view, 6> segments{ "ES", "CS", "SS", "DS", "FS", "GS" };
			if ((name.size() == 5 && name.starts_with("ST(") && name.back() == ')' && name[3] >= '0' && name[3] <= '7') ||
				(name.size() == 3 && name.starts_with("ST") && name[2] >= '0' && name[2] <= '7'))
			{
				const auto code = static_cast<std::uint8_t>(name.size() == 5 ? name[3] - '0' : name[2] - '0');
				return Register{ name, code, 80, code == 0 ? OperandKind::St0 : OperandKind::St, false };
			}
			for (std::size_t i = 0; i < byte_low.size(); ++i)
				if (name == byte_low[i]) return Register{ name, static_cast<std::uint8_t>(i), 8, OperandKind::Reg, false };
			for (std::size_t i = 0; i < byte_high.size(); ++i)
				if (name == byte_high[i]) return Register{ name, static_cast<std::uint8_t>(i + 4), 8, OperandKind::Reg, true };
			for (std::size_t i = 0; i < words.size(); ++i)
				if (name == words[i]) return Register{ name, static_cast<std::uint8_t>(i), 16, OperandKind::Reg, false };
			for (std::size_t i = 0; i < dwords.size(); ++i)
				if (name == dwords[i]) return Register{ name, static_cast<std::uint8_t>(i), 32, OperandKind::Reg, false };
			for (std::size_t i = 0; i < qwords.size(); ++i)
				if (name == qwords[i]) return Register{ name, static_cast<std::uint8_t>(i), 64, OperandKind::Reg, false };
			for (std::size_t i = 0; i < segments.size(); ++i)
				if (name == segments[i]) return Register{ name, static_cast<std::uint8_t>(i), 16, OperandKind::Sreg, false };
			for (const auto prefix : { std::string_view("R"), std::string_view("E"), std::string_view("XMM"), std::string_view("YMM"), std::string_view("MM"), std::string_view("CR"), std::string_view("DR") })
			{
				if (!name.starts_with(prefix) || name.size() == prefix.size()) continue;
				auto number_end = name.data() + name.size();
				std::uint16_t size = 0;
				if (prefix == "R" && (name.back() == 'B' || name.back() == 'W' || name.back() == 'D'))
				{
					size = name.back() == 'B' ? 8 : name.back() == 'W' ? 16 : 32;
					--number_end;
				}
				unsigned value = 0;
				const auto parsed = std::from_chars(name.data() + prefix.size(), number_end, value);
				if (parsed.ec != std::errc{} || parsed.ptr != number_end) continue;
				if (prefix == "R" && value >= 8 && value <= 15) return Register{ name, static_cast<std::uint8_t>(value), size ? size : static_cast<std::uint16_t>(64), OperandKind::Reg, false };
				if (prefix == "E" && value >= 8 && value <= 15) return Register{ name, static_cast<std::uint8_t>(value), 32, OperandKind::Reg, false };
				if (prefix == "XMM" && value <= 15) return Register{ name, static_cast<std::uint8_t>(value), 128, OperandKind::Xmm, false };
				if (prefix == "YMM" && value <= 15) return Register{ name, static_cast<std::uint8_t>(value), 256, OperandKind::Ymm, false };
				if (prefix == "MM" && value <= 7) return Register{ name, static_cast<std::uint8_t>(value), 64, OperandKind::Mm, false };
				if (prefix == "CR" && value <= 15) return Register{ name, static_cast<std::uint8_t>(value), 64, OperandKind::Cr, false };
				if (prefix == "DR" && value <= 15) return Register{ name, static_cast<std::uint8_t>(value), 64, OperandKind::Dr, false };
			}
			return std::nullopt;
		}

		std::vector<std::string> split_operands(std::string_view text)
		{
			std::vector<std::string> result;
			std::size_t begin = 0;
			int nesting = 0;
			for (std::size_t i = 0; i < text.size(); ++i)
			{
				if (text[i] == '[' || text[i] == '(') ++nesting;
				else if (text[i] == ']' || text[i] == ')') --nesting;
				else if (text[i] == ',' && nesting == 0)
				{
					result.push_back(trim(text.substr(begin, i - begin)));
					begin = i + 1;
				}
			}
			if (begin < text.size()) result.push_back(trim(text.substr(begin)));
			return result;
		}

		std::vector<std::string> split_terms(std::string_view text)
		{
			std::vector<std::string> result;
			std::string term;
			char sign = '+';
			for (const auto character : text)
			{
				if (character == '+' || character == '-')
				{
					if (!term.empty())
					{
						auto normalized = trim(term);
						if (sign == '-') normalized.insert(normalized.begin(), '-');
						result.push_back(std::move(normalized));
						term.clear();
					}
					sign = character;
				}
				else term.push_back(character);
			}
			if (!term.empty())
			{
				auto normalized = trim(term);
				if (sign == '-') normalized.insert(normalized.begin(), '-');
				result.push_back(std::move(normalized));
			}
			return result;
		}

		std::optional<std::uint8_t> segment_prefix(std::string_view name)
		{
			const auto value = upper(name);
			if (value == "ES") return static_cast<std::uint8_t>(0x26);
			if (value == "CS") return static_cast<std::uint8_t>(0x2e);
			if (value == "SS") return static_cast<std::uint8_t>(0x36);
			if (value == "DS") return static_cast<std::uint8_t>(0x3e);
			if (value == "FS") return static_cast<std::uint8_t>(0x64);
			if (value == "GS") return static_cast<std::uint8_t>(0x65);
			return std::nullopt;
		}

		struct AddressEncoding
		{
			std::vector<std::uint8_t> bytes;
			std::uint8_t rex_b{};
			std::uint8_t rex_x{};
			std::uint8_t address_size{};
			bool rip_relative{};
			std::int64_t rip_target{};
			std::size_t rip_displacement_offset{};
		std::string relocation_symbol;
		std::int64_t relocation_addend{};
		std::size_t relocation_offset{};
		};

		bool encode_memory(const Operand& operand, std::uint8_t reg_field, const EncoderOptions& options,
			AddressEncoding& result)
		{
			const auto base_register = operand.base.empty() ? std::optional<Register>{} : parse_register(operand.base);
			const auto index_register = operand.index.empty() ? std::optional<Register>{} : parse_register(operand.index);
			const auto address_size = base_register ? base_register->size : index_register ? index_register->size : options.bitness;
			result.address_size = static_cast<std::uint8_t>(address_size);
			std::int64_t displacement = operand.displacement;
			bool has_disp = operand.has_displacement;
			bool relocatable_displacement = false;
			if (operand.has_symbol)
			{
				const auto name = upper(operand.text);
				if (options.preserve_symbolic_fixups && options.relocation_symbols.contains(name))
				{
					result.relocation_symbol = name;
					result.relocation_addend = operand.displacement;
					relocatable_displacement = true;
				}
				else
				{
					const auto symbol = options.symbols.find(name);
					if (symbol == options.symbols.end()) return false;
					displacement += static_cast<std::int64_t>(symbol->second);
				}
				has_disp = true;
			}
			if (address_size == 16)
			{
				static constexpr std::array<std::array<std::string_view, 2>, 8> pairs{{
					{{"BX", "SI"}}, {{"BX", "DI"}}, {{"BP", "SI"}}, {{"BP", "DI"}},
					{{"SI", ""}}, {{"DI", ""}}, {{"BP", ""}}, {{"BX", ""}}
				}};
				std::string base = upper(operand.base);
				std::string index = upper(operand.index);
				if (base.empty() && !index.empty()) std::swap(base, index);
				std::uint8_t rm = 6;
				bool found = false;
				for (std::uint8_t i = 0; i < pairs.size(); ++i)
					if (base == pairs[i][0] && (index == pairs[i][1] || (index.empty() && pairs[i][1].empty()))) { rm = i; found = true; break; }
				if (!found && !(base.empty() && index.empty())) return false;
				std::uint8_t mod = 0;
				if (base.empty() && index.empty()) { mod = 0; rm = 6; has_disp = true; }
				else if (relocatable_displacement) mod = 2;
				else if (!has_disp || displacement == 0) mod = (rm == 6) ? 1 : 0;
				else if (displacement >= -128 && displacement <= 127) mod = 1;
				else mod = 2;
				if (mod == 1 && displacement == 0) displacement = 0;
				result.bytes.push_back(static_cast<std::uint8_t>((mod << 6) | ((reg_field & 7) << 3) | rm));
				if (mod == 1) result.bytes.push_back(static_cast<std::uint8_t>(displacement));
				else if (mod == 2 || (mod == 0 && rm == 6))
				{
					result.relocation_offset = result.bytes.size();
					if (relocatable_displacement)
					{
						result.bytes.push_back(0);
						result.bytes.push_back(0);
					}
					else
					{
						result.bytes.push_back(static_cast<std::uint8_t>(displacement));
						result.bytes.push_back(static_cast<std::uint8_t>(displacement >> 8));
					}
				}
				return true;
			}

			if (operand.rip_relative)
			{
				result.bytes.push_back(static_cast<std::uint8_t>(((reg_field & 7) << 3) | 5));
				result.rip_relative = true;
				result.rip_target = displacement;
				result.rip_displacement_offset = result.bytes.size();
				result.relocation_offset = result.bytes.size();
				for (int i = 0; i < 4; ++i)
					result.bytes.push_back(result.relocation_symbol.empty() ? static_cast<std::uint8_t>(displacement >> (i * 8)) : 0);
				return true;
			}

			if (!base_register && !index_register)
			{
				result.bytes.push_back(static_cast<std::uint8_t>(((reg_field & 7) << 3) | 5));
				result.relocation_offset = result.bytes.size();
				for (int i = 0; i < 4; ++i)
					result.bytes.push_back(result.relocation_symbol.empty() ? static_cast<std::uint8_t>(displacement >> (i * 8)) : 0);
				return true;
			}
			if ((base_register && base_register->size == 16) || (index_register && index_register->size == 16)) return false;
			const std::uint8_t base_code = base_register ? base_register->code : 5;
			const std::uint8_t index_code = index_register ? index_register->code : 4;
			result.rex_b = base_code >= 8 ? 1 : 0;
			result.rex_x = index_code >= 8 ? 1 : 0;
			std::uint8_t mod = 0;
			if (!base_register) mod = 0;
			else if (relocatable_displacement)
				mod = 2;
			else if (!has_disp || displacement == 0)
				mod = (base_code & 7) == 5 ? 1 : 0;
			else if (displacement >= -128 && displacement <= 127) mod = 1;
			else mod = 2;
			const bool sib = index_register || (base_register && (base_code & 7) == 4);
			const std::uint8_t rm = sib ? 4 : static_cast<std::uint8_t>(base_code & 7);
			result.bytes.push_back(static_cast<std::uint8_t>((mod << 6) | ((reg_field & 7) << 3) | rm));
			if (sib)
			{
				std::uint8_t scale_bits = operand.scale == 8 ? 3 : operand.scale == 4 ? 2 : operand.scale == 2 ? 1 : 0;
				result.bytes.push_back(static_cast<std::uint8_t>((scale_bits << 6) | ((index_code & 7) << 3) | (base_code & 7)));
			}
			if (mod == 1) result.bytes.push_back(static_cast<std::uint8_t>(displacement));
			else if (mod == 2 || !base_register)
			{
				result.relocation_offset = result.bytes.size();
				for (int i = 0; i < 4; ++i)
					result.bytes.push_back(result.relocation_symbol.empty() ? static_cast<std::uint8_t>(displacement >> (i * 8)) : 0);
			}
			return true;
		}

		std::uint8_t map_bytes(OpcodeMap map, std::array<std::uint8_t, 3>& output)
		{
			switch (map)
			{
			case OpcodeMap::OneByte: return static_cast<std::uint8_t>(0);
			case OpcodeMap::Map0F: output[0] = 0x0f; return static_cast<std::uint8_t>(1);
			case OpcodeMap::Map0F38: output[0] = 0x0f; output[1] = 0x38; return static_cast<std::uint8_t>(2);
			case OpcodeMap::Map0F3A: output[0] = 0x0f; output[1] = 0x3a; return static_cast<std::uint8_t>(2);
			case OpcodeMap::Map0F0F: output[0] = 0x0f; output[1] = 0x0f; return static_cast<std::uint8_t>(2);
			}
			return static_cast<std::uint8_t>(0);
		}

		bool feature_enabled(CpuFeatureMask required, const EncoderOptions& options)
		{
			if ((required & ~options.enabled_features) != 0) return false;
			if ((required & feature_mask(CpuFeature::X64)) != 0 && options.bitness != 64) return false;
			return options.bitness == 16 || options.bitness == 32 || options.bitness == 64;
		}

		bool mode_enabled(ExecutionModeMask modes, std::uint8_t bitness)
		{
			if (modes == ExecutionModeMask::Unspecified) return true;
			const auto required = bitness == 16 ? ExecutionModeMask::Mode16 :
				bitness == 32 ? ExecutionModeMask::Mode32 : bitness == 64 ? ExecutionModeMask::Mode64 : ExecutionModeMask::Unspecified;
			return (static_cast<std::uint8_t>(modes) & static_cast<std::uint8_t>(required)) != 0;
		}

		Operand parse_operand(std::string text, const EncoderOptions& options)
		{
			Operand operand;
			operand.text = trim(text);
			auto value = operand.text;
			auto upper_value = upper(value);
			if (upper_value.starts_with("LOCK ")) { value = trim(std::string_view(value).substr(5)); upper_value = upper(value); }
			if (upper_value.starts_with("REPNE ")) { value = trim(std::string_view(value).substr(6)); upper_value = upper(value); }
			if (upper_value.starts_with("REPE ")) { value = trim(std::string_view(value).substr(5)); upper_value = upper(value); }
			if (upper_value.starts_with("REP ")) { value = trim(std::string_view(value).substr(4)); upper_value = upper(value); }
			if (upper_value.starts_with("OFFSET ")) { value = trim(std::string_view(value).substr(7)); upper_value = upper(value); }
			for (const auto qualifier : { "BYTE PTR ", "WORD PTR ", "DWORD PTR ", "QWORD PTR ", "TBYTE PTR ", "OWORD PTR ", "YWORD PTR ", "BYTE ", "WORD ", "DWORD ", "QWORD " })
				if (upper_value.starts_with(qualifier))
				{
					operand.size = std::string_view(qualifier).starts_with("BYTE") ? 8 :
						std::string_view(qualifier).starts_with("WORD") ? 16 :
						std::string_view(qualifier).starts_with("DWORD") ? 32 :
						std::string_view(qualifier).starts_with("QWORD") ? 64 :
						std::string_view(qualifier).starts_with("TBYTE") ? 80 :
						std::string_view(qualifier).starts_with("OWORD") ? 128 : 256;
					value = trim(std::string_view(value).substr(std::char_traits<char>::length(qualifier)));
					upper_value = upper(value);
					break;
				}
			const auto segment_colon = upper_value.find(':');
			if (segment_colon == 2)
			{
				const auto candidate = upper_value.substr(0, segment_colon);
				if (candidate == "ES" || candidate == "CS" || candidate == "SS" || candidate == "DS" || candidate == "FS" || candidate == "GS")
				{
					operand.segment = candidate;
					value = trim(std::string_view(value).substr(segment_colon + 1));
					upper_value = upper(value);
					if (upper_value.starts_with("["))
					{
						operand.kind = OperandKind::Mem;
						operand.memory = true;
						operand.memory_size = operand.size;
					}
				}
			}
			if (upper_value.starts_with("ES:[") || upper_value.starts_with("CS:[") || upper_value.starts_with("SS:[") ||
				upper_value.starts_with("DS:[") || upper_value.starts_with("FS:[") || upper_value.starts_with("GS:["))
			{
				const auto colon = upper_value.find(':');
				operand.segment = upper_value.substr(0, colon);
				value = trim(std::string_view(value).substr(colon + 1));
				upper_value = upper(value);
				operand.kind = OperandKind::Mem;
				operand.memory = true;
				operand.memory_size = operand.size;
			}
			if (auto reg = parse_register(value))
			{
				operand.kind = reg->kind;
				if (operand.size && reg->kind == OperandKind::Mem)
					operand.memory_size = operand.size;
				operand.size = reg->size;
				operand.reg = *reg;
				return operand;
			}
			if (upper_value.starts_with("["))
			{
				operand.kind = OperandKind::Mem;
				operand.memory = true;
				operand.memory_size = operand.size;
				const auto close = value.find(']');
				if (close == std::string::npos) return operand;
				auto expression = trim(std::string_view(value).substr(1, close - 1));
				if (upper(expression).starts_with("REL ")) { operand.rip_relative = true; expression = trim(std::string_view(expression).substr(4)); }
				for (const auto& term : split_terms(expression))
				{
					auto normalized = upper(term);
					const auto star = normalized.find('*');
					if (star != std::string::npos)
					{
						operand.index = trim(std::string_view(normalized).substr(0, star));
						std::int64_t scale = 1;
						if (parse_integer(normalized.substr(star + 1), scale) && (scale == 1 || scale == 2 || scale == 4 || scale == 8))
							operand.scale = static_cast<std::uint8_t>(scale);
						continue;
					}
					if (auto reg = parse_register(normalized))
					{
						if (operand.base.empty()) operand.base = reg->name;
						else if (operand.index.empty()) operand.index = reg->name;
						else { operand.kind = OperandKind::Mem; }
						continue;
					}
					std::int64_t amount{};
					if (parse_integer(term, amount)) { operand.displacement += amount; operand.has_displacement = true; }
					else if (!term.empty()) { operand.text = term; operand.has_symbol = true; }
				}
				if (options.bitness == 64 && operand.base.empty() && operand.index.empty() && operand.has_symbol) operand.rip_relative = true;
				return operand;
			}
			std::int64_t number{};
			if (parse_integer(value, number))
			{
				operand.kind = OperandKind::Imm;
				operand.immediate = static_cast<std::uint64_t>(number);
				operand.size = number >= 0 && number <= 255 ? 8 : number >= 0 && number <= 65535 ? 16 : 32;
				return operand;
			}
			operand.kind = OperandKind::Rel;
			operand.relative = true;
			operand.has_symbol = true;
			operand.text = value;
			return operand;
		}

		bool matches_kind(OperandKind expected, const Operand& actual)
		{
			if (expected == OperandKind::Acc) return actual.kind == OperandKind::Reg && actual.reg.code == 0;
			if (expected == OperandKind::Cl) return actual.kind == OperandKind::Reg && actual.reg.name == "CL";
			if (expected == OperandKind::Rm) return actual.kind == OperandKind::Mem || actual.kind == OperandKind::Reg || actual.kind == OperandKind::Xmm || actual.kind == OperandKind::Ymm || actual.kind == OperandKind::Mm;
			if (expected == OperandKind::Mem) return actual.kind == OperandKind::Mem;
			if (expected == OperandKind::St) return actual.kind == OperandKind::St || actual.kind == OperandKind::St0;
			if (expected == OperandKind::St0) return actual.kind == OperandKind::St0;
			if (expected == OperandKind::Rel) return actual.kind == OperandKind::Rel || actual.kind == OperandKind::Imm;
			if (expected == OperandKind::Imm) return actual.kind == OperandKind::Imm;
			return expected == actual.kind;
		}
	}

	Encoder::Encoder(EncoderOptions options, DiagnosticEngine& diagnostics)
		: options_(std::move(options)), diagnostics_(diagnostics)
	{
	}

	bool Encoder::encode_instruction(const AstNode& node, std::vector<std::uint8_t>& bytes)
	{
		std::vector<EncodedFixup> ignored_fixups;
		return encode_instruction(node, bytes, ignored_fixups);
	}

	bool Encoder::encode_instruction(const AstNode& node, std::vector<std::uint8_t>& bytes,
		std::vector<EncodedFixup>& fixups)
	{
		if (node.kind != AstKind::Instruction) return true;
		std::vector<EncodedFixup> instruction_fixups;
		auto directive_text = node.directive;
		auto space = directive_text.find_first_of(" \t");
		auto mnemonic = space == std::string::npos ? directive_text : directive_text.substr(0, space);
		const auto directive_prefix = upper(mnemonic);
		std::uint8_t requested_repeat = 0;
		if (directive_prefix == "REP" || directive_prefix == "REPE" || directive_prefix == "REPZ") requested_repeat = 0xf3;
		else if (directive_prefix == "REPNE" || directive_prefix == "REPNZ") requested_repeat = 0xf2;
		std::string operands_text = node.operands;
		if (requested_repeat)
		{
			auto instruction_text = space == std::string::npos ? operands_text : trim(std::string_view(directive_text).substr(space + 1));
			if (instruction_text.empty())
			{
				diagnostics_.report(DiagCode::NoInstructionForm, Severity::Error, "repeat prefix requires a string instruction", node.location);
				return false;
			}
			const auto instruction_space = instruction_text.find_first_of(" \t");
			mnemonic = instruction_space == std::string::npos ? instruction_text : instruction_text.substr(0, instruction_space);
			operands_text = instruction_space == std::string::npos ? std::string{} : trim(std::string_view(instruction_text).substr(instruction_space + 1));
		}
		const auto normalized_mnemonic = upper(mnemonic);
		const auto forms = find_instructions(mnemonic);
		if (forms.empty())
		{
			diagnostics_.report(DiagCode::NoInstructionForm, Severity::Error, "unknown instruction mnemonic " + mnemonic, node.location);
			return false;
		}
		if (operands_text.empty() && !node.attributes.empty())
		{
			for (std::size_t i = 0; i < node.attributes.size(); ++i) { if (i) operands_text += ","; operands_text += node.attributes[i]; }
		}
		const auto operand_texts = split_operands(operands_text);
		std::vector<Operand> operands;
		for (const auto& text : operand_texts) operands.push_back(parse_operand(text, options_));
		if (options_.bitness != 64 && std::any_of(operands.begin(), operands.end(), [](const Operand& operand)
			{
				return !operand.memory && operand.reg.size == 8 && operand.reg.code >= 4 &&
					operand.reg.code <= 7 && !operand.reg.high_byte;
			}))
		{
			diagnostics_.report(DiagCode::InvalidRegister, Severity::Error,
				"SPL, BPL, SIL, and DIL are only available in 64-bit mode", node.location);
			return false;
		}
		const InstructionDef* selected = nullptr;
		bool form_found = false;
		std::size_t selected_size = std::numeric_limits<std::size_t>::max();
		const bool explicit_movs_operands = normalized_mnemonic == "MOVS" && operands.size() == 2 &&
			operands[0].kind == OperandKind::Mem && operands[1].kind == OperandKind::Mem;
		const bool explicit_stos_operand = normalized_mnemonic == "STOS" && operands.size() == 1 &&
			operands[0].kind == OperandKind::Mem;
		const bool explicit_lods_operand = normalized_mnemonic == "LODS" && operands.size() == 1 &&
			operands[0].kind == OperandKind::Mem;
		const bool explicit_scas_operand = normalized_mnemonic == "SCAS" && operands.size() == 1 &&
			operands[0].kind == OperandKind::Mem;
		const bool explicit_cmps_operands = normalized_mnemonic == "CMPS" && operands.size() == 2 &&
			operands[0].kind == OperandKind::Mem && operands[1].kind == OperandKind::Mem;
		const bool explicit_ins_operands = normalized_mnemonic == "INS" && operands.size() == 2 &&
			operands[0].kind == OperandKind::Mem && operands[1].reg.name == "DX";
		const bool explicit_outs_operands = normalized_mnemonic == "OUTS" && operands.size() == 2 &&
			operands[0].reg.name == "DX" && operands[1].kind == OperandKind::Mem;
		if ((normalized_mnemonic == "INS" && operands.size() == 2 && operands[0].kind == OperandKind::Mem &&
			operands[1].reg.name != "DX") ||
			(normalized_mnemonic == "OUTS" && operands.size() == 2 && operands[1].kind == OperandKind::Mem &&
				operands[0].reg.name != "DX"))
		{
			diagnostics_.report(DiagCode::InvalidOperand, Severity::Error,
				"INS and OUTS require DX as the port register", node.location);
			return false;
		}
		const bool explicit_single_operand_string = explicit_stos_operand || explicit_lods_operand || explicit_scas_operand;
		const bool explicit_string_operands = explicit_movs_operands || explicit_single_operand_string ||
			explicit_cmps_operands || explicit_ins_operands || explicit_outs_operands;
		const auto explicit_movs_size = explicit_movs_operands
			? (operands[0].memory_size ? operands[0].memory_size : operands[1].memory_size) : 0;
		const auto explicit_string_size = explicit_ins_operands ? operands[0].memory_size :
			explicit_outs_operands ? operands[1].memory_size :
			explicit_cmps_operands ? (operands[0].memory_size ? operands[0].memory_size : operands[1].memory_size) :
			explicit_single_operand_string ? operands[0].memory_size : explicit_movs_size;
		const auto address_size_of = [this](const Operand& operand)
		{
			const auto base_register = operand.base.empty() ? std::optional<Register>{} : parse_register(operand.base);
			const auto index_register = operand.index.empty() ? std::optional<Register>{} : parse_register(operand.index);
			return base_register ? base_register->size : index_register ? index_register->size : options_.bitness;
		};
		if ((explicit_movs_operands || explicit_cmps_operands) &&
			address_size_of(operands[0]) != address_size_of(operands[1]))
		{
			diagnostics_.report(DiagCode::InvalidAddressing3264, Severity::Error,
				"string operands must use the same address size", node.location);
			return false;
		}
		if ((explicit_movs_operands && (!explicit_movs_size ||
			(operands[0].memory_size && operands[1].memory_size && operands[0].memory_size != operands[1].memory_size))) ||
			(explicit_cmps_operands && (!explicit_string_size || !operands[0].memory_size || !operands[1].memory_size ||
				operands[0].memory_size != operands[1].memory_size)))
		{
			diagnostics_.report(DiagCode::InvalidOperand, Severity::Error,
				"explicit two-operand string forms must specify matching element sizes", node.location);
			return false;
		}
		if ((explicit_single_operand_string && !operands[0].memory_size) ||
			((explicit_ins_operands || explicit_outs_operands) &&
				!(explicit_ins_operands ? operands[0].memory_size : operands[1].memory_size)))
		{
			diagnostics_.report(DiagCode::InvalidOperand, Severity::Error,
				"explicit string operand must specify an element size", node.location);
			return false;
		}
		if (explicit_stos_operand && !operands[0].segment.empty() && operands[0].segment != "ES")
		{
			diagnostics_.report(DiagCode::InvalidAddressing3264, Severity::Error,
				"STOS destination segment is fixed to ES", node.location);
			return false;
		}
		if (explicit_scas_operand && !operands[0].segment.empty() && operands[0].segment != "ES")
		{
			diagnostics_.report(DiagCode::InvalidAddressing3264, Severity::Error,
				"SCAS destination segment is fixed to ES", node.location);
			return false;
		}
		if (explicit_movs_operands && !operands[0].segment.empty() && operands[0].segment != "ES")
		{
			diagnostics_.report(DiagCode::InvalidAddressing3264, Severity::Error,
				"MOVS destination segment is fixed to ES", node.location);
			return false;
		}
		if (explicit_cmps_operands && !operands[1].segment.empty() && operands[1].segment != "ES")
		{
			diagnostics_.report(DiagCode::InvalidAddressing3264, Severity::Error,
			"CMPS second source segment is fixed to ES", node.location);
			return false;
		}
		if (explicit_ins_operands && !operands[0].segment.empty() && operands[0].segment != "ES")
		{
			diagnostics_.report(DiagCode::InvalidAddressing3264, Severity::Error,
				"INS destination segment is fixed to ES", node.location);
			return false;
		}
		for (const auto& form : forms)
		{
			if (explicit_movs_operands && operand_size_bits(form.operands[0].size) != explicit_movs_size)
				continue;
			if (explicit_single_operand_string && operand_size_bits(form.operands[0].size) != operands[0].memory_size)
				continue;
			if ((explicit_cmps_operands || explicit_ins_operands || explicit_outs_operands) &&
				operand_size_bits(form.operands[explicit_outs_operands ? 1 : 0].size) != explicit_string_size)
				continue;
			if (options_.relative_size != 0 && form.operand_count == 1 &&
				form.operands[0].kind == OperandKind::Rel &&
				operand_size_bits(form.operands[0].size) != options_.relative_size)
				continue;
			if (options_.bitness == 64 && has_flag(form, EncodingFlag::OpcodeRegister) &&
				(mnemonic == "inc" || mnemonic == "dec"))
				continue;
			if (form.operand_count != operands.size()) continue;
			bool matches = true;
			for (std::size_t i = 0; i < operands.size(); ++i)
			{
				if (!matches_kind(form.operands[i].kind, operands[i])) { matches = false; break; }
				if (options_.bitness != 64 && !operands[i].memory &&
					operands[i].reg.kind != OperandKind::None && operands[i].reg.code >= 8)
				{
					matches = false;
					break;
				}
				const auto expected = operand_size_bits(form.operands[i].size);
				const auto actual_size = operands[i].kind == OperandKind::Mem ? operands[i].memory_size : operands[i].size;
				if (form.operands[i].kind == OperandKind::Imm && expected)
				{
					const auto signed_value = static_cast<std::int64_t>(operands[i].immediate);
					const auto min_value = -(std::int64_t{ 1 } << (expected - 1));
					const auto destination_size = form.operand_count ? operand_size_bits(form.operands[0].size) : expected;
					const bool sign_extended = expected < destination_size;
					const auto max_value = expected == 64 ? std::numeric_limits<std::uint64_t>::max() : (std::uint64_t{ 1 } << expected) - 1;
					if (signed_value < min_value || (sign_extended && signed_value > (std::int64_t{ 1 } << (expected - 1)) - 1) ||
						(!sign_extended && signed_value >= 0 && static_cast<std::uint64_t>(signed_value) > max_value))
					{
						matches = false;
						break;
					}
				}
				if (form.operands[i].kind == OperandKind::Rel && expected)
				{
					auto target = static_cast<std::int64_t>(operands[i].immediate);
					bool resolved_symbol = false;
					if (operands[i].has_symbol)
					{
						const auto symbol = options_.symbols.find(upper(operands[i].text));
						if (symbol == options_.symbols.end())
						{
							if (!options_.preserve_symbolic_fixups) { matches = false; break; }
						}
						else
						{
							target = static_cast<std::int64_t>(symbol->second);
							resolved_symbol = true;
						}
					}
					const auto map_size = form.opcode_map == OpcodeMap::OneByte ? 0u :
						form.opcode_map == OpcodeMap::Map0F || form.opcode_map == OpcodeMap::Map0F0F ? 1u : 2u;
					const auto prefix_size = form.mandatory_prefix == MandatoryPrefix::None ? 0u : 1u;
					const auto instruction_size = map_size + prefix_size + 1u + expected / 8u;
					if (!options_.preserve_symbolic_fixups && (!operands[i].has_symbol || resolved_symbol))
					{
						const auto displacement = target - static_cast<std::int64_t>(options_.instruction_address + instruction_size);
						const auto minimum = -(std::int64_t{ 1 } << (expected - 1));
						const auto maximum = (std::int64_t{ 1 } << (expected - 1)) - 1;
						if (displacement < minimum || displacement > maximum) { matches = false; break; }
					}
				}
				const bool vex_scalar_register_source = form.vex.length != VexLength::None &&
					form.operands[i].kind == OperandKind::Rm && operands[i].kind == OperandKind::Xmm &&
					form.operands[0].kind == OperandKind::Xmm && expected < 128;
				const bool explicit_string_memory = explicit_string_operands &&
					form.operands[i].kind == OperandKind::Mem;
				if (expected && actual_size && !vex_scalar_register_source && !explicit_string_memory &&
					operands[i].kind != OperandKind::Imm && operands[i].kind != OperandKind::Rel &&
					expected != actual_size) { matches = false; break; }
			}
			if (!matches) continue;
			form_found = true;
			if (!feature_enabled(form.cpu_features, options_) || !mode_enabled(form.modes, options_.bitness)) continue;
			const auto map_size = form.opcode_map == OpcodeMap::OneByte ? 0u :
				form.opcode_map == OpcodeMap::Map0F || form.opcode_map == OpcodeMap::Map0F0F ? 1u : 2u;
			auto encoded_size = map_size + 1u + (form.modrm_kind == ModRmKind::None ? 0u : 1u);
			if (form.mandatory_prefix != MandatoryPrefix::None) ++encoded_size;
			for (std::size_t i = 0; i < operands.size(); ++i)
				if (form.operands[i].kind == OperandKind::Imm || form.operands[i].kind == OperandKind::Rel)
					encoded_size += operand_size_bits(form.operands[i].size) / 8u;
			if (encoded_size < selected_size)
			{
				selected = &form;
				selected_size = encoded_size;
			}
		}
		if (!selected)
		{
			diagnostics_.report(form_found ? DiagCode::CpuFeatureDisabled : DiagCode::NoInstructionForm,
				Severity::Error, form_found ? "instruction requires a disabled CPU feature or target mode" : "no matching instruction form", node.location);
			return false;
		}
		if (mnemonic == "mov" && selected->opcode_primary == 0x8e &&
			std::any_of(operands.begin(), operands.end(), [](const Operand& operand)
				{ return operand.kind == OperandKind::Sreg && operand.reg.code == 1; }))
		{
			diagnostics_.report(DiagCode::InvalidRegister, Severity::Error, "CS cannot be loaded by MOV", node.location);
			return false;
		}
		if (mnemonic == "mov" && std::any_of(operands.begin(), operands.end(), [](const Operand& operand)
			{ return operand.kind == OperandKind::Sreg && operand.reg.code >= 4; }) &&
			!feature_enabled(feature_mask(CpuFeature::F386), options_))
		{
			diagnostics_.report(DiagCode::CpuFeatureDisabled, Severity::Error, "FS and GS require an 80386 or later target", node.location);
			return false;
		}
		if (requested_repeat)
		{
			const bool repeatable = normalized_mnemonic == "MOVS" || normalized_mnemonic.starts_with("MOVS") ||
				normalized_mnemonic == "STOS" || normalized_mnemonic.starts_with("STOS") ||
				normalized_mnemonic == "LODS" || normalized_mnemonic.starts_with("LODS") ||
				normalized_mnemonic == "INS" || normalized_mnemonic.starts_with("INS") ||
				normalized_mnemonic == "OUTS" || normalized_mnemonic.starts_with("OUTS") ||
				normalized_mnemonic == "CMPS" || normalized_mnemonic.starts_with("CMPS") ||
				normalized_mnemonic == "SCAS" || normalized_mnemonic.starts_with("SCAS");
			const bool conditional_repeat = normalized_mnemonic == "CMPS" || normalized_mnemonic.starts_with("CMPS") ||
				normalized_mnemonic == "SCAS" || normalized_mnemonic.starts_with("SCAS");
			const bool comparison_repeat_alias = directive_prefix == "REPE" || directive_prefix == "REPZ" ||
				directive_prefix == "REPNE" || directive_prefix == "REPNZ";
			if (!repeatable || (comparison_repeat_alias && !conditional_repeat))
			{
				diagnostics_.report(DiagCode::NoInstructionForm, Severity::Error,
					"repeat prefix is not valid for this instruction", node.location);
				return false;
			}
		}

		std::vector<std::uint8_t> output;
		bool lock = false;
		std::uint8_t repeat = requested_repeat;
		std::optional<std::uint8_t> segment;
		for (std::size_t i = 0; i < operands.size(); ++i)
		{
			auto& operand = operands[i];
			const auto upper_text = upper(operand.text);
			if (upper_text.find("LOCK ") != std::string::npos) lock = true;
			if (upper_text.find("REPNE ") != std::string::npos) repeat = 0xf2;
			else if (upper_text.find("REPE ") != std::string::npos || upper_text.find("REP ") != std::string::npos) repeat = 0xf3;
			const bool string_segment_allowed =
				(explicit_movs_operands && i == 1) ||
				(explicit_cmps_operands && i == 0) ||
				(explicit_lods_operand && i == 0) ||
				(explicit_outs_operands && i == 1) ||
				(!explicit_string_operands);
			if (!operand.segment.empty() && string_segment_allowed &&
				!explicit_stos_operand && !explicit_scas_operand && !explicit_ins_operands)
				segment = segment_prefix(operand.segment);
		}
		if (lock) output.push_back(0xf0);
		if (repeat) output.push_back(repeat);
		if (segment) output.push_back(*segment);

		const auto first_size = operands.empty() || (selected->operands[0].kind == OperandKind::Mem &&
			!explicit_string_operands)
			? std::uint16_t(0) : (operands[0].memory ? operands[0].memory_size : operands[0].size);
		const auto active_operand = options_.bitness == 16 ? std::uint16_t(16) : std::uint16_t(32);
		const auto encoded_operand_size = explicit_string_operands ? explicit_string_size :
			selected->operand_size ? selected->operand_size : first_size;
		const bool segment_register_move = mnemonic == "mov" && std::any_of(selected->operands.begin(),
			selected->operands.begin() + selected->operand_count, [](const OperandPattern& operand)
				{ return operand.kind == OperandKind::Sreg; });
		bool operand_override = !segment_register_move && encoded_operand_size &&
			(encoded_operand_size == 16 || encoded_operand_size == 32) && encoded_operand_size != active_operand;
		if (selected->mandatory_prefix == MandatoryPrefix::P66) operand_override = true;
		if (selected->mandatory_prefix == MandatoryPrefix::PF2) output.push_back(0xf2);
		if (selected->mandatory_prefix == MandatoryPrefix::PF3) output.push_back(0xf3);
		if (operand_override) output.push_back(0x66);

		std::array<std::uint8_t, 3> map{};
		const auto map_count = selected->vex.length == VexLength::None ? map_bytes(selected->opcode_map, map) : static_cast<std::uint8_t>(0);
		std::uint8_t modrm_reg = 0;
		std::optional<std::uint8_t> fixed_modrm;
		std::optional<std::size_t> rm_index;
		std::uint8_t rex_r = 0;
		std::uint8_t rex_b = 0;
		std::uint8_t rex_x = 0;
		AddressEncoding address_encoding;
		bool has_address_encoding = false;
		bool address_override = false;
		std::size_t rip_displacement_output_offset = 0;
		if (selected->modrm_kind == ModRmKind::RegRm)
		{
			if (selected->vex.length != VexLength::None)
			{
				modrm_reg = operands[0].reg.code;
				rex_r = modrm_reg >= 8 ? 1 : 0;
				rm_index = 2;
			}
			else
			{
				std::optional<std::size_t> reg_index;
				for (std::size_t i = 0; i < operands.size(); ++i)
				{
					const auto kind = selected->operands[i].kind;
					if (kind == OperandKind::Cr || kind == OperandKind::Dr || kind == OperandKind::Sreg)
						reg_index = i;
					else if (!reg_index && (kind == OperandKind::Reg || kind == OperandKind::Xmm || kind == OperandKind::Ymm || kind == OperandKind::Mm || kind == OperandKind::St || kind == OperandKind::St0))
						reg_index = i;
				}
				if (reg_index)
				{
					modrm_reg = operands[*reg_index].reg.code;
					rex_r = modrm_reg >= 8 ? 1 : 0;
				}
				for (std::size_t i = 0; i < operands.size(); ++i)
				{
					const auto kind = selected->operands[i].kind;
					if (kind == OperandKind::Rm || kind == OperandKind::Mem ||
						((kind == OperandKind::Reg || kind == OperandKind::St || kind == OperandKind::St0) && reg_index && i != *reg_index))
					{
						rm_index = i;
						break;
					}
				}
			}
		}
		if (has_flag(*selected, EncodingFlag::FixedModRm))
			fixed_modrm = selected->opcode_secondary;
		if (selected->modrm_kind == ModRmKind::OpcodeExtension)
		{
			modrm_reg = selected->modrm_reg_extension;
			if (operands.size() == 2 &&
				(selected->operands[0].kind == OperandKind::St0 || selected->operands[1].kind == OperandKind::St0))
				rm_index = selected->operands[0].kind == OperandKind::St0 ? 1 : 0;
			else if (!operands.empty() && (operands[0].memory || operands[0].kind == OperandKind::Reg || operands[0].kind == OperandKind::St || operands[0].kind == OperandKind::St0))
				rm_index = 0;
		}
		if (rm_index)
		{
			if (operands[*rm_index].memory)
			{
				if (!encode_memory(operands[*rm_index], modrm_reg, options_, address_encoding))
				{
					diagnostics_.report(DiagCode::InvalidAddressing3264, Severity::Error, "unsupported or unresolved memory addressing form", node.location);
					return false;
				}
				has_address_encoding = true;
				rex_b = address_encoding.rex_b;
				rex_x = address_encoding.rex_x;
				if (address_encoding.address_size && address_encoding.address_size != options_.bitness)
					address_override = true;
			}
			else
				rex_b = operands[*rm_index].reg.code >= 8 ? 1 : 0;
		}
		if (has_flag(*selected, EncodingFlag::OpcodeRegister) && !operands.empty())
			rex_b = operands[0].reg.code >= 8 ? 1 : rex_b;
		if (explicit_string_operands)
		{
			const auto address_operand_index = explicit_outs_operands ? std::size_t(1) : std::size_t(0);
			const auto& address_operand = operands[address_operand_index];
			const auto address_size = address_size_of(address_operand);
			if (address_size != options_.bitness)
			{
				const bool legal_override = options_.bitness == 64 ? address_size == 32 :
					options_.bitness == 32 ? address_size == 16 : address_size == 32;
				if (!legal_override)
				{
					diagnostics_.report(DiagCode::InvalidAddressing3264, Severity::Error,
					"invalid string address-size override", node.location);
					return false;
				}
				address_override = true;
			}
		}
		if (address_override) output.push_back(0x67);
		if (selected->vex.length != VexLength::None)
		{
			const auto vindex = selected->vex.vvvv_operand;
			const auto vvvv = vindex < operands.size() ? operands[vindex].reg.code : 0;
			const auto vex_r = operands[0].reg.code >= 8 ? 1u : 0u;
			const auto vex_b = !operands[2].memory && operands[2].reg.code >= 8 ? 1u : rex_b;
			const auto l = selected->vex.length == VexLength::L256 ? 1u : 0u;
			const auto pp = selected->vex.pp == VexPp::P66 ? 1u : selected->vex.pp == VexPp::PF3 ? 2u : selected->vex.pp == VexPp::PF2 ? 3u : 0u;
			const auto map_value = selected->vex.mmmmm == VexMap::Map0F ? 1u : selected->vex.mmmmm == VexMap::Map0F38 ? 2u : 3u;
			const bool use_two = map_value == 1 && selected->vex.w == 0 && rex_x == 0 && vex_b == 0;
			if (use_two)
			{
				output.push_back(0xc5);
				output.push_back(static_cast<std::uint8_t>(((vex_r ? 0 : 1) << 7) | ((~vvvv & 0x0f) << 3) | (l << 2) | pp));
			}
			else
			{
				output.push_back(0xc4);
				output.push_back(static_cast<std::uint8_t>(((vex_r ? 0 : 1) << 7) | ((rex_x ? 0 : 1) << 6) | ((vex_b ? 0 : 1) << 5) | map_value));
				output.push_back(static_cast<std::uint8_t>((selected->vex.w << 7) | ((~vvvv & 0x0f) << 3) | (l << 2) | pp));
			}
		}
		else if (options_.bitness == 64)
		{
			const bool rex_w = has_flag(*selected, EncodingFlag::RexW);
			bool rex_needed = rex_w || rex_r || rex_b || rex_x;
			for (const auto& operand : operands)
				if (!operand.memory && operand.reg.kind != OperandKind::None)
				{
					if (operand.reg.code >= 8) rex_needed = true;
					if (operand.reg.size == 8 && operand.reg.code >= 4 && !operand.reg.high_byte) rex_needed = true;
				}
			if (rex_needed)
			{
				for (const auto& operand : operands)
					if (operand.reg.high_byte)
					{
						diagnostics_.report(DiagCode::HighByteWithRex, Severity::Error, "high-byte register cannot be encoded with a REX prefix", node.location);
						return false;
					}
				output.push_back(static_cast<std::uint8_t>(0x40 | (rex_w ? 8 : 0) | (rex_r ? 4 : 0) | (rex_x ? 2 : 0) | (rex_b ? 1 : 0)));
			}
		}
		for (std::uint8_t i = 0; i < map_count; ++i) output.push_back(map[i]);
		if (selected->opcode_map != OpcodeMap::Map0F0F)
		{
			const auto opcode = static_cast<std::uint8_t>(selected->opcode_primary +
				(has_flag(*selected, EncodingFlag::OpcodeRegister) && !operands.empty() ? operands[0].reg.code & 7 : 0));
			output.push_back(opcode);
			if ((normalized_mnemonic == "AAD" || normalized_mnemonic == "AAM") && selected->opcode_secondary)
				output.push_back(selected->opcode_secondary);
		}

		if (fixed_modrm)
			output.push_back(*fixed_modrm);
		else if (selected->modrm_kind != ModRmKind::None)
		{
			if (rm_index && operands[*rm_index].memory)
			{
				if (address_encoding.rip_relative)
					rip_displacement_output_offset = output.size() + address_encoding.rip_displacement_offset;
				const auto address_encoding_output_offset = output.size();
				output.insert(output.end(), address_encoding.bytes.begin(), address_encoding.bytes.end());
				if (!address_encoding.relocation_symbol.empty())
				{
					const bool pc_relative = address_encoding.rip_relative;
					instruction_fixups.push_back({ address_encoding_output_offset + address_encoding.relocation_offset,
						pc_relative ? FixupKind::PcRelative32 : options_.bitness == 16 ? FixupKind::Absolute16 : FixupKind::Absolute32,
						static_cast<std::uint8_t>(pc_relative ? 4 : options_.bitness == 16 ? 2 : 4),
						static_cast<std::uint8_t>(pc_relative ? 4 : 0), address_encoding.relocation_symbol,
						address_encoding.relocation_addend, node.location });
				}
			}
			else if (rm_index)
			{
				const auto& rm = operands[*rm_index].reg;
				output.push_back(static_cast<std::uint8_t>(0xc0 | ((modrm_reg & 7) << 3) | (rm.code & 7)));
			}
			else output.push_back(static_cast<std::uint8_t>(0xc0 | ((modrm_reg & 7) << 3)));
		}
		if (selected->opcode_map == OpcodeMap::Map0F0F) output.push_back(selected->opcode_primary);
		for (std::size_t i = 0; i < operands.size(); ++i)
		{
			if (selected->operands[i].kind == OperandKind::Imm)
			{
				const auto size = operand_size_bits(selected->operands[i].size) / 8;
				for (std::uint16_t byte = 0; byte < size; ++byte) output.push_back(static_cast<std::uint8_t>(operands[i].immediate >> (byte * 8)));
			}
			if (selected->operands[i].kind == OperandKind::Rel)
			{
				const auto size = operand_size_bits(selected->operands[i].size) / 8;
				std::int64_t target = static_cast<std::int64_t>(operands[i].immediate);
				const auto relocation_offset = output.size();
				if (operands[i].has_symbol)
				{
					const auto found = options_.symbols.find(upper(operands[i].text));
					if (found == options_.symbols.end())
					{
						if (options_.preserve_symbolic_fixups)
						{
							for (std::uint16_t byte = 0; byte < size; ++byte) output.push_back(0);
							instruction_fixups.push_back({ relocation_offset,
								size == 1 ? FixupKind::PcRelative8 : size == 2 ? FixupKind::PcRelative16 : FixupKind::PcRelative32,
								static_cast<std::uint8_t>(size), static_cast<std::uint8_t>(size),
								upper(operands[i].text), 0, node.location });
							continue;
						}
						const auto target_name = upper(operands[i].text);
						const bool is_control_transfer = normalized_mnemonic == "JMP" ||
							(normalized_mnemonic.size() > 1 && normalized_mnemonic[0] == 'J' && normalized_mnemonic != "JCXZ" &&
								normalized_mnemonic != "JECXZ" && normalized_mnemonic != "JRCXZ") || normalized_mnemonic == "CALL";
						diagnostics_.report(is_control_transfer ? DiagCode::UndefinedSymbol : DiagCode::UnresolvedConstant,
							Severity::Error, "unresolved relative target " + target_name, node.location);
						return false;
					}
					else target = static_cast<std::int64_t>(found->second);
				}
				const auto relative = target - static_cast<std::int64_t>(options_.instruction_address + output.size() + size);
				if (options_.preserve_symbolic_fixups && operands[i].has_symbol)
				{
					instruction_fixups.push_back({ relocation_offset,
						size == 1 ? FixupKind::PcRelative8 : size == 2 ? FixupKind::PcRelative16 : FixupKind::PcRelative32,
						static_cast<std::uint8_t>(size), static_cast<std::uint8_t>(size),
						upper(operands[i].text), 0, node.location });
					for (std::uint16_t byte = 0; byte < size; ++byte) output.push_back(0);
				}
				else
					for (std::uint16_t byte = 0; byte < size; ++byte) output.push_back(static_cast<std::uint8_t>(relative >> (byte * 8)));
			}
		}
		if (has_address_encoding && address_encoding.rip_relative && address_encoding.relocation_symbol.empty())
		{
			const auto relative = address_encoding.rip_target - static_cast<std::int64_t>(options_.instruction_address + output.size());
			for (std::size_t byte = 0; byte < 4; ++byte)
				output[rip_displacement_output_offset + byte] = static_cast<std::uint8_t>(relative >> (byte * 8));
		}
		bytes.insert(bytes.end(), output.begin(), output.end());
		fixups.insert(fixups.end(), instruction_fixups.begin(), instruction_fixups.end());
		return true;
	}

	EncoderResult Encoder::encode(const AstNode& node)
	{
		EncoderResult result;
		if (node.kind == AstKind::Instruction)
		{
			EncodedInstruction instruction;
			instruction.location = node.location;
			if (encode_instruction(node, instruction.bytes, instruction.fixups))
			{
				result.bytes = instruction.bytes;
				result.fixups.insert(result.fixups.end(), instruction.fixups.begin(), instruction.fixups.end());
				result.instructions.push_back(std::move(instruction));
			}
		}
		for (const auto& child : node.children)
		{
			auto child_result = encode(child);
			result.bytes.insert(result.bytes.end(), child_result.bytes.begin(), child_result.bytes.end());
			result.fixups.insert(result.fixups.end(), child_result.fixups.begin(), child_result.fixups.end());
			result.instructions.insert(result.instructions.end(), child_result.instructions.begin(), child_result.instructions.end());
		}
		return result;
	}

	EncoderResult Encoder::encode(const ParseResult& parse_result)
	{
		EncoderResult result;
		for (const auto& node : parse_result.nodes)
		{
			auto node_result = encode(node);
			result.bytes.insert(result.bytes.end(), node_result.bytes.begin(), node_result.bytes.end());
			result.fixups.insert(result.fixups.end(), node_result.fixups.begin(), node_result.fixups.end());
			result.instructions.insert(result.instructions.end(), node_result.instructions.begin(), node_result.instructions.end());
		}
		return result;
	}
}
