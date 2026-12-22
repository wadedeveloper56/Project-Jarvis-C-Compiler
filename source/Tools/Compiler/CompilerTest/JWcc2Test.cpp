#include "compiler/Lexer.h"
#include "compiler/Compiler.h"
#include "compiler/MasmEmitter.h"
#include "compiler/Parser.h"
#include "compiler/Preprocessor.h"
#include "compiler/Semantic.h"
#include "compiler/Tac.h"
#include "compiler/TargetInfo.h"
#include "CppUnitTest.h"

#include <array>
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <sstream>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>

using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace
{
	bool TestC99Tokens()
	{
		compiler::SourceManager sources;
		const auto file = sources.addSource("lexer.c", "inline int f(void) { return _Bool; }\n");
		const auto mapped = sources.makeMappedSource(file);
		compiler::DiagnosticEngine diagnostics(sources);
		compiler::Lexer lexer(mapped, diagnostics);
		const auto tokens = lexer.lex();
		return tokens.size() == 12 &&
			tokens[0].kind == compiler::TokenKind::KwInline &&
			tokens[1].kind == compiler::TokenKind::KwInt &&
			tokens[2].kind == compiler::TokenKind::Identifier &&
			tokens[7].kind == compiler::TokenKind::KwReturn &&
			tokens[8].kind == compiler::TokenKind::KwBool &&
			tokens.back().kind == compiler::TokenKind::EndOfFile &&
			!diagnostics.hasErrors();
	}

	bool TestMasmEmitterTargets()
	{
		const std::array targets{
			std::pair{ compiler::TargetArch::Masm16, std::string_view(".MODEL SMALL") },
			std::pair{ compiler::TargetArch::Masm32, std::string_view(".MODEL FLAT, C") },
			std::pair{ compiler::TargetArch::Masm64, std::string_view("PROC FRAME") }
		};
		for (const auto& [target, model] : targets)
		{
			compiler::TargetInfo targetInfo(target);
			compiler::SemanticType intType;
			intType.kind = compiler::SemanticTypeKind::Integer;
			intType.scalar = compiler::ScalarType::Int;
			intType.layout = targetInfo.layoutOf(compiler::ScalarType::Int);

			compiler::TacModule module;
			compiler::TacGlobal global;
			global.name = "seed";
			global.type = intType;
			global.initializerValue = 9;
			module.globals.push_back(global);

			compiler::TacFunction function;
			function.name = "sum";
			function.type.kind = compiler::SemanticTypeKind::Function;
			function.type.returnType = std::make_shared<compiler::SemanticType>(intType);
			function.instructions.push_back({ compiler::TacOpcode::Constant, "%t0", "5", {}, {}, intType, {} });
			function.instructions.push_back({ compiler::TacOpcode::Constant, "%t1", "3", {}, {}, intType, {} });
			function.instructions.push_back({ compiler::TacOpcode::Binary, "%t2", "%t0", "%t1",
				std::to_string(static_cast<int>(compiler::TokenKind::Plus)), intType, {} });
			function.instructions.push_back({ compiler::TacOpcode::Return, {}, "%t2", {}, {}, intType, {} });
			module.functions.push_back(std::move(function));

			auto emitter = compiler::createMasmEmitter(target);
			std::string output;
			std::string error;
			if (emitter == nullptr || !emitter->emit(module, output, error) ||
				output.find(model) == std::string::npos || output.find("PUBLIC seed") == std::string::npos ||
				(target == compiler::TargetArch::Masm16 &&
					(output.find(".386\nOPTION SEGMENT:USE16\n.MODEL SMALL") == std::string::npos ||
						output.find("DGROUP GROUP JWCC2_DATA\nJWCC2_DATA SEGMENT PARA PUBLIC 'DATA'") == std::string::npos)) ||
				(target == compiler::TargetArch::Masm32 &&
					output.find("JWCC2_DATA SEGMENT PARA PUBLIC 'DATA'") == std::string::npos) ||
				(target != compiler::TargetArch::Masm64 && output.find("JWCC2_DATA ENDS\n.CODE") == std::string::npos) ||
				output.find("sum PROC") == std::string::npos || output.find("add ") == std::string::npos ||
				output.find(" PTR [[") != std::string::npos || output.find("mov DWORD [") != std::string::npos ||
				output.find("mov WORD [") != std::string::npos)
			{
				Logger::WriteMessage(output.c_str());
				return false;
			}
		}
		return true;
	}

	bool TestMasmReservedExternalProcedureName()
	{
		const auto targets = { compiler::TargetArch::Masm16, compiler::TargetArch::Masm32, compiler::TargetArch::Masm64 };
		for (const auto target : targets)
		{
			compiler::SemanticType intType;
			intType.kind = compiler::SemanticTypeKind::Integer;
			intType.scalar = compiler::ScalarType::Int;
			intType.layout = compiler::TargetInfo(target).layoutOf(compiler::ScalarType::Int);
			compiler::SemanticType functionType;
			functionType.kind = compiler::SemanticTypeKind::Function;
			functionType.returnType = std::make_shared<compiler::SemanticType>(intType);

			compiler::TacFunction caller;
			caller.name = "caller";
			caller.type = functionType;
			caller.instructions.push_back({ compiler::TacOpcode::Address, "%t0", "add", {}, {}, functionType, {} });
			caller.instructions.push_back({ compiler::TacOpcode::Return, {}, {}, {}, {}, intType, {} });
			compiler::TacModule module;
			module.functions.push_back(std::move(caller));

			auto emitter = compiler::createMasmEmitter(target);
			std::string output;
			std::string error;
			if (emitter == nullptr || emitter->emit(module, output, error) ||
				error != "external function 'add' conflicts with a MASM instruction name")
			{
				Logger::WriteMessage(error.c_str());
				Logger::WriteMessage(output.c_str());
				return false;
			}
		}
		return true;
	}

	bool TestMasmReservedProcedureName()
	{
		const auto targets = { compiler::TargetArch::Masm16, compiler::TargetArch::Masm32, compiler::TargetArch::Masm64 };
		for (const auto target : targets)
		{
			compiler::SemanticType intType;
			intType.kind = compiler::SemanticTypeKind::Integer;
			intType.scalar = compiler::ScalarType::Int;
			intType.layout = compiler::TargetInfo(target).layoutOf(compiler::ScalarType::Int);
			compiler::SemanticType functionType;
			functionType.kind = compiler::SemanticTypeKind::Function;
			functionType.returnType = std::make_shared<compiler::SemanticType>(intType);

			compiler::TacFunction addFunction;
			addFunction.name = "add";
			addFunction.type = functionType;
			addFunction.instructions.push_back({ compiler::TacOpcode::Return, {}, {}, {}, {}, intType, {} });
			compiler::TacFunction caller;
			caller.name = "caller";
			caller.type = functionType;
			caller.instructions.push_back({ compiler::TacOpcode::Address, "%t0", "add", {}, {}, functionType, {} });
			caller.instructions.push_back({ compiler::TacOpcode::Return, {}, {}, {}, {}, intType, {} });
			compiler::TacModule module;
			module.functions.push_back(std::move(addFunction));
			module.functions.push_back(std::move(caller));

			auto emitter = compiler::createMasmEmitter(target);
			std::string output;
			std::string error;
			const auto addressInstruction = target == compiler::TargetArch::Masm64 ?
				"lea rax, __jwcc2_masm_proc_add" : "OFFSET __jwcc2_masm_proc_add";
			if (emitter == nullptr || !emitter->emit(module, output, error) ||
				output.find("ALIAS <add> = <__jwcc2_masm_proc_add>") == std::string::npos ||
				output.find("__jwcc2_masm_proc_add PROC") == std::string::npos ||
				output.find(addressInstruction) == std::string::npos)
			{
				Logger::WriteMessage(output.c_str());
				return false;
			}
		}
		return true;
	}

	bool TestMasmGlobalAlignment()
	{
		const auto targets = {
			std::pair{ compiler::TargetArch::Masm16, std::string_view("ALIGN 2\nPUBLIC wide_value\nwide_value DW 7") },
			std::pair{ compiler::TargetArch::Masm32, std::string_view("ALIGN 4\nPUBLIC wide_value\nwide_value DD 7") },
			std::pair{ compiler::TargetArch::Masm64, std::string_view("ALIGN 4\nPUBLIC wide_value\nwide_value DD 7") }
		};
		for (const auto& [target, alignedDefinition] : targets)
		{
			compiler::TargetInfo targetInfo(target);
			compiler::SemanticType charType;
			charType.kind = compiler::SemanticTypeKind::Integer;
			charType.scalar = compiler::ScalarType::Char;
			charType.layout = targetInfo.layoutOf(compiler::ScalarType::Char);
			compiler::SemanticType intType;
			intType.kind = compiler::SemanticTypeKind::Integer;
			intType.scalar = compiler::ScalarType::Int;
			intType.layout = targetInfo.layoutOf(compiler::ScalarType::Int);

			compiler::TacModule module;
			compiler::TacGlobal byteGlobal;
			byteGlobal.name = "byte_value";
			byteGlobal.type = charType;
			byteGlobal.initializerValue = 1;
			module.globals.push_back(std::move(byteGlobal));
			compiler::TacGlobal intGlobal;
			intGlobal.name = "wide_value";
			intGlobal.type = intType;
			intGlobal.initializerValue = 7;
			module.globals.push_back(std::move(intGlobal));
			compiler::SemanticType doubleType;
			doubleType.kind = compiler::SemanticTypeKind::Floating;
			doubleType.scalar = compiler::ScalarType::Double;
			doubleType.layout = targetInfo.layoutOf(compiler::ScalarType::Double);
			compiler::TacGlobal doubleGlobal;
			doubleGlobal.name = "double_value";
			doubleGlobal.type = doubleType;
			doubleGlobal.initializerFloatingValue = "1.5";
			module.globals.push_back(std::move(doubleGlobal));

			auto emitter = compiler::createMasmEmitter(target);
			std::string output;
			std::string error;
			if (emitter == nullptr || !emitter->emit(module, output, error) ||
				output.find("byte_value DB 1\n" + std::string(alignedDefinition)) == std::string::npos)
			{
				std::ofstream diagnostic("C:\\Temp\\compiler-wide-parameter.asm");
				diagnostic << output;
				return false;
			}
			const auto doubleAlignment = target == compiler::TargetArch::Masm32 ? 8 :
				target == compiler::TargetArch::Masm64 ? 8 : 2;
			if (output.find(std::format("ALIGN {}\nPUBLIC double_value\ndouble_value REAL8 1.5", doubleAlignment)) ==
				std::string::npos)
			{
				Logger::WriteMessage(output.c_str());
				return false;
			}
		}
		return true;
	}

	bool TestMasmFunctionStringsAndCompoundLiterals()
	{
		const auto input = std::filesystem::temp_directory_path() / "compiler-string-compound-test.c";
		const auto outputPath = std::filesystem::temp_directory_path() / "compiler-string-compound-test.asm";
		{
			std::ofstream file(input, std::ios::binary | std::ios::trunc);
			if (!file) return false;
			file << "int literal(void) { return \"A\\nB\"[1]; }\n"
				"int compound(void) { return ((int){ 11 }); }\n";
		}
		bool passed = true;
		for (const auto target : { compiler::TargetArch::Masm16, compiler::TargetArch::Masm32 })
		{
			compiler::CompilerOptions options;
			options.target = target;
			options.inputs.push_back(input);
			options.output = outputPath;
			if (compiler::runCompiler(options) != 0)
			{
				passed = false;
				break;
			}
			std::ifstream assemblyFile(outputPath, std::ios::binary);
			const std::string assembly((std::istreambuf_iterator<char>(assemblyFile)),
				std::istreambuf_iterator<char>());
			if (assembly.find("literal_str_") == std::string::npos ||
				assembly.find("compound-literal") != std::string::npos ||
				assembly.find("DB 65, 10, 66, 0") == std::string::npos ||
				assembly.find("_zero_") == std::string::npos)
			{
				passed = false;
				break;
			}
		}
		std::error_code error;
		std::filesystem::remove(input, error);
		std::filesystem::remove(outputPath, error);
		return passed;
	}

	bool TestCompilerFloatingLiterals()
	{
		const auto input = std::filesystem::temp_directory_path() / "compiler-floating-literals-test.c";
		const auto output = std::filesystem::temp_directory_path() / "compiler-floating-literals-test.asm";
		{
			std::ofstream file(input, std::ios::binary | std::ios::trunc);
			if (!file) return false;
			file << "float single(void) { return 1.5f; }\n"
				"double exponent(void) { return 1e2; }\n"
				"double arithmetic(double left, double right) { return left + right; }\n"
				"int integer(void) { return 42; }\n";
		}
		bool passed = true;
		for (const auto target : { compiler::TargetArch::Masm16, compiler::TargetArch::Masm32, compiler::TargetArch::Masm64 })
		{
			compiler::CompilerOptions options;
			options.target = target;
			options.inputs.push_back(input);
			options.output = output;
			if (compiler::runCompiler(options) != 0)
			{
				passed = false;
				break;
			}
			std::ifstream assemblyFile(output, std::ios::binary);
			const std::string assembly((std::istreambuf_iterator<char>(assemblyFile)),
				std::istreambuf_iterator<char>());
			const auto arithmeticStart = assembly.find("arithmetic PROC");
			const auto arithmeticEnd = assembly.find("arithmetic ENDP", arithmeticStart);
			if (assembly.find("single_fp_0 REAL4 1.5\n") == std::string::npos ||
				assembly.find("exponent_fp_0 REAL8 1.0E2\n") == std::string::npos ||
				arithmeticStart == std::string::npos || arithmeticEnd == std::string::npos ||
				assembly.find(target == compiler::TargetArch::Masm64 ? "addsd xmm0," : "faddp st(1), st(0)",
					arithmeticStart) == std::string::npos ||
				assembly.find("mov") == std::string::npos)
			{
				Logger::WriteMessage(assembly.c_str());
				passed = false;
				break;
			}
		}
		{
			std::ofstream file(input, std::ios::binary | std::ios::trunc);
			if (!file) passed = false;
			else file << "int invalid[1.5f];\n";
		}
		compiler::CompilerOptions invalidOptions;
		invalidOptions.inputs.push_back(input);
		invalidOptions.output = output;
		passed = passed && compiler::runCompiler(invalidOptions) != 0;
		std::error_code error;
		std::filesystem::remove(input, error);
		std::filesystem::remove(output, error);
		return passed;
	}

	bool TestMasmAggregateMemberCodegen()
	{
		for (const auto target : { compiler::TargetArch::Masm16, compiler::TargetArch::Masm32 })
		{
			compiler::TargetInfo targetInfo(target);
			compiler::SemanticType intType;
			intType.kind = compiler::SemanticTypeKind::Integer;
			intType.scalar = compiler::ScalarType::Int;
			intType.layout = targetInfo.layoutOf(compiler::ScalarType::Int);
			compiler::SemanticType aggregateType;
			aggregateType.kind = compiler::SemanticTypeKind::Aggregate;
			aggregateType.layout = compiler::TypeLayout{ intType.layout->size * 2, intType.layout->alignment };

			compiler::TacModule module;
			compiler::TacGlobal global;
			global.name = "aggregate_data";
			global.type = aggregateType;
			global.initializerData.assign(aggregateType.layout->size, 0);
			global.initializerData[0] = 1;
			global.initializerData[intType.layout->size] = 5;
			module.globals.push_back(std::move(global));

			compiler::TacFunction function;
			function.name = "member_value";
			function.type.kind = compiler::SemanticTypeKind::Function;
			function.type.returnType = std::make_shared<compiler::SemanticType>(intType);
			function.instructions.push_back({ compiler::TacOpcode::Address, "%t0", "object", {}, {}, aggregateType, {} });
			compiler::TacInstruction memberAddress{ compiler::TacOpcode::Binary, "%t1", "%t0", "field", "member-address", intType, {} };
			memberAddress.memberAccess = compiler::TacInstruction::MemberAccess{
				intType.layout->size, 3, 5, intType.layout->size, true };
			function.instructions.push_back(std::move(memberAddress));
			function.instructions.push_back({ compiler::TacOpcode::Load, "%t2", "%t1", {}, {}, intType, {} });
			function.instructions.push_back({ compiler::TacOpcode::Return, {}, "%t2", {}, {}, intType, {} });
			module.functions.push_back(std::move(function));

			auto emitter = compiler::createMasmEmitter(target);
			std::string output;
			std::string error;
			if (emitter == nullptr || !emitter->emit(module, output, error) ||
				output.find("aggregate_data DB 1") == std::string::npos ||
				output.find("member_value PROC") == std::string::npos ||
				output.find("shr ") == std::string::npos || output.find("and ") == std::string::npos)
			{
				return false;
			}
		}
		return true;
	}

	bool TestMasmLocalFrameAlignment()
	{
		for (const auto target : { compiler::TargetArch::Masm16, compiler::TargetArch::Masm32, compiler::TargetArch::Masm64 })
		{
			compiler::TargetInfo targetInfo(target);
			compiler::SemanticType charType;
			charType.kind = compiler::SemanticTypeKind::Integer;
			charType.scalar = compiler::ScalarType::Char;
			charType.layout = targetInfo.layoutOf(compiler::ScalarType::Char);
			compiler::SemanticType intType;
			intType.kind = compiler::SemanticTypeKind::Integer;
			intType.scalar = compiler::ScalarType::Int;
			intType.layout = targetInfo.layoutOf(compiler::ScalarType::Int);

			compiler::TacModule module;
			compiler::TacFunction function;
			function.name = "aligned_locals";
			function.type.kind = compiler::SemanticTypeKind::Function;
			function.type.returnType = std::make_shared<compiler::SemanticType>(intType);
			function.instructions.push_back({ compiler::TacOpcode::Address, "%t0", "small", {}, {}, charType, {} });
			function.instructions.push_back({ compiler::TacOpcode::Constant, "%t1", "1", {}, {}, intType, {} });
			function.instructions.push_back({ compiler::TacOpcode::Address, "%t2", "whole", {}, {}, intType, {} });
			function.instructions.push_back({ compiler::TacOpcode::Return, {}, "0", {}, {}, intType, {} });
			module.functions.push_back(std::move(function));

			auto emitter = compiler::createMasmEmitter(target);
			std::string output;
			std::string error;
			const auto pointerSize = targetInfo.layoutOf(compiler::ScalarType::Pointer)->size;
			const auto reservedOffset = target == compiler::TargetArch::Masm16 ? pointerSize : std::size_t{ 0 };
			const auto temporaryStart = ((reservedOffset + charType.layout->size + pointerSize - 1) /
				pointerSize) * pointerSize;
			const auto temporaryOffset = temporaryStart + pointerSize;
			const auto intTemporaryEnd = temporaryOffset + std::max(pointerSize, intType.layout->size);
			const auto alignedOffset = ((intTemporaryEnd + intType.layout->alignment - 1) /
				intType.layout->alignment * intType.layout->alignment) + intType.layout->size;
			if (emitter == nullptr || !emitter->emit(module, output, error) ||
				output.find(" - " + std::to_string(temporaryOffset) + "]") == std::string::npos ||
				output.find(" - " + std::to_string(alignedOffset) + "]") == std::string::npos)
			{
				return false;
			}
		}
		return true;
	}

	bool TestMasmWideScalarBoundaries(std::string& failure)
	{
		for (const auto target : { compiler::TargetArch::Masm16, compiler::TargetArch::Masm32 })
		{
			compiler::TargetInfo targetInfo(target);
			compiler::SemanticType wideType;
			wideType.kind = compiler::SemanticTypeKind::Integer;
			wideType.scalar = compiler::ScalarType::LongLong;
			wideType.layout = targetInfo.layoutOf(compiler::ScalarType::LongLong);
			auto emitter = compiler::createMasmEmitter(target);
			std::string output;
			std::string error;
			if (emitter == nullptr)
			{
				return false;
			}
			compiler::SemanticType unsignedWideType = wideType;
			unsignedWideType.isUnsigned = true;
			compiler::TacFunction unsignedConstantFunction;
			unsignedConstantFunction.name = "wide_unsigned_constant";
			unsignedConstantFunction.type.kind = compiler::SemanticTypeKind::Function;
			unsignedConstantFunction.instructions.push_back({ compiler::TacOpcode::Constant, "%t0",
				"18446744073709551615", {}, {}, unsignedWideType, {} });
			compiler::TacModule unsignedConstantModule;
			unsignedConstantModule.functions.push_back(std::move(unsignedConstantFunction));
			if (!emitter->emit(unsignedConstantModule, output, error) ||
				output.find(target == compiler::TargetArch::Masm16 ? "mov ax, 65535" : "mov eax, 4294967295") == std::string::npos)
			{
				failure = std::format("wide unsigned constant emission failed for target {}: {}\n{}",
					static_cast<int>(target), error, output);
				return false;
			}
			compiler::TacModule parameterModule;
			compiler::TacFunction parameterFunction;
			parameterFunction.name = "wide_parameter";
			parameterFunction.type.kind = compiler::SemanticTypeKind::Function;
			parameterFunction.type.returnType = std::make_shared<compiler::SemanticType>();
			parameterFunction.type.returnType->kind = compiler::SemanticTypeKind::Void;
			parameterFunction.parameters.emplace_back("value", wideType);
			parameterFunction.instructions.push_back({ compiler::TacOpcode::Address, "%t0", "value", {}, {}, wideType, {} });
			parameterFunction.instructions.push_back({ compiler::TacOpcode::Constant, "%t1", "4294967296", {}, {}, wideType, {} });
			parameterFunction.instructions.push_back({ compiler::TacOpcode::Store, {}, "%t0", "%t1", {}, wideType, {} });
			parameterFunction.instructions.push_back({ compiler::TacOpcode::Load, "%t2", "%t0", {}, {}, wideType, {} });
			parameterModule.functions.push_back(std::move(parameterFunction));
			const auto firstIncoming = target == compiler::TargetArch::Masm16 ?
				std::string_view("WORD PTR [bp + 4]") : std::string_view("DWORD PTR [ebp + 8]");
			const auto secondIncoming = target == compiler::TargetArch::Masm16 ?
				std::string_view("WORD PTR [bp + 6]") : std::string_view("DWORD PTR [ebp + 12]");
			if (!emitter->emit(parameterModule, output, error) ||
				output.find(firstIncoming) == std::string::npos || output.find(secondIncoming) == std::string::npos)
			{
				failure = std::format("wide parameter ingress failed for target {}: {}\n{}",
					static_cast<int>(target), error, output);
				return false;
			}
			const auto parameterOutput = output;
			compiler::TacFunction unaryFunction;
			unaryFunction.name = "wide_unary";
			unaryFunction.type.kind = compiler::SemanticTypeKind::Function;
			unaryFunction.instructions.push_back({ compiler::TacOpcode::Constant, "%t0", "4294967296", {}, {}, wideType, {} });
			for (const auto [token, result] : std::array{
				std::pair{ compiler::TokenKind::Plus, "%t1" },
				std::pair{ compiler::TokenKind::Minus, "%t2" },
				std::pair{ compiler::TokenKind::Tilde, "%t3" } })
			{
				unaryFunction.instructions.push_back({ compiler::TacOpcode::Unary, result, "%t0", {},
					std::to_string(static_cast<int>(token)), wideType, {} });
			}
			compiler::TacModule unaryModule;
			unaryModule.functions.push_back(std::move(unaryFunction));
			const auto chunkName = target == compiler::TargetArch::Masm16 ? "WORD" : "DWORD";
			const auto chunkRegister = target == compiler::TargetArch::Masm16 ? "ax" : "eax";
			if (!emitter->emit(unaryModule, output, error) ||
				output.find(std::format("not {}", chunkRegister)) == std::string::npos ||
				output.find(std::format("add {} PTR [", chunkName)) == std::string::npos ||
				output.find(std::format("adc {} PTR [", chunkName)) == std::string::npos)
			{
				failure = std::format("wide unary emission failed for target {}: {}\n{}",
					static_cast<int>(target), error, output);
				return false;
			}
			compiler::SemanticType booleanType;
			booleanType.kind = compiler::SemanticTypeKind::Boolean;
			booleanType.layout = targetInfo.layoutOf(compiler::ScalarType::Bool);
			compiler::TacFunction logicalNotFunction;
			logicalNotFunction.name = "wide_logical_not";
			logicalNotFunction.type.kind = compiler::SemanticTypeKind::Function;
			logicalNotFunction.instructions.push_back({ compiler::TacOpcode::Constant, "%t0", "4294967296", {}, {}, wideType, {} });
			logicalNotFunction.instructions.push_back({ compiler::TacOpcode::Unary, "%t1", "%t0", {},
				std::to_string(static_cast<int>(compiler::TokenKind::Bang)), booleanType, {} });
			compiler::TacModule logicalNotModule;
			logicalNotModule.functions.push_back(std::move(logicalNotFunction));
			if (!emitter->emit(logicalNotModule, output, error) ||
				output.find(std::format("mov {}, {} PTR [", chunkRegister, chunkName)) == std::string::npos ||
				output.find(std::format("or {}, {} PTR [", chunkRegister, chunkName)) == std::string::npos ||
				output.find(std::format("cmp {}, 0\nsetz al\nmovzx {}, al", chunkRegister, chunkRegister)) == std::string::npos)
			{
				failure = std::format("wide logical-not emission failed for target {}: {}\n{}",
					static_cast<int>(target), error, output);
				return false;
			}
			compiler::TacFunction branchFunction;
			branchFunction.name = "wide_branch";
			branchFunction.type.kind = compiler::SemanticTypeKind::Function;
			branchFunction.instructions.push_back({ compiler::TacOpcode::Constant, "%t0", "4294967296", {}, {}, wideType, {} });
			branchFunction.instructions.push_back({ compiler::TacOpcode::Branch, {}, "%t0", "label:nonzero", "label:zero", {}, {} });
			branchFunction.instructions.push_back({ compiler::TacOpcode::Label, {}, "label:nonzero", {}, {}, {}, {} });
			branchFunction.instructions.push_back({ compiler::TacOpcode::Label, {}, "label:zero", {}, {}, {}, {} });
			compiler::TacModule branchModule;
			branchModule.functions.push_back(std::move(branchFunction));
			if (!emitter->emit(branchModule, output, error) ||
				output.find(std::format("mov {}, {} PTR [", chunkRegister, chunkName)) == std::string::npos ||
				output.find(std::format("or {}, {} PTR [", chunkRegister, chunkName)) == std::string::npos ||
				output.find(std::format("cmp {}, 0\njne wide_branch_user_nonzero\njmp wide_branch_user_zero", chunkRegister)) == std::string::npos)
			{
				failure = std::format("wide branch condition emission failed for target {}: {}\n{}",
					static_cast<int>(target), error, output);
				return false;
			}
			compiler::TacModule callModule;
			compiler::TacFunction callFunction;
			callFunction.name = "wide_call_result";
			callFunction.type.kind = compiler::SemanticTypeKind::Function;
			callFunction.type.returnType = std::make_shared<compiler::SemanticType>(wideType);
			compiler::SemanticType calleeType;
			calleeType.kind = compiler::SemanticTypeKind::Function;
			calleeType.returnType = std::make_shared<compiler::SemanticType>(wideType);
			callFunction.instructions.push_back({ compiler::TacOpcode::Address, "%t0", "wide_callee", {}, {}, calleeType, {} });
			callFunction.instructions.push_back({ compiler::TacOpcode::Constant, "%t1", "4294967296", {}, {}, wideType, {} });
			callFunction.instructions.push_back({ compiler::TacOpcode::Call, "%t2", "%t0", "%t1", {}, wideType, {} });
			callFunction.instructions.push_back({ compiler::TacOpcode::Return, {}, "%t2", {}, {}, wideType, {} });
			callModule.functions.push_back(std::move(callFunction));
			if (!emitter->emit(callModule, output, error) ||
				output.find(target == compiler::TargetArch::Masm16 ? "add sp, 8" : "add esp, 8") == std::string::npos ||
				(target == compiler::TargetArch::Masm16 &&
					(output.find("mov ax, WORD PTR [bp -") == std::string::npos ||
						output.find("mov WORD PTR [bp -") == std::string::npos ||
						output.find("mov ax, WORD PTR [bp -") == std::string::npos ||
						output.find("mov bx, WORD PTR [bp -") == std::string::npos ||
						output.find("mov cx, WORD PTR [bp -") == std::string::npos ||
						output.find("mov dx, WORD PTR [bp -") == std::string::npos)) ||
				(target == compiler::TargetArch::Masm32 &&
					(output.find("push eax") == std::string::npos ||
						output.find("mov eax, DWORD PTR [ebp -") == std::string::npos ||
						output.find("mov edx, DWORD PTR [ebp -") == std::string::npos)))
			{
				failure = std::format("wide call/return ABI emission failed for target {}: {}\n{}",
					static_cast<int>(target), error, output);
				return false;
			}
			if (target == compiler::TargetArch::Masm32 &&
				(parameterOutput.find("mov DWORD PTR [ecx], edx") == std::string::npos ||
					parameterOutput.find("mov DWORD PTR [ecx + 4], eax") == std::string::npos ||
					parameterOutput.find("mov edx, DWORD PTR [ecx + 4]") == std::string::npos))
			{
				failure = std::format("Masm32 wide memory operation output mismatch:\n{}", parameterOutput);
				return false;
			}
			if (target == compiler::TargetArch::Masm16 &&
				(parameterOutput.find("WORD PTR [bp + 8]") == std::string::npos ||
					parameterOutput.find("WORD PTR [bp + 10]") == std::string::npos ||
					parameterOutput.find("mov ax, 1\nmov WORD PTR [bp - ") == std::string::npos ||
					parameterOutput.find(" + 4], ax") == std::string::npos ||
					parameterOutput.find("mov WORD PTR [bx + 6], ax") == std::string::npos ||
					parameterOutput.find("mov WORD PTR [bx + 4], ax") == std::string::npos ||
					parameterOutput.find("mov WORD PTR [bx + 2], ax") == std::string::npos ||
					parameterOutput.find("mov WORD PTR [bx + 0], ax") == std::string::npos ||
					parameterOutput.find("mov ax, WORD PTR [bx + 0]\nmov WORD PTR [bp -") == std::string::npos ||
					parameterOutput.find("mov ax, WORD PTR [bx + 2]\nmov WORD PTR [bp -") == std::string::npos ||
					parameterOutput.find("mov ax, WORD PTR [bx + 4]\nmov WORD PTR [bp -") == std::string::npos ||
					parameterOutput.find("mov ax, WORD PTR [bx + 6]\nmov WORD PTR [bp -") == std::string::npos))
			{
				failure = std::format("Masm16 chunk output mismatch:\n{}", parameterOutput);
				return false;
			}
		}
		for (const auto target : { compiler::TargetArch::Masm16, compiler::TargetArch::Masm32, compiler::TargetArch::Masm64 })
		{
			compiler::TargetInfo targetInfo(target);
			compiler::SemanticType wideType;
			wideType.kind = compiler::SemanticTypeKind::Integer;
			wideType.scalar = compiler::ScalarType::LongLong;
			wideType.layout = targetInfo.layoutOf(compiler::ScalarType::LongLong);
			compiler::TacModule globalModule;
			compiler::TacGlobal wideGlobal;
			wideGlobal.name = "wide_global";
			wideGlobal.type = wideType;
			wideGlobal.initializerValue = 4294967296LL;
			globalModule.globals.push_back(std::move(wideGlobal));
			auto emitter = compiler::createMasmEmitter(target);
			std::string output;
			std::string error;
			if (emitter == nullptr || !emitter->emit(globalModule, output, error) ||
				output.find("wide_global DQ 4294967296") == std::string::npos)
			{
				failure = std::format("wide global emission failed for target {}: {}\n{}",
					static_cast<int>(target), error, output);
				return false;
			}
			compiler::TacModule module;
			compiler::TacFunction function;
			function.name = "wide_value";
			function.type.kind = compiler::SemanticTypeKind::Function;
			function.type.returnType = std::make_shared<compiler::SemanticType>(wideType);
			function.instructions.push_back({ compiler::TacOpcode::Constant, "%t0", "4294967296", {}, {}, wideType, {} });
			function.instructions.push_back({ compiler::TacOpcode::Constant, "%t1", "7", {}, {}, wideType, {} });
			function.instructions.push_back({ compiler::TacOpcode::Binary, "%t2", "%t0", "%t1",
				std::to_string(static_cast<int>(compiler::TokenKind::Plus)), wideType, {} });
			function.instructions.push_back({ compiler::TacOpcode::Binary, "%t3", "%t2", "%t1",
				std::to_string(static_cast<int>(compiler::TokenKind::Minus)), wideType, {} });
			if (target == compiler::TargetArch::Masm64)
			{
				function.instructions.push_back({ compiler::TacOpcode::Return, {}, "%t3", {}, {}, wideType, {} });
			}
			module.functions.push_back(std::move(function));

			const bool succeeded = emitter != nullptr && emitter->emit(module, output, error);
			if (target == compiler::TargetArch::Masm64)
			{
				if (!succeeded || output.find("4294967296") == std::string::npos ||
					output.find("QWORD PTR") == std::string::npos || output.find("add rax") == std::string::npos)
				{
					failure = std::format("Masm64 wide arithmetic emission failed: {}\n{}", error, output);
					return false;
				}
			}
			else if (target == compiler::TargetArch::Masm32)
			{
				if (!succeeded || output.find("adc edx") == std::string::npos ||
					output.find("sbb edx") == std::string::npos || output.find("mov eax, 1") == std::string::npos)
				{
					failure = std::format("Masm32 wide arithmetic emission failed: {}\n{}", error, output);
					return false;
				}
				compiler::TacFunction multiplicationFunction;
				multiplicationFunction.name = "wide_multiply32";
				multiplicationFunction.type.kind = compiler::SemanticTypeKind::Function;
				multiplicationFunction.instructions.push_back({ compiler::TacOpcode::Constant, "%t0", "4294967295", {}, {}, wideType, {} });
				multiplicationFunction.instructions.push_back({ compiler::TacOpcode::Constant, "%t1", "4294967297", {}, {}, wideType, {} });
				multiplicationFunction.instructions.push_back({ compiler::TacOpcode::Binary, "%t2", "%t0", "%t1",
					std::to_string(static_cast<int>(compiler::TokenKind::Star)), wideType, {} });
				compiler::TacModule multiplicationModule;
				multiplicationModule.functions.push_back(std::move(multiplicationFunction));
				if (!emitter->emit(multiplicationModule, output, error) ||
					output.find("mul WORD PTR [ebp -") == std::string::npos ||
					output.find("adc WORD PTR [ebp -") == std::string::npos)
				{
					failure = std::format("Masm32 wide multiplication output mismatch: {}\n{}", error, output);
					return false;
				}
				compiler::SemanticType booleanType;
				booleanType.kind = compiler::SemanticTypeKind::Boolean;
				booleanType.layout = targetInfo.layoutOf(compiler::ScalarType::Bool);
				compiler::TacFunction comparisonFunction;
				comparisonFunction.name = "wide_compare32";
				comparisonFunction.type.kind = compiler::SemanticTypeKind::Function;
				comparisonFunction.instructions.push_back({ compiler::TacOpcode::Constant, "%t0", "1", {}, {}, wideType, {} });
				comparisonFunction.instructions.push_back({ compiler::TacOpcode::Constant, "%t1", "2", {}, {}, wideType, {} });
				const auto addComparison = [&comparisonFunction, &booleanType](compiler::TokenKind token,
					std::string result, bool isUnsigned)
				{
					comparisonFunction.instructions.push_back({ compiler::TacOpcode::Binary, std::move(result), "%t0", "%t1",
						std::to_string(static_cast<int>(token)), booleanType, {} });
					comparisonFunction.instructions.back().comparisonIsUnsigned = isUnsigned;
				};
				addComparison(compiler::TokenKind::EqualEqual, "%t2", false);
				addComparison(compiler::TokenKind::NotEqual, "%t3", false);
				addComparison(compiler::TokenKind::Less, "%t4", false);
				addComparison(compiler::TokenKind::Less, "%t5", true);
				addComparison(compiler::TokenKind::LessEqual, "%t6", false);
				addComparison(compiler::TokenKind::Greater, "%t7", false);
				addComparison(compiler::TokenKind::GreaterEqual, "%t8", false);
				compiler::TacModule comparisonModule;
				comparisonModule.functions.push_back(std::move(comparisonFunction));
				if (!emitter->emit(comparisonModule, output, error) ||
					output.find("cmp eax, DWORD PTR [ebp -") == std::string::npos ||
					output.find("jl wide_compare32_widecmp_4_true") == std::string::npos ||
					output.find("jb wide_compare32_widecmp_5_true") == std::string::npos ||
					output.find("jg wide_compare32_widecmp_7_true") == std::string::npos ||
					output.find("jne wide_compare32_widecmp_2_cmp_false") == std::string::npos ||
					output.find("jne wide_compare32_widecmp_3_true") == std::string::npos ||
					output.find("wide_compare32_widecmp_2_cmp_done:") == std::string::npos)
				{
					failure = std::format("Masm32 wide comparison output mismatch: {}\n{}", error, output);
					return false;
				}
				compiler::TacFunction bitwiseFunction;
				bitwiseFunction.name = "wide_bitwise32";
				bitwiseFunction.type.kind = compiler::SemanticTypeKind::Function;
				bitwiseFunction.instructions.push_back({ compiler::TacOpcode::Constant, "%t0", "4294967295", {}, {}, wideType, {} });
				bitwiseFunction.instructions.push_back({ compiler::TacOpcode::Constant, "%t1", "2863311530", {}, {}, wideType, {} });
				const std::array bitwiseTokens{ compiler::TokenKind::Ampersand, compiler::TokenKind::Pipe, compiler::TokenKind::Caret };
				for (std::size_t index = 0; index < bitwiseTokens.size(); ++index)
				{
					bitwiseFunction.instructions.push_back({ compiler::TacOpcode::Binary, std::format("%t{}", index + 2), "%t0", "%t1",
						std::to_string(static_cast<int>(bitwiseTokens[index])), wideType, {} });
				}
				compiler::TacModule bitwiseModule;
				bitwiseModule.functions.push_back(std::move(bitwiseFunction));
				if (!emitter->emit(bitwiseModule, output, error) ||
					output.find("and eax, DWORD PTR [ebp -") == std::string::npos ||
					output.find("or eax, DWORD PTR [ebp -") == std::string::npos ||
					output.find("xor eax, DWORD PTR [ebp -") == std::string::npos ||
					output.find("mov DWORD PTR [ebp -") == std::string::npos)
				{
					failure = std::format("Masm32 wide bitwise output mismatch: {}\n{}", error, output);
					return false;
				}
				auto unsignedWideType = wideType;
				unsignedWideType.isUnsigned = true;
				auto shiftCountType = compiler::SemanticType{};
				shiftCountType.kind = compiler::SemanticTypeKind::Integer;
				shiftCountType.scalar = compiler::ScalarType::Int;
				shiftCountType.layout = targetInfo.layoutOf(compiler::ScalarType::Int);
				compiler::TacFunction shiftFunction;
				shiftFunction.name = "wide_shift32";
				shiftFunction.type.kind = compiler::SemanticTypeKind::Function;
				shiftFunction.instructions.push_back({ compiler::TacOpcode::Constant, "%t0", "4294967295", {}, {}, wideType, {} });
				shiftFunction.instructions.push_back({ compiler::TacOpcode::Constant, "%t1", "31", {}, {}, shiftCountType, {} });
				shiftFunction.instructions.push_back({ compiler::TacOpcode::Binary, "%t2", "%t0", "%t1",
					std::to_string(static_cast<int>(compiler::TokenKind::ShiftLeft)), wideType, {} });
				shiftFunction.instructions.push_back({ compiler::TacOpcode::Constant, "%t3", "33", {}, {}, shiftCountType, {} });
				shiftFunction.instructions.push_back({ compiler::TacOpcode::Binary, "%t4", "%t0", "%t3",
					std::to_string(static_cast<int>(compiler::TokenKind::ShiftRight)), wideType, {} });
				shiftFunction.instructions.push_back({ compiler::TacOpcode::Constant, "%t5", "33", {}, {}, shiftCountType, {} });
				shiftFunction.instructions.push_back({ compiler::TacOpcode::Binary, "%t6", "%t0", "%t5",
					std::to_string(static_cast<int>(compiler::TokenKind::ShiftRight)), unsignedWideType, {} });
				compiler::TacModule shiftModule;
				shiftModule.functions.push_back(std::move(shiftFunction));
				const auto shiftSucceeded = emitter->emit(shiftModule, output, error);
				const auto arithmeticShiftPosition = output.find("sar DWORD PTR [ebp -");
				const auto arithmeticCarryPosition = output.find("rcr DWORD PTR [ebp -", arithmeticShiftPosition);
				const auto logicalShiftPosition = output.find("shr DWORD PTR [ebp -", arithmeticCarryPosition);
				const auto logicalCarryPosition = output.find("rcr DWORD PTR [ebp -", logicalShiftPosition);
				if (!shiftSucceeded ||
					output.find("and ecx, 63") == std::string::npos ||
					output.find("shl DWORD PTR [ebp -") == std::string::npos ||
					output.find("sar DWORD PTR [ebp -") == std::string::npos ||
					output.find("shr DWORD PTR [ebp -") == std::string::npos ||
					arithmeticShiftPosition == std::string::npos || arithmeticCarryPosition == std::string::npos ||
					logicalShiftPosition == std::string::npos || logicalCarryPosition == std::string::npos)
				{
					failure = std::format("Masm32 wide shift output mismatch: {}\n{}", error, output);
					return false;
				}
			}
			else if (target == compiler::TargetArch::Masm16)
			{
				if (!succeeded || output.find("add ax, WORD PTR") == std::string::npos ||
					output.find("adc ax, WORD PTR") == std::string::npos ||
					output.find("sub ax, WORD PTR") == std::string::npos ||
					output.find("sbb ax, WORD PTR") == std::string::npos)
				{
					failure = std::format("Masm16 wide arithmetic emission failed: {}\n{}", error, output);
					return false;
				}
			}
			else if (succeeded || error.find("wider than the target register") == std::string::npos)
			{
					failure = std::format("Masm16 wide multiplication emission failed: {}\n{}", error, output);
				return false;
			}
			if (target == compiler::TargetArch::Masm16)
			{
				compiler::TacFunction arithmeticFunction;
				arithmeticFunction.name = "unsupported_wide_arithmetic16";
				arithmeticFunction.type.kind = compiler::SemanticTypeKind::Function;
				arithmeticFunction.instructions.push_back({ compiler::TacOpcode::Constant, "%t0", "1", {}, {}, wideType, {} });
				arithmeticFunction.instructions.push_back({ compiler::TacOpcode::Constant, "%t1", "2", {}, {}, wideType, {} });
				arithmeticFunction.instructions.push_back({ compiler::TacOpcode::Binary, "%t2", "%t0", "%t1",
					std::to_string(static_cast<int>(compiler::TokenKind::Star)), wideType, {} });
				compiler::TacModule arithmeticModule;
				arithmeticModule.functions.push_back(std::move(arithmeticFunction));
				if (!emitter->emit(arithmeticModule, output, error) ||
					output.find("mul WORD PTR [bp -") == std::string::npos ||
					output.find("adc WORD PTR [bp -") == std::string::npos)
				{
					failure = std::format("Masm16 wide multiplication output mismatch: {}\n{}", error, output);
					return false;
				}
				compiler::SemanticType booleanType;
				booleanType.kind = compiler::SemanticTypeKind::Boolean;
				booleanType.layout = targetInfo.layoutOf(compiler::ScalarType::Bool);
				compiler::TacFunction comparisonFunction;
				comparisonFunction.name = "wide_compare";
				comparisonFunction.type.kind = compiler::SemanticTypeKind::Function;
				comparisonFunction.instructions.push_back({ compiler::TacOpcode::Constant, "%t0", "1", {}, {}, wideType, {} });
				comparisonFunction.instructions.push_back({ compiler::TacOpcode::Constant, "%t1", "2", {}, {}, wideType, {} });
				const auto addComparison = [&comparisonFunction, &booleanType](compiler::TokenKind token,
					std::string result, bool isUnsigned)
				{
					comparisonFunction.instructions.push_back({ compiler::TacOpcode::Binary, std::move(result), "%t0", "%t1",
						std::to_string(static_cast<int>(token)), booleanType, {} });
					comparisonFunction.instructions.back().comparisonIsUnsigned = isUnsigned;
				};
				addComparison(compiler::TokenKind::EqualEqual, "%t2", false);
				addComparison(compiler::TokenKind::NotEqual, "%t3", false);
				addComparison(compiler::TokenKind::Less, "%t4", false);
				addComparison(compiler::TokenKind::Less, "%t5", true);
				addComparison(compiler::TokenKind::LessEqual, "%t6", false);
				addComparison(compiler::TokenKind::Greater, "%t7", false);
				addComparison(compiler::TokenKind::GreaterEqual, "%t8", false);
				compiler::TacModule comparisonModule;
				comparisonModule.functions.push_back(std::move(comparisonFunction));
				if (!emitter->emit(comparisonModule, output, error) ||
					output.find("cmp ax, WORD PTR [bp -") == std::string::npos ||
					output.find("jl wide_compare_widecmp_4_true") == std::string::npos ||
					output.find("jb wide_compare_widecmp_5_true") == std::string::npos ||
					output.find("jg wide_compare_widecmp_7_true") == std::string::npos ||
					output.find("jne wide_compare_widecmp_2_cmp_false") == std::string::npos ||
					output.find("jne wide_compare_widecmp_3_true") == std::string::npos ||
					output.find("wide_compare_widecmp_2_cmp_done:") == std::string::npos)
				{
					failure = std::format("Masm16 wide comparison output mismatch:\n{}", output);
					return false;
				}
				compiler::TacFunction bitwiseFunction;
				bitwiseFunction.name = "wide_bitwise16";
				bitwiseFunction.type.kind = compiler::SemanticTypeKind::Function;
				bitwiseFunction.instructions.push_back({ compiler::TacOpcode::Constant, "%t0", "4294967295", {}, {}, wideType, {} });
				bitwiseFunction.instructions.push_back({ compiler::TacOpcode::Constant, "%t1", "2863311530", {}, {}, wideType, {} });
				const std::array bitwiseTokens{ compiler::TokenKind::Ampersand, compiler::TokenKind::Pipe, compiler::TokenKind::Caret };
				for (std::size_t index = 0; index < bitwiseTokens.size(); ++index)
				{
					bitwiseFunction.instructions.push_back({ compiler::TacOpcode::Binary, std::format("%t{}", index + 2), "%t0", "%t1",
						std::to_string(static_cast<int>(bitwiseTokens[index])), wideType, {} });
				}
				compiler::TacModule bitwiseModule;
				bitwiseModule.functions.push_back(std::move(bitwiseFunction));
				if (!emitter->emit(bitwiseModule, output, error) ||
					output.find("and ax, WORD PTR [bp -") == std::string::npos ||
					output.find("or ax, WORD PTR [bp -") == std::string::npos ||
					output.find("xor ax, WORD PTR [bp -") == std::string::npos ||
					output.find("mov WORD PTR [bp -") == std::string::npos)
				{
					failure = std::format("Masm16 wide bitwise output mismatch: {}\n{}", error, output);
					return false;
				}
			}
		}
		compiler::TargetInfo targetInfo(compiler::TargetArch::Masm64);
		compiler::SemanticType unsignedWideType;
		unsignedWideType.kind = compiler::SemanticTypeKind::Integer;
		unsignedWideType.scalar = compiler::ScalarType::LongLong;
		unsignedWideType.isUnsigned = true;
		unsignedWideType.layout = targetInfo.layoutOf(compiler::ScalarType::LongLong);
		compiler::TacFunction function;
		function.name = "wide_unsigned_constant64";
		function.type.kind = compiler::SemanticTypeKind::Function;
		function.instructions.push_back({ compiler::TacOpcode::Constant, "%t0", "18446744073709551615", {}, {}, unsignedWideType, {} });
		compiler::TacModule module;
		module.functions.push_back(std::move(function));
		auto emitter = compiler::createMasmEmitter(compiler::TargetArch::Masm64);
		std::string output;
		std::string error;
		if (emitter == nullptr || !emitter->emit(module, output, error) ||
			output.find("mov rax, 18446744073709551615") == std::string::npos)
		{
			failure = std::format("Masm64 wide unsigned constant emission failed: {}\n{}", error, output);
			return false;
		}
		return true;
	}

	bool TestMasmFloatingPointSupportBoundaries(std::string& failure)
	{
		const auto fail = [&failure](std::string_view message)
		{
			failure = message;
			return false;
		};
		compiler::SemanticType floatType;
		floatType.kind = compiler::SemanticTypeKind::Floating;
		floatType.scalar = compiler::ScalarType::Float;
		floatType.layout = compiler::TypeLayout{ 4, 4 };
		compiler::TacModule module;
		compiler::TacGlobal initialized;
		initialized.name = "floating_global";
		initialized.type = floatType;
		initialized.initializerFloatingValue = "1.5";
		module.globals.push_back(initialized);
		compiler::TacGlobal zeroInitialized;
		zeroInitialized.name = "zero_floating_global";
		zeroInitialized.type = floatType;
		module.globals.push_back(zeroInitialized);
		auto emitter = compiler::createMasmEmitter(compiler::TargetArch::Masm32);
		std::string output;
		std::string error;
		const auto emitCurrentModule = [&]() { return emitter != nullptr && emitter->emit(module, output, error); };
		if (!emitCurrentModule() ||
			output.find("floating_global REAL4 1.5") == std::string::npos ||
			output.find("zero_floating_global DB 4 DUP (0)") == std::string::npos)
		{
			return fail(std::format("REAL4 or zero-global emission failed: {}", error));
		}

		module.globals.clear();
		compiler::TacGlobal doubleGlobal;
		doubleGlobal.name = "double_global";
		doubleGlobal.type = floatType;
		doubleGlobal.type.scalar = compiler::ScalarType::Double;
		doubleGlobal.type.layout = compiler::TypeLayout{ 8, 8 };
		doubleGlobal.initializerFloatingValue = "2.25";
		module.globals.push_back(std::move(doubleGlobal));
		if (!emitter->emit(module, output, error) || output.find("double_global REAL8 2.25") == std::string::npos)
		{
			return fail(std::format("REAL8 global emission failed: {}", error));
		}

		module.globals.clear();
		compiler::TacFunction function;
		function.name = "floating_value";
		function.type.kind = compiler::SemanticTypeKind::Function;
		function.type.returnType = std::make_shared<compiler::SemanticType>(floatType);
		function.instructions.push_back({ compiler::TacOpcode::Constant, "%t0", "1.5", {}, "float-constant", floatType, {} });
		function.instructions.push_back({ compiler::TacOpcode::Return, {}, "%t0", {}, {}, floatType, {} });
		module.functions.push_back(std::move(function));
		if (emitter == nullptr || !emitter->emit(module, output, error) ||
			output.find("floating_value_fp_0 REAL4 1.5") == std::string::npos ||
			output.find("fld DWORD PTR floating_value_fp_0") == std::string::npos ||
			output.find("fld DWORD PTR [ebp -") == std::string::npos)
		{
			return fail(std::format("x87 float constant/return emission failed: {}", error));
		}

		module.functions.clear();
		function.name = "floating_value64";
		function.type.returnType = std::make_shared<compiler::SemanticType>(floatType);
		function.instructions.clear();
		function.instructions.push_back({ compiler::TacOpcode::Constant, "%t0", "1.5", {}, "float-constant", floatType, {} });
		function.instructions.push_back({ compiler::TacOpcode::Return, {}, "%t0", {}, {}, floatType, {} });
		module.functions.push_back(std::move(function));
		emitter = compiler::createMasmEmitter(compiler::TargetArch::Masm64);
		if (emitter == nullptr || !emitter->emit(module, output, error) ||
			output.find("floating_value64_fp_0 REAL4 1.5") == std::string::npos ||
			output.find("movss xmm0, DWORD PTR floating_value64_fp_0") == std::string::npos ||
			output.find("movss DWORD PTR [rbp -") == std::string::npos)
		{
			return fail(std::format("x64 float constant/return emission failed: {}", error));
		}
		function.instructions.clear();
		function.instructions.push_back({ compiler::TacOpcode::Constant, "%t0", "0x1.8p+0", {},
			"float-constant", floatType, {} });
		module.functions.front().instructions = function.instructions;
		if (emitter->emit(module, output, error) ||
			error != "floating constant '0x1.8p+0' is not supported by the MASM emitter")
		{
			return fail(std::format("hexadecimal floating constant was not rejected clearly: {}\n{}", error, output));
		}
		module.functions.clear();
		function = {};
		function.name = "floating_unary64";
		function.type.kind = compiler::SemanticTypeKind::Function;
		function.type.returnType = std::make_shared<compiler::SemanticType>(floatType);
		function.instructions.push_back({ compiler::TacOpcode::Constant, "%t0", "1.5", {}, "float-constant", floatType, {} });
		function.instructions.push_back({ compiler::TacOpcode::Unary, "%t1", "%t0", {},
			std::to_string(static_cast<int>(compiler::TokenKind::Minus)), floatType, {} });
		function.instructions.push_back({ compiler::TacOpcode::Unary, "%t2", "%t1", {},
			std::to_string(static_cast<int>(compiler::TokenKind::Plus)), floatType, {} });
		function.instructions.push_back({ compiler::TacOpcode::Return, {}, "%t2", {}, {}, floatType, {} });
		module.functions.push_back(std::move(function));
		if (!emitter->emit(module, output, error) || output.find("mov r10d, 80000000h") == std::string::npos ||
			output.find("movd xmm1, r10d") == std::string::npos || output.find("xorps xmm0, xmm1") == std::string::npos)
		{
			return fail(std::format("x64 floating unary emission failed: {}\n{}", error, output));
		}
		module.functions.clear();
		function = {};
		function.name = "floating_not64";
		function.type.kind = compiler::SemanticTypeKind::Function;
		compiler::SemanticType floatingBooleanType;
		floatingBooleanType.kind = compiler::SemanticTypeKind::Boolean;
		floatingBooleanType.layout = compiler::TypeLayout{ 1, 1 };
		function.instructions.push_back({ compiler::TacOpcode::Constant, "%t0", "-0.0", {}, "float-constant", floatType, {} });
		function.instructions.push_back({ compiler::TacOpcode::Unary, "%t1", "%t0", {},
			std::to_string(static_cast<int>(compiler::TokenKind::Bang)), floatingBooleanType, {} });
		module.functions.push_back(std::move(function));
		if (!emitter->emit(module, output, error) || output.find("ucomiss xmm0, xmm1") == std::string::npos ||
			output.find("setz al\nsetnp dl\nand al, dl") == std::string::npos)
		{
			return fail(std::format("x64 floating logical-not emission failed: {}\n{}", error, output));
		}
		module.functions.clear();
		function = {};
		function.name = "floating_branch64";
		function.type.kind = compiler::SemanticTypeKind::Function;
		function.instructions.push_back({ compiler::TacOpcode::Constant, "%t0", "-0.0", {}, "float-constant", floatType, {} });
		function.instructions.push_back({ compiler::TacOpcode::Branch, {}, "%t0", "label:nonzero", "label:zero", {}, {} });
		function.instructions.push_back({ compiler::TacOpcode::Label, {}, "label:nonzero", {}, {}, {}, {} });
		function.instructions.push_back({ compiler::TacOpcode::Label, {}, "label:zero", {}, {}, {}, {} });
		module.functions.push_back(std::move(function));
		if (!emitter->emit(module, output, error) || output.find("ucomiss xmm0, xmm1") == std::string::npos ||
			output.find("jne floating_branch64_user_nonzero\njp floating_branch64_user_nonzero\njmp floating_branch64_user_zero") == std::string::npos)
		{
			return fail(std::format("x64 floating branch emission failed: {}\n{}", error, output));
		}

		module.functions.clear();
		function.name = "floating_arithmetic";
		function.type.returnType = std::make_shared<compiler::SemanticType>(floatType);
		function.instructions.clear();
		for (const auto token : { compiler::TokenKind::Plus, compiler::TokenKind::Minus,
			compiler::TokenKind::Star, compiler::TokenKind::Slash })
		{
			function.instructions.push_back({ compiler::TacOpcode::Constant, "%t0", "1.5", {}, "float-constant", floatType, {} });
			function.instructions.push_back({ compiler::TacOpcode::Constant, "%t1", "2.5", {}, "float-constant", floatType, {} });
			function.instructions.push_back({ compiler::TacOpcode::Binary, "%t2", "%t0", "%t1",
				std::to_string(static_cast<int>(token)), floatType, {} });
			function.instructions.push_back({ compiler::TacOpcode::Return, {}, "%t2", {}, {}, floatType, {} });
		}
		module.functions.push_back(std::move(function));
		if (!emitter->emit(module, output, error) || output.find("addss xmm0") == std::string::npos ||
			output.find("subss xmm0") == std::string::npos || output.find("mulss xmm0") == std::string::npos ||
			output.find("divss xmm0") == std::string::npos)
		{
			return fail(std::format("x64 float arithmetic emission failed: {}", error));
		}
		module.functions.clear();
		auto doubleType = floatType;
		doubleType.scalar = compiler::ScalarType::Double;
		doubleType.layout = compiler::TypeLayout{ 8, 8 };
		function = {};
		function.name = "floating_double_arithmetic";
		function.type.kind = compiler::SemanticTypeKind::Function;
		function.type.returnType = std::make_shared<compiler::SemanticType>(doubleType);
		function.instructions.push_back({ compiler::TacOpcode::Constant, "%t0", "1.5", {}, "float-constant", doubleType, {} });
		function.instructions.push_back({ compiler::TacOpcode::Constant, "%t1", "2.5", {}, "float-constant", doubleType, {} });
		function.instructions.push_back({ compiler::TacOpcode::Binary, "%t2", "%t0", "%t1",
			std::to_string(static_cast<int>(compiler::TokenKind::Plus)), doubleType, {} });
		function.instructions.push_back({ compiler::TacOpcode::Return, {}, "%t2", {}, {}, doubleType, {} });
		module.functions.push_back(std::move(function));
		emitter = compiler::createMasmEmitter(compiler::TargetArch::Masm64);
		if (!emitter->emit(module, output, error) || output.find("addsd xmm0") == std::string::npos ||
			output.find("floating_double_arithmetic_fp_0 REAL8 1.5") == std::string::npos)
		{
			return fail(std::format("x64 double arithmetic emission failed: {}", error));
		}
		module.functions.clear();
		function = {};
		function.name = "floating_x87_double_arithmetic";
		function.type.kind = compiler::SemanticTypeKind::Function;
		function.type.returnType = std::make_shared<compiler::SemanticType>(doubleType);
		function.instructions.push_back({ compiler::TacOpcode::Constant, "%t0", "1.5", {}, "float-constant", doubleType, {} });
		function.instructions.push_back({ compiler::TacOpcode::Constant, "%t1", "2.5", {}, "float-constant", doubleType, {} });
		function.instructions.push_back({ compiler::TacOpcode::Binary, "%t2", "%t0", "%t1",
			std::to_string(static_cast<int>(compiler::TokenKind::Minus)), doubleType, {} });
		function.instructions.push_back({ compiler::TacOpcode::Return, {}, "%t2", {}, {}, doubleType, {} });
		module.functions.push_back(std::move(function));
		emitter = compiler::createMasmEmitter(compiler::TargetArch::Masm16);
		if (!emitter->emit(module, output, error) || output.find("fsubrp st(1), st(0)") == std::string::npos ||
			output.find("fld QWORD PTR") == std::string::npos)
		{
			return fail(std::format("x87 double arithmetic emission failed: {}", error));
		}

		module.functions.clear();
		function = {};
		function.name = "floating_x87_arithmetic";
		function.type.kind = compiler::SemanticTypeKind::Function;
		function.type.returnType = std::make_shared<compiler::SemanticType>(floatType);
		function.instructions.clear();
		for (const auto token : { compiler::TokenKind::Plus, compiler::TokenKind::Minus,
			compiler::TokenKind::Star, compiler::TokenKind::Slash })
		{
			function.instructions.push_back({ compiler::TacOpcode::Constant, "%t0", "1.5", {}, "float-constant", floatType, {} });
			function.instructions.push_back({ compiler::TacOpcode::Constant, "%t1", "2.5", {}, "float-constant", floatType, {} });
			function.instructions.push_back({ compiler::TacOpcode::Binary, "%t2", "%t0", "%t1",
				std::to_string(static_cast<int>(token)), floatType, {} });
			function.instructions.push_back({ compiler::TacOpcode::Return, {}, "%t2", {}, {}, floatType, {} });
		}
		module.functions.push_back(std::move(function));
		emitter = compiler::createMasmEmitter(compiler::TargetArch::Masm32);
		if (!emitter->emit(module, output, error) || output.find("faddp st(1), st(0)") == std::string::npos ||
			output.find("fsubrp st(1), st(0)") == std::string::npos ||
			output.find("fmulp st(1), st(0)") == std::string::npos ||
			output.find("fdivrp st(1), st(0)") == std::string::npos ||
			output.find("fld DWORD PTR [ebp - 8]\nfld DWORD PTR [ebp - 4]\nfsubrp st(1), st(0)") == std::string::npos ||
			output.find("fld DWORD PTR [ebp - 8]\nfld DWORD PTR [ebp - 4]\nfdivrp st(1), st(0)") == std::string::npos)
		{
			return fail(std::format("x87 float arithmetic emission failed: {}", error));
		}
		module.functions.clear();
		function = {};
		function.name = "floating_x87_unary";
		function.type.kind = compiler::SemanticTypeKind::Function;
		function.type.returnType = std::make_shared<compiler::SemanticType>(floatType);
		function.instructions.push_back({ compiler::TacOpcode::Constant, "%t0", "1.5", {}, "float-constant", floatType, {} });
		function.instructions.push_back({ compiler::TacOpcode::Unary, "%t1", "%t0", {},
			std::to_string(static_cast<int>(compiler::TokenKind::Minus)), floatType, {} });
		function.instructions.push_back({ compiler::TacOpcode::Unary, "%t2", "%t1", {},
			std::to_string(static_cast<int>(compiler::TokenKind::Plus)), floatType, {} });
		function.instructions.push_back({ compiler::TacOpcode::Return, {}, "%t2", {}, {}, floatType, {} });
		module.functions.push_back(std::move(function));
		if (!emitter->emit(module, output, error) ||
			output.find("fld DWORD PTR [ebp -") == std::string::npos ||
			output.find("fchs\nfstp DWORD PTR") == std::string::npos)
		{
			return fail(std::format("x87 floating unary emission failed: {}\n{}", error, output));
		}
		module.functions.clear();
		function = {};
		function.name = "floating_not_x87";
		function.type.kind = compiler::SemanticTypeKind::Function;
		function.instructions.push_back({ compiler::TacOpcode::Constant, "%t0", "-0.0", {}, "float-constant", floatType, {} });
		function.instructions.push_back({ compiler::TacOpcode::Unary, "%t1", "%t0", {},
			std::to_string(static_cast<int>(compiler::TokenKind::Bang)), floatingBooleanType, {} });
		module.functions.push_back(std::move(function));
		if (!emitter->emit(module, output, error) || output.find("fld DWORD PTR [ebp -") == std::string::npos ||
			output.find("fldz\nfucompp\nfnstsw ax\nsahf\nsetz al\nsetnp dl\nand al, dl") == std::string::npos)
		{
			return fail(std::format("x87 floating logical-not emission failed: {}\n{}", error, output));
		}
		module.functions.clear();
		function = {};
		function.name = "floating_branch_x87";
		function.type.kind = compiler::SemanticTypeKind::Function;
		function.instructions.push_back({ compiler::TacOpcode::Constant, "%t0", "-0.0", {}, "float-constant", floatType, {} });
		function.instructions.push_back({ compiler::TacOpcode::Branch, {}, "%t0", "label:nonzero", "label:zero", {}, {} });
		function.instructions.push_back({ compiler::TacOpcode::Label, {}, "label:nonzero", {}, {}, {}, {} });
		function.instructions.push_back({ compiler::TacOpcode::Label, {}, "label:zero", {}, {}, {}, {} });
		module.functions.push_back(std::move(function));
		if (!emitter->emit(module, output, error) ||
			output.find("fld DWORD PTR [ebp -") == std::string::npos ||
			output.find("fldz\nfucompp\nfnstsw ax\nsahf\njne floating_branch_x87_user_nonzero\njp floating_branch_x87_user_nonzero") == std::string::npos)
		{
			return fail(std::format("x87 floating branch emission failed: {}\n{}", error, output));
		}

		auto extendedArithmeticType = floatType;
		extendedArithmeticType.scalar = compiler::ScalarType::LongDouble;
		extendedArithmeticType.layout = compiler::TypeLayout{ 10, 2 };
		module.functions.clear();
		function = {};
		function.name = "floating_x87_extended_arithmetic";
		function.type.kind = compiler::SemanticTypeKind::Function;
		function.type.returnType = std::make_shared<compiler::SemanticType>(extendedArithmeticType);
		for (const auto token : { compiler::TokenKind::Plus, compiler::TokenKind::Minus,
			compiler::TokenKind::Star, compiler::TokenKind::Slash })
		{
			function.instructions.push_back({ compiler::TacOpcode::Constant, "%t0", "1.5", {}, "float-constant", extendedArithmeticType, {} });
			function.instructions.push_back({ compiler::TacOpcode::Constant, "%t1", "2.5", {}, "float-constant", extendedArithmeticType, {} });
			function.instructions.push_back({ compiler::TacOpcode::Binary, "%t2", "%t0", "%t1",
				std::to_string(static_cast<int>(token)), extendedArithmeticType, {} });
			function.instructions.push_back({ compiler::TacOpcode::Return, {}, "%t2", {}, {}, extendedArithmeticType, {} });
		}
		module.functions.push_back(std::move(function));
		emitter = compiler::createMasmEmitter(compiler::TargetArch::Masm16);
		if (emitter == nullptr || !emitter->emit(module, output, error) ||
			output.find("floating_x87_extended_arithmetic_fp_0 REAL10 1.5") == std::string::npos ||
			output.find("fld TBYTE PTR") == std::string::npos || output.find("fstp TBYTE PTR") == std::string::npos ||
			output.find("faddp st(1), st(0)") == std::string::npos ||
			output.find("fsubrp st(1), st(0)") == std::string::npos ||
			output.find("fmulp st(1), st(0)") == std::string::npos ||
			output.find("fdivrp st(1), st(0)") == std::string::npos)
		{
			return fail(std::format("x87 extended arithmetic emission failed: {}\n{}", error, output));
		}
		module.functions.clear();
		function = {};
		function.name = "floating_x87_extended_unary";
		function.type.kind = compiler::SemanticTypeKind::Function;
		function.type.returnType = std::make_shared<compiler::SemanticType>(extendedArithmeticType);
		function.instructions.push_back({ compiler::TacOpcode::Constant, "%t0", "1.5", {}, "float-constant", extendedArithmeticType, {} });
		function.instructions.push_back({ compiler::TacOpcode::Unary, "%t1", "%t0", {},
			std::to_string(static_cast<int>(compiler::TokenKind::Minus)), extendedArithmeticType, {} });
		module.functions.push_back(std::move(function));
		if (!emitter->emit(module, output, error) || output.find("fld TBYTE PTR [bp -") == std::string::npos ||
			output.find("fchs\nfstp TBYTE PTR") == std::string::npos)
		{
			return fail(std::format("x87 extended unary emission failed: {}\n{}", error, output));
		}

		compiler::SemanticType extendedBoolType;
		extendedBoolType.kind = compiler::SemanticTypeKind::Boolean;
		extendedBoolType.layout = compiler::TypeLayout{ 1, 1 };
		module.functions.clear();
		function = {};
		function.name = "floating_x87_extended_comparisons";
		function.type.kind = compiler::SemanticTypeKind::Function;
		for (const auto token : { compiler::TokenKind::EqualEqual, compiler::TokenKind::NotEqual,
			compiler::TokenKind::Less, compiler::TokenKind::LessEqual,
			compiler::TokenKind::Greater, compiler::TokenKind::GreaterEqual })
		{
			function.instructions.push_back({ compiler::TacOpcode::Constant, "%t0", "1.5", {}, "float-constant", extendedArithmeticType, {} });
			function.instructions.push_back({ compiler::TacOpcode::Constant, "%t1", "2.5", {}, "float-constant", extendedArithmeticType, {} });
			function.instructions.push_back({ compiler::TacOpcode::Binary, "%t2", "%t0", "%t1",
				std::to_string(static_cast<int>(token)), extendedBoolType, {} });
		}
		module.functions.push_back(std::move(function));
		if (!emitter->emit(module, output, error) || output.find("fucompp") == std::string::npos ||
			output.find("fld TBYTE PTR") == std::string::npos || output.find("setnp dl") == std::string::npos ||
			output.find("setp dl") == std::string::npos || output.find("seta al") == std::string::npos ||
			output.find("setae al") == std::string::npos)
		{
			return fail(std::format("x87 extended comparison emission failed: {}\n{}", error, output));
		}

		for (const auto target : { compiler::TargetArch::Masm16, compiler::TargetArch::Masm32, compiler::TargetArch::Masm64 })
		{
			module.functions.clear();
			function = {};
			function.name = "floating_precision_casts";
			function.type.kind = compiler::SemanticTypeKind::Function;
			function.type.returnType = std::make_shared<compiler::SemanticType>(floatType);
			function.instructions.push_back({ compiler::TacOpcode::Constant, "%t0", "1.5", {}, "float-constant", floatType, {} });
			function.instructions.push_back({ compiler::TacOpcode::Unary, "%t1", "%t0", {}, "cast", doubleType, {} });
			function.instructions.push_back({ compiler::TacOpcode::Unary, "%t2", "%t1", {}, "cast", floatType, {} });
			function.instructions.push_back({ compiler::TacOpcode::Return, {}, "%t2", {}, {}, floatType, {} });
			module.functions.push_back(std::move(function));
			emitter = compiler::createMasmEmitter(target);
			if (emitter == nullptr || !emitter->emit(module, output, error) ||
				(target == compiler::TargetArch::Masm64 &&
					(output.find("cvtss2sd xmm0") == std::string::npos || output.find("cvtsd2ss xmm0") == std::string::npos)) ||
				(target != compiler::TargetArch::Masm64 &&
					(output.find("fld DWORD PTR [") == std::string::npos ||
						output.find("fstp QWORD PTR [") == std::string::npos ||
						output.find("fld QWORD PTR [") == std::string::npos ||
						output.find("fstp DWORD PTR [") == std::string::npos)))
			{
				return fail(std::format("float/double conversion emission failed for target {}: {}",
					static_cast<int>(target), error));
			}
		}

		module.functions.clear();
		function = {};
		function.name = "floating_unsigned_integer_cast";
		function.type.kind = compiler::SemanticTypeKind::Function;
		compiler::SemanticType integerType;
		integerType.kind = compiler::SemanticTypeKind::Integer;
		integerType.scalar = compiler::ScalarType::Int;
		integerType.layout = compiler::TypeLayout{ 4, 4 };
		auto unsignedIntegerType = integerType;
		unsignedIntegerType.isUnsigned = true;
		function.instructions.push_back({ compiler::TacOpcode::Constant, "%t0", "3", {}, {}, unsignedIntegerType, {} });
		function.instructions.push_back({ compiler::TacOpcode::Unary, "%t1", "%t0", {}, "cast", floatType, {} });
		module.functions.push_back(std::move(function));
		for (const auto target : { compiler::TargetArch::Masm16, compiler::TargetArch::Masm32, compiler::TargetArch::Masm64 })
		{
			compiler::TargetInfo unsignedTargetInfo(target);
			auto targetUnsignedIntegerType = unsignedIntegerType;
			targetUnsignedIntegerType.layout = unsignedTargetInfo.layoutOf(compiler::ScalarType::Int);
			emitter = compiler::createMasmEmitter(target);
			error.clear();
			module.functions.front().instructions.front().type = targetUnsignedIntegerType;
			if (emitter == nullptr || !emitter->emit(module, output, error) ||
				(target == compiler::TargetArch::Masm64 && output.find("cvtsi2ss xmm0, rax") == std::string::npos) ||
				(target != compiler::TargetArch::Masm64 &&
					(output.find(target == compiler::TargetArch::Masm16 ? "fild WORD PTR" : "fild DWORD PTR") == std::string::npos ||
						output.find(target == compiler::TargetArch::Masm16 ? "fadd REAL10 PTR __jwcc2_u16_bias" :
							"fadd REAL10 PTR __jwcc2_u32_bias") == std::string::npos)))
			{
				return fail(std::format("unsigned integer-to-floating cast failed for target {}: {}\n{}",
					static_cast<int>(target), error, output));
			}
		}

		for (const auto target : { compiler::TargetArch::Masm16, compiler::TargetArch::Masm32 })
		{
			for (const auto scalar : { compiler::ScalarType::Char, compiler::ScalarType::Short,
				compiler::ScalarType::Int, compiler::ScalarType::LongLong })
			{
				compiler::TargetInfo targetInfo(target);
				compiler::SemanticType unsignedType;
				unsignedType.kind = compiler::SemanticTypeKind::Integer;
				unsignedType.scalar = scalar;
				unsignedType.layout = targetInfo.layoutOf(scalar);
				unsignedType.isUnsigned = true;
				module.functions.clear();
				function = {};
				function.name = std::format("floating_unsigned_{}_cast", static_cast<int>(scalar));
				function.type.kind = compiler::SemanticTypeKind::Function;
				function.instructions.push_back({ compiler::TacOpcode::Constant, "%t0", "300", {},
					"float-constant", floatType, {} });
				function.instructions.push_back({ compiler::TacOpcode::Unary, "%t1", "%t0", {}, "cast", unsignedType, {} });
				module.functions.push_back(std::move(function));
				emitter = compiler::createMasmEmitter(target);
				error.clear();
				const auto resultSize = unsignedType.layout->size;
				const auto topBit = resultSize == 1 ? "128" : resultSize == 2 ? "32768" :
					resultSize == 4 ? "2147483648" : "9223372036854775808";
				if (emitter == nullptr || !emitter->emit(module, output, error) ||
					output.find(std::format("__jwcc2_u{}_half REAL10 {}.0", resultSize * 8, topBit)) == std::string::npos ||
					output.find("fsub REAL10 PTR") == std::string::npos ||
					output.find("fistp ") == std::string::npos ||
					output.find("fldcw [") == std::string::npos)
				{
					return fail(std::format("unsigned x87 float-to-integer cast failed for target {} size {}: {}\n{}",
						static_cast<int>(target), resultSize, error, output));
				}
			}
		}

		for (const auto target : { compiler::TargetArch::Masm16, compiler::TargetArch::Masm32, compiler::TargetArch::Masm64 })
		{
			module.functions.clear();
			function = {};
			function.name = "floating_wide_integer_casts";
			function.type.kind = compiler::SemanticTypeKind::Function;
			function.type.returnType = std::make_shared<compiler::SemanticType>(floatType);
			compiler::TargetInfo wideTargetInfo(target);
			auto wideIntegerType = integerType;
			wideIntegerType.scalar = compiler::ScalarType::LongLong;
			wideIntegerType.layout = wideTargetInfo.layoutOf(compiler::ScalarType::LongLong);
			function.instructions.push_back({ compiler::TacOpcode::Constant, "%t0", "4294967296", {}, {}, wideIntegerType, {} });
			function.instructions.push_back({ compiler::TacOpcode::Unary, "%t1", "%t0", {}, "cast", floatType, {} });
			function.instructions.push_back({ compiler::TacOpcode::Unary, "%t2", "%t1", {}, "cast", wideIntegerType, {} });
			function.instructions.push_back({ compiler::TacOpcode::Return, {}, "%t1", {}, {}, floatType, {} });
			module.functions.push_back(std::move(function));
			emitter = compiler::createMasmEmitter(target);
			if (emitter == nullptr || !emitter->emit(module, output, error) ||
				(target == compiler::TargetArch::Masm64 && output.find("cvtsi2ss xmm0, rax") == std::string::npos) ||
				(target != compiler::TargetArch::Masm64 &&
					(output.find("fild QWORD PTR") == std::string::npos || output.find("fistp QWORD PTR") == std::string::npos)))
			{
				return fail(std::format("wider-than-register floating conversion failed for target {}: {}\n{}",
					static_cast<int>(target), error, output));
			}
		}

		for (const auto target : { compiler::TargetArch::Masm16, compiler::TargetArch::Masm32, compiler::TargetArch::Masm64 })
		{
			module.functions.clear();
			function = {};
			function.name = "floating_integer_casts";
			function.type.kind = compiler::SemanticTypeKind::Function;
			function.type.returnType = std::make_shared<compiler::SemanticType>(floatType);
			compiler::TargetInfo targetInfo(target);
			auto targetIntegerType = integerType;
			targetIntegerType.layout = targetInfo.layoutOf(compiler::ScalarType::Int);
			function.instructions.push_back({ compiler::TacOpcode::Constant, "%t0", "-3", {}, {}, targetIntegerType, {} });
			function.instructions.push_back({ compiler::TacOpcode::Unary, "%t1", "%t0", {}, "cast", floatType, {} });
			function.instructions.push_back({ compiler::TacOpcode::Unary, "%t2", "%t1", {}, "cast", targetIntegerType, {} });
			function.instructions.push_back({ compiler::TacOpcode::Return, {}, "%t1", {}, {}, floatType, {} });
			module.functions.push_back(std::move(function));
			emitter = compiler::createMasmEmitter(target);
			if (emitter == nullptr || !emitter->emit(module, output, error) ||
				(target == compiler::TargetArch::Masm64 &&
					(output.find("cvtsi2ss xmm0, rax") == std::string::npos ||
						output.find("cvttss2si eax, xmm0") == std::string::npos)) ||
				(target != compiler::TargetArch::Masm64 &&
					(output.find("fild ") == std::string::npos || output.find("fistp ") == std::string::npos ||
						output.find("fldcw [") == std::string::npos || output.find("fnstcw [") == std::string::npos)))
			{
				return fail(std::format("signed integer/floating cast emission failed for target {}: {}",
					static_cast<int>(target), error));
			}
		}

		for (const auto target : { compiler::TargetArch::Masm16, compiler::TargetArch::Masm32, compiler::TargetArch::Masm64 })
		{
			module.functions.clear();
			function = {};
			function.name = "floating_parameter_ingress";
			function.type.kind = compiler::SemanticTypeKind::Function;
			function.type.returnType = std::make_shared<compiler::SemanticType>(floatType);
			function.parameters.emplace_back("value", floatType);
			compiler::SemanticType floatPointer;
			floatPointer.kind = compiler::SemanticTypeKind::Pointer;
			floatPointer.elementType = std::make_shared<compiler::SemanticType>(floatType);
			floatPointer.layout = compiler::TypeLayout{ target == compiler::TargetArch::Masm64 ? 8U :
				target == compiler::TargetArch::Masm32 ? 4U : 2U, target == compiler::TargetArch::Masm64 ? 8U :
				target == compiler::TargetArch::Masm32 ? 4U : 2U };
			function.instructions.push_back({ compiler::TacOpcode::Address, "%t0", "value", {}, {}, floatPointer, {} });
			function.instructions.push_back({ compiler::TacOpcode::Load, "%t1", "%t0", {}, {}, floatType, {} });
			function.instructions.push_back({ compiler::TacOpcode::Return, {}, "%t1", {}, {}, floatType, {} });
			module.functions.push_back(std::move(function));
			emitter = compiler::createMasmEmitter(target);
			if (emitter == nullptr || !emitter->emit(module, output, error) ||
				(target == compiler::TargetArch::Masm64 && output.find("movss DWORD PTR [rbp -") == std::string::npos) ||
				(target == compiler::TargetArch::Masm16 &&
					(output.find("WORD PTR [bp + 4]") == std::string::npos || output.find("WORD PTR [bp + 6]") == std::string::npos)) ||
				(target == compiler::TargetArch::Masm32 && output.find("DWORD PTR [ebp + 8]") == std::string::npos))
			{
				return fail(std::format("floating parameter ingress failed for target {}: {}",
					static_cast<int>(target), error));
			}
		}

		module.functions.clear();
		function = {};
		function.name = "floating_stack_parameter_ingress";
		function.type.kind = compiler::SemanticTypeKind::Function;
		function.type.returnType = std::make_shared<compiler::SemanticType>(doubleType);
		function.parameters.emplace_back("a", floatType);
		function.parameters.emplace_back("b", floatType);
		function.parameters.emplace_back("c", floatType);
		function.parameters.emplace_back("d", floatType);
		function.parameters.emplace_back("value", doubleType);
		compiler::SemanticType doublePointer;
		doublePointer.kind = compiler::SemanticTypeKind::Pointer;
		doublePointer.elementType = std::make_shared<compiler::SemanticType>(doubleType);
		doublePointer.layout = compiler::TypeLayout{ 8, 8 };
		function.instructions.push_back({ compiler::TacOpcode::Address, "%t0", "value", {}, {}, doublePointer, {} });
		function.instructions.push_back({ compiler::TacOpcode::Load, "%t1", "%t0", {}, {}, doubleType, {} });
		function.instructions.push_back({ compiler::TacOpcode::Return, {}, "%t1", {}, {}, doubleType, {} });
		module.functions.push_back(std::move(function));
		emitter = compiler::createMasmEmitter(compiler::TargetArch::Masm64);
		if (!emitter->emit(module, output, error) || output.find("movsd QWORD PTR [rbp -") == std::string::npos ||
			output.find("QWORD PTR [rbp + 48]") == std::string::npos)
		{
			return fail(std::format("x64 stack floating parameter ingress failed: {}", error));
		}

		module.functions.clear();
		function = {};
		function.name = "floating_call_argument_and_result";
		function.type.kind = compiler::SemanticTypeKind::Function;
		function.type.returnType = std::make_shared<compiler::SemanticType>(floatType);
		compiler::SemanticType calleeType;
		calleeType.kind = compiler::SemanticTypeKind::Function;
		calleeType.returnType = std::make_shared<compiler::SemanticType>(floatType);
		function.instructions.push_back({ compiler::TacOpcode::Address, "%t0", "callee", {}, {}, calleeType, {} });
		function.instructions.push_back({ compiler::TacOpcode::Constant, "%t1", "1.5", {}, "float-constant", floatType, {} });
		function.instructions.push_back({ compiler::TacOpcode::Call, "%t2", "%t0", "%t1", {}, floatType, {} });
		function.instructions.push_back({ compiler::TacOpcode::Return, {}, "%t2", {}, {}, floatType, {} });
		module.functions.push_back(std::move(function));
		for (const auto target : { compiler::TargetArch::Masm16, compiler::TargetArch::Masm32, compiler::TargetArch::Masm64 })
		{
			emitter = compiler::createMasmEmitter(target);
			error.clear();
			if (emitter == nullptr || !emitter->emit(module, output, error) ||
				(target == compiler::TargetArch::Masm32 &&
					(output.find("call eax") == std::string::npos || output.find("add esp, 4") == std::string::npos ||
						output.find("fstp DWORD PTR [ebp -") == std::string::npos)) ||
				(target == compiler::TargetArch::Masm16 &&
					(output.find("call ax") == std::string::npos || output.find("add sp, 4") == std::string::npos ||
						output.find("fstp DWORD PTR [bp -") == std::string::npos)) ||
				(target == compiler::TargetArch::Masm64 &&
					(output.find("movss xmm0, DWORD PTR [rbp -") == std::string::npos ||
						output.find("call rax") == std::string::npos ||
						output.find("movss DWORD PTR [rbp -") == std::string::npos)))
			{
				return fail(std::format("floating call argument/result emission failed for target {}: {}\n{}",
					static_cast<int>(target), error, output));
			}
		}

		module.functions.clear();
		function = {};
		function.name = "floating_comparisons";
		function.type.kind = compiler::SemanticTypeKind::Function;
		compiler::SemanticType boolType;
		boolType.kind = compiler::SemanticTypeKind::Boolean;
		boolType.layout = compiler::TypeLayout{ 1, 1 };
		function.type.returnType = std::make_shared<compiler::SemanticType>(boolType);
		for (const auto target : { compiler::TargetArch::Masm16, compiler::TargetArch::Masm32, compiler::TargetArch::Masm64 })
		{
			module.functions.clear();
			function.instructions.clear();
			function.instructions.push_back({ compiler::TacOpcode::Constant, "%t0", "1.5", {}, "float-constant", floatType, {} });
			function.instructions.push_back({ compiler::TacOpcode::Constant, "%t1", "2.5", {}, "float-constant", floatType, {} });
			const std::array comparisons{ compiler::TokenKind::EqualEqual, compiler::TokenKind::NotEqual,
				compiler::TokenKind::Less, compiler::TokenKind::LessEqual, compiler::TokenKind::Greater,
				compiler::TokenKind::GreaterEqual };
			for (std::size_t index = 0; index < comparisons.size(); ++index)
			{
				function.instructions.push_back({ compiler::TacOpcode::Binary, std::format("%t{}", index + 2), "%t0", "%t1",
					std::to_string(static_cast<int>(comparisons[index])), boolType, {} });
			}
			function.instructions.push_back({ compiler::TacOpcode::Return, {}, "%t7", {}, {}, boolType, {} });
			module.functions.push_back(std::move(function));
			emitter = compiler::createMasmEmitter(target);
			if (emitter == nullptr || !emitter->emit(module, output, error) ||
				output.find(target == compiler::TargetArch::Masm64 ? "ucomiss xmm0" : "fucompp") == std::string::npos ||
				output.find("setnp dl") == std::string::npos || output.find("setp dl") == std::string::npos ||
				output.find("seta al") == std::string::npos || output.find("setae al") == std::string::npos)
			{
				return fail(std::format("floating comparison emission failed for target {}: {}",
					static_cast<int>(target), error));
			}
		}

		module.functions.clear();
		function.name = "floating_unsupported_binary";
		function.instructions.clear();
		function.instructions.push_back({ compiler::TacOpcode::Constant, "%t0", "1.5", {}, "float-constant", floatType, {} });
		function.instructions.push_back({ compiler::TacOpcode::Constant, "%t1", "2.5", {}, "float-constant", floatType, {} });
		function.instructions.push_back({ compiler::TacOpcode::Binary, "%t2", "%t0", "%t1",
			std::to_string(static_cast<int>(compiler::TokenKind::Percent)), floatType, {} });
		module.functions.push_back(std::move(function));
		if (emitter->emit(module, output, error) ||
			error.find("floating-point operation is not yet supported") == std::string::npos)
		{
			return fail(std::format("unsupported float operator was not rejected: {}", error));
		}

		for (const auto target : { compiler::TargetArch::Masm16, compiler::TargetArch::Masm32, compiler::TargetArch::Masm64 })
		{
			module.functions.clear();
			function.name = "floating_extended_call";
			function.type.kind = compiler::SemanticTypeKind::Function;
			function.type.returnType = std::make_shared<compiler::SemanticType>();
			function.type.returnType->kind = compiler::SemanticTypeKind::Void;
			function.instructions.clear();
			auto extendedType = floatType;
			extendedType.scalar = compiler::ScalarType::LongDouble;
			const auto extendedSize = target == compiler::TargetArch::Masm16 ? 10U : 8U;
			extendedType.layout = compiler::TypeLayout{ extendedSize, target == compiler::TargetArch::Masm16 ? 2U : 8U };
			compiler::SemanticType extendedCalleeType;
			extendedCalleeType.kind = compiler::SemanticTypeKind::Function;
			extendedCalleeType.returnType = std::make_shared<compiler::SemanticType>(extendedType);
			function.instructions.push_back({ compiler::TacOpcode::Address, "%t0", "extended_callee", {}, {}, extendedCalleeType, {} });
			function.instructions.push_back({ compiler::TacOpcode::Constant, "%t1", "1.25", {}, "float-constant", extendedType, {} });
			function.instructions.push_back({ compiler::TacOpcode::Call, "%t2", "%t0", "%t1", {}, extendedType, {} });
			function.instructions.push_back({ compiler::TacOpcode::Return, {}, "%t2", {}, {}, extendedType, {} });
			module.functions.push_back(std::move(function));
			emitter = compiler::createMasmEmitter(target);
			if (emitter == nullptr || !emitter->emit(module, output, error) ||
				(target == compiler::TargetArch::Masm16 &&
					(output.find("REAL10") == std::string::npos || output.find("fstp TBYTE PTR") == std::string::npos ||
						output.find("fld TBYTE PTR") == std::string::npos)) ||
				(target != compiler::TargetArch::Masm16 &&
					(output.find("REAL8") == std::string::npos ||
						(target == compiler::TargetArch::Masm32 && output.find("fstp QWORD PTR") == std::string::npos) ||
						(target == compiler::TargetArch::Masm64 && output.find("movsd") == std::string::npos))))
			{
				return fail(std::format("extended floating call/return failed for target {}: {}\n{}",
					static_cast<int>(target), error, output));
			}
		}

		module.functions.clear();
		compiler::TacGlobal global;
		global.name = "floating_global";
		global.type = floatType;
		global.initializerFloatingValue = "3.25";
		module.globals.push_back(std::move(global));
		error.clear();
		if (!emitter->emit(module, output, error) || output.find("floating_global REAL4 3.25") == std::string::npos)
		{
			return fail(std::format("REAL4 global emission after function failures failed: {}", error));
		}
		return true;
	}

	bool TestCompilerWritesMasmOutput()
	{
		const auto input = std::filesystem::temp_directory_path() / "compiler-codegen-test.c";
		const auto output = std::filesystem::temp_directory_path() / "compiler-codegen-test.asm";
		{
			std::ofstream file(input, std::ios::binary | std::ios::trunc);
			if (!file) return false;
			file << "int answer(void) { return 7; }\n";
		}
		bool passed = true;
		for (const auto target : { compiler::TargetArch::Masm16, compiler::TargetArch::Masm32, compiler::TargetArch::Masm64 })
		{
			compiler::CompilerOptions options;
			options.target = target;
			options.inputs.push_back(input);
			options.output = output;
			if (compiler::runCompiler(options) != 0)
			{
				passed = false;
				break;
			}
			std::ifstream assemblyFile(output, std::ios::binary);
			const std::string assembly((std::istreambuf_iterator<char>(assemblyFile)),
				std::istreambuf_iterator<char>());
			if (assembly.find("answer PROC") == std::string::npos || assembly.find("mov ") == std::string::npos)
			{
				passed = false;
				break;
			}
		}
		std::error_code error;
		std::filesystem::remove(input, error);
		std::filesystem::remove(output, error);
		return passed;
	}

	bool TestMasmCompoundAssignmentPromotion()
	{
		const auto input = std::filesystem::temp_directory_path() / "compiler-compound-promotion-test.c";
		const auto output = std::filesystem::temp_directory_path() / "compiler-compound-promotion-test.asm";
		{
			std::ofstream file(input, std::ios::binary | std::ios::trunc);
			if (!file) return false;
			file << "int divide_compound(unsigned char value, int divisor) { return value /= divisor; }\n"
				"int modulo_compound(unsigned char value, int divisor) { return value %= divisor; }\n"
				"signed char signed_shift(signed char value, int count) { return value >>= count; }\n"
				"unsigned int unsigned_shift(unsigned int value, int count) { return value >>= count; }\n";
		}
		bool passed = true;
		for (const auto target : { compiler::TargetArch::Masm16, compiler::TargetArch::Masm32, compiler::TargetArch::Masm64 })
		{
			compiler::CompilerOptions options;
			options.target = target;
			options.inputs.push_back(input);
			options.output = output;
			if (compiler::runCompiler(options) != 0)
			{
				passed = false;
				break;
			}
			std::ifstream assemblyFile(output, std::ios::binary);
			const std::string assembly((std::istreambuf_iterator<char>(assemblyFile)),
				std::istreambuf_iterator<char>());
			const auto functionBody = [&assembly](std::string_view name)
			{
				const auto start = assembly.find(std::string(name) + " PROC");
				if (start == std::string::npos) return std::string_view{};
				const auto end = assembly.find(std::string(name) + " ENDP", start);
				if (end == std::string::npos) return std::string_view{};
				return std::string_view(assembly).substr(start, end - start);
			};
			const auto divideBody = functionBody("divide_compound");
			const auto moduloBody = functionBody("modulo_compound");
			const auto signedShiftBody = functionBody("signed_shift");
			const auto unsignedShiftBody = functionBody("unsigned_shift");
			if (divideBody.empty() || moduloBody.empty() || signedShiftBody.empty() || unsignedShiftBody.empty() ||
				divideBody.find("idiv ") == std::string_view::npos || divideBody.find("\ndiv ") != std::string_view::npos ||
				moduloBody.find("idiv ") == std::string_view::npos || moduloBody.find("\ndiv ") != std::string_view::npos ||
				divideBody.find("mov BYTE PTR") == std::string_view::npos ||
				moduloBody.find("mov BYTE PTR") == std::string_view::npos ||
				signedShiftBody.find("sar ") == std::string_view::npos ||
				signedShiftBody.find("mov BYTE PTR") == std::string_view::npos ||
				unsignedShiftBody.find("shr ") == std::string_view::npos ||
				unsignedShiftBody.find("sar ") != std::string_view::npos)
			{
				passed = false;
				break;
			}
		}
		std::error_code error;
		std::filesystem::remove(input, error);
		std::filesystem::remove(output, error);
		return passed;
	}

	bool TestMasmBooleanCastNormalization()
	{
		const auto input = std::filesystem::temp_directory_path() / "compiler-bool-cast-test.c";
		const auto output = std::filesystem::temp_directory_path() / "compiler-bool-cast-test.asm";
		{
			std::ofstream file(input, std::ios::binary | std::ios::trunc);
			if (!file) return false;
			file << "_Bool cast_bool(int value) { return (_Bool)value; }\n";
		}
		bool passed = true;
		for (const auto target : { compiler::TargetArch::Masm16, compiler::TargetArch::Masm32, compiler::TargetArch::Masm64 })
		{
			compiler::CompilerOptions options;
			options.target = target;
			options.inputs.push_back(input);
			options.output = output;
			if (compiler::runCompiler(options) != 0)
			{
				passed = false;
				break;
			}
			std::ifstream assemblyFile(output, std::ios::binary);
			const std::string assembly((std::istreambuf_iterator<char>(assemblyFile)),
				std::istreambuf_iterator<char>());
			const auto start = assembly.find("cast_bool PROC");
			const auto end = assembly.find("cast_bool ENDP", start);
			if (start == std::string::npos || end == std::string::npos)
			{
				passed = false;
				break;
			}
			const std::string_view body(assembly.data() + start, end - start);
			if (body.find("cmp ") == std::string_view::npos || body.find("setne al") == std::string_view::npos ||
				body.find("movzx ") == std::string_view::npos)
			{
				passed = false;
				break;
			}
		}
		std::error_code error;
		std::filesystem::remove(input, error);
		std::filesystem::remove(output, error);
		return passed;
	}

	bool TestMasmVariadicStackArgumentExtension()
	{
		const auto input = std::filesystem::temp_directory_path() / "compiler-variadic-stack-argument-test.c";
		const auto output = std::filesystem::temp_directory_path() / "compiler-variadic-stack-argument-test.asm";
		{
			std::ofstream file(input, std::ios::binary | std::ios::trunc);
			if (!file) return false;
			file << "int consume_signed(int first, int second, int third, int fourth, ...);\n"
				"int consume_unsigned(int first, int second, int third, int fourth, ...);\n"
				"int invoke_signed(void) { return consume_signed(1, 2, 3, 4, (signed char)-1); }\n"
				"int invoke_unsigned(void) { return consume_unsigned(1, 2, 3, 4, (unsigned int)-1); }\n";
		}
		compiler::CompilerOptions options;
		options.target = compiler::TargetArch::Masm64;
		options.inputs.push_back(input);
		options.output = output;
		bool passed = compiler::runCompiler(options) == 0;
		if (passed)
		{
			std::ifstream assemblyFile(output, std::ios::binary);
			const std::string assembly((std::istreambuf_iterator<char>(assemblyFile)),
				std::istreambuf_iterator<char>());
			const auto procedureBody = [&assembly](std::string_view name)
			{
				const auto start = assembly.find(std::string(name) + " PROC");
				if (start == std::string::npos) return std::string_view{};
				const auto end = assembly.find(std::string(name) + " ENDP", start);
				if (end == std::string::npos) return std::string_view{};
				return std::string_view(assembly).substr(start, end - start);
			};
			const auto hasExtensionBeforeStackStore = [](std::string_view body, std::string_view extensionText)
			{
				const auto stackStore = body.find("mov QWORD PTR [rsp + 32], rax");
				const auto extension = stackStore == std::string_view::npos ? stackStore :
					body.rfind(extensionText, stackStore);
				const auto extensionEnd = extension == std::string_view::npos ? extension : body.find("]\n", extension);
				return extension != std::string_view::npos && stackStore != std::string_view::npos &&
					extensionEnd != std::string_view::npos && extensionEnd + 2 == stackStore;
			};
			const auto signedBody = procedureBody("invoke_signed");
			const auto unsignedBody = procedureBody("invoke_unsigned");
			passed = !signedBody.empty() && !unsignedBody.empty() &&
				hasExtensionBeforeStackStore(signedBody, "movsxd rax, DWORD PTR [rbp - ") &&
				hasExtensionBeforeStackStore(unsignedBody, "mov eax, DWORD PTR [rbp - ");
		}
		std::error_code error;
		std::filesystem::remove(input, error);
		std::filesystem::remove(output, error);
		return passed;
	}

	bool TestMasmPointerDifferenceScaling()
	{
		const auto input = std::filesystem::temp_directory_path() / "compiler-pointer-difference-test.c";
		const auto output = std::filesystem::temp_directory_path() / "compiler-pointer-difference-test.asm";
		{
			std::ofstream file(input, std::ios::binary | std::ios::trunc);
			if (!file) return false;
			file << "int int_difference(int *left, int *right) { return left - right; }\n"
				"int wide_difference(long long *left, long long *right) { return (int)(left - right); }\n";
		}
		bool passed = true;
		for (const auto& [target, intStride, divisor] : {
			std::tuple{ compiler::TargetArch::Masm16, 2, "bx" },
			std::tuple{ compiler::TargetArch::Masm32, 4, "ecx" },
			std::tuple{ compiler::TargetArch::Masm64, 4, "r8" } })
		{
			compiler::CompilerOptions options;
			options.target = target;
			options.inputs.push_back(input);
			options.output = output;
			if (compiler::runCompiler(options) != 0)
			{
				passed = false;
				break;
			}
			std::ifstream assemblyFile(output, std::ios::binary);
			const std::string assembly((std::istreambuf_iterator<char>(assemblyFile)),
				std::istreambuf_iterator<char>());
			if (assembly.find("mov " + std::string(divisor) + ", " + std::to_string(intStride)) == std::string::npos ||
				assembly.find("mov " + std::string(divisor) + ", 8") == std::string::npos ||
				assembly.find("idiv " + std::string(divisor)) == std::string::npos)
			{
				passed = false;
				break;
			}
		}
		std::error_code error;
		std::filesystem::remove(input, error);
		std::filesystem::remove(output, error);
		return passed;
	}

	bool TestMasmReversedPointerAddition()
	{
		const auto input = std::filesystem::temp_directory_path() / "compiler-reversed-pointer-add-test.c";
		const auto output = std::filesystem::temp_directory_path() / "compiler-reversed-pointer-add-test.asm";
		{
			std::ofstream file(input, std::ios::binary | std::ios::trunc);
			if (!file) return false;
			file << "int *pointer_first(int *pointer, int offset) { return pointer + offset; }\n"
				"int *offset_first(int offset, int *pointer) { return offset + pointer; }\n";
		}
		bool passed = true;
		for (const auto& [target, firstRegister, secondRegister, stride] : {
			std::tuple{ compiler::TargetArch::Masm16, "ax", "bx", 2 },
			std::tuple{ compiler::TargetArch::Masm32, "eax", "ecx", 4 },
			std::tuple{ compiler::TargetArch::Masm64, "rax", "r8", 4 } })
		{
			compiler::CompilerOptions options;
			options.target = target;
			options.inputs.push_back(input);
			options.output = output;
			if (compiler::runCompiler(options) != 0)
			{
				passed = false;
				break;
			}
			std::ifstream assemblyFile(output, std::ios::binary);
			const std::string assembly((std::istreambuf_iterator<char>(assemblyFile)),
				std::istreambuf_iterator<char>());
			const auto getFunctionBody = [&assembly](std::string_view name)
			{
				const auto start = assembly.find(std::string(name) + " PROC");
				if (start == std::string::npos) return std::string_view{};
				const auto end = assembly.find(std::string(name) + " ENDP", start);
				if (end == std::string::npos) return std::string_view{};
				return std::string_view(assembly).substr(start, end - start);
			};
			const auto pointerFirstBody = getFunctionBody("pointer_first");
			const auto offsetFirstBody = getFunctionBody("offset_first");
			const auto scaledFirst = "imul " + std::string(firstRegister) + ", " + std::to_string(stride);
			const auto scaledSecond = "imul " + std::string(secondRegister) + ", " + std::to_string(stride);
			if (pointerFirstBody.empty() || offsetFirstBody.empty() ||
				pointerFirstBody.find(scaledSecond) == std::string_view::npos ||
				offsetFirstBody.find(scaledFirst) == std::string_view::npos ||
				offsetFirstBody.find(scaledSecond) != std::string_view::npos)
			{
				passed = false;
				break;
			}
		}
		std::error_code error;
		std::filesystem::remove(input, error);
		std::filesystem::remove(output, error);
		return passed;
	}

	bool TestMasmCalleeSavedScratchRegisters()
	{
		const auto input = std::filesystem::temp_directory_path() / "compiler-callee-saved-test.c";
		const auto output = std::filesystem::temp_directory_path() / "compiler-callee-saved-test.asm";
		{
			std::ofstream file(input, std::ios::binary | std::ios::trunc);
			if (!file) return false;
			file << "int scratch(int left, int right) { return left + right; }\n";
		}
		bool passed = true;
		for (const auto target : { compiler::TargetArch::Masm16, compiler::TargetArch::Masm32, compiler::TargetArch::Masm64 })
		{
			compiler::CompilerOptions options;
			options.target = target;
			options.inputs.push_back(input);
			options.output = output;
			if (compiler::runCompiler(options) != 0)
			{
				passed = false;
				break;
			}
			std::ifstream assemblyFile(output, std::ios::binary);
			const std::string assembly((std::istreambuf_iterator<char>(assemblyFile)),
				std::istreambuf_iterator<char>());
			if (target == compiler::TargetArch::Masm16)
			{
				if (assembly.find("mov WORD PTR [bp - 2], bx") == std::string::npos ||
					assembly.find("mov bx, WORD PTR [bp - 2]") == std::string::npos)
				{
					passed = false;
					break;
				}
			}
			else if (assembly.find("ebx") != std::string::npos || assembly.find("rbx") != std::string::npos)
			{
				passed = false;
				break;
			}
		}
		std::error_code error;
		std::filesystem::remove(input, error);
		std::filesystem::remove(output, error);
		return passed;
	}

	bool TestMasmComparisonSignedness()
	{
		const auto input = std::filesystem::temp_directory_path() / "compiler-comparison-signedness-test.c";
		const auto output = std::filesystem::temp_directory_path() / "compiler-comparison-signedness-test.asm";
		{
			std::ofstream file(input, std::ios::binary | std::ios::trunc);
			if (!file) return false;
			file << "int signed_less(int left, int right) { return left < right; }\n"
				"int unsigned_less(unsigned int left, unsigned int right) { return left < right; }\n"
				"int pointer_less(int *left, int *right) { return left < right; }\n";
		}
		bool passed = true;
		for (const auto target : { compiler::TargetArch::Masm16, compiler::TargetArch::Masm32, compiler::TargetArch::Masm64 })
		{
			compiler::CompilerOptions options;
			options.target = target;
			options.inputs.push_back(input);
			options.output = output;
			if (compiler::runCompiler(options) != 0)
			{
				passed = false;
				break;
			}
			std::ifstream assemblyFile(output, std::ios::binary);
			const std::string assembly((std::istreambuf_iterator<char>(assemblyFile)),
				std::istreambuf_iterator<char>());
			if (assembly.find("setl al") == std::string::npos ||
				assembly.find("setb al") == std::string::npos ||
				assembly.find("pointer_less PROC") == std::string::npos)
			{
				passed = false;
				break;
			}
		}
		std::error_code error;
		std::filesystem::remove(input, error);
		std::filesystem::remove(output, error);
		return passed;
	}

	bool TestSemanticEscapedStringArrayLengths()
	{
		compiler::SourceManager sources;
		const auto file = sources.addSource("semantic-escaped-string-array.c",
			"char inferred[] = \"a\\n\\101\\x42\"; char exact[4] = \"a\\n\\101\"; "
			"char omit_null[3] = \"abc\"; char too_short[2] = \"a\\n\\101\";\n");
		const auto mapped = sources.makeMappedSource(file);
		compiler::DiagnosticEngine diagnostics(sources);
		compiler::Lexer lexer(mapped, diagnostics);
		const auto tokens = lexer.lex();
		compiler::Parser parser(tokens, diagnostics);
		auto unit = parser.parseTranslationUnit();
		const compiler::TargetInfo target(compiler::TargetArch::Masm64);
		compiler::SemanticAnalyzer analyzer(target, diagnostics);
		static_cast<void>(analyzer.analyze(unit));
		const auto reported = diagnostics.diagnostics();
		const auto inferred = std::find_if(analyzer.globalSymbols().begin(), analyzer.globalSymbols().end(),
			[](const compiler::SemanticSymbol& symbol) { return symbol.name == "inferred"; });
		return inferred != analyzer.globalSymbols().end() && inferred->type.arrayCount == std::size_t{ 5 } &&
			reported.size() == 1 && reported.front().id == compiler::DiagId::InvalidInitializer;
	}

	bool TestCompilerRequiresCompleteTac()
	{
		const auto input = std::filesystem::temp_directory_path() / "compiler-tac-pipeline-test.c";
		std::ostringstream diagnostics;
		std::ostringstream assembly;
		auto* previousErrorStream = std::cerr.rdbuf(diagnostics.rdbuf());
		auto* previousOutputStream = std::cout.rdbuf(assembly.rdbuf());
		const auto runWithSource = [&input](std::string_view source)
		{
			{
				std::ofstream file(input, std::ios::binary | std::ios::trunc);
				if (!file) return -1;
				file << source;
			}
			compiler::CompilerOptions options;
			options.inputs.push_back(input);
			return compiler::runCompiler(options);
		};
		const auto supportedStatus = runWithSource("int supported(void) { return 1; }\n");
		const auto incompleteStatus = runWithSource(
			"int incomplete(void) { ; return 0; }\n");
		std::cerr.rdbuf(previousErrorStream);
		std::cout.rdbuf(previousOutputStream);
		std::error_code error;
		std::filesystem::remove(input, error);
		return supportedStatus == 0 && incompleteStatus != 0 &&
			diagnostics.str().find("E2415: cannot lower translation unit completely to TAC") != std::string::npos;
	}

	bool TestLexerLocationsAndErrors()
	{
		compiler::SourceManager sources;
		const auto file = sources.addSource("bad.c", "int x = @;\n/* open");
		const auto mapped = sources.makeMappedSource(file);
		compiler::DiagnosticEngine diagnostics(sources);
		compiler::Lexer lexer(mapped, diagnostics);
		static_cast<void>(lexer.lex());
		const auto reported = diagnostics.diagnostics();
		return reported.size() == 2 &&
			reported[0].id == compiler::DiagId::InvalidCharacter &&
			sources.position(reported[0].location).line == 1 &&
			reported[1].id == compiler::DiagId::UnterminatedComment &&
			sources.position(reported[1].location).line == 2;
	}

	bool TestMacroExpansionAndConditionals()
	{
		compiler::SourceManager sources;
		const auto file = sources.addSource("macros.c",
			"#define VALUE 3\n"
			"#define ADD(a, b) ((a) + (b))\n"
			"#define TEXT(x) #x\n"
			"#define CAT(a, b) a ## b\n"
			"#define LOG(fmt, ...) call(fmt, __VA_ARGS__)\n"
			"#if defined(__STDC_VERSION__) && __STDC_VERSION__ >= 199901L && defined(__JWCC2_M64__)\n"
			"int CAT(ans, wer) = ADD(VALUE, 4);\n"
			"const char *text = TEXT(one + two);\n"
			"LOG(\"%d\", answer);\n"
			"#else\n#error wrong target\n#endif\n");
		compiler::CompilerOptions options;
		options.target = compiler::TargetArch::Masm64;
		compiler::DiagnosticEngine diagnostics(sources);
		compiler::Preprocessor preprocessor(sources, diagnostics, options);
		const auto result = preprocessor.preprocess(file);
		return !diagnostics.hasErrors() &&
			result.text.find("int answer = ((3) + (4));") != std::string::npos &&
			result.text.find("\"one + two\"") != std::string::npos &&
			result.text.find("call(\"%d\", answer)") != std::string::npos;
	}

	bool TestTargetPredefinedMacros()
	{
		constexpr std::array targets{
			std::pair{ compiler::TargetArch::Masm16, std::string_view("target16") },
			std::pair{ compiler::TargetArch::Masm32, std::string_view("target32") },
			std::pair{ compiler::TargetArch::Masm64, std::string_view("target64") }
		};
		constexpr std::string_view input =
			"#if defined(__JWCC2_M16__) && defined(__MSDOS__)\nint target16;\n"
			"#elif defined(__JWCC2_M32__) && defined(__i386__)\nint target32;\n"
			"#elif defined(__JWCC2_M64__) && defined(_WIN64)\nint target64;\n"
			"#else\n#error target macros missing\n#endif\n";
		for (const auto& [target, expected] : targets)
		{
			compiler::SourceManager sources;
			const auto file = sources.addSource("target.c", input);
			compiler::CompilerOptions options;
			options.target = target;
			compiler::DiagnosticEngine diagnostics(sources);
			compiler::Preprocessor preprocessor(sources, diagnostics, options);
			const auto result = preprocessor.preprocess(file);
			if (diagnostics.hasErrors() || result.text.find(expected) == std::string::npos)
			{
				return false;
			}
		}
		return true;
	}

	bool TestTypedTacLowering()
	{
		compiler::SourceManager sources;
		const auto file = sources.addSource("typed-tac.c",
			"extern int global_external; static int global_internal = 6; "
			"struct GlobalPair { int first; int second; int third; }; "
			"struct GlobalPair global_pair = { 3 }; "
			"struct GlobalPair global_designated_pair = { .first = 4, 6 }; "
			"struct GlobalPair global_pair_array[2] = { { 1, 2 }, { 3 } }; "
			"struct GlobalPair global_designated_pair_array[3] = { [1] = { 5, 6 }, { 7 } }; "
			"int global_zero; int global_zero; int global_value = 2 + 3; "
			"int global_braced_value = { 7 }; "
			"int global_values[4] = { 2, 3 + 4 }; "
			"int global_inferred_values[] = { 6, 8, 10 }; "
			"int global_inferred_designated_values[] = { [2] = 9, 4 }; "
			"int global_designated_values[5] = { [2] = 9, 4 }; "
			"int global_matrix[2][3] = { { 1, 2 }, { 3 + 1 } }; "
			"int global_inferred_matrix[][3] = { { 1, 2 }, { 3, 4, 5 } }; "
			"int global_inferred_cube[][2][2] = { { { 1 }, { 2, 3 } }, { { 4, 5 }, { 6 } } }; "
			"int global_inferred_designated_matrix[][3] = { [2] = { 7 }, { 8, 9 } }; "
			"int global_designated_matrix[3][2] = { [1] = { 5 }, { 7, 8 } }; "
			"int global_deep_designated_matrix[2][3] = { [1][2] = 9, [0][1] = 4, [1][0] = 7 }; "
			"int global_chained_positional_matrix[2][3] = { [0][1] = 4, 5, [1][0] = 9, 10 }; "
			"int global_chained_nested_matrix[3][2] = { [0][1] = 1, [1] = { 2, 3 }, { 4, 5 } }; "
			"int global_mixed_designated_matrix[2][3] = { [1] = { 5, 6 }, [0][2] = 9 }; "
			"char global_text[6] = \"a\\n\\101\"; char global_exact[3] = \"abc\";\n"
			"int add(int left, int right) { return left + right; }\n"
			"static int internal_function(void) { return 1; }\n"
			"int call_add(void) { return add(2, 3); }\n"
			"int loop(int n) { int i = 0; for (; i < n; i++) { if (i == 2) break; } return i; }\n"
			"int control(int x) { int y = 0; if (x && (y = 2)) y += x; "
			"switch (x) { case 1: y++; break; case 2: y--; default: y = 0; } "
			"do { y--; } while (y > 0); return x ? y : 3; }\n"
			"int jumps(int x) { again: if (x) { x--; goto again; } "
			"while (x > 0) { x--; continue; } return x; }\n"
			"int old_style(a, b) int a; int b; { return a + b; }\n"
			"int variadic(int fixed, ...); int promoted_call(char small, float real) { return variadic(1, small, real); }\n"
			"int scalar_compound_literal(void) { return (int){ 7 }; }\n"
			"int omitted_initializer_elements(void) { int values[3] = { [2] = 9 }; return values[0]; }\n"
			"int string_array_initializer(void) { char text[4] = \"a\\n\\101\"; return text[0]; }\n"
			"int exact_string_array_initializer(void) { char text[3] = \"abc\"; return text[0]; }\n"
			"int reversed_subscript(int *pointer, int index) { return index[pointer]; }\n"
			"void explicit_void_return(void) { return; }\n"
			"int postfix_old_value(int value) { return value++; }\n"
			"struct InnerTac { int value; }; struct OuterTac { struct InnerTac inner; }; "
			"int nested_designator(void) { struct OuterTac object = { .inner.value = 9 }; return object.inner.value; }\n"
			"struct Pair { int left; int right; }; "
			"int aggregate(void) { struct Pair p = { .right = 4, .left = 2 }; "
			"int values[3] = { [2] = p.right, [0] = p.left }; "
			"return values[0]; }\n");
		const auto mapped = sources.makeMappedSource(file);
		compiler::DiagnosticEngine diagnostics(sources);
		compiler::Lexer lexer(mapped, diagnostics);
		const auto tokens = lexer.lex();
		compiler::Parser parser(tokens, diagnostics);
		auto unit = parser.parseTranslationUnit();
		const compiler::TargetInfo target(compiler::TargetArch::Masm64);
		compiler::SemanticAnalyzer analyzer(target, diagnostics);
		const auto analyzed = analyzer.analyze(unit);
		if (!analyzed || diagnostics.hasErrors())
		{
			return false;
		}
		compiler::TacLowerer lowerer;
		const auto module = lowerer.lower(unit);
		if (!module.complete || module.functions.size() != 17)
		{
			return false;
		}
		const auto zeroGlobal = std::find_if(module.globals.begin(), module.globals.end(),
			[](const compiler::TacGlobal& global) { return global.name == "global_zero"; });
		const auto valueGlobal = std::find_if(module.globals.begin(), module.globals.end(),
			[](const compiler::TacGlobal& global) { return global.name == "global_value"; });
		const auto bracedValueGlobal = std::find_if(module.globals.begin(), module.globals.end(),
			[](const compiler::TacGlobal& global) { return global.name == "global_braced_value"; });
		const auto valuesGlobal = std::find_if(module.globals.begin(), module.globals.end(),
			[](const compiler::TacGlobal& global) { return global.name == "global_values"; });
		const auto inferredValuesGlobal = std::find_if(module.globals.begin(), module.globals.end(),
			[](const compiler::TacGlobal& global) { return global.name == "global_inferred_values"; });
		const auto inferredDesignatedValuesGlobal = std::find_if(module.globals.begin(), module.globals.end(),
			[](const compiler::TacGlobal& global) { return global.name == "global_inferred_designated_values"; });
		const auto designatedValuesGlobal = std::find_if(module.globals.begin(), module.globals.end(),
			[](const compiler::TacGlobal& global) { return global.name == "global_designated_values"; });
		const auto matrixGlobal = std::find_if(module.globals.begin(), module.globals.end(),
			[](const compiler::TacGlobal& global) { return global.name == "global_matrix"; });
		const auto inferredMatrixGlobal = std::find_if(module.globals.begin(), module.globals.end(),
			[](const compiler::TacGlobal& global) { return global.name == "global_inferred_matrix"; });
		const auto inferredCubeGlobal = std::find_if(module.globals.begin(), module.globals.end(),
			[](const compiler::TacGlobal& global) { return global.name == "global_inferred_cube"; });
		const auto inferredDesignatedMatrixGlobal = std::find_if(module.globals.begin(), module.globals.end(),
			[](const compiler::TacGlobal& global) { return global.name == "global_inferred_designated_matrix"; });
		const auto designatedMatrixGlobal = std::find_if(module.globals.begin(), module.globals.end(),
			[](const compiler::TacGlobal& global) { return global.name == "global_designated_matrix"; });
		const auto deepDesignatedMatrixGlobal = std::find_if(module.globals.begin(), module.globals.end(),
			[](const compiler::TacGlobal& global) { return global.name == "global_deep_designated_matrix"; });
		const auto chainedPositionalMatrixGlobal = std::find_if(module.globals.begin(), module.globals.end(),
			[](const compiler::TacGlobal& global) { return global.name == "global_chained_positional_matrix"; });
		const auto chainedNestedMatrixGlobal = std::find_if(module.globals.begin(), module.globals.end(),
			[](const compiler::TacGlobal& global) { return global.name == "global_chained_nested_matrix"; });
		const auto mixedDesignatedMatrixGlobal = std::find_if(module.globals.begin(), module.globals.end(),
			[](const compiler::TacGlobal& global) { return global.name == "global_mixed_designated_matrix"; });
		const auto externalGlobal = std::find_if(module.globals.begin(), module.globals.end(),
			[](const compiler::TacGlobal& global) { return global.name == "global_external"; });
		const auto internalGlobal = std::find_if(module.globals.begin(), module.globals.end(),
			[](const compiler::TacGlobal& global) { return global.name == "global_internal"; });
		const auto pairGlobal = std::find_if(module.globals.begin(), module.globals.end(),
			[](const compiler::TacGlobal& global) { return global.name == "global_pair"; });
		const auto designatedPairGlobal = std::find_if(module.globals.begin(), module.globals.end(),
			[](const compiler::TacGlobal& global) { return global.name == "global_designated_pair"; });
		const auto pairArrayGlobal = std::find_if(module.globals.begin(), module.globals.end(),
			[](const compiler::TacGlobal& global) { return global.name == "global_pair_array"; });
		const auto designatedPairArrayGlobal = std::find_if(module.globals.begin(), module.globals.end(),
			[](const compiler::TacGlobal& global) { return global.name == "global_designated_pair_array"; });
		const auto textGlobal = std::find_if(module.globals.begin(), module.globals.end(),
			[](const compiler::TacGlobal& global) { return global.name == "global_text"; });
		const auto exactGlobal = std::find_if(module.globals.begin(), module.globals.end(),
			[](const compiler::TacGlobal& global) { return global.name == "global_exact"; });
		const bool hasGlobalCount = module.globals.size() == 24;
		const bool hasFunctionCount = module.functions.size() == 17;
		const bool hasZeroGlobal = zeroGlobal != module.globals.end() &&
			zeroGlobal->type.kind == compiler::SemanticTypeKind::Integer && zeroGlobal->isZeroInitialized;
		const bool hasValueGlobal = valueGlobal != module.globals.end() &&
			valueGlobal->type.kind == compiler::SemanticTypeKind::Integer &&
			valueGlobal->initializerValue == 5 && !valueGlobal->isZeroInitialized;
		const bool hasBracedValueGlobal = bracedValueGlobal != module.globals.end() &&
			bracedValueGlobal->initializerValue == 7 && !bracedValueGlobal->isZeroInitialized;
		const bool hasValuesGlobal = valuesGlobal != module.globals.end() &&
			valuesGlobal->initializerElements == std::vector<std::int64_t>{ 2, 7, 0, 0 } &&
			!valuesGlobal->isZeroInitialized;
		const bool hasInferredValuesGlobal = inferredValuesGlobal != module.globals.end() &&
			inferredValuesGlobal->type.arrayCount == std::size_t{ 3 } && inferredValuesGlobal->type.layout == compiler::TypeLayout{ 12, 4 } &&
			inferredValuesGlobal->initializerElements == std::vector<std::int64_t>{ 6, 8, 10 } &&
			!inferredValuesGlobal->isZeroInitialized;
		const bool hasInferredDesignatedValuesGlobal = inferredDesignatedValuesGlobal != module.globals.end() &&
			inferredDesignatedValuesGlobal->type.arrayCount == std::size_t{ 4 } &&
			inferredDesignatedValuesGlobal->type.layout == compiler::TypeLayout{ 16, 4 } &&
			inferredDesignatedValuesGlobal->initializerElements == std::vector<std::int64_t>{ 0, 0, 9, 4 } &&
			!inferredDesignatedValuesGlobal->isZeroInitialized;
		const bool hasDesignatedValuesGlobal = designatedValuesGlobal != module.globals.end() &&
			designatedValuesGlobal->initializerElements == std::vector<std::int64_t>{ 0, 0, 9, 4, 0 } &&
			!designatedValuesGlobal->isZeroInitialized;
		const bool hasMatrixGlobal = matrixGlobal != module.globals.end() &&
			matrixGlobal->initializerElements == std::vector<std::int64_t>{ 1, 2, 0, 4, 0, 0 } &&
			!matrixGlobal->isZeroInitialized;
		const bool hasInferredMatrixGlobal = inferredMatrixGlobal != module.globals.end() &&
			inferredMatrixGlobal->type.arrayCount == std::size_t{ 2 } &&
			inferredMatrixGlobal->type.layout == compiler::TypeLayout{ 24, 4 } &&
			inferredMatrixGlobal->initializerElements == std::vector<std::int64_t>{ 1, 2, 0, 3, 4, 5 } &&
			!inferredMatrixGlobal->isZeroInitialized;
		const bool hasInferredCubeGlobal = inferredCubeGlobal != module.globals.end() &&
			inferredCubeGlobal->type.arrayCount == std::size_t{ 2 } &&
			inferredCubeGlobal->type.layout == compiler::TypeLayout{ 32, 4 } &&
			inferredCubeGlobal->initializerElements == std::vector<std::int64_t>{ 1, 0, 2, 3, 4, 5, 6, 0 } &&
			!inferredCubeGlobal->isZeroInitialized;
		const bool hasInferredDesignatedMatrixGlobal = inferredDesignatedMatrixGlobal != module.globals.end() &&
			inferredDesignatedMatrixGlobal->type.arrayCount == std::size_t{ 4 } &&
			inferredDesignatedMatrixGlobal->type.layout == compiler::TypeLayout{ 48, 4 } &&
			inferredDesignatedMatrixGlobal->initializerElements ==
				std::vector<std::int64_t>{ 0, 0, 0, 0, 0, 0, 7, 0, 0, 8, 9, 0 } &&
			!inferredDesignatedMatrixGlobal->isZeroInitialized;
		const bool hasDesignatedMatrixGlobal = designatedMatrixGlobal != module.globals.end() &&
			designatedMatrixGlobal->initializerElements == std::vector<std::int64_t>{ 0, 0, 5, 0, 7, 8 } &&
			!designatedMatrixGlobal->isZeroInitialized;
		const bool hasDeepDesignatedMatrixGlobal = deepDesignatedMatrixGlobal != module.globals.end() &&
			deepDesignatedMatrixGlobal->initializerElements == std::vector<std::int64_t>{ 0, 4, 0, 7, 0, 9 } &&
			!deepDesignatedMatrixGlobal->isZeroInitialized &&
			chainedPositionalMatrixGlobal != module.globals.end() &&
			chainedPositionalMatrixGlobal->initializerElements ==
				std::vector<std::int64_t>{ 0, 4, 5, 9, 10, 0 } &&
			!chainedPositionalMatrixGlobal->isZeroInitialized &&
			chainedNestedMatrixGlobal != module.globals.end() &&
			chainedNestedMatrixGlobal->initializerElements == std::vector<std::int64_t>{ 0, 1, 2, 3, 4, 5 } &&
			!chainedNestedMatrixGlobal->isZeroInitialized;
		const bool hasMixedDesignatedMatrixGlobal = mixedDesignatedMatrixGlobal != module.globals.end() &&
			mixedDesignatedMatrixGlobal->initializerElements == std::vector<std::int64_t>{ 0, 0, 9, 5, 6, 0 } &&
			!mixedDesignatedMatrixGlobal->isZeroInitialized;
		const bool hasExternalGlobal = externalGlobal != module.globals.end() && externalGlobal->isExternalDeclaration;
		const bool hasInternalGlobal = internalGlobal != module.globals.end() &&
			internalGlobal->hasInternalLinkage && internalGlobal->initializerValue == 6;
		const bool hasPairGlobal = pairGlobal != module.globals.end() &&
			pairGlobal->initializerElements == std::vector<std::int64_t>{ 3, 0, 0 } &&
			!pairGlobal->isZeroInitialized;
		const bool hasDesignatedPairGlobal = designatedPairGlobal != module.globals.end() &&
			designatedPairGlobal->initializerElements == std::vector<std::int64_t>{ 4, 6, 0 } &&
			!designatedPairGlobal->isZeroInitialized;
		const bool hasPairArrayGlobal = pairArrayGlobal != module.globals.end() &&
			pairArrayGlobal->initializerElements == std::vector<std::int64_t>{ 1, 2, 0, 3, 0, 0 } &&
			!pairArrayGlobal->isZeroInitialized;
		const bool hasDesignatedPairArrayGlobal = designatedPairArrayGlobal != module.globals.end() &&
			designatedPairArrayGlobal->initializerElements == std::vector<std::int64_t>{ 0, 0, 0, 5, 6, 0, 7, 0, 0 } &&
			!designatedPairArrayGlobal->isZeroInitialized;
		const auto internalFunction = std::find_if(module.functions.begin(), module.functions.end(),
			[](const compiler::TacFunction& function) { return function.name == "internal_function"; });
		const bool hasInternalFunction = internalFunction != module.functions.end() &&
			internalFunction->hasInternalLinkage;
		const bool hasPaddedTextGlobal = textGlobal != module.globals.end() &&
			textGlobal->initializerBytes == std::vector<std::int64_t>{ 97, 10, 65, 0, 0, 0 };
		const bool hasExactGlobal = exactGlobal != module.globals.end() &&
			exactGlobal->initializerBytes == std::vector<std::int64_t>{ 97, 98, 99 };
		bool hasPrototypeParameters = false;
		bool hasOldStyleParameters = false;
		for (const auto& function : module.functions)
		{
			if (function.name == "add")
			{
				hasPrototypeParameters = function.parameters.size() == 2 &&
					function.parameters[0].first == "left" &&
					function.parameters[1].first == "right" &&
					function.parameters[0].second.kind == compiler::SemanticTypeKind::Integer &&
					function.parameters[1].second.kind == compiler::SemanticTypeKind::Integer;
			}
			else if (function.name == "old_style")
			{
				hasOldStyleParameters = function.parameters.size() == 2 &&
					function.parameters[0].first == "a" && function.parameters[1].first == "b" &&
					function.parameters[0].second.kind == compiler::SemanticTypeKind::Integer &&
					function.parameters[1].second.kind == compiler::SemanticTypeKind::Integer;
			}
		}
		bool hasTypedBinary = false;
		bool hasCall = false;
		bool hasReturn = false;
		bool hasBranch = false;
		bool hasJump = false;
		bool hasLabel = false;
		bool hasIntegerArgumentPromotion = false;
		bool hasFloatingArgumentPromotion = false;
		bool hasScalarCompoundLiteralValue = false;
		bool hasReversedSubscriptOperands = false;
		bool hasNestedDesignatorStore = false;
		bool hasTypedVoidReturn = false;
		bool hasPostfixOldValue = false;
		bool hasZeroInitializedLocalArray = false;
		bool hasStringArrayElements = false;
		bool hasExactFitStringArray = false;
		for (const auto& function : module.functions)
		{
			if (function.name == "exact_string_array_initializer")
			{
				std::vector<std::string> values;
				for (const auto& instruction : function.instructions)
				{
					if (instruction.opcode == compiler::TacOpcode::Constant &&
						instruction.operation == "string-character")
					{
						values.push_back(instruction.firstOperand);
					}
				}
				hasExactFitStringArray = values == std::vector<std::string>{ "97", "98", "99" };
			}
			if (function.name == "string_array_initializer")
			{
				const auto zeroInitialize = std::find_if(function.instructions.begin(), function.instructions.end(),
					[](const compiler::TacInstruction& instruction)
					{
						return instruction.opcode == compiler::TacOpcode::ZeroInitialize &&
							instruction.type.kind == compiler::SemanticTypeKind::Array;
					});
				std::vector<std::string> values;
				for (const auto& instruction : function.instructions)
				{
					if (instruction.opcode == compiler::TacOpcode::Constant &&
						instruction.operation == "string-character" &&
						instruction.type.kind == compiler::SemanticTypeKind::Integer)
					{
						values.push_back(instruction.firstOperand);
					}
				}
				hasStringArrayElements = zeroInitialize != function.instructions.end() && values.size() == 4 &&
					values[0] == "97" && values[1] == "10" && values[2] == "65" && values[3] == "0";
			}
			if (function.name == "omitted_initializer_elements")
			{
				const auto zeroInitialize = std::find_if(function.instructions.begin(), function.instructions.end(),
					[](const compiler::TacInstruction& instruction)
					{
						return instruction.opcode == compiler::TacOpcode::ZeroInitialize &&
							instruction.type.kind == compiler::SemanticTypeKind::Array;
					});
				const auto constant = std::find_if(function.instructions.begin(), function.instructions.end(),
					[](const compiler::TacInstruction& instruction)
					{
						return instruction.opcode == compiler::TacOpcode::Constant && instruction.firstOperand == "9";
					});
				hasZeroInitializedLocalArray = zeroInitialize != function.instructions.end() &&
					constant != function.instructions.end() && zeroInitialize < constant;
			}
			if (function.name == "postfix_old_value")
			{
				const auto postfixLoad = std::find_if(function.instructions.begin(), function.instructions.end(),
					[](const compiler::TacInstruction& instruction)
					{
						return instruction.opcode == compiler::TacOpcode::Load;
					});
				const auto postfixStore = std::find_if(function.instructions.begin(), function.instructions.end(),
					[](const compiler::TacInstruction& instruction)
					{
						return instruction.opcode == compiler::TacOpcode::Store;
					});
				const auto returned = std::find_if(function.instructions.begin(), function.instructions.end(),
					[](const compiler::TacInstruction& instruction)
					{
						return instruction.opcode == compiler::TacOpcode::Return;
					});
				hasPostfixOldValue = postfixLoad != function.instructions.end() &&
					postfixStore != function.instructions.end() && returned != function.instructions.end() &&
					postfixStore->firstOperand == postfixLoad->firstOperand &&
					postfixStore->secondOperand != postfixLoad->result &&
					returned->firstOperand == postfixLoad->result;
			}
			if (function.name == "explicit_void_return")
			{
				hasTypedVoidReturn = std::any_of(function.instructions.begin(), function.instructions.end(),
					[](const compiler::TacInstruction& instruction)
					{
						return instruction.opcode == compiler::TacOpcode::Return &&
							instruction.type.kind == compiler::SemanticTypeKind::Void;
					});
			}
			if (function.name == "nested_designator")
			{
				const auto constant = std::find_if(function.instructions.begin(), function.instructions.end(),
					[](const compiler::TacInstruction& instruction)
					{
						return instruction.opcode == compiler::TacOpcode::Constant && instruction.firstOperand == "9";
					});
				const auto store = std::find_if(function.instructions.begin(), function.instructions.end(),
					[&constant, &function](const compiler::TacInstruction& instruction)
					{
						return instruction.opcode == compiler::TacOpcode::Store &&
							constant != function.instructions.end() && instruction.secondOperand == constant->result &&
							instruction.type.kind == compiler::SemanticTypeKind::Integer;
					});
				if (store != function.instructions.end())
				{
					const auto innerAddress = std::find_if(function.instructions.begin(), store,
						[&store](const compiler::TacInstruction& instruction)
						{
							return instruction.opcode == compiler::TacOpcode::Binary &&
								instruction.operation == "member-address" &&
								instruction.secondOperand == "value" && instruction.result == store->firstOperand;
						});
					if (innerAddress != store)
					{
						const auto outerAddress = std::find_if(function.instructions.begin(), innerAddress,
							[&innerAddress](const compiler::TacInstruction& instruction)
							{
								return instruction.opcode == compiler::TacOpcode::Binary &&
									instruction.operation == "member-address" &&
									instruction.secondOperand == "inner" &&
									instruction.result == innerAddress->firstOperand;
							});
						hasNestedDesignatorStore = outerAddress != innerAddress;
					}
				}
			}
			if (function.name == "reversed_subscript")
			{
				const auto address = std::find_if(function.instructions.begin(), function.instructions.end(),
					[](const compiler::TacInstruction& instruction)
					{
						return instruction.opcode == compiler::TacOpcode::Binary &&
							instruction.operation == "index-address";
					});
				if (address != function.instructions.end())
				{
					const auto pointerValue = std::find_if(function.instructions.begin(), function.instructions.end(),
						[&address](const compiler::TacInstruction& instruction)
						{
							return instruction.opcode == compiler::TacOpcode::Load &&
								instruction.result == address->firstOperand &&
								instruction.type.kind == compiler::SemanticTypeKind::Pointer;
						});
					const auto indexValue = std::find_if(function.instructions.begin(), function.instructions.end(),
						[&address](const compiler::TacInstruction& instruction)
						{
							return instruction.opcode == compiler::TacOpcode::Load &&
								instruction.result == address->secondOperand &&
								instruction.type.kind == compiler::SemanticTypeKind::Integer;
						});
					hasReversedSubscriptOperands = pointerValue != function.instructions.end() &&
						indexValue != function.instructions.end();
				}
			}
			if (function.name == "scalar_compound_literal")
			{
				const auto load = std::find_if(function.instructions.begin(), function.instructions.end(),
					[](const compiler::TacInstruction& instruction)
					{
						return instruction.opcode == compiler::TacOpcode::Load &&
							instruction.type.kind == compiler::SemanticTypeKind::Integer;
					});
				const auto returned = std::find_if(function.instructions.begin(), function.instructions.end(),
					[](const compiler::TacInstruction& instruction)
					{
						return instruction.opcode == compiler::TacOpcode::Return;
					});
				hasScalarCompoundLiteralValue = load != function.instructions.end() &&
					returned != function.instructions.end() && returned->firstOperand == load->result;
			}
			for (const auto& instruction : function.instructions)
			{
				hasTypedBinary = hasTypedBinary ||
					(instruction.opcode == compiler::TacOpcode::Binary && instruction.type.kind == compiler::SemanticTypeKind::Integer);
				hasCall = hasCall || instruction.opcode == compiler::TacOpcode::Call;
				hasReturn = hasReturn || instruction.opcode == compiler::TacOpcode::Return;
				hasBranch = hasBranch || instruction.opcode == compiler::TacOpcode::Branch;
				hasJump = hasJump || instruction.opcode == compiler::TacOpcode::Jump;
				hasLabel = hasLabel || instruction.opcode == compiler::TacOpcode::Label;
				if (instruction.opcode == compiler::TacOpcode::Unary &&
					instruction.operation == "default-argument-promotion")
				{
					hasIntegerArgumentPromotion = hasIntegerArgumentPromotion ||
						(instruction.type.kind == compiler::SemanticTypeKind::Integer &&
							instruction.type.scalar == compiler::ScalarType::Int);
					hasFloatingArgumentPromotion = hasFloatingArgumentPromotion ||
						(instruction.type.kind == compiler::SemanticTypeKind::Floating &&
							instruction.type.scalar == compiler::ScalarType::Double);
				}
			}
		}
		return module.complete && hasFunctionCount && hasGlobalCount && hasZeroGlobal && hasValueGlobal &&
			hasBracedValueGlobal && hasValuesGlobal && hasInferredValuesGlobal &&
			hasInferredDesignatedValuesGlobal &&
			hasDesignatedValuesGlobal && hasMatrixGlobal && hasInferredMatrixGlobal && hasInferredCubeGlobal &&
			hasInferredDesignatedMatrixGlobal && hasDesignatedMatrixGlobal &&
			hasDeepDesignatedMatrixGlobal && hasMixedDesignatedMatrixGlobal && hasPairGlobal &&
			hasDesignatedPairGlobal && hasPairArrayGlobal && hasDesignatedPairArrayGlobal && hasExternalGlobal &&
			hasInternalGlobal && hasInternalFunction &&
			hasPaddedTextGlobal && hasExactGlobal && hasPrototypeParameters &&
			hasOldStyleParameters && hasTypedBinary && hasCall && hasReturn && hasBranch && hasJump &&
			hasLabel && hasIntegerArgumentPromotion && hasFloatingArgumentPromotion &&
			hasScalarCompoundLiteralValue && hasReversedSubscriptOperands && hasNestedDesignatorStore &&
			hasTypedVoidReturn && hasPostfixOldValue && hasZeroInitializedLocalArray &&
			hasStringArrayElements && hasExactFitStringArray;
	}

	bool TestIncludeAndCommandLineDefines()
	{
		compiler::SourceManager sources;
		const auto testDirectory = std::filesystem::path(__FILE__).parent_path();
		const auto file = sources.addSource(testDirectory / "root.c",
			"#include \"fixtures/defs.h\"\nint value = HEADER_VALUE + EXTRA;\n");
		compiler::CompilerOptions options;
		options.defines.emplace_back("EXTRA=5");
		compiler::DiagnosticEngine diagnostics(sources);
		compiler::Preprocessor preprocessor(sources, diagnostics, options);
		const auto result = preprocessor.preprocess(file);
		return !diagnostics.hasErrors() &&
			result.text.find("int value = 7 + 5;") != std::string::npos;
	}

	bool TestPreprocessorRecoveryAndLocationMapping()
	{
		compiler::SourceManager sources;
		const auto file = sources.addSource("mapped.c", "#define BAD @\nBAD\n#endif\n");
		compiler::CompilerOptions options;
		compiler::DiagnosticEngine diagnostics(sources);
		compiler::Preprocessor preprocessor(sources, diagnostics, options);
		const auto preprocessed = preprocessor.preprocess(file);
		compiler::Lexer lexer(preprocessed, diagnostics);
		static_cast<void>(lexer.lex());

		bool mappedError = false;
		bool unmatchedConditional = false;
		for (const auto& diagnostic : diagnostics.diagnostics())
		{
			mappedError = mappedError || (diagnostic.id == compiler::DiagId::InvalidCharacter &&
				sources.position(diagnostic.location).line == 2);
			unmatchedConditional = unmatchedConditional ||
				diagnostic.id == compiler::DiagId::ConditionalDirectiveMismatch;
		}
		return mappedError && unmatchedConditional;
	}

	bool TestParserDeclarationsStatementsAndPrecedence()
	{
		compiler::SourceManager sources;
		const auto file = sources.addSource("parser.c",
			"typedef unsigned long word;\n"
			"int add(word left, word right) {\n"
			"  int sum = left + right * 2;\n"
			"  for (int i = 0; i < 3; i++) sum += i;\n"
			"  if (sum > 10) return sum; else return 10;\n"
			"}\n");
		const auto mapped = sources.makeMappedSource(file);
		compiler::DiagnosticEngine diagnostics(sources);
		compiler::Lexer lexer(mapped, diagnostics);
		const auto tokens = lexer.lex();
		compiler::Parser parser(tokens, diagnostics);
		auto unit = parser.parseTranslationUnit();
		if (diagnostics.hasErrors() || unit.declarations.size() != 2 ||
			!std::holds_alternative<compiler::FunctionDefinition>(unit.declarations.back()))
		{
			return false;
		}

		const auto& function = std::get<compiler::FunctionDefinition>(unit.declarations.back());
		if (function.declarator.name != "add" || function.declarator.suffixes.empty() ||
			function.declarator.suffixes.back().parameters.size() != 2 || function.body == nullptr ||
			function.body->statements.size() != 3)
		{
			return false;
		}

		const auto& local = function.body->statements.front()->declarations.front();
		if (local.declarators.empty() || local.declarators.front().initializer == nullptr ||
			local.declarators.front().initializer->expression == nullptr)
		{
			return false;
		}
		const auto& sum = *local.declarators.front().initializer->expression;
		return sum.kind == compiler::ExpressionKind::Binary && sum.operation == compiler::TokenKind::Plus &&
			sum.operands.size() == 2 && sum.operands[1]->kind == compiler::ExpressionKind::Binary &&
			sum.operands[1]->operation == compiler::TokenKind::Star;
	}

	bool TestParserRecoversAtNextExternalDeclaration()
	{
		compiler::SourceManager sources;
		const auto file = sources.addSource("recovery.c", "int first int second;\n");
		const auto mapped = sources.makeMappedSource(file);
		compiler::DiagnosticEngine diagnostics(sources);
		compiler::Lexer lexer(mapped, diagnostics);
		const auto tokens = lexer.lex();
		compiler::Parser parser(tokens, diagnostics);
		auto unit = parser.parseTranslationUnit();
		return diagnostics.errorCount() == 1 && unit.declarations.size() == 2 &&
			std::holds_alternative<compiler::Declaration>(unit.declarations[1]) &&
			std::get<compiler::Declaration>(unit.declarations[1]).declarators.front().declarator.name == "second";
	}

	bool TestParserC99InlineRestrictVlaAndCompoundLiteral()
	{
		compiler::SourceManager sources;
		const auto file = sources.addSource("c99-parser.c",
			"inline int f(int * restrict p) {\n"
			"  int n = 3;\n"
			"  int values[n];\n"
			"  return (int){ .value = n };\n"
			"}\n");
		const auto mapped = sources.makeMappedSource(file);
		compiler::DiagnosticEngine diagnostics(sources);
		compiler::Lexer lexer(mapped, diagnostics);
		const auto tokens = lexer.lex();
		compiler::Parser parser(tokens, diagnostics);
		auto unit = parser.parseTranslationUnit();
		if (diagnostics.hasErrors() || unit.declarations.size() != 1 ||
			!std::holds_alternative<compiler::FunctionDefinition>(unit.declarations.front()))
		{
			return false;
		}

		const auto& function = std::get<compiler::FunctionDefinition>(unit.declarations.front());
		if (function.specifiers.tokens.empty() || function.specifiers.tokens.front() != compiler::TokenKind::KwInline ||
			function.declarator.suffixes.empty() ||
			function.declarator.suffixes.front().parameters.front().pointerDepth != 1 ||
			function.declarator.suffixes.front().parameters.front().pointerQualifiers !=
				std::vector{ compiler::TokenKind::KwRestrict } ||
			function.body == nullptr || function.body->statements.size() != 3)
		{
			return false;
		}

		const auto& vla = function.body->statements[1]->declarations.front().declarators.front().declarator;
		const auto& returned = function.body->statements.back()->expression;
		return vla.name == "values" && !vla.suffixes.empty() &&
			vla.suffixes.front().kind == compiler::DeclaratorSuffix::Kind::Array &&
			vla.suffixes.front().arrayBound != nullptr && returned != nullptr &&
			returned->kind == compiler::ExpressionKind::CompoundLiteral && returned->initializer != nullptr &&
			returned->initializer->elements.size() == 1 &&
			returned->initializer->elements.front().designators.front().member == "value";
	}

	bool TestParserPreservesAggregateMembersAndEnumerators()
	{
		compiler::SourceManager sources;
		const auto file = sources.addSource("aggregates.c",
			"struct Node { int value; struct Node *next; unsigned flags : 3; unsigned : 0; int matrix[2][3]; };\n"
			"union Payload { long integer; double real; };\n"
			"enum Mode { ModeA, ModeB = 4, ModeC = ModeB + 2, };\n"
			"int values[4] = { [1 + 1] = 3 };\n");
		const auto mapped = sources.makeMappedSource(file);
		compiler::DiagnosticEngine diagnostics(sources);
		compiler::Lexer lexer(mapped, diagnostics);
		const auto tokens = lexer.lex();
		compiler::Parser parser(tokens, diagnostics);
		auto unit = parser.parseTranslationUnit();
		if (diagnostics.hasErrors() || unit.declarations.size() != 4)
		{
			return false;
		}

		const auto& structure = std::get<compiler::Declaration>(unit.declarations[0]);
		const auto& unionType = std::get<compiler::Declaration>(unit.declarations[1]);
		const auto& enumeration = std::get<compiler::Declaration>(unit.declarations[2]);
		if (structure.specifiers.aggregates.size() != 1 || unionType.specifiers.aggregates.size() != 1 ||
			enumeration.specifiers.aggregates.size() != 1)
		{
			return false;
		}

		const auto& node = *structure.specifiers.aggregates.front();
		const auto& payload = *unionType.specifiers.aggregates.front();
		const auto& mode = *enumeration.specifiers.aggregates.front();
		if (node.kind != compiler::AggregateKind::Struct || node.tag != "Node" || !node.isDefinition ||
			node.members.size() != 5 || payload.kind != compiler::AggregateKind::Union ||
			payload.members.size() != 2 || mode.kind != compiler::AggregateKind::Enum ||
			mode.tag != "Mode" || mode.enumerators.size() != 3)
		{
			return false;
		}

		const auto& namedBitField = node.members[2].declarators.front();
		const auto& unnamedBitField = node.members[3].declarators.front();
		const auto& matrix = node.members[4].declarators.front().declarator;
		const auto& arrayInitializer = *std::get<compiler::Declaration>(unit.declarations[3])
			.declarators.front().initializer;
		const auto& indexedInitializer = arrayInitializer.elements.front();
		return namedBitField.declarator.name == "flags" && namedBitField.bitFieldWidth != nullptr &&
			unnamedBitField.declarator.name.empty() && unnamedBitField.bitFieldWidth != nullptr &&
			matrix.name == "matrix" && matrix.suffixes.size() == 2 &&
			mode.enumerators[0].name == "ModeA" && mode.enumerators[0].value == nullptr &&
			mode.enumerators[1].name == "ModeB" && mode.enumerators[1].value != nullptr &&
			mode.enumerators[2].name == "ModeC" && mode.enumerators[2].value != nullptr &&
			mode.enumerators[2].value->kind == compiler::ExpressionKind::Binary &&
			indexedInitializer.designators.size() == 1 &&
			indexedInitializer.designators.front().kind == compiler::DesignatorKind::Array &&
			indexedInitializer.designators.front().index != nullptr &&
			indexedInitializer.designators.front().index->kind == compiler::ExpressionKind::Binary;
	}

	bool TestParserC99ArrayParameterDeclarators()
	{
		compiler::SourceManager sources;
		const auto file = sources.addSource("array-parameters.c",
			"int visit(int values[static const 8], int matrix[*], int (*callback)(int));\n");
		const auto mapped = sources.makeMappedSource(file);
		compiler::DiagnosticEngine diagnostics(sources);
		compiler::Lexer lexer(mapped, diagnostics);
		const auto tokens = lexer.lex();
		compiler::Parser parser(tokens, diagnostics);
		auto unit = parser.parseTranslationUnit();
		if (diagnostics.hasErrors() || unit.declarations.size() != 1)
		{
			return false;
		}

		const auto& declaration = std::get<compiler::Declaration>(unit.declarations.front());
		const auto& function = declaration.declarators.front().declarator;
		if (function.suffixes.empty() || function.suffixes.front().parameters.size() != 3)
		{
			return false;
		}

		const auto& parameters = function.suffixes.front().parameters;
		return parameters[0].name == "values" && parameters[0].suffixes.size() == 1 &&
			parameters[0].suffixes.front().staticArray &&
			parameters[0].suffixes.front().arrayQualifiers == std::vector{ compiler::TokenKind::KwConst } &&
			parameters[0].suffixes.front().arrayBound != nullptr &&
			parameters[1].suffixes.front().variableLengthUnspecified &&
			parameters[2].name == "callback" && parameters[2].pointerDepth == 1 &&
			parameters[2].suffixes.size() == 1 &&
			parameters[2].suffixes.front().kind == compiler::DeclaratorSuffix::Kind::Function;
	}

	bool TestParserRecoversWithinAggregate()
	{
		compiler::SourceManager sources;
		const auto file = sources.addSource("aggregate-recovery.c",
			"struct S { int good; int broken int after; }; int tail;\n");
		const auto mapped = sources.makeMappedSource(file);
		compiler::DiagnosticEngine diagnostics(sources);
		compiler::Lexer lexer(mapped, diagnostics);
		const auto tokens = lexer.lex();
		compiler::Parser parser(tokens, diagnostics);
		auto unit = parser.parseTranslationUnit();
		if (diagnostics.errorCount() != 1 || unit.declarations.size() != 2)
		{
			return false;
		}

		const auto& structure = std::get<compiler::Declaration>(unit.declarations.front());
		return structure.specifiers.aggregates.front()->members.size() == 3 &&
			structure.specifiers.aggregates.front()->members.back().declarators.front().declarator.name == "after" &&
			std::get<compiler::Declaration>(unit.declarations.back()).declarators.front().declarator.name == "tail";
	}

	bool TestParserRecoversWithinEnumeratorList()
	{
		compiler::SourceManager sources;
		const auto file = sources.addSource("enum-recovery.c", "enum E { First, = 2, Last }; int tail;\n");
		const auto mapped = sources.makeMappedSource(file);
		compiler::DiagnosticEngine diagnostics(sources);
		compiler::Lexer lexer(mapped, diagnostics);
		const auto tokens = lexer.lex();
		compiler::Parser parser(tokens, diagnostics);
		auto unit = parser.parseTranslationUnit();
		if (diagnostics.errorCount() != 1 || unit.declarations.size() != 2)
		{
			return false;
		}

		const auto& enumeration = std::get<compiler::Declaration>(unit.declarations.front())
			.specifiers.aggregates.front()->enumerators;
		return enumeration.size() == 2 && enumeration.front().name == "First" &&
			enumeration.back().name == "Last" &&
			std::get<compiler::Declaration>(unit.declarations.back()).declarators.front().declarator.name == "tail";
	}

	bool TestParserOldStyleFunctionDefinitions()
	{
		compiler::SourceManager sources;
		const auto file = sources.addSource("old-style.c",
			"int sum(a, b) int a; int b; { return a + b; }\n"
			"int oldPrototype(value);\n");
		const auto mapped = sources.makeMappedSource(file);
		compiler::DiagnosticEngine diagnostics(sources);
		compiler::Lexer lexer(mapped, diagnostics);
		const auto tokens = lexer.lex();
		compiler::Parser parser(tokens, diagnostics);
		auto unit = parser.parseTranslationUnit();
		if (diagnostics.hasErrors() || unit.declarations.size() != 2 ||
			!std::holds_alternative<compiler::FunctionDefinition>(unit.declarations.front()))
		{
			return false;
		}

		const auto& definition = std::get<compiler::FunctionDefinition>(unit.declarations.front());
		const auto& functionSuffix = definition.declarator.suffixes.back();
		const auto& prototype = std::get<compiler::Declaration>(unit.declarations.back());
		return functionSuffix.oldStyleIdentifierList && functionSuffix.oldStyleParameterNames ==
			std::vector<std::string>{ "a", "b" } && definition.parameterDeclarations.size() == 2 &&
			definition.parameterDeclarations[0].declarators.front().declarator.name == "a" &&
			definition.parameterDeclarations[1].declarators.front().declarator.name == "b" &&
			definition.body != nullptr && definition.body->statements.front()->expression->kind ==
				compiler::ExpressionKind::Binary &&
			std::get<compiler::Declaration>(unit.declarations.back()).declarators.front().declarator.name ==
				"oldPrototype" &&
			prototype.declarators.front().declarator.suffixes.front().oldStyleParameterNames ==
				std::vector<std::string>{ "value" };
	}

	bool TestParserRecoversInOldStyleParameterDeclarations()
	{
		compiler::SourceManager sources;
		const auto file = sources.addSource("old-style-recovery.c",
			"int recovered(value) int value { return value; } int tail;\n");
		const auto mapped = sources.makeMappedSource(file);
		compiler::DiagnosticEngine diagnostics(sources);
		compiler::Lexer lexer(mapped, diagnostics);
		const auto tokens = lexer.lex();
		compiler::Parser parser(tokens, diagnostics);
		const auto unit = parser.parseTranslationUnit();
		return diagnostics.errorCount() == 1 && unit.declarations.size() == 2 &&
			std::holds_alternative<compiler::FunctionDefinition>(unit.declarations.front()) &&
			std::get<compiler::FunctionDefinition>(unit.declarations.front()).parameterDeclarations.size() == 1 &&
			std::get<compiler::Declaration>(unit.declarations.back()).declarators.front().declarator.name == "tail";
	}

	bool TestParserNestedAbstractDeclarators()
	{
		compiler::SourceManager sources;
		const auto file = sources.addSource("abstract-declarators.c",
			"int (*arrayPointer)[4];\n"
			"int (*functionPointer)(int);\n"
			"int cast(void) { return (int (*)(int))0; }\n"
			"int size(void) { return sizeof(int (*)[4]); }\n");
		const auto mapped = sources.makeMappedSource(file);
		compiler::DiagnosticEngine diagnostics(sources);
		compiler::Lexer lexer(mapped, diagnostics);
		const auto tokens = lexer.lex();
		compiler::Parser parser(tokens, diagnostics);
		const auto unit = parser.parseTranslationUnit();
		const auto renderedDiagnostics = diagnostics.renderAll();
		const std::wstring diagnosticMessage(renderedDiagnostics.begin(), renderedDiagnostics.end());
		Assert::IsTrue(!diagnostics.hasErrors(), diagnosticMessage.c_str());
		Assert::IsTrue(unit.declarations.size() == 4);

		const auto& arrayPointer = std::get<compiler::Declaration>(unit.declarations[0])
			.declarators.front().declarator;
		const auto& functionPointer = std::get<compiler::Declaration>(unit.declarations[1])
			.declarators.front().declarator;
		const auto& cast = std::get<compiler::FunctionDefinition>(unit.declarations[2])
			.body->statements.front()->expression;
		const auto& size = std::get<compiler::FunctionDefinition>(unit.declarations[3])
			.body->statements.front()->expression;
		Assert::IsTrue(arrayPointer.pointerDepth == 1 && arrayPointer.suffixes.size() == 1 &&
			arrayPointer.suffixes.front().kind == compiler::DeclaratorSuffix::Kind::Array);
		Assert::IsTrue(functionPointer.pointerDepth == 1 && functionPointer.suffixes.size() == 1 &&
			functionPointer.suffixes.front().kind == compiler::DeclaratorSuffix::Kind::Function);
		Assert::IsTrue(cast != nullptr && cast->kind == compiler::ExpressionKind::Cast && cast->typeName != nullptr);
		Assert::IsTrue(cast->typeName->hasAbstractDeclarator && cast->typeName->abstractDeclarator.pointerDepth == 1 &&
			cast->typeName->abstractDeclarator.suffixes.front().kind == compiler::DeclaratorSuffix::Kind::Function);
		Assert::IsTrue(size != nullptr && size->kind == compiler::ExpressionKind::Sizeof && size->typeName != nullptr);
		Assert::IsTrue(size->typeName->hasAbstractDeclarator && size->typeName->abstractDeclarator.pointerDepth == 1 &&
			size->typeName->abstractDeclarator.suffixes.front().kind == compiler::DeclaratorSuffix::Kind::Array);
		return true;
	}

	bool TestParserDeclarationScopesAndStatements()
	{
		compiler::SourceManager sources;
		const auto file = sources.addSource("typedef-scopes.c",
			"typedef int Value;\n"
			"int use(void) { int Value; Value = 1; { typedef char Inner; Inner item; } return Value; }\n"
			"Value global;\n");
		const auto mapped = sources.makeMappedSource(file);
		compiler::DiagnosticEngine diagnostics(sources);
		compiler::Lexer lexer(mapped, diagnostics);
		const auto tokens = lexer.lex();
		compiler::Parser parser(tokens, diagnostics);
		const auto unit = parser.parseTranslationUnit();
		if (diagnostics.hasErrors() || unit.declarations.size() != 3 ||
			!std::holds_alternative<compiler::FunctionDefinition>(unit.declarations[1]))
		{
			return false;
		}

		const auto& function = std::get<compiler::FunctionDefinition>(unit.declarations[1]);
		const auto& body = *function.body;
		return body.statements.size() == 4 &&
			body.statements[0]->kind == compiler::StatementKind::Declaration &&
			body.statements[0]->declarations.front().declarators.front().declarator.name == "Value" &&
			body.statements[1]->kind == compiler::StatementKind::Expression &&
			body.statements[2]->kind == compiler::StatementKind::Compound &&
			body.statements[2]->statements.front()->kind == compiler::StatementKind::Declaration &&
			std::get<compiler::Declaration>(unit.declarations[2]).declarators.front().declarator.name == "global";
	}

	bool TestParserCompoundLiteralPostfixExpressions()
	{
		compiler::SourceManager sources;
		const auto file = sources.addSource("compound-literal-postfix.c",
			"struct Item { int value; };\n"
			"int access(void) { return ((struct Item){ .value = 1 }).value + (int[]){ 2, 3 }[0]; }\n");
		const auto mapped = sources.makeMappedSource(file);
		compiler::DiagnosticEngine diagnostics(sources);
		compiler::Lexer lexer(mapped, diagnostics);
		const auto tokens = lexer.lex();
		compiler::Parser parser(tokens, diagnostics);
		const auto unit = parser.parseTranslationUnit();
		if (diagnostics.hasErrors() || unit.declarations.size() != 2)
		{
			return false;
		}

		const auto& function = std::get<compiler::FunctionDefinition>(unit.declarations.back());
		const auto& result = *function.body->statements.front()->expression;
		return result.kind == compiler::ExpressionKind::Binary && result.operands.size() == 2 &&
			result.operands[0]->kind == compiler::ExpressionKind::Member &&
			result.operands[0]->operands.front()->kind == compiler::ExpressionKind::CompoundLiteral &&
			result.operands[1]->kind == compiler::ExpressionKind::Subscript &&
			result.operands[1]->operands.front()->kind == compiler::ExpressionKind::CompoundLiteral;
	}

	bool TestParserNestedFunctionDefinitionDeclarator()
	{
		compiler::SourceManager sources;
		const auto file = sources.addSource("function-returning-array-pointer.c",
			"int (*make(void))[3] { static int values[3]; return &values; }\n");
		const auto mapped = sources.makeMappedSource(file);
		compiler::DiagnosticEngine diagnostics(sources);
		compiler::Lexer lexer(mapped, diagnostics);
		const auto tokens = lexer.lex();
		compiler::Parser parser(tokens, diagnostics);
		auto unit = parser.parseTranslationUnit();
		if (diagnostics.hasErrors() || unit.declarations.size() != 1 ||
			!std::holds_alternative<compiler::FunctionDefinition>(unit.declarations.front()))
		{
			return false;
		}

		const auto& definition = std::get<compiler::FunctionDefinition>(unit.declarations.front());
		return definition.declarator.name == "make" && definition.declarator.suffixes.size() == 2 &&
			definition.declarator.suffixes.front().kind == compiler::DeclaratorSuffix::Kind::Function &&
			definition.declarator.suffixes.back().kind == compiler::DeclaratorSuffix::Kind::Array &&
			definition.body != nullptr;
	}

	bool TestTargetScalarLayouts()
	{
		const compiler::TargetInfo target16(compiler::TargetArch::Masm16);
		const compiler::TargetInfo target32(compiler::TargetArch::Masm32);
		const compiler::TargetInfo target64(compiler::TargetArch::Masm64);
		const auto get = [](const compiler::TargetInfo& target, compiler::ScalarType type)
		{
			return target.layoutOf(type).value_or(compiler::TypeLayout{});
		};
		const std::array layouts16{
			std::pair{ compiler::ScalarType::Bool, compiler::TypeLayout{ 1, 1 } },
			std::pair{ compiler::ScalarType::Char, compiler::TypeLayout{ 1, 1 } },
			std::pair{ compiler::ScalarType::Short, compiler::TypeLayout{ 2, 2 } },
			std::pair{ compiler::ScalarType::Int, compiler::TypeLayout{ 2, 2 } },
			std::pair{ compiler::ScalarType::Long, compiler::TypeLayout{ 4, 2 } },
			std::pair{ compiler::ScalarType::LongLong, compiler::TypeLayout{ 8, 2 } },
			std::pair{ compiler::ScalarType::Float, compiler::TypeLayout{ 4, 4 } },
			std::pair{ compiler::ScalarType::Double, compiler::TypeLayout{ 8, 2 } },
			std::pair{ compiler::ScalarType::LongDouble, compiler::TypeLayout{ 10, 2 } },
			std::pair{ compiler::ScalarType::Pointer, compiler::TypeLayout{ 2, 2 } }
		};
		const std::array layouts32{
			std::pair{ compiler::ScalarType::Bool, compiler::TypeLayout{ 1, 1 } },
			std::pair{ compiler::ScalarType::Char, compiler::TypeLayout{ 1, 1 } },
			std::pair{ compiler::ScalarType::Short, compiler::TypeLayout{ 2, 2 } },
			std::pair{ compiler::ScalarType::Int, compiler::TypeLayout{ 4, 4 } },
			std::pair{ compiler::ScalarType::Long, compiler::TypeLayout{ 4, 4 } },
			std::pair{ compiler::ScalarType::LongLong, compiler::TypeLayout{ 8, 8 } },
			std::pair{ compiler::ScalarType::Float, compiler::TypeLayout{ 4, 4 } },
			std::pair{ compiler::ScalarType::Double, compiler::TypeLayout{ 8, 8 } },
			std::pair{ compiler::ScalarType::LongDouble, compiler::TypeLayout{ 8, 8 } },
			std::pair{ compiler::ScalarType::Pointer, compiler::TypeLayout{ 4, 4 } }
		};
		const std::array layouts64{
			std::pair{ compiler::ScalarType::Bool, compiler::TypeLayout{ 1, 1 } },
			std::pair{ compiler::ScalarType::Char, compiler::TypeLayout{ 1, 1 } },
			std::pair{ compiler::ScalarType::Short, compiler::TypeLayout{ 2, 2 } },
			std::pair{ compiler::ScalarType::Int, compiler::TypeLayout{ 4, 4 } },
			std::pair{ compiler::ScalarType::Long, compiler::TypeLayout{ 4, 4 } },
			std::pair{ compiler::ScalarType::LongLong, compiler::TypeLayout{ 8, 8 } },
			std::pair{ compiler::ScalarType::Float, compiler::TypeLayout{ 4, 4 } },
			std::pair{ compiler::ScalarType::Double, compiler::TypeLayout{ 8, 8 } },
			std::pair{ compiler::ScalarType::LongDouble, compiler::TypeLayout{ 8, 8 } },
			std::pair{ compiler::ScalarType::Pointer, compiler::TypeLayout{ 8, 8 } }
		};
		const auto matches = [&get](const compiler::TargetInfo& target, const auto& layouts)
		{
			return std::all_of(layouts.begin(), layouts.end(), [&target, &get](const auto& layout)
			{
				return get(target, layout.first) == layout.second;
			});
		};

		return matches(target16, layouts16) && target16.stackAlignment() == 2 &&
			matches(target32, layouts32) && target32.stackAlignment() == 4 &&
			matches(target64, layouts64) && target64.stackAlignment() == 16;
	}

	bool TestSemanticPrimitiveTypesAndSymbols()
	{
		compiler::SourceManager sources;
		const auto file = sources.addSource("semantic-types.c",
			"typedef unsigned long Count;\n"
			"enum Kind { One };\n"
			"Count total;\n"
			"int compute(int parameter) { int local; { long inner; } return 0; }\n");
		const auto mapped = sources.makeMappedSource(file);
		compiler::DiagnosticEngine diagnostics(sources);
		compiler::Lexer lexer(mapped, diagnostics);
		const auto tokens = lexer.lex();
		compiler::Parser parser(tokens, diagnostics);
		auto unit = parser.parseTranslationUnit();
		const compiler::TargetInfo target(compiler::TargetArch::Masm64);
		compiler::SemanticAnalyzer analyzer(target, diagnostics);
		if (diagnostics.hasErrors() || !analyzer.analyze(unit) || analyzer.globalSymbols().size() != 4)
		{
			return false;
		}

		const auto find = [&analyzer](std::string_view name) -> const compiler::SemanticSymbol*
		{
			for (const auto& symbol : analyzer.globalSymbols())
			{
				if (symbol.name == name)
				{
					return &symbol;
				}
			}
			return nullptr;
		};
		const auto* count = find("Count");
		const auto* enumerator = find("One");
		const auto* total = find("total");
		const auto* function = find("compute");
		return count != nullptr && count->kind == compiler::SemanticSymbolKind::Typedef &&
			count->type.kind == compiler::SemanticTypeKind::Integer && count->type.scalar == compiler::ScalarType::Long &&
			count->type.isUnsigned && count->type.layout == compiler::TypeLayout{ 4, 4 } &&
			enumerator != nullptr && enumerator->kind == compiler::SemanticSymbolKind::Enumerator &&
			enumerator->type.scalar == compiler::ScalarType::Int && total != nullptr &&
			total->type.alias == "Count" && function != nullptr &&
			function->kind == compiler::SemanticSymbolKind::Function;
	}

	bool TestSemanticDiagnostics()
	{
		compiler::SourceManager sources;
		const auto file = sources.addSource("semantic-errors.c",
			"int value; int value = 2; int value = 3;\n"
			"int float invalid;\n");
		const auto mapped = sources.makeMappedSource(file);
		compiler::DiagnosticEngine diagnostics(sources);
		compiler::Lexer lexer(mapped, diagnostics);
		const auto tokens = lexer.lex();
		compiler::Parser parser(tokens, diagnostics);
		auto unit = parser.parseTranslationUnit();
		const auto parserDiagnosticCount = diagnostics.diagnostics().size();
		const compiler::TargetInfo target(compiler::TargetArch::Masm32);
		compiler::SemanticAnalyzer analyzer(target, diagnostics);
		const bool succeeded = analyzer.analyze(unit);
		const auto reported = diagnostics.diagnostics();
		Assert::IsFalse(succeeded);
		Assert::AreEqual(std::size_t{ 0 }, parserDiagnosticCount);
		Assert::AreEqual(std::size_t{ 2 }, reported.size());
		if (reported.size() != 2)
		{
			return false;
		}
		Assert::AreEqual(static_cast<int>(compiler::DiagId::ConflictingDeclaration),
			static_cast<int>(reported[0].id));
		Assert::AreEqual(static_cast<int>(compiler::DiagId::InvalidTypeSpecifierCombination),
			static_cast<int>(reported[1].id));
		const auto duplicatePosition = sources.position(reported[0].location);
		const auto invalidPosition = sources.position(reported[1].location);
		Assert::AreEqual(std::uint32_t{ 1 }, duplicatePosition.line);
		Assert::AreEqual(std::uint32_t{ 31 }, duplicatePosition.column);
		Assert::AreEqual(std::uint32_t{ 2 }, invalidPosition.line);
		Assert::AreEqual(std::uint32_t{ 11 }, invalidPosition.column);
		return true;
	}

	bool TestSemanticFunctionRedeclarations()
	{
		compiler::SourceManager sources;
		const auto file = sources.addSource("semantic-function-redeclarations.c",
			"int compatible_first(); int compatible_first(int);\n"
			"int compatible_second(int); int compatible_second();\n"
			"int invalid_float_parameter(); int invalid_float_parameter(float);\n"
			"int invalid_narrow_parameter(); int invalid_narrow_parameter(char);\n"
			"int invalid_variadic(); int invalid_variadic(int, ...);\n");
		const auto mapped = sources.makeMappedSource(file);
		compiler::DiagnosticEngine diagnostics(sources);
		compiler::Lexer lexer(mapped, diagnostics);
		const auto tokens = lexer.lex();
		compiler::Parser parser(tokens, diagnostics);
		auto unit = parser.parseTranslationUnit();
		const compiler::TargetInfo target(compiler::TargetArch::Masm64);
		compiler::SemanticAnalyzer analyzer(target, diagnostics);
		static_cast<void>(analyzer.analyze(unit));
		const auto reported = diagnostics.diagnostics();
		return reported.size() == 3 && std::all_of(reported.begin(), reported.end(),
			[](const compiler::Diagnostic& diagnostic)
			{
				return diagnostic.id == compiler::DiagId::ConflictingDeclaration;
			});
	}

	bool TestSemanticBlockExternDeclarations()
	{
		compiler::SourceManager sources;
		const auto file = sources.addSource("semantic-block-extern.c",
			"int shared_object; int shared_function(int value);\n"
			"int check(void) { extern int shared_object; extern int shared_function(int); "
			"extern double shared_object; extern int shared_function(double); return 0; }\n"
			"int first_local_linkage(void) { extern int isolated_name; return 0; }\n"
			"int second_local_linkage(void) { extern double isolated_name; return 0; }\n"
			"int prior_compatible(void) { extern int later_object; extern int later_function(int); return 0; }\n"
			"int later_object; int later_function(int value);\n"
			"int prior_conflict(void) { extern int reverse_object; extern int reverse_function(int); return 0; }\n"
			"double reverse_object; int reverse_function(double);\n"
			"int invalid_local_initializer(void) { extern int initialized = 1; return 0; }\n"
			"extern int valid_file_initializer = 2;\n");
		const auto mapped = sources.makeMappedSource(file);
		compiler::DiagnosticEngine diagnostics(sources);
		compiler::Lexer lexer(mapped, diagnostics);
		const auto tokens = lexer.lex();
		compiler::Parser parser(tokens, diagnostics);
		auto unit = parser.parseTranslationUnit();
		const compiler::TargetInfo target(compiler::TargetArch::Masm64);
		compiler::SemanticAnalyzer analyzer(target, diagnostics);
		static_cast<void>(analyzer.analyze(unit));
		const auto reported = diagnostics.diagnostics();
		return reported.size() == 6 &&
			std::count_if(reported.begin(), reported.end(), [](const compiler::Diagnostic& diagnostic)
			{
				return diagnostic.id == compiler::DiagId::ConflictingDeclaration;
			}) == 5 &&
			std::count_if(reported.begin(), reported.end(), [](const compiler::Diagnostic& diagnostic)
			{
				return diagnostic.id == compiler::DiagId::InvalidInitializer;
			}) == 1;
	}

	bool TestSemanticStorageClassSpecifiers()
	{
		compiler::SourceManager sources;
		const auto file = sources.addSource("semantic-storage-classes.c",
			"static int valid_static; typedef int ValidType; extern int valid_extern;\n"
			"static extern int invalid_static_extern;\n"
			"typedef static int InvalidType;\n"
			"auto int invalid_file_auto; register int invalid_file_register;\n"
			"int valid_block_storage(void) { auto int local_auto; register int local_register; "
			"int count = 2; int valid_vla[count]; int (*valid_pointer_to_vla)[count]; "
			"local_auto = 1; local_register = local_auto; return local_register + valid_vla[0] + (*valid_pointer_to_vla)[0]; }\n"
			"int invalid_static_vla(int count) { static int values[count]; return 0; }\n"
			"int invalid_extern_vla(int count) { extern int values[count]; return 0; }\n"
			"int invalid_static_pointer_to_vla(int count) { static int (*pointer)[count]; return 0; }\n");
		const auto mapped = sources.makeMappedSource(file);
		compiler::DiagnosticEngine diagnostics(sources);
		compiler::Lexer lexer(mapped, diagnostics);
		const auto tokens = lexer.lex();
		compiler::Parser parser(tokens, diagnostics);
		auto unit = parser.parseTranslationUnit();
		const auto parserDiagnosticCount = diagnostics.diagnostics().size();
		const compiler::TargetInfo target(compiler::TargetArch::Masm64);
		compiler::SemanticAnalyzer analyzer(target, diagnostics);
		static_cast<void>(analyzer.analyze(unit));
		const auto reported = diagnostics.diagnostics();
		return parserDiagnosticCount == 0 && reported.size() == 7 &&
			std::all_of(reported.begin(), reported.end(), [](const compiler::Diagnostic& diagnostic)
			{
				return diagnostic.id == compiler::DiagId::InvalidTypeSpecifierCombination;
			});
	}

	bool TestSemanticDeclaratorCompositionAndConstants()
	{
		compiler::SourceManager sources;
		const auto file = sources.addSource("semantic-composition.c",
			"enum Values { First = 2, Second = First + 3 };\n"
			"int *arrayOfPointers[3];\n"
			"int (*pointerToArray)[3];\n"
			"int (*functionPointer)(int);\n"
			"int values[2 + 3];\n"
			"int read_value(int input) { return input + Second; }\n");
		const auto mapped = sources.makeMappedSource(file);
		compiler::DiagnosticEngine diagnostics(sources);
		compiler::Lexer lexer(mapped, diagnostics);
		const auto tokens = lexer.lex();
		compiler::Parser parser(tokens, diagnostics);
		auto unit = parser.parseTranslationUnit();
		const compiler::TargetInfo target(compiler::TargetArch::Masm64);
		compiler::SemanticAnalyzer analyzer(target, diagnostics);
		if (diagnostics.hasErrors() || !analyzer.analyze(unit) || diagnostics.hasErrors())
		{
			return false;
		}
		const auto find = [&analyzer](std::string_view name) -> const compiler::SemanticSymbol*
		{
			for (const auto& symbol : analyzer.globalSymbols())
			{
				if (symbol.name == name)
				{
					return &symbol;
				}
			}
			return nullptr;
		};
		const auto* arrayOfPointers = find("arrayOfPointers");
		const auto* pointerToArray = find("pointerToArray");
		const auto* functionPointer = find("functionPointer");
		const auto* values = find("values");
		const auto* second = find("Second");
		return arrayOfPointers != nullptr && arrayOfPointers->type.kind == compiler::SemanticTypeKind::Array &&
			arrayOfPointers->type.elementType != nullptr &&
			arrayOfPointers->type.elementType->kind == compiler::SemanticTypeKind::Pointer &&
			pointerToArray != nullptr && pointerToArray->type.kind == compiler::SemanticTypeKind::Pointer &&
			pointerToArray->type.elementType != nullptr &&
			pointerToArray->type.elementType->kind == compiler::SemanticTypeKind::Array &&
			functionPointer != nullptr && functionPointer->type.kind == compiler::SemanticTypeKind::Pointer &&
			functionPointer->type.elementType != nullptr &&
			functionPointer->type.elementType->kind == compiler::SemanticTypeKind::Function &&
			values != nullptr && values->type.kind == compiler::SemanticTypeKind::Array &&
			values->type.arrayCount == std::size_t{ 5 } && second != nullptr && second->constantValue == 5;
	}

	bool TestSemanticCastTargetTypes()
	{
		compiler::SourceManager sources;
		const auto file = sources.addSource("semantic-casts.c",
			"long scalar_cast(void) { return (long)1; }\n"
			"int *pointer_cast(void) { return (int*)0; }\n"
			"double floating_cast(void) { return (double)1; }\n"
			"void discard_cast(int value) { (void)value; }\n");
		const auto mapped = sources.makeMappedSource(file);
		compiler::DiagnosticEngine diagnostics(sources);
		compiler::Lexer lexer(mapped, diagnostics);
		const auto tokens = lexer.lex();
		compiler::Parser parser(tokens, diagnostics);
		auto unit = parser.parseTranslationUnit();
		const compiler::TargetInfo target(compiler::TargetArch::Masm64);
		compiler::SemanticAnalyzer analyzer(target, diagnostics);
		if (diagnostics.hasErrors() || !analyzer.analyze(unit) || diagnostics.hasErrors() ||
			unit.declarations.size() != 4)
		{
			return false;
		}

		const auto findReturnCast = [&unit](std::string_view functionName) -> const compiler::Expression*
		{
			for (const auto& declaration : unit.declarations)
			{
				const auto* function = std::get_if<compiler::FunctionDefinition>(&declaration);
				if (function == nullptr || function->declarator.name != functionName || function->body == nullptr ||
					function->body->statements.empty() || function->body->statements.front() == nullptr)
				{
					continue;
				}
				const auto& returnStatement = *function->body->statements.front();
				if (returnStatement.kind == compiler::StatementKind::Return && returnStatement.expression != nullptr &&
					returnStatement.expression->kind == compiler::ExpressionKind::Cast)
				{
					return returnStatement.expression.get();
				}
			}
			return nullptr;
		};
		const auto* scalarCast = findReturnCast("scalar_cast");
		const auto* pointerCast = findReturnCast("pointer_cast");
		const auto* floatingCast = findReturnCast("floating_cast");
		compiler::TacLowerer lowerer;
		const auto module = lowerer.lower(unit);
		bool hasTypedCast = false;
		for (const auto& function : module.functions)
		{
			for (const auto& instruction : function.instructions)
			{
				hasTypedCast = hasTypedCast || (instruction.opcode == compiler::TacOpcode::Unary &&
					instruction.operation == "cast" && instruction.type.kind == compiler::SemanticTypeKind::Floating);
			}
		}
		return module.complete && hasTypedCast && scalarCast != nullptr && scalarCast->resolvedType != nullptr &&
			scalarCast->resolvedType->kind == compiler::SemanticTypeKind::Integer &&
			scalarCast->resolvedType->scalar == compiler::ScalarType::Long &&
			pointerCast != nullptr && pointerCast->resolvedType != nullptr &&
			pointerCast->resolvedType->kind == compiler::SemanticTypeKind::Pointer &&
			pointerCast->resolvedType->elementType != nullptr &&
			pointerCast->resolvedType->elementType->kind == compiler::SemanticTypeKind::Integer &&
			pointerCast->resolvedType->elementType->scalar == compiler::ScalarType::Int &&
			floatingCast != nullptr && floatingCast->resolvedType != nullptr &&
			floatingCast->resolvedType->kind == compiler::SemanticTypeKind::Floating &&
			floatingCast->resolvedType->scalar == compiler::ScalarType::Double;
	}

	bool TestSemanticInvalidCastConstraints()
	{
		compiler::SourceManager sources;
		const auto file = sources.addSource("semantic-invalid-casts.c",
			"struct Pair { int value; };\n"
			"int invalid_aggregate(struct Pair pair) { return (int)pair; }\n"
			"struct Pair invalid_target(int value) { return (struct Pair)value; }\n"
			"int invalid_array_target(void) { return (int[2])1; }\n");
		const auto mapped = sources.makeMappedSource(file);
		compiler::DiagnosticEngine diagnostics(sources);
		compiler::Lexer lexer(mapped, diagnostics);
		const auto tokens = lexer.lex();
		compiler::Parser parser(tokens, diagnostics);
		auto unit = parser.parseTranslationUnit();
		const compiler::TargetInfo target(compiler::TargetArch::Masm64);
		compiler::SemanticAnalyzer analyzer(target, diagnostics);
		static_cast<void>(analyzer.analyze(unit));
		const auto reported = diagnostics.diagnostics();
		return reported.size() == 3 && std::all_of(reported.begin(), reported.end(),
			[](const compiler::Diagnostic& diagnostic)
			{
				return diagnostic.id == compiler::DiagId::InvalidCast;
			});
	}

	bool TestSemanticCaseLabelsRequireIntegerConstants()
	{
		compiler::SourceManager sources;
		const auto file = sources.addSource("semantic-case-labels.c",
			"int valid_case_labels(int selector) { switch (selector) { case 1 + 2: return 1; "
			"case 'a': return 2; } return 0; }\n"
			"int invalid_variable_case(int selector, int label) { switch (selector) { case label: return 1; } return 0; }\n"
			"int invalid_floating_case(int selector) { switch (selector) { case 1.5: return 1; } return 0; }\n");
		const auto mapped = sources.makeMappedSource(file);
		compiler::DiagnosticEngine diagnostics(sources);
		compiler::Lexer lexer(mapped, diagnostics);
		const auto tokens = lexer.lex();
		compiler::Parser parser(tokens, diagnostics);
		auto unit = parser.parseTranslationUnit();
		const compiler::TargetInfo target(compiler::TargetArch::Masm64);
		compiler::SemanticAnalyzer analyzer(target, diagnostics);
		static_cast<void>(analyzer.analyze(unit));
		const auto reported = diagnostics.diagnostics();
		return reported.size() == 2 && std::all_of(reported.begin(), reported.end(),
			[](const compiler::Diagnostic& diagnostic)
			{
				return diagnostic.id == compiler::DiagId::InvalidConstantExpression;
			});
	}

	bool TestSemanticEnumeratorRangeConstraints()
	{
		const std::array architectures{ compiler::TargetArch::Masm16, compiler::TargetArch::Masm32,
			compiler::TargetArch::Masm64 };
		for (const auto architecture : architectures)
		{
			const compiler::TargetInfo target(architecture);
			const auto intBits = target.layoutOf(compiler::ScalarType::Int)->size * 8;
			const auto maxValue = (std::uint64_t{ 1 } << (intBits - 1)) - 1;
			const auto overflowValue = std::to_string(maxValue + 1);
			compiler::SourceManager sources;
			const auto file = sources.addSource("semantic-enumerator-range.c",
				"enum Valid { Minimum = -1, Maximum = " + std::to_string(maxValue) + " };\n"
				"enum InvalidExplicit { TooLarge = " + overflowValue + " };\n"
				"enum InvalidImplicit { Last = " + std::to_string(maxValue) + ", Next };\n");
			const auto mapped = sources.makeMappedSource(file);
			compiler::DiagnosticEngine diagnostics(sources);
			compiler::Lexer lexer(mapped, diagnostics);
			const auto tokens = lexer.lex();
			compiler::Parser parser(tokens, diagnostics);
			auto unit = parser.parseTranslationUnit();
			compiler::SemanticAnalyzer analyzer(target, diagnostics);
			static_cast<void>(analyzer.analyze(unit));
			const auto reported = diagnostics.diagnostics();
			if (reported.size() != 2 || !std::all_of(reported.begin(), reported.end(),
				[](const compiler::Diagnostic& diagnostic)
				{ return diagnostic.id == compiler::DiagId::InvalidConstantExpression; }))
			{
				return false;
			}
		}
		return true;
	}

	bool TestSemanticSwitchRequiresIntegerControl()
	{
		compiler::SourceManager sources;
		const auto file = sources.addSource("semantic-switch-control.c",
			"int valid_switch(int selector) { switch (selector) { case 1: return 1; } return 0; }\n"
			"int invalid_floating_switch(double selector) { switch (selector) { case 1: return 1; } return 0; }\n"
			"int invalid_pointer_switch(int *selector) { switch (selector) { case 1: return 1; } return 0; }\n");
		const auto mapped = sources.makeMappedSource(file);
		compiler::DiagnosticEngine diagnostics(sources);
		compiler::Lexer lexer(mapped, diagnostics);
		const auto tokens = lexer.lex();
		compiler::Parser parser(tokens, diagnostics);
		auto unit = parser.parseTranslationUnit();
		const compiler::TargetInfo target(compiler::TargetArch::Masm64);
		compiler::SemanticAnalyzer analyzer(target, diagnostics);
		static_cast<void>(analyzer.analyze(unit));
		const auto reported = diagnostics.diagnostics();
		return reported.size() == 2 && std::all_of(reported.begin(), reported.end(),
			[](const compiler::Diagnostic& diagnostic)
			{
				return diagnostic.id == compiler::DiagId::InvalidBinaryOperands;
			});
	}

	bool TestSemanticControlFlowConditionsRequireScalar()
	{
		compiler::SourceManager sources;
		const auto file = sources.addSource("semantic-control-flow-conditions.c",
			"struct Condition { int value; };\n"
			"int valid_conditions(int value, double real, int *pointer) { "
			"if (value) value++; while (real) break; do { value--; } while (pointer); "
			"for (; value; value--) {} for (;;) break; return value; }\n"
			"int invalid_if(struct Condition condition) { if (condition) return 1; return 0; }\n"
			"int invalid_while(struct Condition condition) { while (condition) return 1; return 0; }\n"
			"int invalid_do_while(struct Condition condition) { do { return 1; } while (condition); return 0; }\n"
			"int invalid_for(struct Condition condition) { for (; condition; ) return 1; return 0; }\n");
		const auto mapped = sources.makeMappedSource(file);
		compiler::DiagnosticEngine diagnostics(sources);
		compiler::Lexer lexer(mapped, diagnostics);
		const auto tokens = lexer.lex();
		compiler::Parser parser(tokens, diagnostics);
		auto unit = parser.parseTranslationUnit();
		const compiler::TargetInfo target(compiler::TargetArch::Masm64);
		compiler::SemanticAnalyzer analyzer(target, diagnostics);
		static_cast<void>(analyzer.analyze(unit));
		const auto reported = diagnostics.diagnostics();
		return reported.size() == 4 && std::all_of(reported.begin(), reported.end(),
			[](const compiler::Diagnostic& diagnostic)
			{
				return diagnostic.id == compiler::DiagId::InvalidUnaryOperand;
			});
	}

	bool TestSemanticBreakContinueContext()
	{
		compiler::SourceManager sources;
		const auto file = sources.addSource("semantic-break-continue.c",
			"int valid_loop_control(int selector) { while (selector) { if (selector) continue; break; } "
			"for (;;) { switch (selector) { case 1: continue; default: break; } break; } return 0; }\n"
			"int invalid_break(void) { break; return 0; }\n"
			"int invalid_continue(void) { continue; return 0; }\n"
			"int invalid_switch_continue(int selector) { switch (selector) { case 1: continue; } return 0; }\n");
		const auto mapped = sources.makeMappedSource(file);
		compiler::DiagnosticEngine diagnostics(sources);
		compiler::Lexer lexer(mapped, diagnostics);
		const auto tokens = lexer.lex();
		compiler::Parser parser(tokens, diagnostics);
		auto unit = parser.parseTranslationUnit();
		const compiler::TargetInfo target(compiler::TargetArch::Masm64);
		compiler::SemanticAnalyzer analyzer(target, diagnostics);
		static_cast<void>(analyzer.analyze(unit));
		const auto reported = diagnostics.diagnostics();
		return reported.size() == 3 && std::all_of(reported.begin(), reported.end(),
			[](const compiler::Diagnostic& diagnostic)
			{
				return diagnostic.id == compiler::DiagId::InvalidJumpStatement;
			});
	}

	bool TestSemanticGotoLabelResolution()
	{
		compiler::SourceManager sources;
		const auto file = sources.addSource("semantic-goto-labels.c",
			"int valid_forward_goto(int value) { goto target; value++; target: return value; }\n"
			"int valid_backward_goto(int value) { target: value++; if (value < 2) goto target; return value; }\n"
			"int invalid_goto_target(void) { goto missing; return 0; }\n"
			"int duplicate_label(void) { target: ; target: return 0; }\n");
		const auto mapped = sources.makeMappedSource(file);
		compiler::DiagnosticEngine diagnostics(sources);
		compiler::Lexer lexer(mapped, diagnostics);
		const auto tokens = lexer.lex();
		compiler::Parser parser(tokens, diagnostics);
		auto unit = parser.parseTranslationUnit();
		const compiler::TargetInfo target(compiler::TargetArch::Masm64);
		compiler::SemanticAnalyzer analyzer(target, diagnostics);
		static_cast<void>(analyzer.analyze(unit));
		const auto reported = diagnostics.diagnostics();
		return reported.size() == 2 &&
			std::count_if(reported.begin(), reported.end(), [](const compiler::Diagnostic& diagnostic)
			{
				return diagnostic.id == compiler::DiagId::InvalidGotoTarget;
			}) == 1 &&
			std::count_if(reported.begin(), reported.end(), [](const compiler::Diagnostic& diagnostic)
			{
				return diagnostic.id == compiler::DiagId::ConflictingDeclaration;
			}) == 1;
	}

	bool TestSemanticCaseLabelScopeAndUniqueness()
	{
		compiler::SourceManager sources;
		const auto file = sources.addSource("semantic-case-label-scope.c",
			"int valid_nested_switches(int outer, int inner) { switch (outer) { case 1: "
			"switch (inner) { case 1: return 1; default: return 2; } break; default: return 0; } }\n"
			"int invalid_case_outside_switch(void) { case 1: return 1; }\n"
			"int invalid_default_outside_switch(void) { default: return 1; }\n"
			"int duplicate_cases(int selector) { switch (selector) { case 1: return 1; "
			"case 1 + 0: return 2; } return 0; }\n"
			"int duplicate_defaults(int selector) { switch (selector) { default: return 1; "
			"default: return 2; } }\n");
		const auto mapped = sources.makeMappedSource(file);
		compiler::DiagnosticEngine diagnostics(sources);
		compiler::Lexer lexer(mapped, diagnostics);
		const auto tokens = lexer.lex();
		compiler::Parser parser(tokens, diagnostics);
		auto unit = parser.parseTranslationUnit();
		const compiler::TargetInfo target(compiler::TargetArch::Masm64);
		compiler::SemanticAnalyzer analyzer(target, diagnostics);
		static_cast<void>(analyzer.analyze(unit));
		const auto reported = diagnostics.diagnostics();
		return reported.size() == 4 && std::all_of(reported.begin(), reported.end(),
			[](const compiler::Diagnostic& diagnostic)
			{
				return diagnostic.id == compiler::DiagId::InvalidCaseLabel;
			});
	}

	bool TestSemanticSizeofRequiresCompleteObjectType()
	{
		const std::array architectures{ compiler::TargetArch::Masm16, compiler::TargetArch::Masm32,
			compiler::TargetArch::Masm64 };
		for (const auto architecture : architectures)
		{
			compiler::SourceManager sources;
			const auto file = sources.addSource("semantic-sizeof.c",
				"int complete_function(void) { return 0; }\n"
				"int valid_sizes(void) { int values[4]; int *pointer; (void)sizeof(int); "
				"(void)sizeof(values); return sizeof(pointer); }\n"
				"int invalid_void_size(void) { return (int)sizeof(void); }\n"
				"int invalid_function_size(void) { return (int)sizeof(complete_function); }\n"
				"struct Incomplete; int invalid_incomplete_size(void) { return (int)sizeof(struct Incomplete); }\n");
			const auto mapped = sources.makeMappedSource(file);
			compiler::DiagnosticEngine diagnostics(sources);
			compiler::Lexer lexer(mapped, diagnostics);
			const auto tokens = lexer.lex();
			compiler::Parser parser(tokens, diagnostics);
			auto unit = parser.parseTranslationUnit();
			const compiler::TargetInfo target(architecture);
			compiler::SemanticAnalyzer analyzer(target, diagnostics);
			static_cast<void>(analyzer.analyze(unit));
			const auto reported = diagnostics.diagnostics();
			const auto renderedDiagnostics = diagnostics.renderAll();
			const std::wstring diagnosticMessage(renderedDiagnostics.begin(), renderedDiagnostics.end());
			Assert::IsTrue(reported.size() == 3, diagnosticMessage.c_str());
			if (!std::all_of(reported.begin(), reported.end(), [](const compiler::Diagnostic& diagnostic)
				{ return diagnostic.id == compiler::DiagId::InvalidSizeofOperand; }))
			{
				return false;
			}
			const auto& validFunction = std::get<compiler::FunctionDefinition>(unit.declarations[1]);
			const auto& sizeExpression = validFunction.body->statements.back()->expression;
			const auto expectedSizeType = architecture == compiler::TargetArch::Masm64 ?
				compiler::ScalarType::LongLong : compiler::ScalarType::Int;
			const auto expectedSize = target.layoutOf(compiler::ScalarType::Pointer)->size;
			if (sizeExpression == nullptr || sizeExpression->resolvedType == nullptr ||
				sizeExpression->resolvedType->kind != compiler::SemanticTypeKind::Integer ||
				!sizeExpression->resolvedType->scalar.has_value() ||
				*sizeExpression->resolvedType->scalar != expectedSizeType ||
				!sizeExpression->resolvedType->isUnsigned ||
				!sizeExpression->resolvedType->layout.has_value() ||
				sizeExpression->resolvedType->layout->size != expectedSize ||
				!sizeExpression->constantValue.has_value() ||
				static_cast<std::size_t>(*sizeExpression->constantValue) != expectedSize)
			{
				return false;
			}
		}
		return true;
	}

	bool TestSemanticNestedDesignatorCursor()
	{
		compiler::SourceManager sources;
		const auto file = sources.addSource("semantic-nested-designator-cursor.c",
			"struct Inner { int value; }; struct Nested { struct Inner inner; int *pointer; double tail; }; "
			"struct ArrayNested { int values[2]; int *pointer; double tail; };\n"
			"int invalid_member_path_cursor(void) { struct Nested value = { .inner.value = 1, 1, 2.0 }; return 0; }\n"
			"int invalid_array_path_cursor(void) { struct ArrayNested value = { .values[1] = 1, 1, 2.0 }; return 0; }\n");
		const auto mapped = sources.makeMappedSource(file);
		compiler::DiagnosticEngine diagnostics(sources);
		compiler::Lexer lexer(mapped, diagnostics);
		const auto tokens = lexer.lex();
		compiler::Parser parser(tokens, diagnostics);
		auto unit = parser.parseTranslationUnit();
		const compiler::TargetInfo target(compiler::TargetArch::Masm64);
		compiler::SemanticAnalyzer analyzer(target, diagnostics);
		static_cast<void>(analyzer.analyze(unit));
		const auto reported = diagnostics.diagnostics();
		return reported.size() == 2 && std::all_of(reported.begin(), reported.end(),
			[](const compiler::Diagnostic& diagnostic)
			{
				return diagnostic.id == compiler::DiagId::InvalidAssignmentConversion;
			});
	}

	bool TestSemanticMixedAggregateInitializers()
	{
		compiler::SourceManager sources;
		const auto file = sources.addSource("semantic-mixed-aggregate-initializers.c",
			"struct Mixed { int first; int *second; double third; };\n"
			"int valid_mixed(void) { struct Mixed value = { .first = 1, 0, 2.0 }; "
			"return value.first + (int)value.third; }\n"
			"int invalid_mixed_conversion(void) { struct Mixed value = { .first = 1, 2, 2.0 }; return 0; }\n"
			"int invalid_mixed_excess(void) { struct Mixed value = { .third = 1.0, 2 }; return 0; }\n");
		const auto mapped = sources.makeMappedSource(file);
		compiler::DiagnosticEngine diagnostics(sources);
		compiler::Lexer lexer(mapped, diagnostics);
		const auto tokens = lexer.lex();
		compiler::Parser parser(tokens, diagnostics);
		auto unit = parser.parseTranslationUnit();
		const compiler::TargetInfo target(compiler::TargetArch::Masm64);
		compiler::SemanticAnalyzer analyzer(target, diagnostics);
		static_cast<void>(analyzer.analyze(unit));
		const auto reported = diagnostics.diagnostics();
		return reported.size() == 2 && std::all_of(reported.begin(), reported.end(),
			[](const compiler::Diagnostic& diagnostic)
			{
				return diagnostic.id == compiler::DiagId::InvalidInitializer ||
					diagnostic.id == compiler::DiagId::InvalidAssignmentConversion;
			});
	}

	bool TestSemanticFileScopeStringArrayInference()
	{
		compiler::SourceManager sources;
		const auto file = sources.addSource("semantic-file-scope-string-array.c",
			"char message[] = \"abc\"; int inferred_values[] = { 2, 4, 6 }; "
			"int inferred_designated[] = { [2] = 9, 4 }; int inferred_matrix[][3] = { { 1 }, { 2, 3 } }; "
			"int inferred_designated_matrix[][3] = { [2] = { 7 }, { 8, 9 } }; "
			"int inferred_cube[][2][2] = { { { 1 }, { 2, 3 } }, { { 4, 5 }, { 6 } } }; "
			"char incomplete[];\n");
		const auto mapped = sources.makeMappedSource(file);
		compiler::DiagnosticEngine diagnostics(sources);
		compiler::Lexer lexer(mapped, diagnostics);
		const auto tokens = lexer.lex();
		compiler::Parser parser(tokens, diagnostics);
		auto unit = parser.parseTranslationUnit();
		const compiler::TargetInfo target(compiler::TargetArch::Masm64);
		compiler::SemanticAnalyzer analyzer(target, diagnostics);
		static_cast<void>(analyzer.analyze(unit));
		const auto reported = diagnostics.diagnostics();
		const auto message = std::find_if(analyzer.globalSymbols().begin(), analyzer.globalSymbols().end(),
			[](const compiler::SemanticSymbol& symbol) { return symbol.name == "message"; });
		const auto inferredValues = std::find_if(analyzer.globalSymbols().begin(), analyzer.globalSymbols().end(),
			[](const compiler::SemanticSymbol& symbol) { return symbol.name == "inferred_values"; });
		const auto inferredDesignated = std::find_if(analyzer.globalSymbols().begin(), analyzer.globalSymbols().end(),
			[](const compiler::SemanticSymbol& symbol) { return symbol.name == "inferred_designated"; });
		const auto inferredMatrix = std::find_if(analyzer.globalSymbols().begin(), analyzer.globalSymbols().end(),
			[](const compiler::SemanticSymbol& symbol) { return symbol.name == "inferred_matrix"; });
		const auto inferredDesignatedMatrix = std::find_if(analyzer.globalSymbols().begin(), analyzer.globalSymbols().end(),
			[](const compiler::SemanticSymbol& symbol) { return symbol.name == "inferred_designated_matrix"; });
		const auto inferredCube = std::find_if(analyzer.globalSymbols().begin(), analyzer.globalSymbols().end(),
			[](const compiler::SemanticSymbol& symbol) { return symbol.name == "inferred_cube"; });
		return reported.size() == 1 && reported.front().id == compiler::DiagId::InvalidConstantExpression &&
			message != analyzer.globalSymbols().end() && message->type.arrayCount == std::size_t{ 4 } &&
			message->type.layout == compiler::TypeLayout{ 4, 1 } &&
			inferredValues != analyzer.globalSymbols().end() && inferredValues->type.arrayCount == std::size_t{ 3 } &&
			inferredValues->type.layout == compiler::TypeLayout{ 12, 4 } &&
			inferredDesignated != analyzer.globalSymbols().end() && inferredDesignated->type.arrayCount == std::size_t{ 4 } &&
			inferredDesignated->type.layout == compiler::TypeLayout{ 16, 4 } &&
			inferredMatrix != analyzer.globalSymbols().end() && inferredMatrix->type.arrayCount == std::size_t{ 2 } &&
			inferredMatrix->type.layout == compiler::TypeLayout{ 24, 4 } &&
			inferredDesignatedMatrix != analyzer.globalSymbols().end() &&
			inferredDesignatedMatrix->type.arrayCount == std::size_t{ 4 } &&
			inferredDesignatedMatrix->type.layout == compiler::TypeLayout{ 48, 4 } &&
			inferredCube != analyzer.globalSymbols().end() && inferredCube->type.arrayCount == std::size_t{ 2 } &&
			inferredCube->type.layout == compiler::TypeLayout{ 32, 4 };
	}

	bool TestSemanticArrayBoundsMustBePositive()
	{
		compiler::SourceManager sources;
		const auto file = sources.addSource("semantic-array-bounds.c",
			"int valid_fixed[2];\n"
			"int invalid_file_zero[0];\n"
			"int arrays(int count) { int valid_variable[count]; int invalid_local_incomplete[]; int invalid_local_zero[0]; "
			"double real_count; int invalid_floating_variable[real_count]; return 0; }\n");
		const auto mapped = sources.makeMappedSource(file);
		compiler::DiagnosticEngine diagnostics(sources);
		compiler::Lexer lexer(mapped, diagnostics);
		const auto tokens = lexer.lex();
		compiler::Parser parser(tokens, diagnostics);
		auto unit = parser.parseTranslationUnit();
		const compiler::TargetInfo target(compiler::TargetArch::Masm64);
		compiler::SemanticAnalyzer analyzer(target, diagnostics);
		static_cast<void>(analyzer.analyze(unit));
		const auto reported = diagnostics.diagnostics();
		const auto invalidObjectType = std::count_if(reported.begin(), reported.end(),
			[](const compiler::Diagnostic& diagnostic)
			{ return diagnostic.id == compiler::DiagId::InvalidObjectType; });
		const auto invalidBounds = std::count_if(reported.begin(), reported.end(),
			[](const compiler::Diagnostic& diagnostic)
			{ return diagnostic.id == compiler::DiagId::InvalidConstantExpression; });
		return reported.size() == 4 && invalidObjectType == 1 && invalidBounds == 3;
	}

	bool TestSemanticStringArrayInitializers()
	{
		compiler::SourceManager sources;
		const auto file = sources.addSource("semantic-string-array-initializers.c",
			"int valid_string_arrays(void) { char exact[3] = \"ab\"; char inferred[] = \"xy\"; "
			"char larger[5] = \"z\"; return exact[0] + inferred[0] + larger[0]; }\n"
			"int invalid_short_string_array(void) { char text[1] = \"ab\"; return 0; }\n"
			"int invalid_noncharacter_string_array(void) { int values[4] = \"abc\"; return 0; }\n");
		const auto mapped = sources.makeMappedSource(file);
		compiler::DiagnosticEngine diagnostics(sources);
		compiler::Lexer lexer(mapped, diagnostics);
		const auto tokens = lexer.lex();
		compiler::Parser parser(tokens, diagnostics);
		auto unit = parser.parseTranslationUnit();
		const compiler::TargetInfo target(compiler::TargetArch::Masm64);
		compiler::SemanticAnalyzer analyzer(target, diagnostics);
		static_cast<void>(analyzer.analyze(unit));
		const auto reported = diagnostics.diagnostics();
		return reported.size() == 2 && std::all_of(reported.begin(), reported.end(),
			[](const compiler::Diagnostic& diagnostic)
			{
				return diagnostic.id == compiler::DiagId::InvalidInitializer;
			});
	}

	bool TestSemanticNestedAggregateInitializers()
	{
		compiler::SourceManager sources;
		const auto file = sources.addSource("semantic-nested-aggregate-initializers.c",
			"struct Inner { int value; int *pointer; }; struct Outer { struct Inner inner; int values[2]; };\n"
			"int valid_nested(void) { struct Outer outer = { { 1, 0 }, { 2, 3 } }; "
			"return outer.inner.value + outer.values[0] + outer.values[1]; }\n"
			"int valid_scalar_braces(void) { int value = { 1 }; return value; }\n"
			"int invalid_nested_conversion(void) { struct Outer outer = { { (int*)0, 0 }, { 2, 3 } }; return 0; }\n"
			"int invalid_nested_array_excess(void) { struct Outer outer = { { 1, 0 }, { 2, 3, 4 } }; return 0; }\n"
			"int invalid_empty_scalar(void) { int value = {}; return value; }\n"
			"int invalid_empty_aggregate(void) { struct Inner inner = {}; return 0; }\n"
			"int invalid_empty_nested_array(void) { struct Outer outer = { { 1, 0 }, {} }; return 0; }\n");
		const auto mapped = sources.makeMappedSource(file);
		compiler::DiagnosticEngine diagnostics(sources);
		compiler::Lexer lexer(mapped, diagnostics);
		const auto tokens = lexer.lex();
		compiler::Parser parser(tokens, diagnostics);
		auto unit = parser.parseTranslationUnit();
		const compiler::TargetInfo target(compiler::TargetArch::Masm64);
		compiler::SemanticAnalyzer analyzer(target, diagnostics);
		static_cast<void>(analyzer.analyze(unit));
		const auto reported = diagnostics.diagnostics();
		return reported.size() == 5 && std::all_of(reported.begin(), reported.end(),
			[](const compiler::Diagnostic& diagnostic)
			{
				return diagnostic.id == compiler::DiagId::InvalidInitializer ||
					diagnostic.id == compiler::DiagId::InvalidAssignmentConversion;
			});
	}

	bool TestSemanticUnaryOperators()
	{
		compiler::SourceManager sources;
		const auto file = sources.addSource("semantic-unary.c",
			"int unary(int value, int *pointer) { int result = +value + -value + ~value + !pointer; "
			"++value; value--; return *&value + *pointer + result; }\n");
		const auto mapped = sources.makeMappedSource(file);
		compiler::DiagnosticEngine diagnostics(sources);
		compiler::Lexer lexer(mapped, diagnostics);
		const auto tokens = lexer.lex();
		compiler::Parser parser(tokens, diagnostics);
		auto unit = parser.parseTranslationUnit();
		const compiler::TargetInfo target(compiler::TargetArch::Masm64);
		compiler::SemanticAnalyzer analyzer(target, diagnostics);
		return !diagnostics.hasErrors() && analyzer.analyze(unit) && !diagnostics.hasErrors();
	}

	bool TestSemanticUnaryIntegerPromotions()
	{
		compiler::SourceManager sources;
		const auto file = sources.addSource("semantic-unary-promotions.c",
			"int unary_plus(char value) { return +value; }\n"
			"int unary_minus(char value) { return -value; }\n"
			"int unary_complement(char value) { return ~value; }\n"
			"enum Number { NumberValue = 1 }; int unary_enum(enum Number value) { return -value; }\n");
		const auto mapped = sources.makeMappedSource(file);
		compiler::DiagnosticEngine diagnostics(sources);
		compiler::Lexer lexer(mapped, diagnostics);
		const auto tokens = lexer.lex();
		compiler::Parser parser(tokens, diagnostics);
		auto unit = parser.parseTranslationUnit();
		const compiler::TargetInfo target(compiler::TargetArch::Masm64);
		compiler::SemanticAnalyzer analyzer(target, diagnostics);
		if (diagnostics.hasErrors() || !analyzer.analyze(unit) || diagnostics.hasErrors())
		{
			return false;
		}
		for (const auto& declaration : unit.declarations)
		{
			const auto* function = std::get_if<compiler::FunctionDefinition>(&declaration);
			if (function == nullptr || function->body == nullptr || function->body->statements.empty()) continue;
			const auto& returned = function->body->statements.front()->expression;
			const bool isPromotedInteger = returned != nullptr && returned->resolvedType != nullptr &&
				returned->resolvedType->kind == compiler::SemanticTypeKind::Integer &&
				returned->resolvedType->scalar == compiler::ScalarType::Int;
			const std::wstring functionName(function->declarator.name.begin(), function->declarator.name.end());
			Assert::IsTrue(isPromotedInteger, functionName.c_str());
			if (!isPromotedInteger ||
				returned == nullptr)
			{
				return false;
			}
		}
		return true;
	}

	bool TestSemanticInvalidUnaryOperands()
	{
		compiler::SourceManager sources;
		const auto file = sources.addSource("semantic-invalid-unary.c",
			"struct Pair { int value; };\n"
			"int invalid(struct Pair pair) { return +pair; }\n"
			"int invalid_increment(void) { return ++1; }\n"
			"int invalid_not(struct Pair pair) { return !pair; }\n");
		const auto mapped = sources.makeMappedSource(file);
		compiler::DiagnosticEngine diagnostics(sources);
		compiler::Lexer lexer(mapped, diagnostics);
		const auto tokens = lexer.lex();
		compiler::Parser parser(tokens, diagnostics);
		auto unit = parser.parseTranslationUnit();
		const compiler::TargetInfo target(compiler::TargetArch::Masm64);
		compiler::SemanticAnalyzer analyzer(target, diagnostics);
		static_cast<void>(analyzer.analyze(unit));
		const auto reported = diagnostics.diagnostics();
		return reported.size() == 3 && std::all_of(reported.begin(), reported.end(),
			[](const compiler::Diagnostic& diagnostic)
			{
				return diagnostic.id == compiler::DiagId::InvalidUnaryOperand;
			});
	}

	bool TestSemanticPointerIncrementConstraints()
	{
		compiler::SourceManager sources;
		const auto file = sources.addSource("semantic-pointer-increment.c",
			"int function_target(void) { return 0; }\n"
			"int valid_object_pointer_increment(int *pointer) { ++pointer; pointer--; return 0; }\n"
			"int invalid_void_pointer_increment(void *pointer) { ++pointer; return 0; }\n"
			"int invalid_void_pointer_decrement(void *pointer) { pointer--; return 0; }\n"
			"int invalid_function_pointer_increment(int (*pointer)(void)) { ++pointer; return 0; }\n"
			"int invalid_function_pointer_decrement(int (*pointer)(void)) { pointer--; return 0; }\n");
		const auto mapped = sources.makeMappedSource(file);
		compiler::DiagnosticEngine diagnostics(sources);
		compiler::Lexer lexer(mapped, diagnostics);
		const auto tokens = lexer.lex();
		compiler::Parser parser(tokens, diagnostics);
		auto unit = parser.parseTranslationUnit();
		const compiler::TargetInfo target(compiler::TargetArch::Masm64);
		compiler::SemanticAnalyzer analyzer(target, diagnostics);
		static_cast<void>(analyzer.analyze(unit));
		const auto reported = diagnostics.diagnostics();
		return reported.size() == 4 && std::all_of(reported.begin(), reported.end(),
			[](const compiler::Diagnostic& diagnostic)
			{
				return diagnostic.id == compiler::DiagId::InvalidUnaryOperand;
			});
	}

	bool TestSemanticSubscriptConstraints()
	{
		compiler::SourceManager sources;
		const auto file = sources.addSource("semantic-subscript.c",
			"struct Index { int value; };\n"
			"struct Incomplete;\n"
			"int valid_subscripts(int values[2], int *pointer, int index) { return values[index] + pointer[index] + index[pointer]; }\n"
			"int invalid_floating_index(int values[2], double index) { return values[index]; }\n"
			"int invalid_aggregate_index(int values[2], struct Index index) { return values[index]; }\n"
			"int invalid_incomplete_element(struct Incomplete *pointer, int index) { return pointer[index].member; }\n");
		const auto mapped = sources.makeMappedSource(file);
		compiler::DiagnosticEngine diagnostics(sources);
		compiler::Lexer lexer(mapped, diagnostics);
		const auto tokens = lexer.lex();
		compiler::Parser parser(tokens, diagnostics);
		auto unit = parser.parseTranslationUnit();
		const compiler::TargetInfo target(compiler::TargetArch::Masm64);
		compiler::SemanticAnalyzer analyzer(target, diagnostics);
		static_cast<void>(analyzer.analyze(unit));
		const auto reported = diagnostics.diagnostics();
		return reported.size() == 3 && std::all_of(reported.begin(), reported.end(),
			[](const compiler::Diagnostic& diagnostic)
			{
				return diagnostic.id == compiler::DiagId::InvalidBinaryOperands;
			});
	}

	bool TestSemanticBinaryExpressionTypes()
	{
		compiler::SourceManager sources;
		const auto file = sources.addSource("semantic-binary.c",
			"long arithmetic(long left, int right) { return left + right; }\n"
			"int comparison(int left, double right) { return left < right; }\n"
			"int logical(int *pointer) { return pointer && 1; }\n"
			"int bitwise(unsigned char left, int right) { return left & right; }\n"
			"unsigned long remainder_common(int left, unsigned long right) { return left % right; }\n"
			"unsigned long bitwise_and_common(int left, unsigned long right) { return left & right; }\n"
			"unsigned long bitwise_or_common(int left, unsigned long right) { return left | right; }\n"
			"unsigned long bitwise_xor_common(int left, unsigned long right) { return left ^ right; }\n"
			"unsigned int unsigned_result(unsigned int left, int right) { return left + right; }\n"
			"int narrow_shift(unsigned char left, long right) { return left << right; }\n"
			"int shift_ignores_right_type(int left, unsigned long right) { return left << right; }\n"
			"int narrow_signed(unsigned char left, int right) { return left + right; }\n"
			"unsigned int narrow_unsigned(unsigned char left, unsigned int right) { return left + right; }\n"
			"int signed_wide(signed long long left, unsigned int right) { return left + right; }\n"
			"enum Number { NumberValue = 1 }; int enum_arithmetic(enum Number value) { return value + 1; }\n");
		const auto mapped = sources.makeMappedSource(file);
		compiler::DiagnosticEngine diagnostics(sources);
		compiler::Lexer lexer(mapped, diagnostics);
		const auto tokens = lexer.lex();
		compiler::Parser parser(tokens, diagnostics);
		auto unit = parser.parseTranslationUnit();
		const compiler::TargetInfo target(compiler::TargetArch::Masm64);
		compiler::SemanticAnalyzer analyzer(target, diagnostics);
		if (diagnostics.hasErrors() || !analyzer.analyze(unit) || diagnostics.hasErrors())
		{
			return false;
		}
		const auto findReturnType = [&unit](std::string_view functionName) -> const compiler::SemanticType*
		{
			for (const auto& declaration : unit.declarations)
			{
				const auto* function = std::get_if<compiler::FunctionDefinition>(&declaration);
				if (function != nullptr && function->declarator.name == functionName && function->body != nullptr &&
					!function->body->statements.empty() && function->body->statements.front() != nullptr)
				{
					const auto& statement = *function->body->statements.front();
					if (statement.kind == compiler::StatementKind::Return && statement.expression != nullptr &&
						statement.expression->resolvedType != nullptr)
					{
						return statement.expression->resolvedType.get();
					}
				}
			}
			return nullptr;
		};
		const auto* arithmetic = findReturnType("arithmetic");
		const auto* comparison = findReturnType("comparison");
		const auto* logical = findReturnType("logical");
		const auto* bitwise = findReturnType("bitwise");
		const auto* remainderCommon = findReturnType("remainder_common");
		const auto* bitwiseAndCommon = findReturnType("bitwise_and_common");
		const auto* bitwiseOrCommon = findReturnType("bitwise_or_common");
		const auto* bitwiseXorCommon = findReturnType("bitwise_xor_common");
		const auto* unsignedResult = findReturnType("unsigned_result");
		const auto* narrowShift = findReturnType("narrow_shift");
		const auto* shiftIgnoresRightType = findReturnType("shift_ignores_right_type");
		const auto* narrowSigned = findReturnType("narrow_signed");
		const auto* narrowUnsigned = findReturnType("narrow_unsigned");
		const auto* signedWide = findReturnType("signed_wide");
		const auto* enumArithmetic = findReturnType("enum_arithmetic");
		return arithmetic != nullptr && arithmetic->kind == compiler::SemanticTypeKind::Integer &&
			arithmetic->scalar == compiler::ScalarType::Long &&
			comparison != nullptr && comparison->kind == compiler::SemanticTypeKind::Integer &&
			comparison->scalar == compiler::ScalarType::Int &&
			logical != nullptr && logical->kind == compiler::SemanticTypeKind::Integer &&
			logical->scalar == compiler::ScalarType::Int &&
			bitwise != nullptr && bitwise->kind == compiler::SemanticTypeKind::Integer &&
			bitwise->scalar == compiler::ScalarType::Int &&
			remainderCommon != nullptr && remainderCommon->kind == compiler::SemanticTypeKind::Integer &&
			remainderCommon->scalar == compiler::ScalarType::Long && remainderCommon->isUnsigned &&
			bitwiseAndCommon != nullptr && bitwiseAndCommon->kind == compiler::SemanticTypeKind::Integer &&
			bitwiseAndCommon->scalar == compiler::ScalarType::Long && bitwiseAndCommon->isUnsigned &&
			bitwiseOrCommon != nullptr && bitwiseOrCommon->kind == compiler::SemanticTypeKind::Integer &&
			bitwiseOrCommon->scalar == compiler::ScalarType::Long && bitwiseOrCommon->isUnsigned &&
			bitwiseXorCommon != nullptr && bitwiseXorCommon->kind == compiler::SemanticTypeKind::Integer &&
			bitwiseXorCommon->scalar == compiler::ScalarType::Long && bitwiseXorCommon->isUnsigned &&
			unsignedResult != nullptr && unsignedResult->kind == compiler::SemanticTypeKind::Integer &&
			unsignedResult->scalar == compiler::ScalarType::Int && unsignedResult->isUnsigned &&
			narrowShift != nullptr && narrowShift->kind == compiler::SemanticTypeKind::Integer &&
			narrowShift->scalar == compiler::ScalarType::Int &&
			shiftIgnoresRightType != nullptr && shiftIgnoresRightType->kind == compiler::SemanticTypeKind::Integer &&
			shiftIgnoresRightType->scalar == compiler::ScalarType::Int && !shiftIgnoresRightType->isUnsigned &&
			narrowSigned != nullptr && narrowSigned->kind == compiler::SemanticTypeKind::Integer &&
			narrowSigned->scalar == compiler::ScalarType::Int && !narrowSigned->isUnsigned &&
			narrowUnsigned != nullptr && narrowUnsigned->kind == compiler::SemanticTypeKind::Integer &&
			narrowUnsigned->scalar == compiler::ScalarType::Int && narrowUnsigned->isUnsigned &&
			signedWide != nullptr && signedWide->kind == compiler::SemanticTypeKind::Integer &&
			signedWide->scalar == compiler::ScalarType::LongLong && !signedWide->isUnsigned &&
			enumArithmetic != nullptr && enumArithmetic->kind == compiler::SemanticTypeKind::Integer &&
			enumArithmetic->scalar == compiler::ScalarType::Int;
	}

	bool TestSemanticInvalidBinaryOperands()
	{
		compiler::SourceManager sources;
		const auto file = sources.addSource("semantic-invalid-binary.c",
			"struct Pair { int value; };\n"
			"int invalid_arithmetic(struct Pair pair) { return pair + 1; }\n"
			"int invalid_bitwise(int left, double right) { return left & right; }\n"
			"int invalid_logical(struct Pair left, int right) { return left && right; }\n");
		const auto mapped = sources.makeMappedSource(file);
		compiler::DiagnosticEngine diagnostics(sources);
		compiler::Lexer lexer(mapped, diagnostics);
		const auto tokens = lexer.lex();
		compiler::Parser parser(tokens, diagnostics);
		auto unit = parser.parseTranslationUnit();
		const compiler::TargetInfo target(compiler::TargetArch::Masm64);
		compiler::SemanticAnalyzer analyzer(target, diagnostics);
		static_cast<void>(analyzer.analyze(unit));
		const auto reported = diagnostics.diagnostics();
		return reported.size() == 3 && std::all_of(reported.begin(), reported.end(),
			[](const compiler::Diagnostic& diagnostic)
			{
				return diagnostic.id == compiler::DiagId::InvalidBinaryOperands;
			});
	}

	bool TestSemanticConditionalExpressionTypes()
	{
		compiler::SourceManager sources;
		const auto file = sources.addSource("semantic-conditional.c",
			"struct Pair { int value; }; struct Other { int value; };\n"
			"long arithmetic_conditional(int condition, char small, long wide) { return condition ? small : wide; }\n"
			"void *pointer_conditional(int condition, int *object, void *generic) { return condition ? object : generic; }\n"
			"int *pointer_null_conditional(int condition, int *object) { return condition ? object : 0; }\n"
			"int *null_pointer_conditional(int condition, int *object) { return condition ? 0 : object; }\n"
			"int invalid_condition(struct Pair pair) { return pair ? 1 : 2; }\n"
			"int invalid_pointer_alternatives(int condition, int *left, double *right) { return condition ? left : right; }\n"
			"int invalid_pointer_nonzero(int condition, int *object) { return condition ? object : 1; }\n"
			"struct Pair invalid_aggregate_alternatives(int condition, struct Pair left, struct Other right) { "
			"return condition ? left : right; }\n"
			"const int *mutable_then_const(int condition, int *mutable_value, const int *qualified_value) { "
			"return condition ? mutable_value : qualified_value; }\n"
			"const int *const_then_mutable(int condition, int *mutable_value, const int *qualified_value) { "
			"return condition ? qualified_value : mutable_value; }\n"
			"void *generic_then_object(int condition, void *generic, int *object) { return condition ? generic : object; }\n");
		const auto mapped = sources.makeMappedSource(file);
		compiler::DiagnosticEngine diagnostics(sources);
		compiler::Lexer lexer(mapped, diagnostics);
		const auto tokens = lexer.lex();
		compiler::Parser parser(tokens, diagnostics);
		auto unit = parser.parseTranslationUnit();
		const compiler::TargetInfo target(compiler::TargetArch::Masm64);
		compiler::SemanticAnalyzer analyzer(target, diagnostics);
		static_cast<void>(analyzer.analyze(unit));
		const auto reported = diagnostics.diagnostics();
		if (reported.size() != 4 || !std::all_of(reported.begin(), reported.end(),
			[](const compiler::Diagnostic& diagnostic)
			{ return diagnostic.id == compiler::DiagId::InvalidBinaryOperands; }))
		{
			return false;
		}
		const auto& arithmeticFunction = std::get<compiler::FunctionDefinition>(unit.declarations[2]);
		const auto& pointerFunction = std::get<compiler::FunctionDefinition>(unit.declarations[3]);
		const auto& pointerNullFunction = std::get<compiler::FunctionDefinition>(unit.declarations[4]);
		const auto& nullPointerFunction = std::get<compiler::FunctionDefinition>(unit.declarations[5]);
		const auto& mutableThenConstFunction = std::get<compiler::FunctionDefinition>(unit.declarations[10]);
		const auto& constThenMutableFunction = std::get<compiler::FunctionDefinition>(unit.declarations[11]);
		const auto& genericThenObjectFunction = std::get<compiler::FunctionDefinition>(unit.declarations[12]);
		const auto& arithmeticExpression = arithmeticFunction.body->statements.front()->expression;
		const auto& pointerExpression = pointerFunction.body->statements.front()->expression;
		const auto& pointerNullExpression = pointerNullFunction.body->statements.front()->expression;
		const auto& nullPointerExpression = nullPointerFunction.body->statements.front()->expression;
		const auto& mutableThenConstExpression = mutableThenConstFunction.body->statements.front()->expression;
		const auto& constThenMutableExpression = constThenMutableFunction.body->statements.front()->expression;
		const auto& genericThenObjectExpression = genericThenObjectFunction.body->statements.front()->expression;
		return arithmeticExpression != nullptr && arithmeticExpression->resolvedType != nullptr &&
			arithmeticExpression->resolvedType->kind == compiler::SemanticTypeKind::Integer &&
			arithmeticExpression->resolvedType->scalar == compiler::ScalarType::Long &&
			pointerExpression != nullptr && pointerExpression->resolvedType != nullptr &&
			pointerExpression->resolvedType->kind == compiler::SemanticTypeKind::Pointer &&
			pointerExpression->resolvedType->elementType != nullptr &&
			pointerExpression->resolvedType->elementType->kind == compiler::SemanticTypeKind::Void &&
			pointerNullExpression != nullptr && pointerNullExpression->resolvedType != nullptr &&
			pointerNullExpression->resolvedType->kind == compiler::SemanticTypeKind::Pointer &&
			nullPointerExpression != nullptr && nullPointerExpression->resolvedType != nullptr &&
			nullPointerExpression->resolvedType->kind == compiler::SemanticTypeKind::Pointer &&
			mutableThenConstExpression != nullptr && mutableThenConstExpression->resolvedType != nullptr &&
			mutableThenConstExpression->resolvedType->kind == compiler::SemanticTypeKind::Pointer &&
			mutableThenConstExpression->resolvedType->elementType != nullptr &&
			mutableThenConstExpression->resolvedType->elementType->isConst &&
			constThenMutableExpression != nullptr && constThenMutableExpression->resolvedType != nullptr &&
			constThenMutableExpression->resolvedType->kind == compiler::SemanticTypeKind::Pointer &&
			constThenMutableExpression->resolvedType->elementType != nullptr &&
			constThenMutableExpression->resolvedType->elementType->isConst &&
			genericThenObjectExpression != nullptr && genericThenObjectExpression->resolvedType != nullptr &&
			genericThenObjectExpression->resolvedType->kind == compiler::SemanticTypeKind::Pointer &&
			genericThenObjectExpression->resolvedType->elementType != nullptr &&
			genericThenObjectExpression->resolvedType->elementType->kind == compiler::SemanticTypeKind::Void;
	}

	bool TestSemanticShiftCountConstraints()
	{
		const std::array architectures{ compiler::TargetArch::Masm16, compiler::TargetArch::Masm32,
			compiler::TargetArch::Masm64 };
		for (const auto architecture : architectures)
		{
			const compiler::TargetInfo target(architecture);
			const auto width = target.layoutOf(compiler::ScalarType::Int)->size * 8;
			const auto widthText = std::to_string(width);
			const auto signedMax = std::to_string((std::uint64_t{ 1 } << (width - 1)) - 1);
			compiler::SourceManager sources;
			const auto file = sources.addSource("semantic-shift-count.c",
				"int valid_boundary(int value) { return value << " + std::to_string(width - 1) + "; }\n" +
				"int valid_right_boundary(int value) { return value >> " + std::to_string(width - 1) + "; }\n" +
				"int invalid_equal_width(int value) { return value << " + widthText + "; }\n"
				"int invalid_right_equal_width(int value) { return value >> " + widthText + "; }\n" +
				"int invalid_negative(int value) { return value << -1; }\n"
				"int invalid_right_negative(int value) { return value >> -1; }\n"
				"int invalid_negative_left(void) { return -1 << 1; }\n" +
				"int invalid_signed_overflow(void) { return " + signedMax + " << 1; }\n" +
				"int valid_signed_left(void) { return 1 << 1; }\n"
				"int valid_negative_right(void) { return -1 >> 1; }\n"
				"int variable_count(int value, int count) { return value << count; }\n");
			const auto mapped = sources.makeMappedSource(file);
			compiler::DiagnosticEngine diagnostics(sources);
			compiler::Lexer lexer(mapped, diagnostics);
			const auto tokens = lexer.lex();
			compiler::Parser parser(tokens, diagnostics);
			auto unit = parser.parseTranslationUnit();
			compiler::SemanticAnalyzer analyzer(target, diagnostics);
			static_cast<void>(analyzer.analyze(unit));
			const auto reported = diagnostics.diagnostics();
			if (reported.size() != 6 || !std::all_of(reported.begin(), reported.end(),
				[](const compiler::Diagnostic& diagnostic)
				{ return diagnostic.id == compiler::DiagId::InvalidBinaryOperands; }))
			{
				return false;
			}
		}
		return true;
	}

	bool TestSemanticPointerBinaryOperations()
	{
		compiler::SourceManager sources;
		const auto file = sources.addSource("semantic-pointer-binary.c",
			"struct Node { int value; };\n"
			"struct Incomplete;\n"
			"int (*compatible_function_equality(int (*left)(int), int (*right)(int)))(int) { return left == right ? left : right; }\n"
			"int compatible_mixed_function_equality(int (*typed)(int), int (*unprototyped)()) { return typed != unprototyped; }\n"
			"int *valid_add(int *pointer, int offset) { return pointer + offset; }\n"
			"int *valid_add_reversed(int offset, int *pointer) { return offset + pointer; }\n"
			"int *valid_subtract_offset(int *pointer, int offset) { return pointer - offset; }\n"
			"long long valid_subtract_pointers(int *left, int *right) { return left - right; }\n"
			"int valid_incomplete_pointer_relational(void) { struct Incomplete *left, *right; return left < right; }\n"
			"int valid_pointer_comparisons(int *left, const int *right, void *generic) { return left == right || left < right || left == generic; }\n"
			"void *invalid_void_arithmetic(void *pointer) { return pointer + 1; }\n"
			"int invalid_pointer_comparison(int *left, double *right) { return left == right; }\n"
			"int invalid_function_pointer_comparison(int (*left)(int), double (*right)(int)) { return left == right; }\n"
			"int invalid_function_pointer_relational(int (*left)(int), int (*right)(int)) { return left < right; }\n"
			"int invalid_pointer_subtraction(int *left, double *right) { return (int)(left - right); }\n"
			"int invalid_function_pointer_arithmetic(int (*function)(int), int offset) { return (int)(function + offset); }\n");
		const auto mapped = sources.makeMappedSource(file);
		compiler::DiagnosticEngine diagnostics(sources);
		compiler::Lexer lexer(mapped, diagnostics);
		const auto tokens = lexer.lex();
		compiler::Parser parser(tokens, diagnostics);
		auto unit = parser.parseTranslationUnit();
		const compiler::TargetInfo target(compiler::TargetArch::Masm64);
		compiler::SemanticAnalyzer analyzer(target, diagnostics);
		static_cast<void>(analyzer.analyze(unit));
		const auto reported = diagnostics.diagnostics();
		return reported.size() == 6 && std::all_of(reported.begin(), reported.end(),
			[](const compiler::Diagnostic& diagnostic)
			{
				return diagnostic.id == compiler::DiagId::InvalidBinaryOperands;
			});
	}

	bool TestSemanticAssignmentLvalues()
	{
		compiler::SourceManager sources;
		const auto file = sources.addSource("semantic-assignment-lvalues.c",
			"struct Pair { int value; };\n"
			"int update(int value, int *pointer, struct Pair pair, int values[2]) { "
			"value = 2; *pointer = value; pair.value = 3; values[0] = pair.value; "
			"value += 1; ++value; value++; return value; }\n");
		const auto mapped = sources.makeMappedSource(file);
		compiler::DiagnosticEngine diagnostics(sources);
		compiler::Lexer lexer(mapped, diagnostics);
		const auto tokens = lexer.lex();
		compiler::Parser parser(tokens, diagnostics);
		auto unit = parser.parseTranslationUnit();
		const compiler::TargetInfo target(compiler::TargetArch::Masm64);
		compiler::SemanticAnalyzer analyzer(target, diagnostics);
		return !diagnostics.hasErrors() && analyzer.analyze(unit) && !diagnostics.hasErrors();
	}

	bool TestSemanticInvalidAssignmentLvalues()
	{
		compiler::SourceManager sources;
		const auto file = sources.addSource("semantic-invalid-assignment-lvalues.c",
			"int value(void) { return 1; }\n"
			"int invalid_literal(void) { return (1 = 2); }\n"
			"int invalid_call(void) { return (value() = 2); }\n"
			"int invalid_increment(void) { return ++1; }\n"
			"int invalid_compound(void) { return (1 += 2); }\n"
			"int invalid_array(void) { int values[2]; values = values; return 0; }\n");
		const auto mapped = sources.makeMappedSource(file);
		compiler::DiagnosticEngine diagnostics(sources);
		compiler::Lexer lexer(mapped, diagnostics);
		const auto tokens = lexer.lex();
		compiler::Parser parser(tokens, diagnostics);
		auto unit = parser.parseTranslationUnit();
		const compiler::TargetInfo target(compiler::TargetArch::Masm64);
		compiler::SemanticAnalyzer analyzer(target, diagnostics);
		static_cast<void>(analyzer.analyze(unit));
		const auto reported = diagnostics.diagnostics();
		return reported.size() == 5 && std::all_of(reported.begin(), reported.end(),
			[](const compiler::Diagnostic& diagnostic)
			{
				return diagnostic.id == compiler::DiagId::InvalidAssignmentTarget ||
					diagnostic.id == compiler::DiagId::InvalidUnaryOperand;
			});
	}

	bool TestSemanticConstLvalues()
	{
		compiler::SourceManager sources;
		const auto file = sources.addSource("semantic-const-lvalues.c",
			"typedef int Value;\n"
			"struct Pair { int member; };\n"
			"int invalid_const(void) { const int value = 1; value = 2; return 0; }\n"
			"int invalid_typedef_const(void) { const Value value = 1; ++value; return 0; }\n"
			"int invalid_const_member(void) { const struct Pair pair = { 1 }; pair.member = 2; return 0; }\n"
			"int invalid_const_arrow_assignment(const struct Pair *pair) { pair->member = 2; return 0; }\n"
			"int invalid_const_arrow_increment(const struct Pair *pair) { ++pair->member; return 0; }\n"
			"int valid_mutable_arrow(struct Pair *pair) { pair->member = 2; return 0; }\n"
			"int valid_mutable(void) { int value = 1; struct Pair pair = { 1 }; value++; pair.member = value; return pair.member; }\n");
		const auto mapped = sources.makeMappedSource(file);
		compiler::DiagnosticEngine diagnostics(sources);
		compiler::Lexer lexer(mapped, diagnostics);
		const auto tokens = lexer.lex();
		compiler::Parser parser(tokens, diagnostics);
		auto unit = parser.parseTranslationUnit();
		const compiler::TargetInfo target(compiler::TargetArch::Masm64);
		compiler::SemanticAnalyzer analyzer(target, diagnostics);
		static_cast<void>(analyzer.analyze(unit));
		const auto reported = diagnostics.diagnostics();
		return reported.size() == 5 && std::all_of(reported.begin(), reported.end(),
			[](const compiler::Diagnostic& diagnostic)
			{
				return diagnostic.id == compiler::DiagId::InvalidAssignmentTarget ||
					diagnostic.id == compiler::DiagId::InvalidUnaryOperand;
			});
	}

	bool TestSemanticAssignmentConversions()
	{
		compiler::SourceManager sources;
		const auto file = sources.addSource("semantic-assignment-conversions.c",
			"struct Pair { int member; }; struct Other { int member; };\n"
			"int callback(int value) { return value; } double other_callback(int value) { return value; }\n"
			"int (*return_callback(void))(int) { return callback; }\n"
			"int valid_conversions(void) { int value = 0; double real = 1.0; int *pointer = 0; const int *const_pointer = pointer; "
			"void *generic = pointer; pointer = 0; pointer = generic; generic = pointer; value = real; "
			"struct Pair first, second; first = second; "
			"int (*typed)(int); int (*same_typed)(int); int (*unprototyped)(); int (*initialized)(int) = callback; "
			"typed = same_typed; typed = unprototyped; unprototyped = typed; typed = callback; return value; }\n"
			"int invalid_function_designator_conversion(void) { int (*destination)(int); destination = other_callback; return 0; }\n"
			"int invalid_pointer(void) { int *pointer; double *other; pointer = other; return 0; }\n"
			"int invalid_nonzero_integer_pointer(void) { int *pointer; pointer = 1; return 0; }\n"
			"int invalid_const_discard(void) { const int *source; int *destination; destination = source; return 0; }\n"
			"int invalid_function_pointer_parameter(void) { int (*source)(double); int (*destination)(int); destination = source; return 0; }\n"
			"int invalid_function_pointer_return(void) { int (*source)(int); double (*destination)(int); destination = source; return 0; }\n"
			"int invalid_aggregate(void) { struct Pair first; struct Other second; first = second; return 0; }\n");
		const auto mapped = sources.makeMappedSource(file);
		compiler::DiagnosticEngine diagnostics(sources);
		compiler::Lexer lexer(mapped, diagnostics);
		const auto tokens = lexer.lex();
		compiler::Parser parser(tokens, diagnostics);
		auto unit = parser.parseTranslationUnit();
		const compiler::TargetInfo target(compiler::TargetArch::Masm64);
		compiler::SemanticAnalyzer analyzer(target, diagnostics);
		static_cast<void>(analyzer.analyze(unit));
		const auto reported = diagnostics.diagnostics();
		return reported.size() == 7 && std::all_of(reported.begin(), reported.end(),
			[](const compiler::Diagnostic& diagnostic)
			{
				return diagnostic.id == compiler::DiagId::InvalidAssignmentConversion;
			});
	}

	bool TestSemanticInitializerConversions()
	{
		compiler::SourceManager sources;
		const auto file = sources.addSource("semantic-initializer-conversions.c",
			"int valid_initializers(void) { double real = 1; int *pointer = 0; void *generic = pointer; "
			"int *from_generic = generic; int values[2] = { 1, 2 }; return (int)real + values[0] + (pointer == from_generic); }\n"
			"int invalid_nonzero_pointer_initializer(void) { int *pointer = 1; return 0; }\n"
			"int invalid_pointer_initializer(void) { int *pointer; double *other = pointer; return 0; }\n"
			"int invalid_pointer_to_scalar_initializer(void) { int *pointer; int value = pointer; return 0; }\n");
		const auto mapped = sources.makeMappedSource(file);
		compiler::DiagnosticEngine diagnostics(sources);
		compiler::Lexer lexer(mapped, diagnostics);
		const auto tokens = lexer.lex();
		compiler::Parser parser(tokens, diagnostics);
		auto unit = parser.parseTranslationUnit();
		const compiler::TargetInfo target(compiler::TargetArch::Masm64);
		compiler::SemanticAnalyzer analyzer(target, diagnostics);
		static_cast<void>(analyzer.analyze(unit));
		const auto reported = diagnostics.diagnostics();
		return reported.size() == 3 && std::all_of(reported.begin(), reported.end(),
			[](const compiler::Diagnostic& diagnostic)
			{
				return diagnostic.id == compiler::DiagId::InvalidAssignmentConversion;
			});
	}

	bool TestSemanticDesignatedInitializers()
	{
		compiler::SourceManager sources;
		const auto file = sources.addSource("semantic-designated-initializers.c",
			"struct Pair { int first; int second; }; union Value { int integer; double real; };\n"
			"int valid_designators(void) { struct Pair pair = { .second = 2, .first = 1 }; "
			"union Value value = { .real = 1.0 }; int values[3] = { [2] = 4, [0] = 1 }; "
			"return pair.first + pair.second + (int)value.real + values[0] + values[2]; }\n"
			"int invalid_multiple_union_designators(void) { union Value value = { .integer = 1, .real = 2.0 }; return 0; }\n"
			"int invalid_mixed_union_entries(void) { union Value value = { .integer = 1, 2 }; return 0; }\n"
			"int invalid_member_designator(void) { struct Pair pair = { .missing = 1 }; return 0; }\n"
			"int invalid_array_designator(void) { int values[2] = { [2] = 1 }; return 0; }\n"
			"int invalid_designated_value(void) { int *pointer = 0; struct Pair pair = { .first = pointer }; return 0; }\n");
		const auto mapped = sources.makeMappedSource(file);
		compiler::DiagnosticEngine diagnostics(sources);
		compiler::Lexer lexer(mapped, diagnostics);
		const auto tokens = lexer.lex();
		compiler::Parser parser(tokens, diagnostics);
		auto unit = parser.parseTranslationUnit();
		const compiler::TargetInfo target(compiler::TargetArch::Masm64);
		compiler::SemanticAnalyzer analyzer(target, diagnostics);
		static_cast<void>(analyzer.analyze(unit));
		const auto reported = diagnostics.diagnostics();
		return reported.size() == 5 && std::all_of(reported.begin(), reported.end(),
			[](const compiler::Diagnostic& diagnostic)
			{
				return diagnostic.id == compiler::DiagId::InvalidInitializer ||
					diagnostic.id == compiler::DiagId::InvalidAssignmentConversion;
			});
	}

	bool TestSemanticPositionalAggregateInitializers()
	{
		compiler::SourceManager sources;
		const auto file = sources.addSource("semantic-positional-aggregate-initializers.c",
			"struct Pair { int first; double second; }; union Value { int integer; double real; };\n"
			"int valid_positional(void) { struct Pair pair = { 1, 2.0 }; union Value value = { 3 }; return pair.first + value.integer; }\n"
			"int invalid_excess_struct(void) { struct Pair pair = { 1, 2.0, 3 }; return 0; }\n"
			"int invalid_excess_union(void) { union Value value = { 1, 2.0 }; return 0; }\n"
			"int invalid_member_conversion(void) { struct Pair pair = { 1, (int*)0 }; return 0; }\n");
		const auto mapped = sources.makeMappedSource(file);
		compiler::DiagnosticEngine diagnostics(sources);
		compiler::Lexer lexer(mapped, diagnostics);
		const auto tokens = lexer.lex();
		compiler::Parser parser(tokens, diagnostics);
		auto unit = parser.parseTranslationUnit();
		const compiler::TargetInfo target(compiler::TargetArch::Masm64);
		compiler::SemanticAnalyzer analyzer(target, diagnostics);
		static_cast<void>(analyzer.analyze(unit));
		const auto reported = diagnostics.diagnostics();
		return reported.size() == 3 && std::all_of(reported.begin(), reported.end(),
			[](const compiler::Diagnostic& diagnostic)
			{
				return diagnostic.id == compiler::DiagId::InvalidInitializer ||
					diagnostic.id == compiler::DiagId::InvalidAssignmentConversion;
			});
	}

	bool TestSemanticReturnAndCallConversions()
	{
		compiler::SourceManager sources;
		const auto file = sources.addSource("semantic-return-call-conversions.c",
			"struct ReturnPair { int value; }; struct OtherReturnPair { int value; }; "
			"struct ReturnPair take_pair(struct ReturnPair value); "
			"struct OtherReturnPair take_other_pair(struct OtherReturnPair value); "
			"int take_int(int value) { return value; } int take_pointer(int *value) { return 1; } "
			"int take_callback(int (*callback)(int), int value); int callback_target(int value) { return value; } "
			"int take_const_callback(int (*callback)(const int *)); "
			"int callback_const_target(const int *value) { return *value; } "
			"int callback_mutable_target(int *value) { return *value; }\n"
			"int variadic(int fixed, ...); int old_call(); int (*old_call_pointer)(); void no_value(void);\n"
			"int valid_returns(void) { double value = 2.0; return value; }\n"
			"int valid_calls(void) { int value = 1; int *pointer = 0; return take_int(value) + take_pointer(pointer); }\n"
			"int valid_decay_calls(void) { int values[2]; return take_pointer(values) + take_callback(callback_target, 1) + take_const_callback(callback_const_target); }\n"
			"int valid_variadic_calls(void) { return variadic(1) + variadic(1, 2, 3.0); }\n"
			"int variadic_promotions(void) { char small = 1; float real = 2.0f; return variadic(1, small, real); }\n"
			"int no_prototype_promotions(void) { char small = 1; float real = 2.0f; return old_call(small, real, 1); }\n"
			"int no_prototype_pointer_call(void) { char small = 1; return old_call_pointer(small); }\n"
			"struct ReturnPair return_pair(struct ReturnPair value) { return value; } "
			"int valid_aggregate_return_call(void) { struct ReturnPair value = { 1 }; "
			"return take_pair(return_pair(value)).value; }\n"
			"struct OtherReturnPair invalid_aggregate_return(void) { struct ReturnPair value = { 1 }; return value; }\n"
			"int invalid_aggregate_argument(struct ReturnPair value) { return take_other_pair(value).value; }\n"
			"int invalid_return_conversion(void) { int *pointer = 0; return pointer; }\n"
			"int invalid_missing_return(void) { return; }\n"
			"void invalid_value_return(void) { return 1; }\n"
			"int invalid_argument_conversion(void) { double *pointer = 0; return take_int(pointer); }\n"
			"int invalid_callback_conversion(void) { return take_const_callback(callback_mutable_target); }\n"
			"int invalid_array_argument(void) { double values[2]; return take_pointer(values); }\n"
			"int invalid_argument_count(void) { return take_int(); }\n"
			"int invalid_variadic_fixed_count(void) { return variadic(); }\n"
			"int invalid_variadic_void_extra(void) { return variadic(1, no_value()); }\n"
			"int invalid_no_prototype_void(void) { return old_call(no_value()); }\n"
			"int zero_parameters(void) { return 0; } int invalid_zero_parameter_count(void) { return zero_parameters(1); }\n");
		const auto mapped = sources.makeMappedSource(file);
		compiler::DiagnosticEngine diagnostics(sources);
		compiler::Lexer lexer(mapped, diagnostics);
		const auto tokens = lexer.lex();
		compiler::Parser parser(tokens, diagnostics);
		auto unit = parser.parseTranslationUnit();
		const compiler::TargetInfo target(compiler::TargetArch::Masm64);
		compiler::SemanticAnalyzer analyzer(target, diagnostics);
		static_cast<void>(analyzer.analyze(unit));
		const auto reported = diagnostics.diagnostics();
		if (reported.size() != 13 || !std::all_of(reported.begin(), reported.end(),
			[](const compiler::Diagnostic& diagnostic)
			{
				return diagnostic.id == compiler::DiagId::InvalidReturnValue ||
					diagnostic.id == compiler::DiagId::InvalidCallArguments;
			}))
		{
			return false;
		}
		const compiler::Statement* callStatement = nullptr;
		const compiler::FunctionDefinition* promotionFunction = nullptr;
		for (const auto& declaration : unit.declarations)
		{
			const auto* function = std::get_if<compiler::FunctionDefinition>(&declaration);
			if (function != nullptr && function->declarator.name == "variadic_promotions" &&
				function->body != nullptr)
			{
				promotionFunction = function;
				break;
			}
		}
		if (promotionFunction != nullptr && promotionFunction->body != nullptr)
		{
			for (const auto& statement : promotionFunction->body->statements)
			{
				if (statement != nullptr && statement->kind == compiler::StatementKind::Return)
				{
					callStatement = statement.get();
					break;
				}
			}
		}
		if (callStatement == nullptr || callStatement->kind != compiler::StatementKind::Return ||
			callStatement->expression == nullptr || callStatement->expression->kind != compiler::ExpressionKind::Call ||
			callStatement->expression->callArgumentTypes.size() != 3)
		{
			return false;
		}
		const auto& callTypes = callStatement->expression->callArgumentTypes;
		if (callTypes[0] != nullptr || callTypes[1] == nullptr ||
			callTypes[1]->kind != compiler::SemanticTypeKind::Integer || callTypes[1]->scalar != compiler::ScalarType::Int ||
			callTypes[2] == nullptr || callTypes[2]->kind != compiler::SemanticTypeKind::Floating ||
			callTypes[2]->scalar != compiler::ScalarType::Double)
		{
			return false;
		}
		const compiler::Expression* noPrototypeCall = nullptr;
		const compiler::Expression* noPrototypePointerCall = nullptr;
		for (const auto& declaration : unit.declarations)
		{
			const auto* function = std::get_if<compiler::FunctionDefinition>(&declaration);
			if (function == nullptr || function->body == nullptr ||
				(function->declarator.name != "no_prototype_promotions" &&
					function->declarator.name != "no_prototype_pointer_call"))
			{
				continue;
			}
			for (const auto& statement : function->body->statements)
			{
				if (statement != nullptr && statement->kind == compiler::StatementKind::Return &&
					statement->expression != nullptr)
				{
					if (function->declarator.name == "no_prototype_promotions")
					{
						noPrototypeCall = statement->expression.get();
					}
					else
					{
						noPrototypePointerCall = statement->expression.get();
					}
				}
			}
		}
		return noPrototypeCall != nullptr && noPrototypeCall->kind == compiler::ExpressionKind::Call &&
			noPrototypeCall->callArgumentTypes.size() == 3 && noPrototypeCall->callArgumentTypes[0] != nullptr &&
			noPrototypeCall->callArgumentTypes[0]->scalar == compiler::ScalarType::Int &&
			noPrototypeCall->callArgumentTypes[1] != nullptr &&
			noPrototypeCall->callArgumentTypes[1]->scalar == compiler::ScalarType::Double &&
			noPrototypeCall->callArgumentTypes[2] == nullptr &&
			noPrototypePointerCall != nullptr && noPrototypePointerCall->kind == compiler::ExpressionKind::Call &&
			noPrototypePointerCall->callArgumentTypes.size() == 1 &&
			noPrototypePointerCall->callArgumentTypes[0] != nullptr &&
			noPrototypePointerCall->callArgumentTypes[0]->scalar == compiler::ScalarType::Int &&
			callTypes[0] == nullptr && callTypes[1] != nullptr &&
			callTypes[1]->kind == compiler::SemanticTypeKind::Integer && callTypes[1]->scalar == compiler::ScalarType::Int &&
			callTypes[2] != nullptr && callTypes[2]->kind == compiler::SemanticTypeKind::Floating &&
			callTypes[2]->scalar == compiler::ScalarType::Double;
	}

	bool TestSemanticCompoundAssignments()
	{
		compiler::SourceManager sources;
		const auto file = sources.addSource("semantic-compound-assignments.c",
			"int valid_compound(int value, int *pointer) { char small = 0; long wide = 1; small += wide; "
			"float real = 0.0f; double precise = 1.0; real += precise; value += 2; value *= 3; "
			"value %= 2; value <<= 1; pointer += 1; pointer -= 1; return value + small + (int)real; }\n"
			"int invalid_float_remainder(void) { double value = 2.0; value %= 1; return 0; }\n"
			"int invalid_float_bitwise(void) { double value = 2.0; value &= 1; return 0; }\n"
			"int invalid_pointer_addition(int *left, int *right) { left += right; return 0; }\n"
			"int invalid_void_pointer_addition(void *pointer) { pointer += 1; return 0; }\n");
		const auto mapped = sources.makeMappedSource(file);
		compiler::DiagnosticEngine diagnostics(sources);
		compiler::Lexer lexer(mapped, diagnostics);
		const auto tokens = lexer.lex();
		compiler::Parser parser(tokens, diagnostics);
		auto unit = parser.parseTranslationUnit();
		const compiler::TargetInfo target(compiler::TargetArch::Masm64);
		compiler::SemanticAnalyzer analyzer(target, diagnostics);
		static_cast<void>(analyzer.analyze(unit));
		const auto reported = diagnostics.diagnostics();
		const auto function = std::find_if(unit.declarations.begin(), unit.declarations.end(),
			[](const compiler::ExternalDeclaration& declaration)
			{
				const auto* definition = std::get_if<compiler::FunctionDefinition>(&declaration);
				return definition != nullptr && definition->declarator.name == "valid_compound";
			});
		if (function == unit.declarations.end()) return false;
		const auto* definition = std::get_if<compiler::FunctionDefinition>(&*function);
		std::size_t narrowingResults = 0;
		for (const auto& statement : definition->body->statements)
		{
			if (statement->kind != compiler::StatementKind::Expression || statement->expression == nullptr ||
				statement->expression->kind != compiler::ExpressionKind::Binary ||
				(statement->expression->operation != compiler::TokenKind::AddAssign))
			{
				continue;
			}
			const auto& expression = *statement->expression;
			if (expression.operands.size() == 2 && expression.operands[0] != nullptr &&
				expression.operands[0]->text == "small" && expression.resolvedType != nullptr &&
				expression.resolvedType->scalar == compiler::ScalarType::Char)
			{
				++narrowingResults;
			}
			if (expression.operands.size() == 2 && expression.operands[0] != nullptr &&
				expression.operands[0]->text == "real" && expression.resolvedType != nullptr &&
				expression.resolvedType->scalar == compiler::ScalarType::Float)
			{
				++narrowingResults;
			}
		}
		return narrowingResults == 2 && reported.size() == 4 && std::all_of(reported.begin(), reported.end(),
			[](const compiler::Diagnostic& diagnostic)
			{
				return diagnostic.id == compiler::DiagId::InvalidBinaryOperands;
			});
	}

	bool TestSemanticAggregateLayoutAndNameDiagnostics()
	{
		compiler::SourceManager sources;
		const auto file = sources.addSource("semantic-layout.c",
			"struct Pair { char first; int second; };\n"
			"union Value { char byte; int word; };\n"
			"struct Bits { unsigned int first : 1; };\n"
			"struct Flexible { char tag; int values[]; };\n"
			"struct Pair pair; union Value value; struct Bits bits; struct Flexible flexible;\n"
			"int read_pair(void) { return pair.second; }\n");
		const auto mapped = sources.makeMappedSource(file);
		compiler::DiagnosticEngine diagnostics(sources);
		compiler::Lexer lexer(mapped, diagnostics);
		const auto tokens = lexer.lex();
		compiler::Parser parser(tokens, diagnostics);
		auto unit = parser.parseTranslationUnit();
		const compiler::TargetInfo target(compiler::TargetArch::Masm64);
		compiler::SemanticAnalyzer analyzer(target, diagnostics);
		if (diagnostics.hasErrors() || !analyzer.analyze(unit) || diagnostics.hasErrors())
		{
			return false;
		}
		const auto find = [&analyzer](std::string_view name) -> const compiler::SemanticSymbol*
		{
			for (const auto& symbol : analyzer.globalSymbols())
			{
				if (symbol.name == name)
				{
					return &symbol;
				}
			}
			return nullptr;
		};
		const auto* pair = find("pair");
		const auto* value = find("value");
		const auto* bits = find("bits");
		const auto* flexible = find("flexible");
		if (pair == nullptr || value == nullptr || bits == nullptr || flexible == nullptr ||
			pair->type.aggregate == nullptr || value->type.aggregate == nullptr || bits->type.aggregate == nullptr ||
			flexible->type.aggregate == nullptr)
		{
			return false;
		}
		const auto& pairAggregate = *pair->type.aggregate;
		const auto& valueAggregate = *value->type.aggregate;
		const auto& flexibleAggregate = *flexible->type.aggregate;
		return pair->type.layout == compiler::TypeLayout{ 8, 4 } &&
			value->type.layout == compiler::TypeLayout{ 4, 4 } &&
			bits->type.layout == compiler::TypeLayout{ 4, 4 } &&
			flexible->type.layout == compiler::TypeLayout{ 4, 4 } &&
			pairAggregate.memberOffsets == std::vector<std::size_t>{ 0, 4 } &&
			valueAggregate.memberOffsets == std::vector<std::size_t>{ 0, 0 } &&
			bits->type.aggregate->memberOffsets == std::vector<std::size_t>{ 0 } &&
			flexibleAggregate.memberOffsets == std::vector<std::size_t>{ 0, 4 };
	}

	bool TestSemanticBitFieldLayoutForTarget(compiler::TargetArch architecture, std::size_t expectedSize,
		std::size_t expectedAlignment)
	{
		compiler::SourceManager sources;
		const auto file = sources.addSource("semantic-bit-field-layout.c",
			"struct Bits { unsigned int first : 3; unsigned int second : 5; unsigned int third : 9; "
			"unsigned short other : 2; unsigned int : 0; unsigned int last : 1; "
			"unsigned long long wide : 1; } bits;\n");
		const auto mapped = sources.makeMappedSource(file);
		compiler::DiagnosticEngine diagnostics(sources);
		compiler::Lexer lexer(mapped, diagnostics);
		const auto tokens = lexer.lex();
		compiler::Parser parser(tokens, diagnostics);
		auto unit = parser.parseTranslationUnit();
		const compiler::TargetInfo target(architecture);
		compiler::SemanticAnalyzer analyzer(target, diagnostics);
		if (diagnostics.hasErrors() || !analyzer.analyze(unit) || diagnostics.hasErrors() ||
			analyzer.globalSymbols().empty()) return false;
		const auto& symbol = analyzer.globalSymbols().front();
		if (symbol.type.aggregate == nullptr || !symbol.type.layout.has_value() ||
			symbol.type.layout->size != expectedSize || symbol.type.layout->alignment != expectedAlignment) return false;
		const auto& aggregate = *symbol.type.aggregate;
		if (architecture == compiler::TargetArch::Masm16)
		{
			return aggregate.memberOffsets == std::vector<std::size_t>{ 0, 0, 2, 4, 6, 6, 8 } &&
				aggregate.memberBitOffsets == std::vector<std::size_t>{ 0, 3, 0, 0, 0, 0, 0 };
		}
		return aggregate.memberOffsets == std::vector<std::size_t>{ 0, 0, 0, 4, 8, 8, 16 } &&
			aggregate.memberBitOffsets == std::vector<std::size_t>{ 0, 3, 8, 0, 0, 0, 0 };
	}

	bool TestSemanticFlexibleArrayMemberConstraints()
	{
		compiler::SourceManager sources;
		const auto file = sources.addSource("semantic-flexible-array-members.c",
			"struct Valid { int count; char data[]; };\n"
			"struct ContainsFlexible { struct Valid nested; };\n"
			"struct ContainsFlexibleArray { struct Valid nested[2]; };\n"
			"struct Valid *valid_pointer;\n"
			"union InvalidUnion { int count; char data[]; };\n"
			"struct InvalidFirst { char data[]; int count; };\n"
			"struct InvalidOnly { char data[]; };\n"
			"struct Incomplete; struct InvalidElement { int count; struct Incomplete data[]; };\n");
		const auto mapped = sources.makeMappedSource(file);
		compiler::DiagnosticEngine diagnostics(sources);
		compiler::Lexer lexer(mapped, diagnostics);
		const auto tokens = lexer.lex();
		compiler::Parser parser(tokens, diagnostics);
		auto unit = parser.parseTranslationUnit();
		const compiler::TargetInfo target(compiler::TargetArch::Masm64);
		compiler::SemanticAnalyzer analyzer(target, diagnostics);
		static_cast<void>(analyzer.analyze(unit));
		const auto reported = diagnostics.diagnostics();
		return reported.size() == 6 && std::all_of(reported.begin(), reported.end(),
			[](const compiler::Diagnostic& diagnostic)
			{
				return diagnostic.id == compiler::DiagId::InvalidInitializer;
			});
	}

	bool TestSemanticVoidObjectConstraints()
	{
		compiler::SourceManager sources;
		const auto file = sources.addSource("semantic-void-objects.c",
			"void *pointer; void function(void); typedef void VoidType; VoidType *typedef_pointer;\n"
			"void invalid_object; void invalid_array[2];\n");
		const auto mapped = sources.makeMappedSource(file);
		compiler::DiagnosticEngine diagnostics(sources);
		compiler::Lexer lexer(mapped, diagnostics);
		const auto tokens = lexer.lex();
		compiler::Parser parser(tokens, diagnostics);
		auto unit = parser.parseTranslationUnit();
		const compiler::TargetInfo target(compiler::TargetArch::Masm64);
		compiler::SemanticAnalyzer analyzer(target, diagnostics);
		static_cast<void>(analyzer.analyze(unit));
		const auto reported = diagnostics.diagnostics();
		const auto pointer = std::find_if(analyzer.globalSymbols().begin(), analyzer.globalSymbols().end(),
			[](const compiler::SemanticSymbol& symbol) { return symbol.name == "pointer"; });
		const auto function = std::find_if(analyzer.globalSymbols().begin(), analyzer.globalSymbols().end(),
			[](const compiler::SemanticSymbol& symbol) { return symbol.name == "function"; });
		const auto typedefPointer = std::find_if(analyzer.globalSymbols().begin(), analyzer.globalSymbols().end(),
			[](const compiler::SemanticSymbol& symbol) { return symbol.name == "typedef_pointer"; });
		return reported.size() == 2 && std::all_of(reported.begin(), reported.end(),
			[](const compiler::Diagnostic& diagnostic)
			{ return diagnostic.id == compiler::DiagId::InvalidTypeSpecifierCombination; }) &&
			pointer != analyzer.globalSymbols().end() && pointer->type.kind == compiler::SemanticTypeKind::Pointer &&
			function != analyzer.globalSymbols().end() && function->kind == compiler::SemanticSymbolKind::Function &&
			typedefPointer != analyzer.globalSymbols().end() &&
			typedefPointer->type.kind == compiler::SemanticTypeKind::Pointer;
	}

	bool TestSemanticIncompleteObjectConstraints()
	{
		compiler::SourceManager sources;
		const auto file = sources.addSource("semantic-incomplete-objects.c",
			"struct Incomplete; extern struct Incomplete external_object; extern int external_array[]; "
			"struct Incomplete *valid_pointer;\n"
			"struct Incomplete invalid_object; struct Incomplete invalid_array[2];\n");
		const auto mapped = sources.makeMappedSource(file);
		compiler::DiagnosticEngine diagnostics(sources);
		compiler::Lexer lexer(mapped, diagnostics);
		const auto tokens = lexer.lex();
		compiler::Parser parser(tokens, diagnostics);
		auto unit = parser.parseTranslationUnit();
		const compiler::TargetInfo target(compiler::TargetArch::Masm64);
		compiler::SemanticAnalyzer analyzer(target, diagnostics);
		static_cast<void>(analyzer.analyze(unit));
		const auto reported = diagnostics.diagnostics();
		const auto find = [&analyzer](std::string_view name)
		{
			return std::find_if(analyzer.globalSymbols().begin(), analyzer.globalSymbols().end(),
				[name](const compiler::SemanticSymbol& symbol) { return symbol.name == name; });
		};
		const auto externalObject = find("external_object");
		const auto externalArray = find("external_array");
		const auto pointer = find("valid_pointer");
		return reported.size() == 2 && std::all_of(reported.begin(), reported.end(),
			[](const compiler::Diagnostic& diagnostic)
			{ return diagnostic.id == compiler::DiagId::InvalidObjectType; }) &&
			externalObject != analyzer.globalSymbols().end() &&
			externalArray != analyzer.globalSymbols().end() && pointer != analyzer.globalSymbols().end() &&
			pointer->type.kind == compiler::SemanticTypeKind::Pointer;
	}

	bool TestSemanticBitFieldWidthConstraints()
	{
		compiler::SourceManager sources;
		const auto file = sources.addSource("semantic-bit-field-widths.c",
			"int runtime_width; struct InvalidBits { int negative : -1; int too_wide : 33; "
			"float non_integer : 1; int named_zero : 0; int nonconstant : runtime_width; };\n");
		const auto mapped = sources.makeMappedSource(file);
		compiler::DiagnosticEngine diagnostics(sources);
		compiler::Lexer lexer(mapped, diagnostics);
		const auto tokens = lexer.lex();
		compiler::Parser parser(tokens, diagnostics);
		auto unit = parser.parseTranslationUnit();
		const compiler::TargetInfo target(compiler::TargetArch::Masm64);
		compiler::SemanticAnalyzer analyzer(target, diagnostics);
		static_cast<void>(analyzer.analyze(unit));
		const auto reported = diagnostics.diagnostics();
		return reported.size() == 5 && std::all_of(reported.begin(), reported.end(),
			[](const compiler::Diagnostic& diagnostic)
			{
				return diagnostic.id == compiler::DiagId::InvalidInitializer ||
					diagnostic.id == compiler::DiagId::InvalidConstantExpression;
			});
	}

	bool TestSemanticUndeclaredIdentifierDiagnostic()
	{
		compiler::SourceManager sources;
		const auto file = sources.addSource("semantic-name.c", "int f(void) { return missing; }\n");
		const auto mapped = sources.makeMappedSource(file);
		compiler::DiagnosticEngine diagnostics(sources);
		compiler::Lexer lexer(mapped, diagnostics);
		const auto tokens = lexer.lex();
		compiler::Parser parser(tokens, diagnostics);
		auto unit = parser.parseTranslationUnit();
		const compiler::TargetInfo target(compiler::TargetArch::Masm64);
		compiler::SemanticAnalyzer analyzer(target, diagnostics);
		static_cast<void>(analyzer.analyze(unit));
		return diagnostics.diagnostics().size() == 1 &&
			diagnostics.diagnostics().front().id == compiler::DiagId::UndeclaredIdentifier;
	}
}

namespace JWcc2Test
{
	TEST_CLASS(JWcc2Test)
	{
	public:
		TEST_METHOD(C99Tokenization)
		{
			Assert::IsTrue(TestC99Tokens());
		}

		TEST_METHOD(LexerLocationsAndErrors)
		{
			Assert::IsTrue(TestLexerLocationsAndErrors());
		}

		TEST_METHOD(MacroExpansionAndConditionals)
		{
			Assert::IsTrue(TestMacroExpansionAndConditionals());
		}

		TEST_METHOD(TargetPredefinedMacros)
		{
			Assert::IsTrue(TestTargetPredefinedMacros());
		}

		TEST_METHOD(IncludeAndCommandLineDefines)
		{
			Assert::IsTrue(TestIncludeAndCommandLineDefines());
		}

		TEST_METHOD(PreprocessorRecoveryAndLocationMapping)
		{
			Assert::IsTrue(TestPreprocessorRecoveryAndLocationMapping());
		}

		TEST_METHOD(ParserDeclarationsStatementsAndPrecedence)
		{
			Assert::IsTrue(TestParserDeclarationsStatementsAndPrecedence());
		}

		TEST_METHOD(ParserRecoversAtNextExternalDeclaration)
		{
			Assert::IsTrue(TestParserRecoversAtNextExternalDeclaration());
		}

		TEST_METHOD(ParserC99InlineRestrictVlaAndCompoundLiteral)
		{
			Assert::IsTrue(TestParserC99InlineRestrictVlaAndCompoundLiteral());
		}

		TEST_METHOD(ParserPreservesAggregateMembersAndEnumerators)
		{
			Assert::IsTrue(TestParserPreservesAggregateMembersAndEnumerators());
		}

		TEST_METHOD(ParserC99ArrayParameterDeclarators)
		{
			Assert::IsTrue(TestParserC99ArrayParameterDeclarators());
		}

		TEST_METHOD(ParserRecoversWithinAggregate)
		{
			Assert::IsTrue(TestParserRecoversWithinAggregate());
		}

		TEST_METHOD(ParserRecoversWithinEnumeratorList)
		{
			Assert::IsTrue(TestParserRecoversWithinEnumeratorList());
		}

		TEST_METHOD(ParserOldStyleFunctionDefinitions)
		{
			Assert::IsTrue(TestParserOldStyleFunctionDefinitions());
		}

		TEST_METHOD(ParserRecoversInOldStyleParameterDeclarations)
		{
			Assert::IsTrue(TestParserRecoversInOldStyleParameterDeclarations());
		}

		TEST_METHOD(ParserNestedAbstractDeclarators)
		{
			Assert::IsTrue(TestParserNestedAbstractDeclarators());
		}

		TEST_METHOD(ParserDeclarationScopesAndStatements)
		{
			Assert::IsTrue(TestParserDeclarationScopesAndStatements());
		}

		TEST_METHOD(ParserCompoundLiteralPostfixExpressions)
		{
			Assert::IsTrue(TestParserCompoundLiteralPostfixExpressions());
		}

		TEST_METHOD(ParserNestedFunctionDefinitionDeclarator)
		{
			Assert::IsTrue(TestParserNestedFunctionDefinitionDeclarator());
		}

		TEST_METHOD(TargetScalarLayouts)
		{
			Assert::IsTrue(TestTargetScalarLayouts());
		}

		TEST_METHOD(SemanticPrimitiveTypesAndSymbols)
		{
			Assert::IsTrue(TestSemanticPrimitiveTypesAndSymbols());
		}

		TEST_METHOD(SemanticDiagnostics)
		{
			Assert::IsTrue(TestSemanticDiagnostics());
		}

		TEST_METHOD(SemanticFunctionRedeclarations)
		{
			Assert::IsTrue(TestSemanticFunctionRedeclarations());
		}

		TEST_METHOD(SemanticBlockExternDeclarations)
		{
			Assert::IsTrue(TestSemanticBlockExternDeclarations());
		}

		TEST_METHOD(SemanticStorageClassSpecifiers)
		{
			Assert::IsTrue(TestSemanticStorageClassSpecifiers());
		}

		TEST_METHOD(SemanticDeclaratorCompositionAndConstants)
		{
			Assert::IsTrue(TestSemanticDeclaratorCompositionAndConstants());
		}

		TEST_METHOD(SemanticCastTargetTypes)
		{
			Assert::IsTrue(TestSemanticCastTargetTypes());
		}

		TEST_METHOD(SemanticSizeofRequiresCompleteObjectType)
		{
			Assert::IsTrue(TestSemanticSizeofRequiresCompleteObjectType());
		}

		TEST_METHOD(SemanticInvalidCastConstraints)
		{
			Assert::IsTrue(TestSemanticInvalidCastConstraints());
		}

		TEST_METHOD(SemanticUnaryOperators)
		{
			Assert::IsTrue(TestSemanticUnaryOperators());
		}

		TEST_METHOD(SemanticUnaryIntegerPromotions)
		{
			Assert::IsTrue(TestSemanticUnaryIntegerPromotions());
		}

		TEST_METHOD(SemanticInvalidUnaryOperands)
		{
			Assert::IsTrue(TestSemanticInvalidUnaryOperands());
		}

		TEST_METHOD(SemanticPointerIncrementConstraints)
		{
			Assert::IsTrue(TestSemanticPointerIncrementConstraints());
		}

		TEST_METHOD(SemanticSubscriptConstraints)
		{
			Assert::IsTrue(TestSemanticSubscriptConstraints());
		}

		TEST_METHOD(SemanticBinaryExpressionTypes)
		{
			Assert::IsTrue(TestSemanticBinaryExpressionTypes());
		}

		TEST_METHOD(SemanticInvalidBinaryOperands)
		{
			Assert::IsTrue(TestSemanticInvalidBinaryOperands());
		}

		TEST_METHOD(SemanticConditionalExpressionTypes)
		{
			Assert::IsTrue(TestSemanticConditionalExpressionTypes());
		}

		TEST_METHOD(SemanticShiftCountConstraints)
		{
			Assert::IsTrue(TestSemanticShiftCountConstraints());
		}

		TEST_METHOD(SemanticCaseLabelsRequireIntegerConstants)
		{
			Assert::IsTrue(TestSemanticCaseLabelsRequireIntegerConstants());
		}

		TEST_METHOD(SemanticEnumeratorRangeConstraints)
		{
			Assert::IsTrue(TestSemanticEnumeratorRangeConstraints());
		}

		TEST_METHOD(SemanticSwitchRequiresIntegerControl)
		{
			Assert::IsTrue(TestSemanticSwitchRequiresIntegerControl());
		}

		TEST_METHOD(SemanticControlFlowConditionsRequireScalar)
		{
			Assert::IsTrue(TestSemanticControlFlowConditionsRequireScalar());
		}

		TEST_METHOD(SemanticBreakContinueContext)
		{
			Assert::IsTrue(TestSemanticBreakContinueContext());
		}

		TEST_METHOD(SemanticGotoLabelResolution)
		{
			Assert::IsTrue(TestSemanticGotoLabelResolution());
		}

		TEST_METHOD(SemanticCaseLabelScopeAndUniqueness)
		{
			Assert::IsTrue(TestSemanticCaseLabelScopeAndUniqueness());
		}

		TEST_METHOD(SemanticPointerBinaryOperations)
		{
			Assert::IsTrue(TestSemanticPointerBinaryOperations());
		}

		TEST_METHOD(SemanticAssignmentLvalues)
		{
			Assert::IsTrue(TestSemanticAssignmentLvalues());
		}

		TEST_METHOD(SemanticInvalidAssignmentLvalues)
		{
			Assert::IsTrue(TestSemanticInvalidAssignmentLvalues());
		}

		TEST_METHOD(SemanticConstLvalues)
		{
			Assert::IsTrue(TestSemanticConstLvalues());
		}

		TEST_METHOD(SemanticAssignmentConversions)
		{
			Assert::IsTrue(TestSemanticAssignmentConversions());
		}

		TEST_METHOD(SemanticInitializerConversions)
		{
			Assert::IsTrue(TestSemanticInitializerConversions());
		}

		TEST_METHOD(SemanticDesignatedInitializers)
		{
			Assert::IsTrue(TestSemanticDesignatedInitializers());
		}

		TEST_METHOD(SemanticMixedAggregateInitializers)
		{
			Assert::IsTrue(TestSemanticMixedAggregateInitializers());
		}

		TEST_METHOD(SemanticNestedDesignatorCursor)
		{
			Assert::IsTrue(TestSemanticNestedDesignatorCursor());
		}

		TEST_METHOD(SemanticPositionalAggregateInitializers)
		{
			Assert::IsTrue(TestSemanticPositionalAggregateInitializers());
		}

		TEST_METHOD(SemanticNestedAggregateInitializers)
		{
			Assert::IsTrue(TestSemanticNestedAggregateInitializers());
		}

		TEST_METHOD(SemanticStringArrayInitializers)
		{
			Assert::IsTrue(TestSemanticStringArrayInitializers());
		}

		TEST_METHOD(SemanticEscapedStringArrayLengths)
		{
			Assert::IsTrue(TestSemanticEscapedStringArrayLengths());
		}

		TEST_METHOD(SemanticFileScopeStringArrayInference)
		{
			Assert::IsTrue(TestSemanticFileScopeStringArrayInference());
		}

		TEST_METHOD(SemanticArrayBoundsMustBePositive)
		{
			Assert::IsTrue(TestSemanticArrayBoundsMustBePositive());
		}

		TEST_METHOD(SemanticReturnAndCallConversions)
		{
			Assert::IsTrue(TestSemanticReturnAndCallConversions());
		}

		TEST_METHOD(SemanticCompoundAssignments)
		{
			Assert::IsTrue(TestSemanticCompoundAssignments());
		}

		TEST_METHOD(SemanticAggregateLayoutAndNameDiagnostics)
		{
			Assert::IsTrue(TestSemanticAggregateLayoutAndNameDiagnostics());
		}

		TEST_METHOD(SemanticBitFieldWidthConstraints)
		{
			Assert::IsTrue(TestSemanticBitFieldWidthConstraints());
		}

		TEST_METHOD(SemanticTargetBitFieldLayout16)
		{
			Assert::IsTrue(TestSemanticBitFieldLayoutForTarget(compiler::TargetArch::Masm16, 16, 2));
		}

		TEST_METHOD(SemanticTargetBitFieldLayout32)
		{
			Assert::IsTrue(TestSemanticBitFieldLayoutForTarget(compiler::TargetArch::Masm32, 24, 8));
		}

		TEST_METHOD(SemanticTargetBitFieldLayout64)
		{
			Assert::IsTrue(TestSemanticBitFieldLayoutForTarget(compiler::TargetArch::Masm64, 24, 8));
		}

		TEST_METHOD(SemanticFlexibleArrayMemberConstraints)
		{
			Assert::IsTrue(TestSemanticFlexibleArrayMemberConstraints());
		}

		TEST_METHOD(SemanticVoidObjectConstraints)
		{
			Assert::IsTrue(TestSemanticVoidObjectConstraints());
		}

		TEST_METHOD(SemanticIncompleteObjectConstraints)
		{
			Assert::IsTrue(TestSemanticIncompleteObjectConstraints());
		}

		TEST_METHOD(SemanticUndeclaredIdentifierDiagnostic)
		{
			Assert::IsTrue(TestSemanticUndeclaredIdentifierDiagnostic());
		}

		TEST_METHOD(TypedTacLowering)
		{
			Assert::IsTrue(TestTypedTacLowering());
		}

		TEST_METHOD(CompilerRequiresCompleteTac)
		{
			Assert::IsTrue(TestCompilerRequiresCompleteTac());
		}

		TEST_METHOD(MasmEmitterTargets)
		{
			Assert::IsTrue(TestMasmEmitterTargets());
		}

		TEST_METHOD(MasmReservedProcedureName)
		{
			Assert::IsTrue(TestMasmReservedProcedureName());
		}

		TEST_METHOD(MasmReservedExternalProcedureName)
		{
			Assert::IsTrue(TestMasmReservedExternalProcedureName());
		}

		TEST_METHOD(MasmGlobalAlignment)
		{
			Assert::IsTrue(TestMasmGlobalAlignment());
		}

		TEST_METHOD(MasmAggregateMemberCodegen)
		{
			Assert::IsTrue(TestMasmAggregateMemberCodegen());
		}

		TEST_METHOD(MasmLocalFrameAlignment)
		{
			Assert::IsTrue(TestMasmLocalFrameAlignment());
		}

		TEST_METHOD(MasmComparisonSignedness)
		{
			Assert::IsTrue(TestMasmComparisonSignedness());
		}

		TEST_METHOD(MasmCompoundAssignmentPromotion)
		{
			Assert::IsTrue(TestMasmCompoundAssignmentPromotion());
		}

		TEST_METHOD(MasmBooleanCastNormalization)
		{
			Assert::IsTrue(TestMasmBooleanCastNormalization());
		}

		TEST_METHOD(MasmVariadicStackArgumentExtension)
		{
			Assert::IsTrue(TestMasmVariadicStackArgumentExtension());
		}

		TEST_METHOD(MasmPointerDifferenceScaling)
		{
			Assert::IsTrue(TestMasmPointerDifferenceScaling());
		}

		TEST_METHOD(MasmReversedPointerAddition)
		{
			Assert::IsTrue(TestMasmReversedPointerAddition());
		}

		TEST_METHOD(MasmCalleeSavedScratchRegisters)
		{
			Assert::IsTrue(TestMasmCalleeSavedScratchRegisters());
		}

		TEST_METHOD(MasmWideScalarBoundaries)
		{
			std::string failure;
			const auto passed = TestMasmWideScalarBoundaries(failure);
			const std::wstring wideFailure(failure.begin(), failure.end());
			if (!passed) Logger::WriteMessage(wideFailure.c_str());
			Assert::IsTrue(passed, wideFailure.c_str());
		}

		TEST_METHOD(MasmFloatingPointSupportBoundaries)
		{
			std::string failure;
			const auto passed = TestMasmFloatingPointSupportBoundaries(failure);
			const std::wstring wideFailure(failure.begin(), failure.end());
			Assert::IsTrue(passed, wideFailure.c_str());
		}

		TEST_METHOD(MasmFunctionStringsAndCompoundLiterals)
		{
			Assert::IsTrue(TestMasmFunctionStringsAndCompoundLiterals());
		}

		TEST_METHOD(CompilerWritesMasmOutput)
		{
			Assert::IsTrue(TestCompilerWritesMasmOutput());
		}

		TEST_METHOD(CompilerFloatingLiterals)
		{
			Assert::IsTrue(TestCompilerFloatingLiterals());
		}
	};
}
