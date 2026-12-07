#pragma once

#include "Token.h"

#include <memory>
#include <string>
#include <variant>
#include <vector>

namespace jwcc2
{
	enum class ExpressionKind
	{
		Identifier,
		NumberLiteral,
		StringLiteral,
		CharacterLiteral,
		Unary,
		Binary,
		Conditional,
		Call,
		Subscript,
		Member,
		Postfix,
		Cast,
		CompoundLiteral,
		Sizeof
	};

	struct Expression;
	using ExpressionPtr = std::unique_ptr<Expression>;
	struct Initializer;
	struct TypeName;

	struct Expression
	{
		ExpressionKind kind{ ExpressionKind::Identifier };
		SourceLocation location;
		TokenKind operation{ TokenKind::EndOfFile };
		std::string text;
		std::vector<ExpressionPtr> operands;
		std::unique_ptr<Initializer> initializer;
		std::shared_ptr<TypeName> typeName;
	};

	enum class DesignatorKind
	{
		Member,
		Array
	};

	struct Designator
	{
		DesignatorKind kind{ DesignatorKind::Member };
		std::string member;
		ExpressionPtr index;
	};

	struct Initializer
	{
		SourceLocation location;
		ExpressionPtr expression;
		std::vector<Designator> designators;
		std::vector<Initializer> elements;
	};

	struct AggregateSpecifier;

	struct DeclarationSpecifiers
	{
		std::vector<TokenKind> tokens;
		std::vector<std::shared_ptr<AggregateSpecifier>> aggregates;
	};

	struct DeclaratorSuffix;

	struct ParameterDeclaration
	{
		DeclarationSpecifiers specifiers;
		std::string name;
		std::size_t pointerDepth{};
		std::vector<TokenKind> pointerQualifiers;
		std::vector<DeclaratorSuffix> suffixes;
	};

	struct DeclaratorSuffix
	{
		enum class Kind
		{
			Array,
			Function
		};

		Kind kind{ Kind::Array };
		ExpressionPtr arrayBound;
		std::vector<TokenKind> arrayQualifiers;
		std::vector<ParameterDeclaration> parameters;
		std::vector<std::string> oldStyleParameterNames;
		bool staticArray{};
		bool variableLengthUnspecified{};
		bool oldStyleIdentifierList{};
		bool variadic{};
	};

	struct Declarator
	{
		SourceLocation location;
		std::string name;
		std::size_t pointerDepth{};
		std::vector<TokenKind> pointerQualifiers;
		std::vector<DeclaratorSuffix> suffixes;
	};

	struct TypeName
	{
		DeclarationSpecifiers specifiers;
		Declarator abstractDeclarator;
		bool hasAbstractDeclarator{};
	};

	struct InitDeclarator
	{
		Declarator declarator;
		std::unique_ptr<Initializer> initializer;
		ExpressionPtr bitFieldWidth;
	};

	struct Declaration
	{
		SourceLocation location;
		DeclarationSpecifiers specifiers;
		std::vector<InitDeclarator> declarators;
		bool isTypedef{};
	};

	enum class AggregateKind
	{
		Struct,
		Union,
		Enum
	};

	struct Enumerator
	{
		SourceLocation location;
		std::string name;
		ExpressionPtr value;
	};

	struct AggregateSpecifier
	{
		AggregateKind kind{ AggregateKind::Struct };
		SourceLocation location;
		std::string tag;
		bool isDefinition{};
		std::vector<Declaration> members;
		std::vector<Enumerator> enumerators;
	};

	enum class StatementKind
	{
		Compound,
		Declaration,
		Expression,
		If,
		Switch,
		While,
		DoWhile,
		For,
		Return,
		Break,
		Continue,
		Goto,
		Label,
		Case,
		Default
	};

	struct Statement;
	using StatementPtr = std::unique_ptr<Statement>;

	struct Statement
	{
		StatementKind kind{ StatementKind::Expression };
		SourceLocation location;
		std::string label;
		ExpressionPtr expression;
		ExpressionPtr secondExpression;
		ExpressionPtr thirdExpression;
		std::vector<Declaration> declarations;
		std::vector<StatementPtr> statements;
	};

	struct FunctionDefinition
	{
		SourceLocation location;
		DeclarationSpecifiers specifiers;
		Declarator declarator;
		std::vector<Declaration> parameterDeclarations;
		StatementPtr body;
	};

	using ExternalDeclaration = std::variant<Declaration, FunctionDefinition>;

	struct TranslationUnit
	{
		std::vector<ExternalDeclaration> declarations;
	};
}
