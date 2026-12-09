#include "jwcc2/MasmEmitter.h"

#include "jwcc2/TargetInfo.h"
#include "jwcc2/Token.h"

#include <algorithm>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <format>
#include <limits>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace jwcc2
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
				if (!writeGlobals(module, text, error)) return false;
				writeExternFunctions(module, text);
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
						text += std::format("{} {} {}\n", floatingConstantLabel(function, instruction.result),
							directive, instruction.firstOperand);
					}
					for (const auto& literal : function.stringLiterals)
					{
						text += std::format("{} DB ", literal.name);
						appendValues(text, literal.bytes);
						text += "\n";
					}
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

			void writeExternFunctions(const TacModule& module, std::string& text) const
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
					}
				}
				for (const auto& name : external) text += std::format("EXTERN {}:PROC\n", name);
			}

		private:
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

			void writeHeader(std::string& text) const
			{
				text += "OPTION CASEMAP:NONE\n";
				if (target_ == TargetArch::Masm16)
				{
					text += ".386\n.MODEL SMALL\n.STACK 100h\n.DATA\n";
				}
				else if (target_ == TargetArch::Masm32)
				{
					text += ".386\n.MODEL FLAT, C\n.DATA\n";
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
							text += std::format("{} {} {}\n", global.name, directive, global.initializerFloatingValue);
						}
						else
						{
							text += std::format("{} DB {} DUP (0)\n", global.name, size);
						}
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
				std::size_t offset = target_ == TargetArch::Masm16 ? wordSize_ : 0;
				for (const auto& global : module.globals) functionSymbols.insert(global.name);
				for (const auto& [name, type] : function.parameters)
				{
					if (type.kind == SemanticTypeKind::Floating)
					{
						error = std::format("floating-point parameter '{}' is not yet supported in function '{}'", name, function.name);
						return false;
					}
					if (!addLocal(locals, name, type, offset, error)) return false;
				}
				for (const auto& instruction : function.instructions)
				{
					if (instruction.opcode == TacOpcode::Call && instruction.type.kind == SemanticTypeKind::Floating)
					{
						error = std::format("floating-point call is not yet supported in function '{}'", function.name);
						return false;
					}
					const bool supportedFloatingBinary = instruction.opcode == TacOpcode::Binary &&
						instruction.type.scalar.has_value() &&
						(*instruction.type.scalar == ScalarType::Float || *instruction.type.scalar == ScalarType::Double) &&
						(instruction.operation == std::to_string(static_cast<int>(TokenKind::Plus)) ||
							instruction.operation == std::to_string(static_cast<int>(TokenKind::Minus)) ||
							instruction.operation == std::to_string(static_cast<int>(TokenKind::Star)) ||
							instruction.operation == std::to_string(static_cast<int>(TokenKind::Slash)));
					if (instruction.type.kind == SemanticTypeKind::Floating &&
						(instruction.opcode != TacOpcode::Constant || instruction.operation != "float-constant") &&
						instruction.opcode != TacOpcode::Return && instruction.opcode != TacOpcode::Call &&
						!supportedFloatingBinary)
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
					if (instruction.type.kind != SemanticTypeKind::Floating && isScalarCodegenType(instruction.type) &&
						objectSize(instruction.type, wordSize_) > wordSize_)
					{
						int token{};
						const auto parsed = std::from_chars(instruction.operation.data(),
							instruction.operation.data() + instruction.operation.size(), token);
						const auto operation = parsed.ec == std::errc{} ?
							static_cast<TokenKind>(token) : TokenKind::EndOfFile;
						const bool supportedWide32 = target_ == TargetArch::Masm32 && objectSize(instruction.type, wordSize_) == 8 &&
							(instruction.opcode == TacOpcode::Constant || instruction.opcode == TacOpcode::Address || instruction.opcode == TacOpcode::Load ||
								instruction.opcode == TacOpcode::Store || (instruction.opcode == TacOpcode::Binary &&
									(operation == TokenKind::Plus || operation == TokenKind::Minus)));
						if (!supportedWide32)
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
						!aggregateStorageOperation)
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
				}

				const auto scratch = callScratchSize(function);
				const auto frameSize = alignTo(offset + scratch, targetInfo_.stackAlignment());
				if (!function.hasInternalLinkage) text += std::format("PUBLIC {}\n", function.name);
				if (target_ == TargetArch::Masm64)
				{
					text += std::format("{} PROC FRAME\n", function.name);
					text += "push rbp\n.pushreg rbp\nmov rbp, rsp\n.setframe rbp, 0\n";
					if (frameSize != 0) text += std::format("sub rsp, {}\n.allocstack {}\n", frameSize, frameSize);
					text += ".endprolog\n";
				}
				else
				{
					text += std::format("{} PROC\n", function.name);
					text += target_ == TargetArch::Masm16 ? "push bp\nmov bp, sp\n" : "push ebp\nmov ebp, esp\n";
					if (frameSize != 0) text += std::format("sub {}, {}\n", stackPointer(target_), frameSize);
				}
				if (target_ == TargetArch::Masm16)
				{
					text += std::format("mov WORD PTR {}, bx\n", frameOperand(wordSize_));
				}
				if (!writeParameterCopies(function, locals, text, error)) return false;
				for (const auto& instruction : function.instructions)
				{
					if (!writeInstruction(module, function, instruction, locals, compoundLiterals, temporaries, bitFieldAddresses,
						text, error)) return false;
				}
				text += std::format("{}_exit:\n", function.name);
				if (target_ == TargetArch::Masm16)
				{
					text += std::format("mov bx, WORD PTR {}\n", frameOperand(wordSize_));
				}
				if (target_ == TargetArch::Masm64)
				{
					text += "mov rsp, rbp\npop rbp\nret\n";
				}
				else
				{
					text += target_ == TargetArch::Masm16 ? "mov sp, bp\npop bp\nret\n" : "mov esp, ebp\npop ebp\nret\n";
				}
				text += std::format("{} ENDP\n", function.name);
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
					if (!isScalarCodegenType(type))
					{
						error = std::format("parameter '{}' has an unsupported type", name);
						return false;
					}
					const auto size = objectSize(type, wordSize_);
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
				std::string& text, std::string& error) const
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
						error = std::format("unsupported constant '{}'", instruction.firstOperand);
						return false;
					}
					if (target_ == TargetArch::Masm32 && objectSize(instruction.type, wordSize_) == 8)
					{
						const auto low = static_cast<std::uint32_t>(static_cast<std::uint64_t>(constant));
						const auto high = static_cast<std::uint32_t>(static_cast<std::uint64_t>(constant) >> 32);
						const auto slot = temporaries.find(instruction.result);
						if (slot == temporaries.end())
						{
							error = std::format("TAC result '{}' has no stack slot", instruction.result);
							return false;
						}
						text += std::format("mov eax, {}\nmov DWORD PTR {}, eax\nmov eax, {}\n"
							"mov DWORD PTR [{} - {} + 4], eax\n", low, frameOperand(slot->second.offset), high,
							basePointer(target_), slot->second.offset);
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
					text += target_ == TargetArch::Masm64 ?
						std::format("lea {}, {}\n", wordRegister(target_), instruction.firstOperand) :
						std::format("mov {}, OFFSET {}\n", wordRegister(target_), instruction.firstOperand);
					}
					else
					{
						error = std::format("unresolved address operand '{}'", instruction.firstOperand);
						return false;
					}
					return storeResult(instruction.result, wordSize_, temporaries, text, error);
				}
				case TacOpcode::Load:
					if (target_ == TargetArch::Masm32 && objectSize(instruction.type, wordSize_) == 8)
					{
						if (!loadValue(instruction.firstOperand, instruction.type, temporaries, text, error)) return false;
						text += "mov ecx, eax\nmov eax, DWORD PTR [ecx]\nmov edx, DWORD PTR [ecx + 4]\n";
						return storeWide32Result(instruction.result, temporaries, text, error);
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
					return writeUnary(instruction, temporaries, text, error);
				case TacOpcode::Binary:
					return writeBinary(instruction, temporaries, text, error);
				case TacOpcode::Call:
					return writeCall(instruction, function, locals, temporaries, text, error);
				case TacOpcode::Label:
					text += std::format("{}:\n", normalizeLabel(instruction.firstOperand, function.name));
					return true;
				case TacOpcode::Jump:
					text += std::format("jmp {}\n", normalizeLabel(instruction.firstOperand, function.name));
					return true;
				case TacOpcode::Branch:
					if (!loadValue(instruction.firstOperand, instruction.type, temporaries, text, error)) return false;
					text += std::format("cmp {}, 0\njne {}\njmp {}\n", wordRegister(target_),
						normalizeLabel(instruction.secondOperand, function.name),
						normalizeLabel(instruction.operation, function.name));
					return true;
				case TacOpcode::Return:
					if (!instruction.firstOperand.empty() && instruction.type.kind == SemanticTypeKind::Floating)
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
				const std::unordered_map<std::string, Slot>& temporaries, std::string& text, std::string& error) const
			{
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

			[[nodiscard]] bool writeBinary(const TacInstruction& instruction,
				const std::unordered_map<std::string, Slot>& temporaries, std::string& text, std::string& error) const
			{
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
					if (size != 4 && size != 8)
					{
						error = "floating-point arithmetic requires float or double";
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
					const auto suffix = size == 4 ? " DWORD PTR " : " QWORD PTR ";
					const auto reverse = token == TokenKind::Minus || token == TokenKind::Slash;
					const auto firstOffset = reverse ? left->second.offset : right->second.offset;
					const auto secondOffset = reverse ? right->second.offset : left->second.offset;
					text += std::format("fld{}{}\nfld{}{}\n{} st(1), st(0)\nfstp{}{}\n",
						suffix, frameOperand(firstOffset), suffix, frameOperand(secondOffset), opcode,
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
					if (token != TokenKind::Plus && token != TokenKind::Minus)
					{
						error = std::format("unsupported wide binary operation '{}'", instruction.operation);
						return false;
					}
					if (!loadValue(instruction.secondOperand, instruction.type, temporaries, text, error)) return false;
					text += "push edx\npush eax\n";
					if (!loadValue(instruction.firstOperand, instruction.type, temporaries, text, error)) return false;
					text += token == TokenKind::Plus ?
						"add eax, DWORD PTR [esp]\nadc edx, DWORD PTR [esp + 4]\nadd esp, 8\n" :
						"sub eax, DWORD PTR [esp]\nsbb edx, DWORD PTR [esp + 4]\nadd esp, 8\n";
					return storeWide32Result(instruction.result, temporaries, text, error);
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
					for (std::size_t index = 0; index < arguments.size(); ++index)
					{
						if (index < 4)
						{
						if (!loadValue(arguments[index], instruction.type, temporaries, text, error)) return false;
						text += std::format("mov {}, {}\n", argumentRegister(index), wordRegister(target_));
						}
						else
						{
						const auto slot = temporaries.find(std::string(arguments[index]));
						if (slot == temporaries.end())
						{
							error = std::format("call argument '{}' has no stack slot", arguments[index]);
							return false;
						}
						if (!loadValue(arguments[index], slot->second.type, temporaries, text, error)) return false;
						text += std::format("mov QWORD PTR [rsp + {}], rax\n", 32 + (index - 4) * wordSize_);
						}
					}
				}
				else
				{
					for (auto argument = arguments.rbegin(); argument != arguments.rend(); ++argument)
					{
						if (!loadValue(*argument, instruction.type, temporaries, text, error)) return false;
						text += std::format("push {}\n", wordRegister(target_));
					}
				}
				if (!loadValue(instruction.firstOperand, instruction.type, temporaries, text, error)) return false;
				text += std::format("call {}\n", wordRegister(target_));
				if (target_ != TargetArch::Masm64 && !arguments.empty())
				{
					text += std::format("add {}, {}\n", stackPointer(target_), arguments.size() * wordSize_);
				}
				if (instruction.type.kind != SemanticTypeKind::Void)
				{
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
