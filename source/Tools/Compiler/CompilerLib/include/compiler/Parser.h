#pragma once

#include "Ast.h"
#include "DiagnosticEngine.h"

#include <span>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace compiler
{
	class Parser
	{
	public:
		Parser(std::span<const Token> tokens, DiagnosticEngine& diagnostics);

		[[nodiscard]] TranslationUnit parseTranslationUnit();

	private:
		[[nodiscard]] const Token& current() const noexcept;
		[[nodiscard]] const Token& peek(std::size_t lookahead) const noexcept;
		[[nodiscard]] bool at(TokenKind kind) const noexcept;
		[[nodiscard]] Token consume() noexcept;
		[[nodiscard]] bool match(TokenKind kind) noexcept;
		[[nodiscard]] bool expect(TokenKind kind, std::string_view expected);
		[[nodiscard]] bool isDeclarationStart() const;
		[[nodiscard]] bool isTypeNameStart(std::size_t lookahead = 0) const;
		[[nodiscard]] bool isOldStyleIdentifierList() const;
		[[nodiscard]] bool parseDeclarationSpecifiers(DeclarationSpecifiers& specifiers, bool& isTypedef);
		[[nodiscard]] std::shared_ptr<AggregateSpecifier> parseAggregateSpecifier(TokenKind kind);
		[[nodiscard]] bool parseDeclarator(Declarator& declarator, bool allowAbstract = false,
			bool allowOldStyleIdentifierList = true);
		[[nodiscard]] bool parseParameter(ParameterDeclaration& parameter);
		[[nodiscard]] Declaration parseDeclaration(bool consumeSemicolon = true, bool allowBitField = false,
			bool registerNames = true);
		[[nodiscard]] std::unique_ptr<Initializer> parseInitializer();
		[[nodiscard]] StatementPtr parseStatement();
		[[nodiscard]] StatementPtr parseCompoundStatement(bool createScope = true);
		[[nodiscard]] ExpressionPtr parseExpression(int minimumPrecedence = 1);
		[[nodiscard]] ExpressionPtr parseUnaryExpression();
		[[nodiscard]] ExpressionPtr parsePostfixExpression(ExpressionPtr expression = nullptr);
		[[nodiscard]] ExpressionPtr parsePrimaryExpression();
		[[nodiscard]] std::shared_ptr<TypeName> parseTypeName();
		void synchronizeAggregate();
		void synchronizeEnumerator();
		void synchronizeExternal();
		void synchronizeStatement();
		[[nodiscard]] int precedence(TokenKind kind) const noexcept;
		[[nodiscard]] bool isRightAssociative(TokenKind kind) const noexcept;
		[[nodiscard]] bool isTypedefName(std::string_view name) const;
		void declareName(std::string name, bool isTypedef);
		void reportExpected(std::string_view expected);

		std::span<const Token> tokens_;
		DiagnosticEngine& diagnostics_;
		std::vector<std::unordered_map<std::string, bool>> nameScopes_;
		std::size_t index_{};
	};
}
