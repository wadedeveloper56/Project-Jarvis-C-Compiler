#pragma once

#include "Token.h"

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <variant>
#include <vector>

namespace compiler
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
	struct SemanticType;
	struct SemanticSymbol;

	struct Expression
	{
		ExpressionKind kind{ ExpressionKind::Identifier };
		SourceLocation location;
		TokenKind operation{ TokenKind::EndOfFile };
		std::string text;
		std::vector<ExpressionPtr> operands;
		std::unique_ptr<Initializer> initializer;
		std::shared_ptr<TypeName> typeName;
		std::shared_ptr<SemanticType> resolvedType;
		bool comparisonIsUnsigned{};
		std::shared_ptr<SemanticType> compoundOperationType;
		std::vector<std::shared_ptr<SemanticType>> callArgumentTypes;
		std::string resolvedSymbol;
		std::optional<std::int64_t> constantValue;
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
	struct Declarator;

	struct DeclarationSpecifiers
	{
		std::vector<TokenKind> tokens;
		std::string typedefName;
		std::vector<std::shared_ptr<AggregateSpecifier>> aggregates;
	};

	struct DeclaratorSuffix;

	struct ParameterDeclaration
	{
		DeclarationSpecifiers specifiers;
		std::string name;
		std::size_t pointerDepth{};
		std::size_t directPointerDepth{};
		std::vector<TokenKind> pointerQualifiers;
		std::vector<DeclaratorSuffix> suffixes;
		std::shared_ptr<Declarator> nested;
		std::shared_ptr<SemanticType> resolvedType;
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
		bool hasParameterTypeList{};
		bool variadic{};
	};

	struct Declarator
	{
		SourceLocation location;
		std::string name;
		std::size_t pointerDepth{};
		std::size_t directPointerDepth{};
		std::vector<TokenKind> pointerQualifiers;
		std::vector<DeclaratorSuffix> suffixes;
		std::shared_ptr<Declarator> nested;
		std::shared_ptr<SemanticType> resolvedType;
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
		std::optional<std::size_t> size;
		std::size_t alignment{};
		std::vector<std::size_t> memberOffsets;
		std::vector<std::size_t> memberBitOffsets;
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
