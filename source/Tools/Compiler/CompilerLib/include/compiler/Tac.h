#pragma once

#include "Ast.h"
#include "Semantic.h"

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace compiler
{
	enum class TacOpcode
	{
		Constant,
		Address,
		Load,
		Store,
		ZeroInitialize,
		Unary,
		Binary,
		Call,
		Label,
		Jump,
		Branch,
		Return
	};

	struct TacInstruction
	{
		TacOpcode opcode{ TacOpcode::Constant };
		std::string result;
		std::string firstOperand;
		std::string secondOperand;
		std::string operation;
		SemanticType type;
		SourceLocation location;
		struct MemberAccess
		{
			std::size_t byteOffset{};
			std::size_t bitOffset{};
			std::size_t bitWidth{};
			std::size_t storageSize{};
			bool isBitField{};
		};
		std::optional<MemberAccess> memberAccess;
		bool comparisonIsUnsigned{};
		std::size_t pointerDifferenceStride{};
		bool pointerAdditionOffsetIsFirst{};
	};

	struct TacFunction
	{
		struct StringLiteral
		{
			std::string name;
			std::vector<std::uint8_t> bytes;
		};

		std::string name;
		SemanticType type;
		bool hasInternalLinkage{};
		std::vector<std::pair<std::string, SemanticType>> parameters;
		std::vector<StringLiteral> stringLiterals;
		std::vector<TacInstruction> instructions;
		bool complete{ true };
	};

	struct TacGlobal
	{
		std::string name;
		SemanticType type;
		std::optional<std::int64_t> initializerValue;
		std::string initializerFloatingValue;
		std::vector<std::int64_t> initializerElements;
		std::vector<std::int64_t> initializerBytes;
		std::vector<std::uint8_t> initializerData;
		bool isZeroInitialized{};
		bool isExternalDeclaration{};
		bool hasInternalLinkage{};
	};

	struct TacModule
	{
		std::vector<TacGlobal> globals;
		std::vector<TacFunction> functions;
		bool complete{ true };
	};

	class TacLowerer
	{
	public:
		[[nodiscard]] TacModule lower(const TranslationUnit& unit);

	private:
		[[nodiscard]] std::string lowerExpression(const Expression& expression, TacFunction& function);
		void lowerStatement(const Statement& statement, TacFunction& function);
		[[nodiscard]] std::string lowerAddress(const Expression& expression, TacFunction& function);
		void lowerDeclarations(const std::vector<Declaration>& declarations, TacFunction& function);
		void lowerGlobalDeclaration(const Declaration& declaration, TacModule& module);
		void lowerInitializer(const Initializer& initializer, const std::string& address,
			const SemanticType& type, TacFunction& function);
		[[nodiscard]] std::string newTemporary();
		[[nodiscard]] std::string newLabel();
		void emit(TacFunction& function, TacOpcode opcode, std::string result, std::string first,
			std::string second, std::string operation, const SemanticType& type, SourceLocation location);

		std::size_t nextTemporary_{};
		std::size_t nextLabel_{};
		std::vector<std::string> breakTargets_;
		std::vector<std::string> continueTargets_;
		std::vector<std::vector<std::pair<const Statement*, std::string>>> switchLabels_;
	};
}
