#pragma once

#include "Ast.h"
#include "Semantic.h"

#include <string>
#include <utility>
#include <vector>

namespace jwcc2
{
	enum class TacOpcode
	{
		Constant,
		Address,
		Load,
		Store,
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
	};

	struct TacFunction
	{
		std::string name;
		SemanticType type;
		std::vector<std::pair<std::string, SemanticType>> parameters;
		std::vector<TacInstruction> instructions;
		bool complete{ true };
	};

	struct TacModule
	{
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
