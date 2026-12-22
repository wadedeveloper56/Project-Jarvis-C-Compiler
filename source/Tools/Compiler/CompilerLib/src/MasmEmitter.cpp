#include "compiler/MasmEmitter.h"

#include "compiler/TargetInfo.h"
#include "compiler/Token.h"

#include <algorithm>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <format>
#include <limits>
#include <cctype>
#include <optional>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace compiler
{
	namespace
	{
		[[nodiscard]] std::string_view wordRegister(TargetArch target)
		{
			switch (target)
			{
			case TargetArch::Masm16: return "ax";
			case TargetArch::Masm32: return "eax";
			case TargetArch::Masm64: return "rax";
			}
			return "rax";
		}

		[[nodiscard]] std::string masmProcedureName(std::string_view name)
		{
			std::string folded(name);
			std::transform(folded.begin(), folded.end(), folded.begin(),
				[](unsigned char value) { return static_cast<char>(std::tolower(value)); });
			static const std::unordered_set<std::string> reserved{
				"aaa", "aad", "aam", "aas", "adc", "add", "and", "call", "cbw", "cdq", "clc", "cld", "cli",
				"cmc", "cmp", "cwd", "daa", "das", "dec", "div", "enter", "hlt", "idiv", "imul", "in",
				"inc", "int", "int3", "into", "iret", "ja", "jae", "jb", "jbe", "jc", "je", "jg", "jge",
				"jl", "jle", "jmp", "jne", "jno", "jnp", "jns", "jo", "jp", "js", "jz", "lea", "leave",
				"lods", "loop", "mov", "movsx", "movzx", "mul", "neg", "nop", "not", "or", "out", "pop",
				"push", "rcl", "rcr", "ret", "rol", "ror", "sar", "sbb", "scas", "seta", "setae", "setb",
				"setbe", "sete", "setg", "setge", "setl", "setle", "setne", "seto", "setp", "sets", "shl",
				"shr", "stos", "sub", "test", "wait", "xchg", "xor"
			};
			return reserved.contains(folded) ? std::format("__jwcc2_masm_proc_{}", name) : std::string(name);
		}

		[[nodiscard]] std::string masmModuleProcedureName(const TacModule& module, std::string_view name)
		{
			const auto function = std::find_if(module.functions.begin(), module.functions.end(),
				[name](const TacFunction& candidate) { return candidate.name == name; });
			return function == module.functions.end() ? std::string(name) : masmProcedureName(name);
		}

		[[nodiscard]] bool isMasmReservedProcedureName(std::string_view name)
		{
			return masmProcedureName(name) != name;
		}

		[[nodiscard]] std::string_view floatingDataDirective(std::size_t size)
		{
			switch (size)
			{
			case 4: return "REAL4";
			case 8: return "REAL8";
			case 10: return "REAL10";
			default: return {};
			}
		}

		[[nodiscard]] std::optional<std::string> masmFloatingLiteral(std::string_view text)
		{
			if (text.starts_with("0x") || text.starts_with("0X")) return std::nullopt;
			if (!text.empty() && (text.back() == 'f' || text.back() == 'F' || text.back() == 'l' || text.back() == 'L'))
			{
				text.remove_suffix(1);
			}
			std::string value(text);
			auto exponent = value.find_first_of("eE");
			const auto significandEnd = exponent == std::string::npos ? value.size() : exponent;
			if (value.find('.') == std::string::npos || value.find('.') >= significandEnd)
			{
				value.insert(significandEnd, ".0");
			}
			exponent = value.find_first_of("eE");
			if (exponent != std::string::npos) value[exponent] = 'E';
			return value;
		}

		[[nodiscard]] std::string floatingConstantLabel(const TacFunction& function, std::string_view result)
		{
			const auto temporaryId = result.starts_with("%t") ? result.substr(2) : result;
			return std::format("{}_fp_{}", function.name, temporaryId);
		}

		[[nodiscard]] std::string_view secondRegister(TargetArch target)
		{
			switch (target)
			{
			case TargetArch::Masm16: return "bx";
			case TargetArch::Masm32: return "ecx";
			case TargetArch::Masm64: return "r8";
			}
			return "r8";
		}

		[[nodiscard]] std::string_view countRegister(TargetArch target)
		{
			switch (target)
			{
			case TargetArch::Masm16: return "cx";
			case TargetArch::Masm32: return "ecx";
			case TargetArch::Masm64: return "rcx";
			}
			return "rcx";
		}

		[[nodiscard]] std::string_view dataRegister(TargetArch target)
		{
			switch (target)
			{
			case TargetArch::Masm16: return "dx";
			case TargetArch::Masm32: return "edx";
			case TargetArch::Masm64: return "rdx";
			}
			return "rdx";
		}

		[[nodiscard]] std::string_view addressRegister(TargetArch target)
		{
			switch (target)
			{
			case TargetArch::Masm16: return "bx";
			case TargetArch::Masm32: return "edx";
			case TargetArch::Masm64: return "r10";
			}
			return "r10";
		}

		[[nodiscard]] std::string_view basePointer(TargetArch target)
		{
			switch (target)
			{
			case TargetArch::Masm16: return "bp";
			case TargetArch::Masm32: return "ebp";
			case TargetArch::Masm64: return "rbp";
			}
			return "rbp";
		}

		[[nodiscard]] std::string_view stackPointer(TargetArch target)
		{
			switch (target)
			{
			case TargetArch::Masm16: return "sp";
			case TargetArch::Masm32: return "esp";
			case TargetArch::Masm64: return "rsp";
			}
			return "rsp";
		}

		[[nodiscard]] std::size_t targetWordSize(TargetArch target)
		{
			switch (target)
			{
			case TargetArch::Masm16: return 2;
			case TargetArch::Masm32: return 4;
			case TargetArch::Masm64: return 8;
			}
			return 8;
		}

		[[nodiscard]] std::string_view sizeName(std::size_t size)
		{
			switch (size)
			{
			case 1: return "BYTE";
			case 2: return "WORD";
		case 4: return "DWORD";
		case 8: return "QWORD";
			case 10: return "TBYTE";
		default: return {};
		}
		}

		[[nodiscard]] std::string_view dataDirective(std::size_t size)
		{
			switch (size)
			{
			case 1: return "DB";
			case 2: return "DW";
			case 4: return "DD";
			case 8: return "DQ";
		default: return "DB";
		}
		}

		[[nodiscard]] std::size_t objectSize(const SemanticType& type, std::size_t wordSize)
		{
			if (type.kind == SemanticTypeKind::Pointer || type.kind == SemanticTypeKind::Function)
			{
				return wordSize;
			}
			return type.layout.has_value() ? type.layout->size : wordSize;
		}

		[[nodiscard]] bool isScalarCodegenType(const SemanticType& type)
		{
			return type.kind == SemanticTypeKind::Boolean || type.kind == SemanticTypeKind::Integer ||
				type.kind == SemanticTypeKind::Pointer;
		}

		[[nodiscard]] std::string normalizeLabel(std::string_view label, std::string_view function)
		{
			std::string value;
			if (label.starts_with("%L"))
			{
				value = "L";
				value.append(label.substr(2));
			}
			else if (label.starts_with("label:"))
			{
				value = "user_";
				value.append(label.substr(6));
			}
			else
			{
				value = "L_";
				value.append(label);
			}
			return std::format("{}_{}", function, value);
		}

		[[nodiscard]] std::vector<std::string_view> splitArguments(std::string_view arguments)
		{
			std::vector<std::string_view> result;
			while (!arguments.empty())
			{
				const auto separator = arguments.find(',');
				result.push_back(arguments.substr(0, separator));
				if (separator == std::string_view::npos) break;
				arguments.remove_prefix(separator + 1);
			}
			return result;
		}

		class Emitter
		{
		public:
			explicit Emitter(TargetArch target)
				: target_(target), wordSize_(targetWordSize(target)), targetInfo_(target)
			{
			}

			[[nodiscard]] bool emit(const TacModule& module, std::string& output, std::string& error)
			{
				if (!module.complete)
				{
					error = "translation unit has incomplete TAC";
					return false;
				}
				std::string text;
				writeHeader(text);
				if (target_ != TargetArch::Masm64 && usesUnsignedIntegerConversions(module))
				{
					text += "__jwcc2_u16_bias REAL10 65536.0\n__jwcc2_u32_bias REAL10 4294967296.0\n"
						"__jwcc2_u64_bias REAL10 18446744073709551616.0\n"
						"__jwcc2_u8_half REAL10 128.0\n__jwcc2_u16_half REAL10 32768.0\n"
						"__jwcc2_u32_half REAL10 2147483648.0\n__jwcc2_u64_half REAL10 9223372036854775808.0\n";
				}
				if (!writeGlobals(module, text, error)) return false;
				if (!writeExternFunctions(module, text, error)) return false;
				for (const auto& function : module.functions)
				{
					if (!function.hasInternalLinkage && isMasmReservedProcedureName(function.name))
					{
						text += std::format("ALIAS <{}> = <{}>\n", function.name, masmProcedureName(function.name));
					}
				}
				for (const auto& function : module.functions)
				{
					for (const auto& instruction : function.instructions)
					{
						if (instruction.opcode != TacOpcode::Constant || instruction.operation != "float-constant") continue;
						const auto size = objectSize(instruction.type, wordSize_);
						const auto directive = floatingDataDirective(size);
						if (directive.empty())
						{
							error = std::format("floating constant in function '{}' has an unsupported representation", function.name);
							return false;
						}
						const auto literal = masmFloatingLiteral(instruction.firstOperand);
						if (!literal.has_value())
						{
							error = std::format("floating constant '{}' is not supported by the MASM emitter", instruction.firstOperand);
							return false;
						}
						text += std::format("{} {} {}\n", floatingConstantLabel(function, instruction.result),
							directive, *literal);
					}
					for (const auto& literal : function.stringLiterals)
					{
						text += std::format("{} DB ", literal.name);
						appendValues(text, literal.bytes);
						text += "\n";
					}
				}
				if (target_ != TargetArch::Masm64)
				{
					text += "JWCC2_DATA ENDS\n";
				}
				text += ".CODE\n";
				for (const auto& function : module.functions)
				{
					if (!writeFunction(module, function, text, error)) return false;
				}
				text += "END\n";
				output = std::move(text);
				return true;
			}

			[[nodiscard]] bool writeExternFunctions(const TacModule& module, std::string& text,
				std::string& error) const
			{
				std::unordered_set<std::string> defined;
				std::unordered_set<std::string> external;
				for (const auto& function : module.functions) defined.insert(function.name);
				for (const auto& function : module.functions)
				{
					for (const auto& instruction : function.instructions)
					{
						if (instruction.opcode == TacOpcode::Address && instruction.type.kind == SemanticTypeKind::Function &&
							!defined.contains(instruction.firstOperand))
						{
							external.insert(instruction.firstOperand);
						}
						if (instruction.opcode == TacOpcode::Call &&
							!instruction.firstOperand.starts_with("%t") && !defined.contains(instruction.firstOperand))
						{
							external.insert(instruction.firstOperand);
						}
					}
				}
				for (const auto& name : external)
				{
					if (isMasmReservedProcedureName(name))
					{
						error = std::format("external function '{}' conflicts with a MASM instruction name", name);
						return false;
					}
					text += std::format("EXTERN {}:PROC\n", name);
				}
				return true;
			}

		private:
			[[nodiscard]] static bool usesUnsignedIntegerConversions(const TacModule& module)
			{
				for (const auto& function : module.functions)
				{
					for (const auto& instruction : function.instructions)
					{
						if (instruction.opcode != TacOpcode::Unary || instruction.operation != "cast") continue;
						const auto source = std::find_if(function.instructions.begin(), function.instructions.end(),
							[&instruction](const TacInstruction& candidate) { return candidate.result == instruction.firstOperand; });
						const bool unsignedIntegerSource = source != function.instructions.end() &&
							source->type.kind == SemanticTypeKind::Integer && source->type.isUnsigned &&
							instruction.type.kind == SemanticTypeKind::Floating;
						const bool unsignedIntegerDestination = instruction.type.kind == SemanticTypeKind::Integer &&
							instruction.type.isUnsigned && source != function.instructions.end() &&
							source->type.kind == SemanticTypeKind::Floating;
						if (unsignedIntegerSource || unsignedIntegerDestination) return true;
					}
				}
				return false;
			}

			struct Slot
			{
				std::size_t offset{};
				std::size_t size{};
				SemanticType type;
			};

			[[nodiscard]] bool storeWide32Result(std::string_view result,
				const std::unordered_map<std::string, Slot>& temporaries, std::string& text, std::string& error) const
			{
				const auto slot = temporaries.find(std::string(result));
				if (slot == temporaries.end())
				{
					error = std::format("TAC result '{}' has no stack slot", result);
					return false;
				}
				text += std::format("mov DWORD PTR {}, eax\nmov DWORD PTR [{} - {} + 4], edx\n",
					frameOperand(slot->second.offset), basePointer(target_), slot->second.offset);
				return true;
			}

			[[nodiscard]] bool storeWide16Result(std::string_view result,
				const std::unordered_map<std::string, Slot>& temporaries, std::string& text, std::string& error) const
			{
				const auto slot = temporaries.find(std::string(result));
				if (slot == temporaries.end())
				{
					error = std::format("TAC result '{}' has no stack slot", result);
					return false;
				}
				constexpr std::string_view registers[]{ "ax", "bx", "cx", "dx" };
				for (std::size_t chunk = 0; chunk < 4; ++chunk)
				{
					text += std::format("mov WORD PTR [{} - {} + {}], {}\n", basePointer(target_),
						slot->second.offset, chunk * 2, registers[chunk]);
				}
				return true;
			}

			void writeHeader(std::string& text) const
			{
				text += "OPTION CASEMAP:NONE\n";
				if (target_ == TargetArch::Masm16)
				{
					text += ".386\nOPTION SEGMENT:USE16\n.MODEL SMALL\n.STACK 100h\n"
						"DGROUP GROUP JWCC2_DATA\nJWCC2_DATA SEGMENT PARA PUBLIC 'DATA'\n";
				}
				else if (target_ == TargetArch::Masm32)
				{
					text += ".386\n.MODEL FLAT, C\nJWCC2_DATA SEGMENT PARA PUBLIC 'DATA'\n";
				}
				else
				{
					text += "OPTION PROLOGUE:NONE\nOPTION EPILOGUE:NONE\n.DATA\n";
				}
			}

			[[nodiscard]] bool writeGlobals(const TacModule& module, std::string& text, std::string& error) const
			{
				for (const auto& global : module.globals)
				{
					if (global.isExternalDeclaration)
					{
						text += std::format("EXTERN {}:BYTE\n", global.name);
						continue;
					}
					if (isScalarCodegenType(global.type) && objectSize(global.type, wordSize_) > 8)
					{
						error = std::format("global '{}' uses a scalar wider than 64 bits", global.name);
						return false;
					}
					if (global.type.layout.has_value() && global.type.layout->alignment > 1)
					{
						text += std::format("ALIGN {}\n", global.type.layout->alignment);
					}
					if (!global.hasInternalLinkage) text += std::format("PUBLIC {}\n", global.name);
					const auto size = objectSize(global.type, wordSize_);
					if (global.type.kind == SemanticTypeKind::Floating)
					{
						const auto directive = floatingDataDirective(size);
						if (directive.empty())
						{
							error = std::format("global '{}' has an unsupported floating-point representation", global.name);
							return false;
						}
						if (!global.initializerFloatingValue.empty())
						{
							const auto literal = masmFloatingLiteral(global.initializerFloatingValue);
							if (!literal.has_value())
							{
								error = std::format("floating initializer '{}' is not supported by the MASM emitter",
									global.initializerFloatingValue);
								return false;
							}
							text += std::format("{} {} {}\n", global.name, directive, *literal);
						}
						else
						{
							text += std::format("{} DB {} DUP (0)\n", global.name, size);
						}
						continue;
					}
					if (size == 8 && isScalarCodegenType(global.type) && global.initializerValue.has_value())
					{
						text += std::format("{} DQ {}\n", global.name, *global.initializerValue);
						continue;
					}
					if (!global.initializerData.empty())
					{
						text += std::format("{} DB ", global.name);
						appendValues(text, global.initializerData);
						text += "\n";
					}
					else if (!global.initializerBytes.empty())
					{
						text += std::format("{} DB ", global.name);
						appendValues(text, global.initializerBytes);
						text += "\n";
					}
					else if (!global.initializerElements.empty())
					{
						const auto elementType = scalarElementType(global.type);
						if (elementType == nullptr || !isScalarCodegenType(*elementType))
						{
							error = std::format("global '{}' has an unsupported aggregate initializer", global.name);
						return false;
						}
						const auto elementSize = objectSize(*elementType, wordSize_);
						if (elementSize > 8)
						{
							error = std::format("global '{}' has elements wider than 64 bits", global.name);
							return false;
						}
						text += std::format("{} {} ", global.name, dataDirective(elementSize));
						appendValues(text, global.initializerElements);
						text += "\n";
					}
					else if (global.initializerValue.has_value())
					{
						const auto scalarSize = objectSize(global.type, wordSize_);
						text += std::format("{} {} {}\n", global.name, dataDirective(scalarSize), *global.initializerValue);
					}
					else
					{
						text += std::format("{} DB {} DUP (0)\n", global.name, size);
					}
				}
				return true;
			}

			[[nodiscard]] static const SemanticType* scalarElementType(const SemanticType& type)
			{
				const SemanticType* element = &type;
				while (element->kind == SemanticTypeKind::Array && element->elementType != nullptr)
				{
					element = element->elementType.get();
				}
				return element;
			}

			template <typename Values>
			static void appendValues(std::string& text, const Values& values)
			{
				for (std::size_t index = 0; index < values.size(); ++index)
				{
					if (index != 0) text += ", ";
					text += std::to_string(values[index]);
				}
			}

			[[nodiscard]] bool writeFunction(const TacModule& module, const TacFunction& function,
				std::string& text, std::string& error)
			{
				std::unordered_map<std::string, Slot> locals;
				std::unordered_map<std::string, Slot> temporaries;
				std::unordered_map<std::string, Slot> compoundLiterals;
				std::unordered_map<std::string, TacInstruction::MemberAccess> bitFieldAddresses;
				std::unordered_set<std::string> functionSymbols;
				std::size_t x87ConversionScratch{};
				std::size_t offset = target_ == TargetArch::Masm16 ? wordSize_ : 0;
				for (const auto& global : module.globals) functionSymbols.insert(global.name);
				for (const auto& [name, type] : function.parameters)
				{
					if (type.kind == SemanticTypeKind::Floating &&
						(!type.scalar.has_value() || (*type.scalar != ScalarType::Float && *type.scalar != ScalarType::Double &&
							*type.scalar != ScalarType::LongDouble)))
					{
						error = std::format("floating-point parameter '{}' must be float or double in function '{}'", name, function.name);
						return false;
					}
					if (!addLocal(locals, name, type, offset, error)) return false;
				}
				for (const auto& instruction : function.instructions)
				{
					if (instruction.opcode == TacOpcode::Call && instruction.type.kind == SemanticTypeKind::Floating &&
						(!instruction.type.scalar.has_value() || (*instruction.type.scalar != ScalarType::Float &&
							*instruction.type.scalar != ScalarType::Double && *instruction.type.scalar != ScalarType::LongDouble)))
					{
						error = std::format("floating-point call result must be float or double in function '{}'", function.name);
						return false;
					}
					const bool supportedFloatingBinary = instruction.opcode == TacOpcode::Binary &&
						instruction.type.scalar.has_value() &&
						(*instruction.type.scalar == ScalarType::Float || *instruction.type.scalar == ScalarType::Double ||
							(target_ == TargetArch::Masm16 && *instruction.type.scalar == ScalarType::LongDouble)) &&
						(instruction.operation == std::to_string(static_cast<int>(TokenKind::Plus)) ||
							instruction.operation == std::to_string(static_cast<int>(TokenKind::Minus)) ||
							instruction.operation == std::to_string(static_cast<int>(TokenKind::Star)) ||
							instruction.operation == std::to_string(static_cast<int>(TokenKind::Slash)));
					const bool floatingCast = instruction.opcode == TacOpcode::Unary &&
						instruction.operation == "cast" && instruction.type.kind == SemanticTypeKind::Floating;
					const bool floatingUnary = instruction.opcode == TacOpcode::Unary &&
						instruction.type.kind == SemanticTypeKind::Floating && instruction.type.scalar.has_value() &&
						(*instruction.type.scalar == ScalarType::Float || *instruction.type.scalar == ScalarType::Double ||
							(target_ == TargetArch::Masm16 && *instruction.type.scalar == ScalarType::LongDouble)) &&
						(instruction.operation == std::to_string(static_cast<int>(TokenKind::Plus)) ||
							instruction.operation == std::to_string(static_cast<int>(TokenKind::Minus)));
					const bool floatingMemoryAccess = (instruction.opcode == TacOpcode::Load ||
						instruction.opcode == TacOpcode::Store) && instruction.type.kind == SemanticTypeKind::Floating &&
						instruction.type.scalar.has_value() &&
						(*instruction.type.scalar == ScalarType::Float || *instruction.type.scalar == ScalarType::Double ||
							*instruction.type.scalar == ScalarType::LongDouble);
					const bool floatingComparison = instruction.opcode == TacOpcode::Binary &&
						instruction.type.kind == SemanticTypeKind::Boolean &&
						(instruction.operation == std::to_string(static_cast<int>(TokenKind::EqualEqual)) ||
							instruction.operation == std::to_string(static_cast<int>(TokenKind::NotEqual)) ||
							instruction.operation == std::to_string(static_cast<int>(TokenKind::Less)) ||
							instruction.operation == std::to_string(static_cast<int>(TokenKind::LessEqual)) ||
							instruction.operation == std::to_string(static_cast<int>(TokenKind::Greater)) ||
							instruction.operation == std::to_string(static_cast<int>(TokenKind::GreaterEqual)));
					const auto wideComparisonOperand = instruction.opcode == TacOpcode::Binary &&
						instruction.type.kind == SemanticTypeKind::Boolean ? temporaries.find(instruction.firstOperand) : temporaries.end();
					const auto wideComparisonRightOperand = instruction.opcode == TacOpcode::Binary &&
						instruction.type.kind == SemanticTypeKind::Boolean ? temporaries.find(instruction.secondOperand) : temporaries.end();
					int comparisonToken{};
					const auto comparisonParse = std::from_chars(instruction.operation.data(),
						instruction.operation.data() + instruction.operation.size(), comparisonToken);
					const auto comparisonOperation = comparisonParse.ec == std::errc{} ?
						static_cast<TokenKind>(comparisonToken) : TokenKind::EndOfFile;
					const bool supportedWideComparisonOperator = comparisonOperation == TokenKind::EqualEqual ||
						comparisonOperation == TokenKind::NotEqual || comparisonOperation == TokenKind::Less ||
						comparisonOperation == TokenKind::LessEqual || comparisonOperation == TokenKind::Greater ||
						comparisonOperation == TokenKind::GreaterEqual;
					const bool supportedWide16Comparison = target_ == TargetArch::Masm16 &&
						instruction.type.kind == SemanticTypeKind::Boolean && supportedWideComparisonOperator &&
						wideComparisonOperand != temporaries.end() && wideComparisonRightOperand != temporaries.end() &&
						objectSize(wideComparisonOperand->second.type, wordSize_) == 8 &&
						objectSize(wideComparisonRightOperand->second.type, wordSize_) == 8;
					if (instruction.type.kind == SemanticTypeKind::Floating &&
						(instruction.opcode != TacOpcode::Constant || instruction.operation != "float-constant") &&
						instruction.opcode != TacOpcode::Address &&
						instruction.opcode != TacOpcode::Return && instruction.opcode != TacOpcode::Call &&
						!supportedFloatingBinary && !floatingComparison && !floatingCast && !floatingUnary && !floatingMemoryAccess)
					{
						error = std::format("floating-point operation is not yet supported in function '{}'", function.name);
						return false;
					}
					if (instruction.type.kind == SemanticTypeKind::Floating && instruction.opcode == TacOpcode::Binary &&
						!supportedFloatingBinary)
					{
						error = std::format("unsupported floating-point binary operation in function '{}'", function.name);
						return false;
					}
					if (instruction.opcode == TacOpcode::Constant && instruction.operation == "float-constant" &&
						instruction.type.kind != SemanticTypeKind::Floating)
					{
						error = "floating-point constant has a non-floating TAC type";
						return false;
					}
					if (instruction.opcode == TacOpcode::Return && instruction.type.kind == SemanticTypeKind::Floating &&
						function.type.returnType == nullptr)
					{
						error = "floating-point return type is missing";
						return false;
					}
					if (!supportedWide16Comparison && instruction.type.kind != SemanticTypeKind::Floating && isScalarCodegenType(instruction.type) &&
						objectSize(instruction.type, wordSize_) > wordSize_)
					{
						int token{};
						const auto parsed = std::from_chars(instruction.operation.data(),
							instruction.operation.data() + instruction.operation.size(), token);
						const auto operation = parsed.ec == std::errc{} ?
							static_cast<TokenKind>(token) : TokenKind::EndOfFile;
						const bool supportedWideStorage = objectSize(instruction.type, wordSize_) <= 8 &&
							(instruction.opcode == TacOpcode::Constant || instruction.opcode == TacOpcode::Address ||
								instruction.opcode == TacOpcode::Load || instruction.opcode == TacOpcode::Store ||
								instruction.opcode == TacOpcode::Return || instruction.opcode == TacOpcode::Call);
						const bool supportedWide32Arithmetic = target_ == TargetArch::Masm32 &&
							objectSize(instruction.type, wordSize_) == 8 && instruction.opcode == TacOpcode::Binary &&
							(operation == TokenKind::Plus || operation == TokenKind::Minus || operation == TokenKind::Star ||
								operation == TokenKind::Ampersand || operation == TokenKind::Pipe || operation == TokenKind::Caret ||
								operation == TokenKind::ShiftLeft || operation == TokenKind::ShiftRight);
						const bool supportedWide16Arithmetic = target_ == TargetArch::Masm16 &&
							objectSize(instruction.type, wordSize_) == 8 && instruction.opcode == TacOpcode::Binary &&
							(operation == TokenKind::Plus || operation == TokenKind::Minus || operation == TokenKind::Star ||
								operation == TokenKind::Ampersand || operation == TokenKind::Pipe || operation == TokenKind::Caret ||
								operation == TokenKind::ShiftLeft || operation == TokenKind::ShiftRight);
						const bool supportedWideUnary = (target_ == TargetArch::Masm16 || target_ == TargetArch::Masm32) &&
							objectSize(instruction.type, wordSize_) == 8 && instruction.opcode == TacOpcode::Unary &&
							(instruction.operation == std::to_string(static_cast<int>(TokenKind::Plus)) ||
								instruction.operation == std::to_string(static_cast<int>(TokenKind::Minus)) ||
								instruction.operation == std::to_string(static_cast<int>(TokenKind::Tilde)));
						const bool supportedWideConversion = objectSize(instruction.type, wordSize_) == 8 &&
							instruction.opcode == TacOpcode::Unary && instruction.operation == "cast";
						const auto wideCastSource = instruction.opcode == TacOpcode::Unary && instruction.operation == "cast" ?
							temporaries.find(instruction.firstOperand) : temporaries.end();
						const bool supportedWideCastSource = wideCastSource != temporaries.end() &&
							wideCastSource->second.type.kind == SemanticTypeKind::Integer &&
							objectSize(wideCastSource->second.type, wordSize_) > wordSize_ &&
							objectSize(wideCastSource->second.type, wordSize_) <= 8;
						if (!supportedWideStorage && !supportedWide32Arithmetic && !supportedWide16Arithmetic &&
							!supportedWideUnary &&
							!supportedWideConversion && !supportedWideCastSource)
						{
							error = std::format("function '{}' uses a scalar wider than the target register", function.name);
							return false;
						}
					}
					if (instruction.opcode == TacOpcode::Binary && instruction.memberAccess.has_value() &&
						instruction.memberAccess->isBitField)
					{
						bitFieldAddresses.insert_or_assign(instruction.result, *instruction.memberAccess);
					}
					if (instruction.opcode == TacOpcode::Address &&
						!instruction.firstOperand.starts_with("compound-literal-") &&
						!instruction.firstOperand.starts_with("%t") && !functionSymbols.contains(instruction.firstOperand) &&
						instruction.type.kind != SemanticTypeKind::Function)
					{
						if (!addLocal(locals, instruction.firstOperand, instruction.type, offset, error)) return false;
					}
					if (instruction.opcode == TacOpcode::Address && instruction.firstOperand.starts_with("compound-literal-"))
					{
						if (!addLocal(compoundLiterals, instruction.firstOperand, instruction.type, offset, error)) return false;
					}
					const bool aggregateStorageOperation = instruction.type.kind == SemanticTypeKind::Aggregate &&
						(instruction.opcode == TacOpcode::Address || instruction.opcode == TacOpcode::ZeroInitialize ||
							(instruction.opcode == TacOpcode::Binary && instruction.memberAccess.has_value()));
					if (!isScalarCodegenType(instruction.type) && instruction.type.kind != SemanticTypeKind::Floating &&
						instruction.type.kind != SemanticTypeKind::Array &&
						instruction.type.kind != SemanticTypeKind::Function && instruction.type.kind != SemanticTypeKind::Void &&
						instruction.type.kind != SemanticTypeKind::Unknown && !aggregateStorageOperation)
					{
						error = std::format("function '{}' uses a type not yet supported by the MASM backend", function.name);
						return false;
					}
					if (instruction.result.starts_with("%t"))
					{
						auto resultType = instruction.type;
						const bool pointerResult = instruction.opcode == TacOpcode::Address ||
							(instruction.opcode == TacOpcode::Constant && instruction.operation == "string") ||
							(instruction.opcode == TacOpcode::Binary &&
								(instruction.operation == "index-address" || instruction.operation == "member-address" ||
									instruction.operation == "initializer-address"));
						if (pointerResult)
						{
							resultType.kind = SemanticTypeKind::Pointer;
							resultType.layout = TypeLayout{ wordSize_, wordSize_ };
						}
						const auto size = pointerResult ? wordSize_ : std::max(wordSize_, objectSize(resultType, wordSize_));
						if (!temporaries.contains(instruction.result))
						{
							const auto alignment = resultType.layout.has_value() ?
								std::min(resultType.layout->alignment, targetInfo_.stackAlignment()) : std::size_t{ 1 };
							offset = alignTo(offset, alignment);
							offset += size;
							temporaries.emplace(instruction.result, Slot{ offset, size, std::move(resultType) });
						}
					}
					if (target_ != TargetArch::Masm64 && instruction.opcode == TacOpcode::Unary &&
						instruction.operation == "cast" && instruction.type.kind == SemanticTypeKind::Integer)
					{
						const auto source = temporaries.find(instruction.firstOperand);
						if (source != temporaries.end() && source->second.type.kind == SemanticTypeKind::Floating)
						{
							x87ConversionScratch = alignTo(offset + 1, 2);
						offset = x87ConversionScratch + 12;
						}
					}
				}

				const auto scratch = callScratchSize(function);
				const auto frameSize = alignTo(offset + scratch, targetInfo_.stackAlignment());
				const auto procedureName = masmModuleProcedureName(module, function.name);
				if (!function.hasInternalLinkage)
				{
					text += std::format("PUBLIC {}\n", procedureName);
				}
				if (target_ == TargetArch::Masm64)
				{
					text += std::format("{} PROC FRAME\n", procedureName);
					text += "push rbp\n.pushreg rbp\nmov rbp, rsp\n.setframe rbp, 0\n";
					if (frameSize != 0) text += std::format("sub rsp, {}\n.allocstack {}\n", frameSize, frameSize);
					text += ".endprolog\n";
				}
				else
				{
					text += std::format("{} PROC\n", procedureName);
					text += target_ == TargetArch::Masm16 ? "push bp\nmov bp, sp\n" : "push ebp\nmov ebp, esp\n";
					if (frameSize != 0) text += std::format("sub {}, {}\n", stackPointer(target_), frameSize);
				}
				if (target_ == TargetArch::Masm16)
				{
					text += std::format("mov WORD PTR {}, bx\n", frameOperand(wordSize_));
				}
				if (!writeParameterCopies(function, locals, text, error)) return false;
				if (x87ConversionScratch != 0)
				{
					text += std::format("fnstcw {}\nmov ax, WORD PTR {}\nor ax, 0c00h\nmov WORD PTR {}, ax\n",
						frameOperand(x87ConversionScratch), frameOperand(x87ConversionScratch),
						frameOperand(x87ConversionScratch + 2));
				}
				for (const auto& instruction : function.instructions)
				{
					if (!writeInstruction(module, function, instruction, locals, compoundLiterals, temporaries, bitFieldAddresses,
						x87ConversionScratch, text, error)) return false;
				}
				text += std::format("{}_exit:\n", function.name);
				if (target_ == TargetArch::Masm16)
				{
					if (function.type.returnType == nullptr || objectSize(*function.type.returnType, wordSize_) != 8)
					{
						text += std::format("mov bx, WORD PTR {}\n", frameOperand(wordSize_));
					}
				}
				if (target_ == TargetArch::Masm64)
				{
					text += "mov rsp, rbp\npop rbp\nret\n";
				}
				else
				{
					text += target_ == TargetArch::Masm16 ? "mov sp, bp\npop bp\nret\n" : "mov esp, ebp\npop ebp\nret\n";
				}
				text += std::format("{} ENDP\n", procedureName);
				return true;
			}

			[[nodiscard]] bool addLocal(std::unordered_map<std::string, Slot>& locals, const std::string& name,
				const SemanticType& type, std::size_t& offset, std::string& error) const
			{
				if (locals.contains(name)) return true;
				const auto size = objectSize(type, wordSize_);
				if (size == 0 || size > 65535)
				{
					error = std::format("local '{}' has an unsupported size", name);
					return false;
				}
				const auto alignment = type.layout.has_value() ?
					std::min(type.layout->alignment, targetInfo_.stackAlignment()) : std::size_t{ 1 };
				offset = alignTo(offset, alignment);
				offset += size;
				locals.emplace(name, Slot{ offset, size, type });
				return true;
			}

			[[nodiscard]] std::size_t callScratchSize(const TacFunction& function) const
			{
				std::size_t maxArguments = 0;
				for (const auto& instruction : function.instructions)
				{
					if (instruction.opcode == TacOpcode::Call)
					{
						maxArguments = std::max(maxArguments, splitArguments(instruction.secondOperand).size());
					}
				}
				if (target_ == TargetArch::Masm64)
				{
					return 32 + (maxArguments > 4 ? (maxArguments - 4) * wordSize_ : 0);
				}
				return 0;
			}

			[[nodiscard]] bool writeParameterCopies(const TacFunction& function,
				const std::unordered_map<std::string, Slot>& locals, std::string& text, std::string& error) const
			{
				for (std::size_t index = 0; index < function.parameters.size(); ++index)
				{
					const auto& [name, type] = function.parameters[index];
					const auto slot = locals.find(name);
					if (slot == locals.end()) continue;
					if (!isScalarCodegenType(type) && type.kind != SemanticTypeKind::Floating)
					{
						error = std::format("parameter '{}' has an unsupported type", name);
						return false;
					}
					const auto size = objectSize(type, wordSize_);
					if (type.kind == SemanticTypeKind::Floating)
					{
						if ((size != 4 && size != 8 && !(target_ == TargetArch::Masm16 && size == 10)) ||
							slot->second.size < size)
						{
							error = std::format("floating-point parameter '{}' has an unsupported representation", name);
							return false;
						}
						if (target_ == TargetArch::Masm64 && size != 4 && size != 8)
						{
							error = "Masm64 floating parameter has an unsupported representation";
							return false;
						}
						if (target_ == TargetArch::Masm64 && index < 4)
						{
							text += std::format("mov{} {} PTR {}, xmm{}\n", size == 4 ? "ss" : "sd",
								sizeName(size), frameOperand(slot->second.offset), index);
							continue;
						}
						const auto argumentOffset = target_ == TargetArch::Masm64 ?
							48 + (index - 4) * wordSize_ : incomingArgumentOffset(function, index);
						for (std::size_t chunkOffset = 0; chunkOffset < size; chunkOffset += wordSize_)
						{
							const auto chunkSize = std::min(wordSize_, size - chunkOffset);
							const auto source = std::format("{} PTR [{} + {}]", sizeName(chunkSize),
								target_ == TargetArch::Masm64 ? "rbp" : target_ == TargetArch::Masm16 ? "bp" : "ebp",
								argumentOffset + chunkOffset);
							const auto destination = std::format("[{} - {} + {}]", basePointer(target_),
								slot->second.offset, chunkOffset);
							text += std::format("mov {}, {}\nmov {} PTR {}, {}\n", wordRegister(target_), source,
								sizeName(chunkSize), destination, lowRegister(chunkSize));
						}
						continue;
					}
					if (size > 8)
					{
						error = std::format("parameter '{}' uses a scalar wider than 64 bits", name);
						return false;
					}
					if (target_ == TargetArch::Masm64 || size <= wordSize_)
					{
						const auto source = incomingArgument(index);
						text += std::format("mov {}, {}\n", wordRegister(target_), source);
						text += std::format("mov {} PTR {}, {}\n", sizeName(size), frameOperand(slot->second.offset), lowRegister(size));
						continue;
					}
					const auto argumentOffset = incomingArgumentOffset(function, index);
					for (std::size_t chunkOffset = 0; chunkOffset < size; chunkOffset += wordSize_)
					{
						const auto chunkSize = std::min(wordSize_, size - chunkOffset);
						const auto source = std::format("{} PTR [{} + {}]", sizeName(chunkSize),
							target_ == TargetArch::Masm16 ? "bp" : "ebp", argumentOffset + chunkOffset);
						const auto destination = std::format("[{} - {} + {}]", basePointer(target_),
							slot->second.offset, chunkOffset);
						text += std::format("mov {}, {}\nmov {} PTR {}, {}\n", wordRegister(target_), source,
							sizeName(chunkSize), destination, lowRegister(chunkSize));
					}
				}
				return true;
			}

			[[nodiscard]] std::string_view argumentRegister(std::size_t index) const
			{
				if (target_ != TargetArch::Masm64) return wordRegister(target_);
				constexpr std::string_view registers[]{ "rcx", "rdx", "r8", "r9" };
				return index < 4 ? registers[index] : "rax";
			}

			[[nodiscard]] std::string incomingArgument(std::size_t index) const
			{
				if (target_ == TargetArch::Masm64)
				{
					if (index < 4) return std::string(argumentRegister(index));
					return std::format("QWORD PTR [rbp + {}]", 48 + (index - 4) * wordSize_);
				}
				const auto base = target_ == TargetArch::Masm16 ? "bp" : "ebp";
				const auto returnAddressSize = target_ == TargetArch::Masm16 ? 4 : 8;
				return std::format("{} PTR [{} + {}]", sizeName(wordSize_), base, returnAddressSize + index * wordSize_);
			}

			[[nodiscard]] std::size_t incomingArgumentOffset(const TacFunction& function, std::size_t index) const
			{
				std::size_t offset = target_ == TargetArch::Masm16 ? 4 : 8;
				for (std::size_t parameter = 0; parameter < index; ++parameter)
				{
					const auto parameterSize = objectSize(function.parameters[parameter].second, wordSize_);
					offset += alignTo(std::max(parameterSize, wordSize_), wordSize_);
				}
				return offset;
			}

			[[nodiscard]] std::string frameOperand(std::size_t offset) const
			{
				return std::format("[{} - {}]", basePointer(target_), offset);
			}

			[[nodiscard]] std::string memoryOperand(std::string_view base, std::size_t size) const
			{
				return std::format("{} PTR [{}]", sizeName(size), base);
			}

			[[nodiscard]] std::string_view lowRegister(std::size_t size) const
			{
				if (target_ == TargetArch::Masm16)
				{
					return size == 1 ? "al" : "ax";
				}
				if (target_ == TargetArch::Masm32)
				{
					return size == 1 ? "al" : size == 2 ? "ax" : "eax";
				}
				return size == 1 ? "al" : size == 2 ? "ax" : size == 4 ? "eax" : "rax";
			}

			[[nodiscard]] bool loadValue(std::string_view value, const SemanticType& type,
				const std::unordered_map<std::string, Slot>& temporaries, std::string& text, std::string& error) const
			{
				static_cast<void>(type);
				const auto slot = temporaries.find(std::string(value));
				if (slot != temporaries.end())
				{
					const auto& sourceType = slot->second.type;
					if (target_ == TargetArch::Masm32 && objectSize(sourceType, wordSize_) == 8)
					{
						text += std::format("mov eax, DWORD PTR {}\nmov edx, DWORD PTR [{} - {} + 4]\n",
							frameOperand(slot->second.offset), basePointer(target_), slot->second.offset);
						return true;
					}
					const auto size = std::min(std::max(objectSize(sourceType, wordSize_), std::size_t{ 1 }), wordSize_);
					if (size < wordSize_)
					{
						if (target_ == TargetArch::Masm16)
						{
							text += std::format("mov {}, {}\n", lowRegister(size), frameOperand(slot->second.offset));
							if (size == 1) text += sourceType.isUnsigned ? "xor ah, ah\n" : "cbw\n";
						}
						else
						{
							const auto sourceMemory = std::format("{} PTR {}", sizeName(size), frameOperand(slot->second.offset));
							if (target_ == TargetArch::Masm64 && size == 4)
							{
								text += sourceType.isUnsigned ?
									std::format("mov eax, {}\n", sourceMemory) :
									std::format("movsxd rax, {}\n", sourceMemory);
							}
							else
							{
								text += std::format("mov{} {}, {}\n", sourceType.isUnsigned ? "zx" : "sx",
									wordRegister(target_), sourceMemory);
							}
						}
					}
					else
					{
						text += std::format("mov {}, {}\n", wordRegister(target_), frameOperand(slot->second.offset));
					}
					return true;
				}
				std::int64_t constant{};
				const auto parsed = std::from_chars(value.data(), value.data() + value.size(), constant);
				if (parsed.ec == std::errc{} && parsed.ptr == value.data() + value.size())
				{
					text += std::format("mov {}, {}\n", wordRegister(target_), constant);
					return true;
				}
				error = std::format("unsupported TAC value '{}'", value);
				return false;
			}

			[[nodiscard]] bool storeResult(std::string_view result, std::size_t size,
				const std::unordered_map<std::string, Slot>& temporaries, std::string& text, std::string& error) const
			{
				const auto slot = temporaries.find(std::string(result));
				if (slot == temporaries.end())
				{
					error = std::format("TAC result '{}' has no stack slot", result);
					return false;
				}
				text += std::format("mov {} PTR {}, {}\n", sizeName(std::min(std::max(size, std::size_t{ 1 }), wordSize_)),
					frameOperand(slot->second.offset), lowRegister(std::min(std::max(size, std::size_t{ 1 }), wordSize_)));
				return true;
			}

			[[nodiscard]] bool writeInstruction(const TacModule& module, const TacFunction& function,
				const TacInstruction& instruction, const std::unordered_map<std::string, Slot>& locals,
				const std::unordered_map<std::string, Slot>& compoundLiterals,
				const std::unordered_map<std::string, Slot>& temporaries,
				const std::unordered_map<std::string, TacInstruction::MemberAccess>& bitFieldAddresses,
				std::size_t x87ConversionScratch, std::string& text, std::string& error) const
			{
				const auto valueSize = std::min(std::max(objectSize(instruction.type, wordSize_), std::size_t{ 1 }), wordSize_);
				switch (instruction.opcode)
				{
				case TacOpcode::Constant:
				{
					if (instruction.operation == "string")
					{
						text += target_ == TargetArch::Masm64 ?
							std::format("lea {}, {}\n", wordRegister(target_), instruction.firstOperand) :
							std::format("mov {}, OFFSET {}\n", wordRegister(target_), instruction.firstOperand);
						return storeResult(instruction.result, wordSize_, temporaries, text, error);
					}
					if (instruction.operation == "float-constant")
					{
						const auto size = objectSize(instruction.type, wordSize_);
						const auto slot = temporaries.find(instruction.result);
						if (slot == temporaries.end())
						{
							error = std::format("TAC result '{}' has no stack slot", instruction.result);
							return false;
						}
						if (target_ == TargetArch::Masm64)
						{
							const auto move = size == 4 ? "movss" : "movsd";
						text += std::format("{} xmm0, {} PTR {}\n{} {} PTR {}, xmm0\n", move, sizeName(size),
							floatingConstantLabel(function, instruction.result), move, sizeName(size),
							frameOperand(slot->second.offset));
						return true;
						}
						text += std::format("fld {} PTR {}\nfstp {} PTR {}\n", sizeName(size),
							floatingConstantLabel(function, instruction.result), sizeName(size), frameOperand(slot->second.offset));
						return true;
					}
					std::int64_t constant{};
					const auto parsed = std::from_chars(instruction.firstOperand.data(),
						instruction.firstOperand.data() + instruction.firstOperand.size(), constant);
					if (parsed.ec != std::errc{} || parsed.ptr != instruction.firstOperand.data() + instruction.firstOperand.size())
					{
						if (instruction.type.kind == SemanticTypeKind::Integer && instruction.type.isUnsigned &&
							objectSize(instruction.type, wordSize_) <= 8)
						{
							std::uint64_t unsignedConstant{};
						const auto unsignedParsed = std::from_chars(instruction.firstOperand.data(),
							instruction.firstOperand.data() + instruction.firstOperand.size(), unsignedConstant);
						if (unsignedParsed.ec == std::errc{} &&
							unsignedParsed.ptr == instruction.firstOperand.data() + instruction.firstOperand.size())
						{
							if (target_ == TargetArch::Masm64)
							{
								text += std::format("mov {}, {}\n", wordRegister(target_), unsignedConstant);
								return storeResult(instruction.result, valueSize, temporaries, text, error);
							}
							if (objectSize(instruction.type, wordSize_) > wordSize_)
							{
								const auto slot = temporaries.find(instruction.result);
								if (slot == temporaries.end())
								{
									error = std::format("TAC result '{}' has no stack slot", instruction.result);
									return false;
								}
								for (std::size_t chunkOffset = 0; chunkOffset < 8; chunkOffset += wordSize_)
								{
									const auto chunk = static_cast<std::uint32_t>(unsignedConstant >> (chunkOffset * 8));
									if (target_ == TargetArch::Masm16)
									{
										const auto word = static_cast<std::uint16_t>(chunk);
										text += std::format("mov ax, {}\nmov WORD PTR [{} - {} + {}], ax\n", word,
											basePointer(target_), slot->second.offset, chunkOffset);
									}
									else
									{
										text += std::format("mov eax, {}\nmov DWORD PTR [{} - {} + {}], eax\n", chunk,
											basePointer(target_), slot->second.offset, chunkOffset);
									}
								}
								return true;
								}
							}
						}
						error = std::format("unsupported constant '{}'", instruction.firstOperand);
						return false;
					}
					if (target_ != TargetArch::Masm64 && instruction.type.kind == SemanticTypeKind::Integer &&
						objectSize(instruction.type, wordSize_) > wordSize_ && objectSize(instruction.type, wordSize_) <= 8)
					{
						const auto slot = temporaries.find(instruction.result);
						if (slot == temporaries.end())
						{
							error = std::format("TAC result '{}' has no stack slot", instruction.result);
							return false;
						}
						const auto bits = static_cast<std::uint64_t>(constant);
						for (std::size_t chunkOffset = 0; chunkOffset < 8; chunkOffset += wordSize_)
						{
							const auto chunk = static_cast<std::uint32_t>(bits >> (chunkOffset * 8));
							if (target_ == TargetArch::Masm16)
							{
								const auto word = static_cast<std::uint16_t>(chunk);
								text += std::format("mov ax, {}\nmov WORD PTR [{} - {} + {}], ax\n", word,
									basePointer(target_), slot->second.offset, chunkOffset);
							}
							else
							{
								text += std::format("mov eax, {}\nmov DWORD PTR [{} - {} + {}], eax\n", chunk,
									basePointer(target_), slot->second.offset, chunkOffset);
							}
						}
						return true;
					}
					text += std::format("mov {}, {}\n", wordRegister(target_), constant);
					return storeResult(instruction.result, valueSize, temporaries, text, error);
				}
				case TacOpcode::Address:
				{
					if (instruction.firstOperand.starts_with("compound-literal-"))
					{
						const auto slot = compoundLiterals.find(instruction.firstOperand);
						if (slot == compoundLiterals.end())
						{
							error = "compound literal has no allocated frame slot";
							return false;
						}
						text += std::format("lea {}, {}\n", wordRegister(target_), frameOperand(slot->second.offset));
						return storeResult(instruction.result, wordSize_, temporaries, text, error);
					}
					const auto local = locals.find(instruction.firstOperand);
					const bool isGlobal = std::any_of(module.globals.begin(), module.globals.end(),
						[&instruction](const TacGlobal& global) { return global.name == instruction.firstOperand; });
					if (local != locals.end())
					{
						text += std::format("lea {}, {}\n", wordRegister(target_), frameOperand(local->second.offset));
					}
					else if (isGlobal || instruction.type.kind == SemanticTypeKind::Function)
					{
						const auto symbol = instruction.type.kind == SemanticTypeKind::Function ?
							masmModuleProcedureName(module, instruction.firstOperand) : instruction.firstOperand;
						text += target_ == TargetArch::Masm64 ?
							std::format("lea {}, {}\n", wordRegister(target_), symbol) :
							std::format("mov {}, OFFSET {}\n", wordRegister(target_), symbol);
					}
					else
					{
						error = std::format("unresolved address operand '{}'", instruction.firstOperand);
						return false;
					}
					return storeResult(instruction.result, wordSize_, temporaries, text, error);
				}
				case TacOpcode::Load:
					if (instruction.type.kind == SemanticTypeKind::Floating)
					{
						const auto address = temporaries.find(instruction.firstOperand);
						const auto result = temporaries.find(instruction.result);
						if (address == temporaries.end() || result == temporaries.end())
						{
							error = "floating load address or result has no stack slot";
							return false;
						}
						const auto size = objectSize(instruction.type, wordSize_);
						if (size != 4 && size != 8 &&
							!(target_ != TargetArch::Masm64 && size == 10))
						{
							error = "floating load has an unsupported representation";
							return false;
						}
						if (target_ == TargetArch::Masm64)
						{
							const auto move = size == 4 ? "movss" : "movsd";
							text += std::format("mov r10, {}\n{} xmm0, {} PTR [r10]\n{} {} PTR {}, xmm0\n",
								frameOperand(address->second.offset), move, sizeName(size), move, sizeName(size),
								frameOperand(result->second.offset));
						}
						else
						{
							text += std::format("mov {}, {}\nfld {} PTR [{}]\nfstp {} PTR {}\n",
								addressRegister(target_), frameOperand(address->second.offset), sizeName(size),
								addressRegister(target_), sizeName(size), frameOperand(result->second.offset));
						}
						return true;
					}
					if (target_ == TargetArch::Masm32 && objectSize(instruction.type, wordSize_) == 8)
					{
						if (!loadValue(instruction.firstOperand, instruction.type, temporaries, text, error)) return false;
						text += "mov ecx, eax\nmov eax, DWORD PTR [ecx]\nmov edx, DWORD PTR [ecx + 4]\n";
						return storeWide32Result(instruction.result, temporaries, text, error);
					}
					if (target_ == TargetArch::Masm16 && objectSize(instruction.type, wordSize_) == 8)
					{
						const auto result = temporaries.find(instruction.result);
						if (result == temporaries.end() || !loadValue(instruction.firstOperand, instruction.type, temporaries, text, error))
						{
							if (error.empty()) error = "wide load address or result has no stack slot";
							return false;
						}
						text += "mov bx, ax\n";
						for (std::size_t chunkOffset = 0; chunkOffset < 8; chunkOffset += 2)
						{
							text += std::format("mov ax, WORD PTR [bx + {}]\nmov WORD PTR [{} - {} + {}], ax\n",
								chunkOffset, basePointer(target_), result->second.offset, chunkOffset);
						}
						return true;
					}
					if (const auto bitField = bitFieldAddresses.find(instruction.firstOperand);
						bitField != bitFieldAddresses.end())
					{
						return writeBitFieldLoad(instruction, bitField->second, temporaries, text, error);
					}
					if (const auto compound = compoundLiterals.find(instruction.firstOperand);
						compound != compoundLiterals.end())
					{
						text += std::format("lea {}, {}\n", addressRegister(target_), frameOperand(compound->second.offset));
					}
					else if (!loadValue(instruction.firstOperand, instruction.type, temporaries, text, error)) return false;
					text += std::format("mov {}, {}\n", addressRegister(target_), wordRegister(target_));
					text += std::format("mov {}, {}\n", lowRegister(valueSize),
						memoryOperand(addressRegister(target_), valueSize));
					return storeResult(instruction.result, valueSize, temporaries, text, error);
				case TacOpcode::Store:
					if (instruction.type.kind == SemanticTypeKind::Floating)
					{
						const auto address = temporaries.find(instruction.firstOperand);
						const auto value = temporaries.find(instruction.secondOperand);
						if (address == temporaries.end() || value == temporaries.end())
						{
							error = "floating store address or value has no stack slot";
							return false;
						}
						const auto size = objectSize(instruction.type, wordSize_);
						if (size != 4 && size != 8 && !(target_ != TargetArch::Masm64 && size == 10))
						{
							error = "floating store has an unsupported representation";
							return false;
						}
						if (target_ == TargetArch::Masm64)
						{
							const auto move = size == 4 ? "movss" : "movsd";
							text += std::format("mov r10, {}\n{} xmm0, {} PTR {}\n{} {} PTR [r10], xmm0\n",
								frameOperand(address->second.offset), move, sizeName(size), frameOperand(value->second.offset),
								move, sizeName(size));
						}
						else
						{
							text += std::format("mov {}, {}\nfld {} PTR {}\nfstp {} PTR [{}]\n",
								addressRegister(target_), frameOperand(address->second.offset), sizeName(size),
								frameOperand(value->second.offset), sizeName(size), addressRegister(target_));
						}
						return true;
					}
					if (target_ == TargetArch::Masm16 && objectSize(instruction.type, wordSize_) == 8)
					{
						const auto address = temporaries.find(instruction.firstOperand);
						const auto value = temporaries.find(instruction.secondOperand);
						if (address == temporaries.end() || value == temporaries.end())
						{
							error = "wide store address or value has no stack slot";
							return false;
						}
						text += std::format("mov bx, {}\n", frameOperand(address->second.offset));
						for (std::size_t chunkOffset = 0; chunkOffset < 8; chunkOffset += 2)
						{
							text += std::format("mov ax, WORD PTR [{} - {} + {}]\nmov WORD PTR [bx + {}], ax\n",
								basePointer(target_), value->second.offset, chunkOffset, chunkOffset);
						}
						return true;
					}
					if (target_ == TargetArch::Masm32 && objectSize(instruction.type, wordSize_) == 8)
					{
						if (!loadValue(instruction.firstOperand, instruction.type, temporaries, text, error)) return false;
						text += "push eax\n";
						if (!loadValue(instruction.secondOperand, instruction.type, temporaries, text, error)) return false;
						text += "mov ecx, eax\nmov eax, edx\nmov edx, ecx\npop ecx\n"
							"mov DWORD PTR [ecx], edx\nmov DWORD PTR [ecx + 4], eax\n";
						return true;
					}
					if (const auto bitField = bitFieldAddresses.find(instruction.firstOperand);
						bitField != bitFieldAddresses.end())
					{
						return writeBitFieldStore(instruction, bitField->second, temporaries, text, error);
					}
					if (!loadValue(instruction.firstOperand, instruction.type, temporaries, text, error)) return false;
					text += std::format("mov {}, {}\n", addressRegister(target_), wordRegister(target_));
					if (!loadValue(instruction.secondOperand, instruction.type, temporaries, text, error)) return false;
					text += std::format("mov {}, {}\n", addressRegister(target_),
						addressRegister(target_));
					text += std::format("mov {}, {}\n", memoryOperand(addressRegister(target_), valueSize), lowRegister(valueSize));
					return true;
				case TacOpcode::ZeroInitialize:
				{
					const auto size = objectSize(instruction.type, wordSize_);
					if (size == 0 || size > 65535)
					{
						error = "zero-initialized object has an unsupported size";
						return false;
					}
					if (!loadValue(instruction.firstOperand, instruction.type, temporaries, text, error)) return false;
					text += std::format("mov {}, {}\nmov {}, {}\n", addressRegister(target_), wordRegister(target_),
						countRegister(target_), size);
					const auto loopLabel = std::format("{}_zero_{}", function.name, instruction.location.offset);
					text += std::format("{}:\nmov BYTE PTR [{}], 0\ninc {}\nloop {}\n",
						loopLabel, addressRegister(target_), addressRegister(target_), loopLabel);
					return true;
				}
				case TacOpcode::Unary:
					return writeUnary(instruction, temporaries, x87ConversionScratch, text, error);
				case TacOpcode::Binary:
					return writeBinary(function, instruction, temporaries, text, error);
				case TacOpcode::Call:
					return writeCall(instruction, function, locals, temporaries, text, error);
				case TacOpcode::Label:
					text += std::format("{}:\n", normalizeLabel(instruction.firstOperand, function.name));
					return true;
				case TacOpcode::Jump:
					text += std::format("jmp {}\n", normalizeLabel(instruction.firstOperand, function.name));
					return true;
				case TacOpcode::Branch:
					if (const auto condition = temporaries.find(instruction.firstOperand);
						condition != temporaries.end() && condition->second.type.kind == SemanticTypeKind::Floating)
					{
						const auto size = objectSize(condition->second.type, wordSize_);
						if (size != 4 && size != 8 && !(target_ == TargetArch::Masm16 && size == 10))
						{
							error = "floating branch condition has an unsupported representation";
							return false;
						}
						if (target_ == TargetArch::Masm64)
						{
							const auto compare = size == 4 ? "ucomiss" : "ucomisd";
						const auto zero = size == 4 ? "xorps" : "xorpd";
						text += std::format("{} xmm1, xmm1\n{} xmm0, {} PTR {}\n{} xmm0, xmm1\n",
							zero, size == 4 ? "movss" : "movsd", sizeName(size), frameOperand(condition->second.offset), compare);
						}
						else
						{
							const auto operand = size == 4 ? " DWORD PTR " : size == 8 ? " QWORD PTR " : " TBYTE PTR ";
							text += std::format("fld{}{}\nfldz\nfucompp\nfnstsw ax\nsahf\n", operand,
								frameOperand(condition->second.offset));
						}
						text += std::format("jne {}\njp {}\njmp {}\n",
							normalizeLabel(instruction.secondOperand, function.name),
							normalizeLabel(instruction.secondOperand, function.name),
							normalizeLabel(instruction.operation, function.name));
						return true;
					}
					if (target_ != TargetArch::Masm64)
					{
						const auto condition = temporaries.find(instruction.firstOperand);
						if (condition != temporaries.end() && objectSize(condition->second.type, wordSize_) == 8)
						{
							const auto reg = wordRegister(target_);
						text += std::format("mov {}, {} PTR [{} - {} + 0]\n", reg, sizeName(wordSize_),
								basePointer(target_), condition->second.offset);
							for (std::size_t offset = wordSize_; offset < 8; offset += wordSize_)
							{
								text += std::format("or {}, {} PTR [{} - {} + {}]\n", reg, sizeName(wordSize_),
									basePointer(target_), condition->second.offset, offset);
							}
						}
						else if (!loadValue(instruction.firstOperand, instruction.type, temporaries, text, error))
						{
							return false;
						}
					}
					else if (!loadValue(instruction.firstOperand, instruction.type, temporaries, text, error))
					{
						return false;
					}
					text += std::format("cmp {}, 0\njne {}\njmp {}\n", wordRegister(target_),
						normalizeLabel(instruction.secondOperand, function.name),
						normalizeLabel(instruction.operation, function.name));
					return true;
				case TacOpcode::Return:
					if (!instruction.firstOperand.empty() && objectSize(instruction.type, wordSize_) == 8 &&
						instruction.type.kind != SemanticTypeKind::Floating && target_ != TargetArch::Masm64)
					{
						const auto slot = temporaries.find(instruction.firstOperand);
						if (slot == temporaries.end())
						{
							error = "wide return value has no stack slot";
							return false;
						}
						if (target_ == TargetArch::Masm32)
						{
							text += std::format("mov eax, DWORD PTR {}\nmov edx, DWORD PTR [{} - {} + 4]\n",
								frameOperand(slot->second.offset), basePointer(target_), slot->second.offset);
						}
						else
						{
							constexpr std::string_view registers[]{ "ax", "bx", "cx", "dx" };
							for (std::size_t chunk = 0; chunk < 4; ++chunk)
							{
								text += std::format("mov {}, WORD PTR [{} - {} + {}]\n", registers[chunk],
									basePointer(target_), slot->second.offset, chunk * 2);
							}
						}
					}
					else if (!instruction.firstOperand.empty() && instruction.type.kind == SemanticTypeKind::Floating)
					{
						const auto slot = temporaries.find(instruction.firstOperand);
						if (slot == temporaries.end())
						{
							error = std::format("floating TAC value '{}' has no stack slot", instruction.firstOperand);
							return false;
						}
						const auto size = objectSize(instruction.type, wordSize_);
						if (target_ == TargetArch::Masm64)
						{
							text += std::format("{} xmm0, {} PTR {}\n", size == 4 ? "movss" : "movsd",
								sizeName(size), frameOperand(slot->second.offset));
						}
						else
						{
							text += std::format("fld {} PTR {}\n", sizeName(size), frameOperand(slot->second.offset));
						}
					}
					else if (!instruction.firstOperand.empty() &&
						!loadValue(instruction.firstOperand, instruction.type, temporaries, text, error)) return false;
					text += std::format("jmp {}_exit\n", function.name);
					return true;
				}
				error = "unrecognized TAC opcode";
				return false;
			}

			[[nodiscard]] std::string_view bitFieldScratch() const
			{
				if (target_ == TargetArch::Masm16) return "dx";
				if (target_ == TargetArch::Masm32) return "ecx";
				return "r11";
			}

			[[nodiscard]] bool writeBitFieldLoad(const TacInstruction& instruction,
				const TacInstruction::MemberAccess& access,
				const std::unordered_map<std::string, Slot>& temporaries, std::string& text, std::string& error) const
			{
				const auto size = access.storageSize;
				const auto bits = size * 8;
				if (size == 0 || size > wordSize_ || access.bitWidth == 0 || access.bitWidth > bits ||
					access.bitOffset > bits - access.bitWidth)
				{
					error = "bit-field width exceeds the target storage unit";
					return false;
				}
				if (!loadValue(instruction.firstOperand, instruction.type, temporaries, text, error)) return false;
				text += std::format("mov {}, {}\n", addressRegister(target_), wordRegister(target_));
				if (size == wordSize_ || target_ == TargetArch::Masm16 && size == 2)
				{
					text += std::format("mov {}, {}\n", wordRegister(target_), memoryOperand(addressRegister(target_), size));
				}
				else
				{
					text += std::format("movzx {}, {}\n", wordRegister(target_), memoryOperand(addressRegister(target_), size));
				}
				if (access.bitOffset != 0) text += std::format("shr {}, {}\n", wordRegister(target_), access.bitOffset);
				if (access.bitWidth < bits)
				{
					const auto mask = (std::uint64_t{ 1 } << access.bitWidth) - 1;
					text += std::format("mov {}, {}\nand {}, {}\n", bitFieldScratch(), mask,
						wordRegister(target_), bitFieldScratch());
					if (!instruction.type.isUnsigned)
					{
						const auto signShift = bits - access.bitWidth;
						text += std::format("shl {}, {}\nsar {}, {}\n", wordRegister(target_), signShift,
							wordRegister(target_), signShift);
					}
				}
				return storeResult(instruction.result, objectSize(instruction.type, wordSize_), temporaries, text, error);
			}

			[[nodiscard]] bool writeBitFieldStore(const TacInstruction& instruction,
				const TacInstruction::MemberAccess& access,
				const std::unordered_map<std::string, Slot>& temporaries, std::string& text, std::string& error) const
			{
				const auto size = access.storageSize;
				const auto bits = size * 8;
				if (size == 0 || size > wordSize_ || access.bitWidth == 0 || access.bitWidth > bits ||
					access.bitOffset > bits - access.bitWidth)
				{
					error = "bit-field width exceeds the target storage unit";
					return false;
				}
				if (!loadValue(instruction.firstOperand, instruction.type, temporaries, text, error)) return false;
				text += std::format("mov {}, {}\npush {}\n", addressRegister(target_), wordRegister(target_),
					addressRegister(target_));
				if (size == wordSize_ || (target_ == TargetArch::Masm16 && size == 2))
				{
					text += std::format("mov {}, {}\n", wordRegister(target_), memoryOperand(addressRegister(target_), size));
				}
				else
				{
					text += std::format("movzx {}, {}\n", wordRegister(target_), memoryOperand(addressRegister(target_), size));
				}
				const auto fieldMask = access.bitWidth == bits ? std::numeric_limits<std::uint64_t>::max() :
					(std::uint64_t{ 1 } << access.bitWidth) - 1;
				const auto unitMask = bits == 64 ? std::numeric_limits<std::uint64_t>::max() :
					(std::uint64_t{ 1 } << bits) - 1;
				const auto clearMask = unitMask & ~(fieldMask << access.bitOffset);
				if (clearMask != unitMask)
				{
					if (clearMask == 0)
					{
						text += std::format("xor {}, {}\n", wordRegister(target_), wordRegister(target_));
					}
					else
					{
						text += std::format("mov {}, {}\nand {}, {}\n", bitFieldScratch(), clearMask,
							wordRegister(target_), bitFieldScratch());
					}
				}
				text += std::format("push {}\n", wordRegister(target_));
				if (!loadValue(instruction.secondOperand, instruction.type, temporaries, text, error)) return false;
				if (fieldMask != unitMask)
				{
					text += std::format("mov {}, {}\nand {}, {}\n", bitFieldScratch(), fieldMask,
						wordRegister(target_), bitFieldScratch());
				}
				if (access.bitOffset != 0) text += std::format("shl {}, {}\n", wordRegister(target_), access.bitOffset);
				text += std::format("pop {}\nor {}, {}\npop {}\nmov {}, {}\n", bitFieldScratch(),
					wordRegister(target_), bitFieldScratch(), addressRegister(target_),
					memoryOperand(addressRegister(target_), size), lowRegister(size));
				return true;
			}

			[[nodiscard]] bool writeUnary(const TacInstruction& instruction,
				const std::unordered_map<std::string, Slot>& temporaries, std::size_t x87ConversionScratch,
				std::string& text, std::string& error) const
			{
				if (instruction.type.kind == SemanticTypeKind::Boolean &&
					instruction.operation == std::to_string(static_cast<int>(TokenKind::Bang)))
				{
					const auto source = temporaries.find(instruction.firstOperand);
					if (source != temporaries.end() && source->second.type.kind == SemanticTypeKind::Floating)
					{
						const auto size = objectSize(source->second.type, wordSize_);
						const auto destination = temporaries.find(instruction.result);
						if (destination == temporaries.end() ||
							(size != 4 && size != 8 && !(target_ == TargetArch::Masm16 && size == 10)))
						{
							error = "floating logical-not source or destination has an unsupported representation";
							return false;
						}
						if (target_ == TargetArch::Masm64)
						{
							const auto move = size == 4 ? "movss" : "movsd";
						const auto compare = size == 4 ? "ucomiss" : "ucomisd";
						text += std::format("{} xmm0, {} PTR {}\nxorps xmm1, xmm1\n{} xmm0, xmm1\n",
								move, sizeName(size), frameOperand(source->second.offset), compare);
						}
						else
						{
							const auto operand = size == 4 ? " DWORD PTR " : size == 8 ? " QWORD PTR " : " TBYTE PTR ";
							text += std::format("fld{}{}\nfldz\nfucompp\nfnstsw ax\nsahf\n", operand,
								frameOperand(source->second.offset));
						}
						text += std::format("setz al\nsetnp dl\nand al, dl\nmovzx {}, al\n", wordRegister(target_));
						return storeResult(instruction.result, 1, temporaries, text, error);
					}
				}
				if (instruction.type.kind == SemanticTypeKind::Floating && instruction.operation != "cast")
				{
					int operation{};
					const auto parsed = std::from_chars(instruction.operation.data(),
						instruction.operation.data() + instruction.operation.size(), operation);
					const auto source = temporaries.find(instruction.firstOperand);
					const auto destination = temporaries.find(instruction.result);
					if (parsed.ec != std::errc{} || source == temporaries.end() || destination == temporaries.end())
					{
						error = "floating unary source or destination has no stack slot";
						return false;
					}
					const auto token = static_cast<TokenKind>(operation);
					const auto size = objectSize(instruction.type, wordSize_);
					if ((token != TokenKind::Plus && token != TokenKind::Minus) ||
						(source->second.type.scalar != instruction.type.scalar) ||
						(size != 4 && size != 8 && !(target_ == TargetArch::Masm16 && size == 10)))
					{
						error = "floating unary operation requires matching supported floating types";
						return false;
					}
					if (target_ == TargetArch::Masm64)
					{
						const auto move = size == 4 ? "movss" : "movsd";
						text += std::format("{} xmm0, {} PTR {}\n", move, sizeName(size), frameOperand(source->second.offset));
						if (token == TokenKind::Minus)
						{
							if (size == 4)
							{
								text += "mov r10d, 80000000h\nmovd xmm1, r10d\nxorps xmm0, xmm1\n";
							}
							else
							{
								text += "mov r10, 8000000000000000h\nmovq xmm1, r10\nxorpd xmm0, xmm1\n";
							}
						}
						text += std::format("{} {} PTR {}, xmm0\n", move, sizeName(size), frameOperand(destination->second.offset));
						return true;
					}
					if (token == TokenKind::Plus)
					{
						text += std::format("fld{}{}\nfstp{}{}\n", size == 4 ? " DWORD PTR " :
							size == 8 ? " QWORD PTR " : " TBYTE PTR ", frameOperand(source->second.offset),
							size == 4 ? " DWORD PTR " : size == 8 ? " QWORD PTR " : " TBYTE PTR ",
							frameOperand(destination->second.offset));
					}
					else
					{
						text += std::format("fld{}{}\nfchs\nfstp{}{}\n", size == 4 ? " DWORD PTR " :
							size == 8 ? " QWORD PTR " : " TBYTE PTR ", frameOperand(source->second.offset),
							size == 4 ? " DWORD PTR " : size == 8 ? " QWORD PTR " : " TBYTE PTR ",
							frameOperand(destination->second.offset));
					}
					return true;
				}
				if (target_ != TargetArch::Masm64 && instruction.type.kind == SemanticTypeKind::Boolean &&
					instruction.operation == std::to_string(static_cast<int>(TokenKind::Bang)))
				{
					const auto source = temporaries.find(instruction.firstOperand);
					if (source != temporaries.end() && objectSize(source->second.type, wordSize_) == 8)
					{
						const auto destination = temporaries.find(instruction.result);
						if (destination == temporaries.end())
						{
							error = "wide logical-not destination has no stack slot";
							return false;
						}
						const auto reg = wordRegister(target_);
						text += std::format("mov {}, {} PTR [{} - {} + 0]\n", reg, sizeName(wordSize_),
							basePointer(target_), source->second.offset);
						for (std::size_t offset = wordSize_; offset < 8; offset += wordSize_)
						{
							text += std::format("or {}, {} PTR [{} - {} + {}]\n", reg, sizeName(wordSize_),
								basePointer(target_), source->second.offset, offset);
						}
						text += std::format("cmp {}, 0\nsetz al\nmovzx {}, al\n", reg, reg);
						return storeResult(instruction.result, objectSize(instruction.type, wordSize_),
							temporaries, text, error);
					}
				}
				if (target_ != TargetArch::Masm64 && instruction.type.kind == SemanticTypeKind::Integer &&
					objectSize(instruction.type, wordSize_) == 8 && instruction.operation != "cast" &&
					instruction.operation != "booleanize")
				{
					int operation{};
					const auto parsed = std::from_chars(instruction.operation.data(),
						instruction.operation.data() + instruction.operation.size(), operation);
					if (parsed.ec == std::errc{})
					{
						const auto token = static_cast<TokenKind>(operation);
						if (token == TokenKind::Plus || token == TokenKind::Minus || token == TokenKind::Tilde)
						{
							const auto source = temporaries.find(instruction.firstOperand);
						const auto destination = temporaries.find(instruction.result);
						if (source == temporaries.end() || destination == temporaries.end())
						{
							error = "wide unary source or destination has no stack slot";
							return false;
						}
						const auto chunkCount = 8 / wordSize_;
						for (std::size_t chunk = 0; chunk < chunkCount; ++chunk)
						{
							const auto offset = chunk * wordSize_;
						const auto reg = target_ == TargetArch::Masm16 ? "ax" : chunk == 0 ? "eax" : "edx";
							text += std::format("mov {}, {} PTR [{} - {} + {}]\n", reg, sizeName(wordSize_),
							basePointer(target_), source->second.offset, offset);
							if (token == TokenKind::Tilde || token == TokenKind::Minus) text += std::format("not {}\n", reg);
							text += std::format("mov {} PTR [{} - {} + {}], {}\n", sizeName(wordSize_),
								basePointer(target_), destination->second.offset, offset, reg);
						}
						if (token == TokenKind::Minus)
						{
							text += std::format("add {} PTR [{} - {} + 0], 1\n", sizeName(wordSize_),
								basePointer(target_), destination->second.offset);
							for (std::size_t chunk = 1; chunk < chunkCount; ++chunk)
							{
								const auto offset = chunk * wordSize_;
								text += std::format("adc {} PTR [{} - {} + {}], 0\n", sizeName(wordSize_),
									basePointer(target_), destination->second.offset, offset);
							}
						}
						return true;
						}
					}
				}
				if (instruction.operation == "cast")
				{
					const auto source = temporaries.find(instruction.firstOperand);
					const auto destination = temporaries.find(instruction.result);
					const bool sourceFloating = source != temporaries.end() &&
						source->second.type.kind == SemanticTypeKind::Floating;
					const bool destinationFloating = instruction.type.kind == SemanticTypeKind::Floating;
					if ((sourceFloating && instruction.type.kind != SemanticTypeKind::Boolean) || destinationFloating)
					{
						if (source == temporaries.end() || destination == temporaries.end())
						{
							error = "cast source or destination has no stack slot";
							return false;
						}
						if (sourceFloating && destinationFloating)
						{
							if (!source->second.type.scalar.has_value() || !instruction.type.scalar.has_value() ||
								(source->second.type.scalar != ScalarType::Float && source->second.type.scalar != ScalarType::Double &&
									source->second.type.scalar != ScalarType::LongDouble) ||
								(instruction.type.scalar != ScalarType::Float && instruction.type.scalar != ScalarType::Double &&
									instruction.type.scalar != ScalarType::LongDouble))
							{
								error = "floating precision conversion requires float or double";
								return false;
							}
							const auto sourceSize = objectSize(source->second.type, wordSize_);
							const auto destinationSize = objectSize(instruction.type, wordSize_);
								if ((sourceSize != 4 && sourceSize != 8 && !(target_ != TargetArch::Masm64 && sourceSize == 10)) ||
								(destinationSize != 4 && destinationSize != 8 &&
									!(target_ != TargetArch::Masm64 && destinationSize == 10)))
							{
								error = "floating precision conversion requires float or double";
								return false;
							}
							if (sourceSize == destinationSize)
							{
								if (target_ == TargetArch::Masm64)
								{
									const auto move = sourceSize == 4 ? "movss" : "movsd";
									text += std::format("{} xmm0, {} PTR {}\n{} {} PTR {}, xmm0\n", move,
										sizeName(sourceSize), frameOperand(source->second.offset), move,
										sizeName(destinationSize), frameOperand(destination->second.offset));
								}
								else
								{
									text += std::format("fld {} PTR {}\nfstp {} PTR {}\n", sizeName(sourceSize),
										frameOperand(source->second.offset), sizeName(destinationSize),
										frameOperand(destination->second.offset));
								}
								return true;
							}
							if (target_ == TargetArch::Masm64 && sourceSize != 10 && destinationSize != 10)
							{
								const auto conversion = sourceSize == 4 ? "cvtss2sd" : "cvtsd2ss";
								const auto move = destinationSize == 4 ? "movss" : "movsd";
								text += std::format("{} xmm0, {} PTR {}\n{} {} PTR {}, xmm0\n", conversion,
									sizeName(sourceSize), frameOperand(source->second.offset), move,
									sizeName(destinationSize), frameOperand(destination->second.offset));
							}
							else
							{
								text += std::format("fld {} PTR {}\nfstp {} PTR {}\n", sizeName(sourceSize),
									frameOperand(source->second.offset), sizeName(destinationSize),
									frameOperand(destination->second.offset));
							}
							return true;
						}
						const bool integerToFloating = !sourceFloating && destinationFloating &&
							source->second.type.kind == SemanticTypeKind::Integer &&
							source->second.type.scalar.has_value();
						const bool floatingToInteger = sourceFloating && !destinationFloating &&
							instruction.type.kind == SemanticTypeKind::Integer && instruction.type.scalar.has_value();
					if ((!integerToFloating && !floatingToInteger) ||
						(sourceFloating && (!source->second.type.scalar.has_value() ||
							(*source->second.type.scalar != ScalarType::Float && *source->second.type.scalar != ScalarType::Double &&
								*source->second.type.scalar != ScalarType::LongDouble))) ||
						(destinationFloating && (!instruction.type.scalar.has_value() ||
							(*instruction.type.scalar != ScalarType::Float && *instruction.type.scalar != ScalarType::Double &&
								*instruction.type.scalar != ScalarType::LongDouble))) ||
						(target_ == TargetArch::Masm64 &&
							((sourceFloating && objectSize(source->second.type, wordSize_) == 10) ||
								(destinationFloating && objectSize(instruction.type, wordSize_) == 10))))
					{
						error = "numeric cast has an unsupported integer or floating representation";
						return false;
					}
					const auto integerType = integerToFloating ? source->second.type : instruction.type;
					const auto integerSize = objectSize(integerType, wordSize_);
					if (integerSize == 0 || integerSize > 8)
					{
						error = "integer/floating conversion requires a 16-, 32-, or 64-bit integer";
						return false;
					}
					if (integerToFloating)
					{
						const auto floatSize = objectSize(instruction.type, wordSize_);
						if (floatSize != 4 && floatSize != 8 && !(target_ != TargetArch::Masm64 && floatSize == 10))
						{
							error = "integer conversion destination must be float or double";
							return false;
						}
						if (!loadValue(instruction.firstOperand, integerType, temporaries, text, error)) return false;
						if (target_ == TargetArch::Masm64)
						{
							const auto conversion = floatSize == 4 ? "cvtsi2ss" : "cvtsi2sd";
							const auto move = floatSize == 4 ? "movss" : "movsd";
							text += std::format("{} xmm0, rax\n{} {} PTR {}, xmm0\n", conversion, move,
								sizeName(floatSize), frameOperand(destination->second.offset));
						}
						else
						{
							const auto integerSlot = temporaries.find(instruction.firstOperand);
							if (integerSlot == temporaries.end())
							{
								error = "integer conversion source has no stack slot";
								return false;
							}
							text += std::format("fild {} PTR {}\n", sizeName(integerSize),
								frameOperand(integerSlot->second.offset));
							if (integerType.isUnsigned)
							{
								const auto bits = integerSize * 8;
								const auto signOffset = integerSlot->second.offset + integerSize - wordSize_;
								const auto label = std::format("{}_u{}_positive", destination->first, bits);
								text += std::format("test {} PTR [{} - {}], {}\njnz {}\nfadd REAL10 PTR __jwcc2_u{}_bias\n{}:\n",
									sizeName(wordSize_), basePointer(target_), signOffset,
									wordSize_ == 2 ? "8000h" : "80000000h", label, bits, label);
							}
							text += std::format("fstp {} PTR {}\n", sizeName(floatSize),
								frameOperand(destination->second.offset));
						}
						return true;
					}
					const auto floatSize = objectSize(source->second.type, wordSize_);
					if (floatSize != 4 && floatSize != 8 && !(target_ != TargetArch::Masm64 && floatSize == 10))
					{
						error = "floating conversion source must be float or double";
						return false;
					}
								if (target_ == TargetArch::Masm64)
					{
								if (instruction.type.isUnsigned && integerSize == 8)
						{
									const auto label = std::format("{}_u64_float", destination->first);
									const auto floatMove = floatSize == 4 ? "movss" : "movsd";
									const auto conversion = floatSize == 4 ? "cvttss2si" : "cvttsd2si";
									const auto biasLabel = std::format("{}_u64_bias", destination->first);
									text += std::format("{} xmm0, {} PTR {}\nmov r10, 43e0000000000000h\nmovq xmm1, r10\n"
										"ucomisd xmm0, xmm1\njae {}\n{} rax, xmm0\njmp {}_done\n{}:\nsub{} xmm0, xmm1\n{} rax, xmm0\n"
										"bts rax, 63\n{}_done:\n",
										floatMove, sizeName(floatSize), frameOperand(source->second.offset), label,
										conversion, label, label, floatSize == 4 ? "ss" : "sd", conversion, label);
									static_cast<void>(biasLabel);
									return storeResult(instruction.result, integerSize, temporaries, text, error);
						}
						const auto floatMove = floatSize == 4 ? "movss" : "movsd";
						const auto conversion = floatSize == 4 ? "cvttss2si" : "cvttsd2si";
								const auto integerRegister = instruction.type.isUnsigned ? "rax" : integerSize == 8 ? "rax" : "eax";
						text += std::format("{} xmm0, {} PTR {}\n{} {}, xmm0\n", floatMove,
							sizeName(floatSize), frameOperand(source->second.offset), conversion, integerRegister);
						return storeResult(instruction.result, objectSize(instruction.type, wordSize_), temporaries, text, error);
					}
					const auto spillSize = integerSize;
					if (x87ConversionScratch == 0)
					{
						error = "x87 float-to-integer conversion scratch storage is missing";
						return false;
					}
					if (instruction.type.isUnsigned)
					{
						if (integerSize != 1 && integerSize != 2 && integerSize != 4 && integerSize != 8)
						{
							error = "unsigned floating-to-integer conversion requires an integer up to 64 bits";
							return false;
						}
						const auto bits = integerSize * 8;
						const auto biasLabel = std::format("__jwcc2_u{}_half", bits);
						const auto lowLabel = std::format("{}_u{}_float_low", destination->first, bits);
						const auto doneLabel = std::format("{}_u{}_float_done", destination->first, bits);
						const auto scratchOperand = frameOperand(x87ConversionScratch + 4);
						const auto integerOperand = integerSize == 1 ? "WORD" : sizeName(integerSize);
						text += std::format("fldcw {}\nfld REAL10 PTR {}\nfld {} PTR {}\nfcompp\nfnstsw ax\nsahf\n"
							"jb {}\nfld {} PTR {}\nfsub REAL10 PTR {}\nfistp {} PTR {}\n",
							frameOperand(x87ConversionScratch + 2), biasLabel, sizeName(floatSize),
							frameOperand(source->second.offset), lowLabel, sizeName(floatSize),
							frameOperand(source->second.offset), biasLabel, integerOperand, scratchOperand);
						const auto highChunkSize = integerSize < wordSize_ ? integerSize : wordSize_;
						const auto highChunkOffset = integerSize - highChunkSize;
						const auto highBit = integerSize < wordSize_ ? 1U << (bits - 1) :
							wordSize_ == 2 ? 0x8000U : 0x80000000U;
						text += std::format("or {} PTR [{} - {} + {}], {}\njmp {}\n{}:\nfld {} PTR {}\nfistp {} PTR {}\n{}:\nfldcw {}\n",
							sizeName(highChunkSize), basePointer(target_),
							x87ConversionScratch + 4, highChunkOffset, highBit, doneLabel, lowLabel,
							sizeName(floatSize), frameOperand(source->second.offset), integerOperand, scratchOperand,
							doneLabel, frameOperand(x87ConversionScratch));
						for (std::size_t chunkOffset = 0; chunkOffset < integerSize; chunkOffset += wordSize_)
						{
							const auto chunkSize = std::min(wordSize_, integerSize - chunkOffset);
							text += std::format("mov {}, {} PTR [{} - {} + {}]\nmov {} PTR [{} - {} + {}], {}\n",
								lowRegister(chunkSize), sizeName(chunkSize), basePointer(target_),
								x87ConversionScratch + 4, chunkOffset, sizeName(chunkSize), basePointer(target_),
								destination->second.offset, chunkOffset, lowRegister(chunkSize));
						}
						return true;
					}
					text += std::format("fldcw {}\nfld {} PTR {}\nfistp {} PTR {}\nfldcw {}\n",
						frameOperand(x87ConversionScratch + 2), sizeName(floatSize), frameOperand(source->second.offset),
						sizeName(spillSize), frameOperand(destination->second.offset), frameOperand(x87ConversionScratch));
					return true;
					}
				}
				if (!loadValue(instruction.firstOperand, instruction.type, temporaries, text, error)) return false;
				if (instruction.operation == "booleanize" ||
					(instruction.operation == "cast" && instruction.type.kind == SemanticTypeKind::Boolean))
				{
					text += std::format("cmp {}, 0\nsetne al\nmovzx {}, al\n", wordRegister(target_), wordRegister(target_));
				}
				else if (instruction.operation == "cast" || instruction.operation == "default-argument-promotion")
				{
				}
				else
				{
					int operation{};
					const auto parsed = std::from_chars(instruction.operation.data(),
						instruction.operation.data() + instruction.operation.size(), operation);
					if (parsed.ec != std::errc{})
					{
						error = std::format("unsupported unary operation '{}'", instruction.operation);
						return false;
					}
					switch (static_cast<TokenKind>(operation))
					{
					case TokenKind::Plus: break;
					case TokenKind::Minus: text += std::format("neg {}\n", wordRegister(target_)); break;
					case TokenKind::Tilde: text += std::format("not {}\n", wordRegister(target_)); break;
					case TokenKind::Bang:
						text += std::format("cmp {}, 0\nsetz al\nmovzx {}, al\n", wordRegister(target_), wordRegister(target_));
						break;
					default:
						error = std::format("unsupported unary operator '{}'", instruction.operation);
						return false;
					}
				}
				return storeResult(instruction.result, objectSize(instruction.type, wordSize_), temporaries, text, error);
			}

			[[nodiscard]] bool writeBinary(const TacFunction& function, const TacInstruction& instruction,
				const std::unordered_map<std::string, Slot>& temporaries, std::string& text, std::string& error) const
			{
				const auto leftValue = temporaries.find(instruction.firstOperand);
				const auto rightValue = temporaries.find(instruction.secondOperand);
				const bool hasFloatingOperand =
					(leftValue != temporaries.end() && leftValue->second.type.kind == SemanticTypeKind::Floating) ||
					(rightValue != temporaries.end() && rightValue->second.type.kind == SemanticTypeKind::Floating);
				if (hasFloatingOperand && instruction.type.kind == SemanticTypeKind::Boolean)
				{
					if (leftValue == temporaries.end() || rightValue == temporaries.end() ||
						leftValue->second.type.kind != SemanticTypeKind::Floating ||
						rightValue->second.type.kind != SemanticTypeKind::Floating ||
						leftValue->second.type.scalar != rightValue->second.type.scalar)
					{
						error = "mixed or non-floating comparison operands are not supported with floating-point values";
						return false;
					}
					int comparison{};
					const auto parsed = std::from_chars(instruction.operation.data(),
						instruction.operation.data() + instruction.operation.size(), comparison);
					if (parsed.ec != std::errc{})
					{
						error = std::format("unsupported floating-point comparison '{}'", instruction.operation);
						return false;
					}
					const auto token = static_cast<TokenKind>(comparison);
					if (token != TokenKind::EqualEqual && token != TokenKind::NotEqual && token != TokenKind::Less &&
						token != TokenKind::LessEqual && token != TokenKind::Greater && token != TokenKind::GreaterEqual)
					{
						error = std::format("unsupported floating-point comparison '{}'", instruction.operation);
						return false;
					}
					const auto size = objectSize(leftValue->second.type, wordSize_);
					if (size != 4 && size != 8 && !(target_ == TargetArch::Masm16 && size == 10))
					{
						error = "floating-point comparison requires a supported target representation";
						return false;
					}
					const auto result = temporaries.find(instruction.result);
					if (result == temporaries.end() || instruction.type.kind != SemanticTypeKind::Boolean)
					{
						error = "floating-point comparison result must be a Boolean temporary";
						return false;
					}
					if (target_ == TargetArch::Masm64)
					{
						const auto suffix = size == 4 ? "ss" : "sd";
						text += std::format("mov{} xmm0, {} PTR {}\nucomi{} xmm0, {} PTR {}\n",
							suffix, sizeName(size), frameOperand(leftValue->second.offset), suffix,
							sizeName(size), frameOperand(rightValue->second.offset));
					}
					else
					{
						const auto operandSize = size == 4 ? " DWORD PTR " : size == 8 ? " QWORD PTR " : " TBYTE PTR ";
						text += std::format("fld{}{}\nfld{}{}\nfucompp\nfnstsw ax\nsahf\n",
							operandSize, frameOperand(rightValue->second.offset), operandSize,
							frameOperand(leftValue->second.offset));
					}
					const auto condition = token == TokenKind::EqualEqual ? "e" : token == TokenKind::NotEqual ? "ne" :
						token == TokenKind::Less ? "b" : token == TokenKind::LessEqual ? "be" :
						token == TokenKind::Greater ? "a" : "ae";
					text += std::format("set{} al\n", condition);
					if (token == TokenKind::NotEqual)
					{
						text += "setp dl\nor al, dl\n";
					}
					else
					{
						text += "setnp dl\nand al, dl\n";
					}
					text += std::format("movzx {}, al\n", wordRegister(target_));
					return storeResult(instruction.result, 1, temporaries, text, error);
				}
				if (target_ == TargetArch::Masm16 && instruction.type.kind == SemanticTypeKind::Boolean &&
					leftValue != temporaries.end() && rightValue != temporaries.end() &&
					objectSize(leftValue->second.type, wordSize_) == 8 &&
					objectSize(rightValue->second.type, wordSize_) == 8)
				{
					int comparison{};
					const auto parsed = std::from_chars(instruction.operation.data(),
						instruction.operation.data() + instruction.operation.size(), comparison);
					if (parsed.ec != std::errc{})
					{
						error = std::format("unsupported wide comparison '{}'", instruction.operation);
						return false;
					}
					const auto token = static_cast<TokenKind>(comparison);
					if (token != TokenKind::EqualEqual && token != TokenKind::NotEqual && token != TokenKind::Less &&
						token != TokenKind::LessEqual && token != TokenKind::Greater && token != TokenKind::GreaterEqual)
					{
						error = std::format("unsupported wide comparison '{}'", instruction.operation);
						return false;
					}
					const auto result = temporaries.find(instruction.result);
					if (result == temporaries.end())
					{
						error = "wide comparison result has no stack slot";
						return false;
					}
					const auto labelBase = std::format("{}_widecmp_{}", function.name, instruction.result.substr(2));
					const auto trueLabel = labelBase + "_true";
					const auto falseLabel = labelBase + "_cmp_false";
					const auto doneLabel = labelBase + "_cmp_done";
					const auto relationLess = token == TokenKind::Less || token == TokenKind::LessEqual;
					for (std::size_t chunkIndex = 0; chunkIndex < 4; ++chunkIndex)
					{
						const auto chunkOffset = 6 - chunkIndex * 2;
						text += std::format("mov ax, WORD PTR [{} - {} + {}]\ncmp ax, WORD PTR [{} - {} + {}]\n",
							basePointer(target_), leftValue->second.offset, chunkOffset,
							basePointer(target_), rightValue->second.offset, chunkOffset);
						if (token == TokenKind::EqualEqual || token == TokenKind::NotEqual)
						{
							text += std::format("jne {}\n", token == TokenKind::NotEqual ? trueLabel : falseLabel);
							continue;
						}
						const auto signedTopChunk = chunkIndex == 0 && !instruction.comparisonIsUnsigned;
						const auto lessCondition = signedTopChunk ? "l" : "b";
						const auto greaterCondition = signedTopChunk ? "g" : "a";
						text += std::format("j{} {}\nj{} {}\n", lessCondition,
							relationLess ? trueLabel : falseLabel, greaterCondition,
							relationLess ? falseLabel : trueLabel);
					}
					if (token == TokenKind::EqualEqual || token == TokenKind::LessEqual || token == TokenKind::GreaterEqual)
					{
						text += std::format("jmp {}\n", trueLabel);
					}
					else
					{
						text += std::format("jmp {}\n", falseLabel);
					}
					text += std::format("{}:\nmov ax, 1\njmp {}\n{}:\nmov ax, 0\n{}:\n",
						trueLabel, doneLabel, falseLabel, doneLabel);
					return storeResult(instruction.result, 1, temporaries, text, error);
				}
				if (target_ == TargetArch::Masm32 && instruction.type.kind == SemanticTypeKind::Boolean &&
					leftValue != temporaries.end() && rightValue != temporaries.end() &&
					objectSize(leftValue->second.type, wordSize_) == 8 &&
					objectSize(rightValue->second.type, wordSize_) == 8)
				{
					int comparison{};
					const auto parsed = std::from_chars(instruction.operation.data(),
						instruction.operation.data() + instruction.operation.size(), comparison);
					if (parsed.ec != std::errc{})
					{
						error = std::format("unsupported wide comparison '{}'", instruction.operation);
						return false;
					}
					const auto token = static_cast<TokenKind>(comparison);
					if (token != TokenKind::EqualEqual && token != TokenKind::NotEqual && token != TokenKind::Less &&
						token != TokenKind::LessEqual && token != TokenKind::Greater && token != TokenKind::GreaterEqual)
					{
						error = std::format("unsupported wide comparison '{}'", instruction.operation);
						return false;
					}
					const auto result = temporaries.find(instruction.result);
					if (result == temporaries.end())
					{
						error = "wide comparison result has no stack slot";
						return false;
					}
					const auto labelBase = std::format("{}_widecmp_{}", function.name, instruction.result.substr(2));
					const auto trueLabel = labelBase + "_true";
					const auto falseLabel = labelBase + "_cmp_false";
					const auto doneLabel = labelBase + "_cmp_done";
					const auto relationLess = token == TokenKind::Less || token == TokenKind::LessEqual;
				for (const std::size_t chunkOffset : { std::size_t{ 4 }, std::size_t{ 0 } })
					{
						text += std::format("mov eax, DWORD PTR [{} - {} + {}]\ncmp eax, DWORD PTR [{} - {} + {}]\n",
							basePointer(target_), leftValue->second.offset, chunkOffset,
							basePointer(target_), rightValue->second.offset, chunkOffset);
						if (token == TokenKind::EqualEqual || token == TokenKind::NotEqual)
						{
							text += std::format("jne {}\n", token == TokenKind::NotEqual ? trueLabel : falseLabel);
							continue;
						}
						const bool signedHighChunk = chunkOffset == 4 && !instruction.comparisonIsUnsigned;
						const auto lessCondition = signedHighChunk ? "l" : "b";
						const auto greaterCondition = signedHighChunk ? "g" : "a";
						text += std::format("j{} {}\nj{} {}\n", lessCondition,
							relationLess ? trueLabel : falseLabel, greaterCondition,
							relationLess ? falseLabel : trueLabel);
					}
					if (token == TokenKind::EqualEqual || token == TokenKind::LessEqual || token == TokenKind::GreaterEqual)
					{
						text += std::format("jmp {}\n", trueLabel);
					}
					else
					{
						text += std::format("jmp {}\n", falseLabel);
					}
					text += std::format("{}:\nmov eax, 1\njmp {}\n{}:\nmov eax, 0\n{}:\n",
						trueLabel, doneLabel, falseLabel, doneLabel);
					return storeResult(instruction.result, 1, temporaries, text, error);
				}
				if (instruction.type.kind == SemanticTypeKind::Floating)
				{
					const auto left = temporaries.find(instruction.firstOperand);
					const auto right = temporaries.find(instruction.secondOperand);
					const auto result = temporaries.find(instruction.result);
					if (left == temporaries.end() || right == temporaries.end() || result == temporaries.end())
					{
						error = "floating-point binary operand or result has no stack slot";
						return false;
					}
					if (left->second.type.scalar != instruction.type.scalar ||
						right->second.type.scalar != instruction.type.scalar)
					{
						error = "mixed-precision floating-point arithmetic is not yet supported";
						return false;
					}
					int operation{};
					const auto parsed = std::from_chars(instruction.operation.data(),
						instruction.operation.data() + instruction.operation.size(), operation);
					if (parsed.ec != std::errc{})
					{
						error = std::format("unsupported floating-point binary operation '{}'", instruction.operation);
						return false;
					}
					const auto token = static_cast<TokenKind>(operation);
					const auto size = objectSize(instruction.type, wordSize_);
					if (size != 4 && size != 8 && !(target_ == TargetArch::Masm16 && size == 10))
					{
						error = "floating-point arithmetic requires a supported target representation";
						return false;
					}
					const auto opcode = token == TokenKind::Plus ? "faddp" : token == TokenKind::Minus ? "fsubrp" :
						token == TokenKind::Star ? "fmulp" : token == TokenKind::Slash ? "fdivrp" : nullptr;
					if (opcode == nullptr)
					{
						error = std::format("unsupported floating-point binary operation '{}'", instruction.operation);
						return false;
					}
					if (target_ == TargetArch::Masm64)
					{
						const auto suffix = size == 4 ? "ss" : "sd";
						const auto mnemonic = token == TokenKind::Plus ? "add" : token == TokenKind::Minus ? "sub" :
							token == TokenKind::Star ? "mul" : "div";
						text += std::format("mov{} xmm0, {} PTR {}\n{}{} xmm0, {} PTR {}\nmov{} {} PTR {}, xmm0\n",
							suffix, sizeName(size), frameOperand(left->second.offset), mnemonic, suffix,
							sizeName(size), frameOperand(right->second.offset), suffix, sizeName(size),
							frameOperand(result->second.offset));
						return true;
					}
					const auto suffix = size == 4 ? " DWORD PTR " : size == 8 ? " QWORD PTR " : " TBYTE PTR ";
					text += std::format("fld{}{}\nfld{}{}\n{} st(1), st(0)\nfstp{}{}\n",
						suffix, frameOperand(right->second.offset), suffix, frameOperand(left->second.offset), opcode,
						suffix, frameOperand(result->second.offset));
					return true;
				}
				if (target_ == TargetArch::Masm32 && objectSize(instruction.type, wordSize_) == 8)
				{
					int operation{};
					const auto parsed = std::from_chars(instruction.operation.data(),
						instruction.operation.data() + instruction.operation.size(), operation);
					if (parsed.ec != std::errc{})
					{
						error = std::format("unsupported binary operation '{}'", instruction.operation);
						return false;
					}
					const auto token = static_cast<TokenKind>(operation);
					if (token != TokenKind::Plus && token != TokenKind::Minus && token != TokenKind::Star &&
						token != TokenKind::Ampersand && token != TokenKind::Pipe && token != TokenKind::Caret &&
						token != TokenKind::ShiftLeft && token != TokenKind::ShiftRight)
					{
						error = std::format("unsupported wide binary operation '{}'", instruction.operation);
						return false;
					}
					if (token == TokenKind::Ampersand || token == TokenKind::Pipe || token == TokenKind::Caret)
					{
						const auto left = temporaries.find(instruction.firstOperand);
						const auto right = temporaries.find(instruction.secondOperand);
						const auto result = temporaries.find(instruction.result);
						if (left == temporaries.end() || right == temporaries.end() || result == temporaries.end())
						{
							error = "wide bitwise operand or result has no stack slot";
							return false;
						}
						const auto mnemonic = token == TokenKind::Ampersand ? "and" : token == TokenKind::Pipe ? "or" : "xor";
						for (std::size_t chunkOffset = 0; chunkOffset < 8; chunkOffset += 4)
						{
							text += std::format("mov eax, DWORD PTR [{} - {} + {}]\n{} eax, DWORD PTR [{} - {} + {}]\n"
								"mov DWORD PTR [{} - {} + {}], eax\n",
								basePointer(target_), left->second.offset, chunkOffset, mnemonic,
								basePointer(target_), right->second.offset, chunkOffset,
								basePointer(target_), result->second.offset, chunkOffset);
						}
						return true;
					}
					if (token == TokenKind::ShiftLeft || token == TokenKind::ShiftRight)
					{
						const auto left = temporaries.find(instruction.firstOperand);
						const auto count = temporaries.find(instruction.secondOperand);
						const auto result = temporaries.find(instruction.result);
						if (left == temporaries.end() || count == temporaries.end() || result == temporaries.end())
						{
							error = "wide shift operand, count, or result has no stack slot";
							return false;
						}
						for (std::size_t chunkOffset = 0; chunkOffset < 8; chunkOffset += 4)
						{
							text += std::format("mov eax, DWORD PTR [{} - {} + {}]\nmov DWORD PTR [{} - {} + {}], eax\n",
								basePointer(target_), left->second.offset, chunkOffset,
								basePointer(target_), result->second.offset, chunkOffset);
						}
						const auto loopLabel = std::format("{}_wide_shift_{}", function.name, instruction.result.substr(2));
						const auto doneLabel = loopLabel + "_done";
						text += std::format("mov ecx, DWORD PTR {}\nand ecx, 63\njecxz {}\n{}:\n",
							frameOperand(count->second.offset), doneLabel, loopLabel);
						if (token == TokenKind::ShiftLeft)
						{
							text += std::format("shl DWORD PTR [{} - {}], 1\nrcl DWORD PTR [{} - {} + 4], 1\n",
								basePointer(target_), result->second.offset, basePointer(target_), result->second.offset);
						}
						else
						{
							const auto highShift = instruction.type.isUnsigned ? "shr" : "sar";
							text += std::format("{} DWORD PTR [{} - {} + 4], 1\nrcr DWORD PTR [{} - {}], 1\n",
								highShift, basePointer(target_), result->second.offset,
								basePointer(target_), result->second.offset);
						}
						text += std::format("loop {}\n{}:\n", loopLabel, doneLabel);
						return true;
					}
					if (token == TokenKind::Star)
					{
						const auto left = temporaries.find(instruction.firstOperand);
						const auto right = temporaries.find(instruction.secondOperand);
						const auto result = temporaries.find(instruction.result);
						if (left == temporaries.end() || right == temporaries.end() || result == temporaries.end())
						{
							error = "wide multiplication operand or result has no stack slot";
							return false;
						}
						for (std::size_t offset = 0; offset < 8; offset += 2)
						{
							text += std::format("mov WORD PTR [{} - {} + {}], 0\n",
								basePointer(target_), result->second.offset, offset);
						}
						for (std::size_t leftIndex = 0; leftIndex < 4; ++leftIndex)
						{
							for (std::size_t rightIndex = 0; rightIndex + leftIndex < 4; ++rightIndex)
							{
								const auto resultOffset = (leftIndex + rightIndex) * 2;
								text += std::format("mov ax, WORD PTR [{} - {} + {}]\nmul WORD PTR [{} - {} + {}]\n"
									"add WORD PTR [{} - {} + {}], ax\n",
									basePointer(target_), left->second.offset, leftIndex * 2,
									basePointer(target_), right->second.offset, rightIndex * 2,
									basePointer(target_), result->second.offset, resultOffset);
								if (resultOffset + 2 < 8)
								{
									text += std::format("adc WORD PTR [{} - {} + {}], dx\n",
										basePointer(target_), result->second.offset, resultOffset + 2);
								}
								for (std::size_t carryOffset = resultOffset + 4; carryOffset < 8; carryOffset += 2)
								{
									text += std::format("adc WORD PTR [{} - {} + {}], 0\n",
										basePointer(target_), result->second.offset, carryOffset);
								}
							}
						}
						return true;
					}
					if (!loadValue(instruction.secondOperand, instruction.type, temporaries, text, error)) return false;
					text += "push edx\npush eax\n";
					if (!loadValue(instruction.firstOperand, instruction.type, temporaries, text, error)) return false;
					text += token == TokenKind::Plus ?
						"add eax, DWORD PTR [esp]\nadc edx, DWORD PTR [esp + 4]\nadd esp, 8\n" :
						"sub eax, DWORD PTR [esp]\nsbb edx, DWORD PTR [esp + 4]\nadd esp, 8\n";
					return storeWide32Result(instruction.result, temporaries, text, error);
				}
				if (target_ == TargetArch::Masm16 && objectSize(instruction.type, wordSize_) == 8)
				{
					int operation{};
					const auto parsed = std::from_chars(instruction.operation.data(),
						instruction.operation.data() + instruction.operation.size(), operation);
					if (parsed.ec != std::errc{})
					{
						error = std::format("unsupported binary operation '{}'", instruction.operation);
						return false;
					}
					const auto token = static_cast<TokenKind>(operation);
					if (token != TokenKind::Plus && token != TokenKind::Minus && token != TokenKind::Star &&
						token != TokenKind::Ampersand && token != TokenKind::Pipe && token != TokenKind::Caret &&
						token != TokenKind::ShiftLeft && token != TokenKind::ShiftRight)
					{
						error = std::format("unsupported wide binary operation '{}'", instruction.operation);
						return false;
					}
					const auto left = temporaries.find(instruction.firstOperand);
					const auto right = temporaries.find(instruction.secondOperand);
					const auto result = temporaries.find(instruction.result);
					if (left == temporaries.end() || right == temporaries.end() || result == temporaries.end())
					{
						error = "wide binary operand or result has no stack slot";
						return false;
					}
					if (token == TokenKind::Ampersand || token == TokenKind::Pipe || token == TokenKind::Caret)
					{
						const auto mnemonic = token == TokenKind::Ampersand ? "and" : token == TokenKind::Pipe ? "or" : "xor";
						for (std::size_t chunkOffset = 0; chunkOffset < 8; chunkOffset += 2)
						{
							text += std::format("mov ax, WORD PTR [{} - {} + {}]\n{} ax, WORD PTR [{} - {} + {}]\n"
								"mov WORD PTR [{} - {} + {}], ax\n",
								basePointer(target_), left->second.offset, chunkOffset, mnemonic,
								basePointer(target_), right->second.offset, chunkOffset,
								basePointer(target_), result->second.offset, chunkOffset);
						}
						return true;
					}
					if (token == TokenKind::ShiftLeft || token == TokenKind::ShiftRight)
					{
						const auto count = temporaries.find(instruction.secondOperand);
						if (count == temporaries.end())
						{
							error = "wide shift count has no stack slot";
							return false;
						}
						for (std::size_t chunkOffset = 0; chunkOffset < 8; chunkOffset += 2)
						{
							text += std::format("mov ax, WORD PTR [{} - {} + {}]\nmov WORD PTR [{} - {} + {}], ax\n",
								basePointer(target_), left->second.offset, chunkOffset,
								basePointer(target_), result->second.offset, chunkOffset);
						}
						const auto loopLabel = std::format("{}_wide_shift_{}", function.name, instruction.result.substr(2));
						const auto doneLabel = loopLabel + "_done";
						text += std::format("mov cx, WORD PTR {}\nand cx, 63\njcxz {}\n{}:\n",
							frameOperand(count->second.offset), doneLabel, loopLabel);
						if (token == TokenKind::ShiftLeft)
						{
							text += std::format("shl WORD PTR [{} - {}], 1\nrcl WORD PTR [{} - {} + 2], 1\n"
								"rcl WORD PTR [{} - {} + 4], 1\nrcl WORD PTR [{} - {} + 6], 1\n",
								basePointer(target_), result->second.offset, basePointer(target_), result->second.offset,
								basePointer(target_), result->second.offset, basePointer(target_), result->second.offset);
						}
						else
						{
							const auto highShift = instruction.type.isUnsigned ? "shr" : "sar";
							text += std::format("{} WORD PTR [{} - {} + 6], 1\n"
								"rcr WORD PTR [{} - {} + 4], 1\nrcr WORD PTR [{} - {} + 2], 1\nrcr WORD PTR [{} - {}], 1\n",
								highShift, basePointer(target_), result->second.offset,
								basePointer(target_), result->second.offset, basePointer(target_), result->second.offset,
								basePointer(target_), result->second.offset);
						}
						text += std::format("loop {}\n{}:\n", loopLabel, doneLabel);
						return true;
					}
					if (token == TokenKind::Star)
					{
						for (std::size_t offset = 0; offset < 8; offset += 2)
						{
							text += std::format("mov WORD PTR [{} - {} + {}], 0\n",
								basePointer(target_), result->second.offset, offset);
						}
						for (std::size_t leftIndex = 0; leftIndex < 4; ++leftIndex)
						{
							for (std::size_t rightIndex = 0; rightIndex + leftIndex < 4; ++rightIndex)
							{
								const auto resultOffset = (leftIndex + rightIndex) * 2;
								text += std::format("mov ax, WORD PTR [{} - {} + {}]\nmul WORD PTR [{} - {} + {}]\n"
									"add WORD PTR [{} - {} + {}], ax\n",
									basePointer(target_), left->second.offset, leftIndex * 2,
									basePointer(target_), right->second.offset, rightIndex * 2,
									basePointer(target_), result->second.offset, resultOffset);
								if (resultOffset + 2 < 8)
								{
									text += std::format("adc WORD PTR [{} - {} + {}], dx\n",
										basePointer(target_), result->second.offset, resultOffset + 2);
								}
								for (std::size_t carryOffset = resultOffset + 4; carryOffset < 8; carryOffset += 2)
								{
									text += std::format("adc WORD PTR [{} - {} + {}], 0\n",
										basePointer(target_), result->second.offset, carryOffset);
								}
							}
						}
						return true;
					}
					const auto operationName = token == TokenKind::Plus ? "add" : "sub";
					const auto carryName = token == TokenKind::Plus ? "adc" : "sbb";
					for (std::size_t chunkOffset = 0; chunkOffset < 8; chunkOffset += 2)
					{
						text += std::format("mov ax, WORD PTR [{} - {} + {}]\n{} ax, WORD PTR [{} - {} + {}]\n"
							"mov WORD PTR [{} - {} + {}], ax\n",
							basePointer(target_), left->second.offset, chunkOffset,
							chunkOffset == 0 ? operationName : carryName,
							basePointer(target_), right->second.offset, chunkOffset,
							basePointer(target_), result->second.offset, chunkOffset);
					}
					return true;
				}
				if (instruction.operation == "member-address")
				{
					if (!instruction.memberAccess.has_value())
					{
						error = "aggregate member offset is missing from TAC";
						return false;
					}
					if (!loadValue(instruction.firstOperand, instruction.type, temporaries, text, error)) return false;
					text += std::format("mov {}, {}\n", addressRegister(target_), wordRegister(target_));
					if (instruction.memberAccess->byteOffset != 0)
					{
						text += std::format("add {}, {}\n", addressRegister(target_), instruction.memberAccess->byteOffset);
					}
					text += std::format("mov {}, {}\n", wordRegister(target_), addressRegister(target_));
					return storeResult(instruction.result, wordSize_, temporaries, text, error);
				}
				if (instruction.operation == "index-address" || instruction.operation == "initializer-address")
				{
					if (!loadValue(instruction.firstOperand, instruction.type, temporaries, text, error)) return false;
					text += std::format("mov {}, {}\n", addressRegister(target_), wordRegister(target_));
					if (!loadValue(instruction.secondOperand, instruction.type, temporaries, text, error)) return false;
					const auto stride = instruction.type.kind == SemanticTypeKind::Pointer && instruction.type.elementType != nullptr ?
						objectSize(*instruction.type.elementType, wordSize_) :
						instruction.type.layout.has_value() ? instruction.type.layout->size : 1;
					if (stride > 1) text += std::format("imul {}, {}\n", wordRegister(target_), stride);
					text += std::format("add {}, {}\n", addressRegister(target_), wordRegister(target_));
					text += std::format("mov {}, {}\n", wordRegister(target_), addressRegister(target_));
					return storeResult(instruction.result, wordSize_, temporaries, text, error);
				}
				if (instruction.operation == "copy")
				{
					if (!loadValue(instruction.firstOperand, instruction.type, temporaries, text, error)) return false;
					return storeResult(instruction.result, objectSize(instruction.type, wordSize_), temporaries, text, error);
				}
				int operation{};
				const auto parsed = std::from_chars(instruction.operation.data(),
					instruction.operation.data() + instruction.operation.size(), operation);
				if (parsed.ec != std::errc{})
				{
					error = std::format("unsupported binary operation '{}'", instruction.operation);
					return false;
				}
				if (!loadValue(instruction.secondOperand, instruction.type, temporaries, text, error)) return false;
				text += std::format("mov {}, {}\n", secondRegister(target_), wordRegister(target_));
				if (!loadValue(instruction.firstOperand, instruction.type, temporaries, text, error)) return false;
				const auto token = static_cast<TokenKind>(operation);
				if (instruction.type.kind == SemanticTypeKind::Pointer && instruction.type.elementType != nullptr &&
					(token == TokenKind::Plus || token == TokenKind::Minus))
				{
					const auto stride = objectSize(*instruction.type.elementType, wordSize_);
					const auto offsetRegister = token == TokenKind::Plus && instruction.pointerAdditionOffsetIsFirst ?
						wordRegister(target_) : secondRegister(target_);
					if (stride > 1) text += std::format("imul {}, {}\n", offsetRegister, stride);
				}
				const auto compare = [&](std::string_view condition)
				{
					text += std::format("cmp {}, {}\nset{} al\nmovzx {}, al\n", wordRegister(target_), secondRegister(target_),
						condition, wordRegister(target_));
				};
				switch (token)
				{
				case TokenKind::Plus: text += std::format("add {}, {}\n", wordRegister(target_), secondRegister(target_)); break;
				case TokenKind::Minus:
					text += std::format("sub {}, {}\n", wordRegister(target_), secondRegister(target_));
					if (instruction.pointerDifferenceStride > 1)
					{
						text += target_ == TargetArch::Masm16 ? "cwd\n" :
							target_ == TargetArch::Masm32 ? "cdq\n" : "cqo\n";
						text += std::format("mov {}, {}\nidiv {}\n", secondRegister(target_),
							instruction.pointerDifferenceStride, secondRegister(target_));
					}
					break;
				case TokenKind::Star: text += std::format("imul {}, {}\n", wordRegister(target_), secondRegister(target_)); break;
				case TokenKind::Slash:
			case TokenKind::Percent:
					if (instruction.type.isUnsigned)
					{
						text += std::format("xor {}, {}\n", dataRegister(target_), dataRegister(target_));
						text += std::format("div {}\n", secondRegister(target_));
					}
					else
					{
						text += target_ == TargetArch::Masm16 ? "cwd\n" : target_ == TargetArch::Masm32 ? "cdq\n" : "cqo\n";
						text += std::format("idiv {}\n", secondRegister(target_));
					}
					if (token == TokenKind::Percent)
					{
						text += std::format("mov {}, {}\n", wordRegister(target_), dataRegister(target_));
					}
					else
					{
						text += std::format("mov {}, {}\n", wordRegister(target_), wordRegister(target_));
					}
					break;
				case TokenKind::Ampersand: text += std::format("and {}, {}\n", wordRegister(target_), secondRegister(target_)); break;
				case TokenKind::Pipe: text += std::format("or {}, {}\n", wordRegister(target_), secondRegister(target_)); break;
				case TokenKind::Caret: text += std::format("xor {}, {}\n", wordRegister(target_), secondRegister(target_)); break;
				case TokenKind::ShiftLeft:
					text += std::format("mov {}, {}\nshl {}, cl\n", countRegister(target_), secondRegister(target_), wordRegister(target_));
					break;
				case TokenKind::ShiftRight:
					text += std::format("mov {}, {}\n{} {}, cl\n", countRegister(target_), secondRegister(target_),
						instruction.type.isUnsigned ? "shr" : "sar", wordRegister(target_));
					break;
				case TokenKind::EqualEqual: compare("e"); break;
				case TokenKind::NotEqual: compare("ne"); break;
				case TokenKind::Less: compare(instruction.comparisonIsUnsigned ? "b" : "l"); break;
				case TokenKind::LessEqual: compare(instruction.comparisonIsUnsigned ? "be" : "le"); break;
				case TokenKind::Greater: compare(instruction.comparisonIsUnsigned ? "a" : "g"); break;
				case TokenKind::GreaterEqual: compare(instruction.comparisonIsUnsigned ? "ae" : "ge"); break;
			default:
				error = std::format("unsupported binary operator '{}'", instruction.operation);
				return false;
				}
				return storeResult(instruction.result, objectSize(instruction.type, wordSize_), temporaries, text, error);
			}

			[[nodiscard]] bool writeCall(const TacInstruction& instruction, const TacFunction& function,
				const std::unordered_map<std::string, Slot>& locals,
				const std::unordered_map<std::string, Slot>& temporaries, std::string& text, std::string& error) const
			{
				const auto arguments = splitArguments(instruction.secondOperand);
				if (target_ == TargetArch::Masm64)
				{
					for (std::size_t index = 4; index < arguments.size(); ++index)
					{
						const auto slot = temporaries.find(std::string(arguments[index]));
						if (slot == temporaries.end())
						{
							error = std::format("call argument '{}' has no stack slot", arguments[index]);
							return false;
						}
						const auto size = objectSize(slot->second.type, wordSize_);
						if (slot->second.type.kind == SemanticTypeKind::Floating)
						{
							if ((size != 4 && size != 8 && !(target_ != TargetArch::Masm64 && size == 10)) ||
								size > slot->second.size)
							{
								error = "floating call argument must be float or double";
								return false;
							}
							const auto move = size == 4 ? "movss" : "movsd";
							text += std::format("{} xmm4, {} PTR {}\n{} {} PTR [rsp + {}], xmm4\n", move, sizeName(size),
								frameOperand(slot->second.offset), move, sizeName(size), 32 + (index - 4) * wordSize_);
						}
						else
						{
							if (size > wordSize_)
							{
								error = "wide integer call arguments are not yet supported";
								return false;
							}
							if (!loadValue(arguments[index], slot->second.type, temporaries, text, error)) return false;
							text += std::format("mov QWORD PTR [rsp + {}], rax\n", 32 + (index - 4) * wordSize_);
						}
					}
					for (std::size_t index = 0; index < arguments.size() && index < 4; ++index)
					{
						const auto slot = temporaries.find(std::string(arguments[index]));
						if (slot == temporaries.end())
						{
							error = std::format("call argument '{}' has no stack slot", arguments[index]);
							return false;
						}
						const auto size = objectSize(slot->second.type, wordSize_);
						if (slot->second.type.kind == SemanticTypeKind::Floating)
						{
							if ((size != 4 && size != 8 && !(target_ != TargetArch::Masm64 && size == 10)) ||
								size > slot->second.size)
							{
								error = "floating call argument must be float or double";
								return false;
							}
							text += std::format("mov{} xmm{}, {} PTR {}\n", size == 4 ? "ss" : "sd", index,
								sizeName(size), frameOperand(slot->second.offset));
						}
						else
						{
							if (size > wordSize_)
							{
								error = "wide integer call arguments are not yet supported";
								return false;
							}
							if (!loadValue(arguments[index], slot->second.type, temporaries, text, error)) return false;
							text += std::format("mov {}, {}\n", argumentRegister(index), wordRegister(target_));
						}
					}
				}
				else
				{
					for (auto argument = arguments.rbegin(); argument != arguments.rend(); ++argument)
					{
						const auto slot = temporaries.find(std::string(*argument));
						if (slot == temporaries.end())
						{
							error = std::format("call argument '{}' has no stack slot", *argument);
							return false;
						}
						const auto size = objectSize(slot->second.type, wordSize_);
						if (slot->second.type.kind == SemanticTypeKind::Floating)
						{
							if ((size != 4 && size != 8 && !(target_ != TargetArch::Masm64 && size == 10)) ||
								size > slot->second.size)
							{
								error = "floating call argument must be float or double";
								return false;
							}
							for (std::size_t end = size; end != 0;)
							{
								const auto chunk = std::min(wordSize_, end);
								const auto chunkOffset = end - chunk;
								const auto source = chunkOffset == 0 ? frameOperand(slot->second.offset) :
									std::format("[{} - {} + {}]", basePointer(target_), slot->second.offset, chunkOffset);
								text += std::format("mov {}, {} PTR {}\npush {}\n", wordRegister(target_),
									sizeName(chunk), source, wordRegister(target_));
								end = chunkOffset;
							}
						}
						else
						{
						const auto argumentBytes = alignTo(std::max(size, wordSize_), wordSize_);
						for (std::size_t end = argumentBytes; end != 0;)
						{
							const auto chunk = std::min(wordSize_, end);
							const auto chunkOffset = end - chunk;
							const auto source = chunkOffset == 0 ? frameOperand(slot->second.offset) :
								std::format("[{} - {} + {}]", basePointer(target_), slot->second.offset, chunkOffset);
							text += std::format("mov {}, {} PTR {}\npush {}\n", wordRegister(target_),
								sizeName(chunk), source, wordRegister(target_));
							end = chunkOffset;
						}
						}
					}
				}
				if (!loadValue(instruction.firstOperand, instruction.type, temporaries, text, error)) return false;
				text += std::format("call {}\n", wordRegister(target_));
				if (target_ != TargetArch::Masm64 && !arguments.empty())
				{
					std::size_t argumentBytes = 0;
					for (const auto argument : arguments)
					{
						const auto slot = temporaries.find(std::string(argument));
						if (slot == temporaries.end())
						{
							error = std::format("call argument '{}' has no stack slot", argument);
							return false;
						}
						argumentBytes += alignTo(std::max(objectSize(slot->second.type, wordSize_), wordSize_), wordSize_);
					}
					text += std::format("add {}, {}\n", stackPointer(target_), argumentBytes);
				}
				if (instruction.type.kind != SemanticTypeKind::Void)
				{
					if (objectSize(instruction.type, wordSize_) == 8 &&
						instruction.type.kind != SemanticTypeKind::Floating && target_ != TargetArch::Masm64)
					{
						return target_ == TargetArch::Masm32 ?
							storeWide32Result(instruction.result, temporaries, text, error) :
							storeWide16Result(instruction.result, temporaries, text, error);
					}
					if (instruction.type.kind == SemanticTypeKind::Floating)
					{
						const auto result = temporaries.find(instruction.result);
						const auto size = objectSize(instruction.type, wordSize_);
						if (result == temporaries.end() ||
							(size != 4 && size != 8 && !(target_ != TargetArch::Masm64 && size == 10)) ||
							size > result->second.size)
						{
							error = "floating call result must be float or double with a stack slot";
							return false;
						}
						if (target_ == TargetArch::Masm64)
						{
							const auto move = size == 4 ? "movss" : "movsd";
							text += std::format("{} {} PTR {}, xmm0\n", move, sizeName(size),
								frameOperand(result->second.offset));
						}
						else
						{
							text += std::format("fstp {} PTR {}\n", sizeName(size), frameOperand(result->second.offset));
						}
						return true;
					}
					return storeResult(instruction.result, objectSize(instruction.type, wordSize_), temporaries, text, error);
				}
				static_cast<void>(function);
				static_cast<void>(locals);
				return true;
			}

			[[nodiscard]] static std::size_t alignTo(std::size_t value, std::size_t alignment)
			{
				return alignment == 0 ? value : (value + alignment - 1) / alignment * alignment;
			}

			TargetArch target_;
			std::size_t wordSize_;
			TargetInfo targetInfo_;
		};

		[[nodiscard]] bool emitForTarget(TargetArch target, const TacModule& module,
			std::string& output, std::string& error)
		{
			Emitter emitter(target);
			return emitter.emit(module, output, error);
		}
	}

	bool Masm16Emitter::emit(const TacModule& module, std::string& output, std::string& error) const
	{
		return emitForTarget(TargetArch::Masm16, module, output, error);
	}

	bool Masm32Emitter::emit(const TacModule& module, std::string& output, std::string& error) const
	{
		return emitForTarget(TargetArch::Masm32, module, output, error);
	}

	bool Masm64Emitter::emit(const TacModule& module, std::string& output, std::string& error) const
	{
		return emitForTarget(TargetArch::Masm64, module, output, error);
	}

	std::unique_ptr<MasmEmitter> createMasmEmitter(TargetArch target)
	{
		switch (target)
		{
		case TargetArch::Masm16: return std::make_unique<Masm16Emitter>();
		case TargetArch::Masm32: return std::make_unique<Masm32Emitter>();
		case TargetArch::Masm64: return std::make_unique<Masm64Emitter>();
		}
		return {};
	}

}
