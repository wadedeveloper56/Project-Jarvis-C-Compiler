#include "compiler/Parser.h"

#include <utility>

namespace compiler
{
	namespace
	{
		[[nodiscard]] bool isStorageClass(TokenKind kind) noexcept
		{
			return kind == TokenKind::KwAuto || kind == TokenKind::KwExtern || kind == TokenKind::KwRegister ||
				kind == TokenKind::KwStatic || kind == TokenKind::KwTypedef;
		}

		[[nodiscard]] bool isTypeSpecifier(TokenKind kind) noexcept
		{
			return kind == TokenKind::KwChar || kind == TokenKind::KwDouble || kind == TokenKind::KwFloat ||
				kind == TokenKind::KwInt || kind == TokenKind::KwLong || kind == TokenKind::KwShort ||
				kind == TokenKind::KwSigned || kind == TokenKind::KwUnsigned || kind == TokenKind::KwVoid ||
				kind == TokenKind::KwBool || kind == TokenKind::KwComplex || kind == TokenKind::KwImaginary ||
				kind == TokenKind::KwStruct || kind == TokenKind::KwUnion || kind == TokenKind::KwEnum;
		}

		[[nodiscard]] bool isTypeQualifier(TokenKind kind) noexcept
		{
			return kind == TokenKind::KwConst || kind == TokenKind::KwRestrict || kind == TokenKind::KwVolatile;
		}

		[[nodiscard]] bool isFunctionSpecifier(TokenKind kind) noexcept
		{
			return kind == TokenKind::KwInline;
		}

		[[nodiscard]] bool isAssignmentOperator(TokenKind kind) noexcept
		{
			return kind == TokenKind::Assign || kind == TokenKind::MultiplyAssign ||
				kind == TokenKind::DivideAssign || kind == TokenKind::ModuloAssign ||
				kind == TokenKind::AddAssign || kind == TokenKind::SubtractAssign ||
				kind == TokenKind::ShiftLeftAssign || kind == TokenKind::ShiftRightAssign ||
				kind == TokenKind::AndAssign || kind == TokenKind::XorAssign || kind == TokenKind::OrAssign;
		}
	}

	bool Parser::isTypedefName(std::string_view name) const
	{
		for (auto scope = nameScopes_.rbegin(); scope != nameScopes_.rend(); ++scope)
		{
			const auto binding = scope->find(std::string(name));
			if (binding != scope->end())
			{
				return binding->second;
			}
		}
		return false;
	}

	void Parser::declareName(std::string name, bool isTypedef)
	{
		if (nameScopes_.empty())
		{
			nameScopes_.emplace_back();
		}
		nameScopes_.back().insert_or_assign(std::move(name), isTypedef);
	}

	Parser::Parser(std::span<const Token> tokens, DiagnosticEngine& diagnostics)
		: tokens_(tokens), diagnostics_(diagnostics)
	{
		nameScopes_.emplace_back();
	}

	TranslationUnit Parser::parseTranslationUnit()
	{
		TranslationUnit unit;
		while (!at(TokenKind::EndOfFile) && !diagnostics_.shouldHalt())
		{
			const auto start = index_;
			DeclarationSpecifiers specifiers;
			bool isTypedef = false;
			if (!parseDeclarationSpecifiers(specifiers, isTypedef))
			{
				reportExpected("external declaration");
				synchronizeExternal();
				continue;
			}

			if (match(TokenKind::Semicolon))
			{
				unit.declarations.emplace_back(Declaration{ tokens_[start].location, std::move(specifiers), {}, isTypedef });
				continue;
			}

			Declarator first;
			if (!parseDeclarator(first))
			{
				reportExpected("declarator");
				synchronizeExternal();
				continue;
			}

			const bool isFunction = !first.suffixes.empty() &&
				first.suffixes.front().kind == DeclaratorSuffix::Kind::Function;
			const bool oldStyleDefinition = isFunction && first.suffixes.front().oldStyleIdentifierList &&
				(isDeclarationStart() || at(TokenKind::LBrace));
			if (isFunction && (at(TokenKind::LBrace) || oldStyleDefinition))
			{
				FunctionDefinition definition;
				definition.location = first.location;
				definition.specifiers = std::move(specifiers);
				definition.declarator = std::move(first);
				if (!definition.declarator.name.empty())
				{
					declareName(definition.declarator.name, false);
				}
				nameScopes_.emplace_back();
				for (const auto& parameter : definition.declarator.suffixes.front().parameters)
				{
					if (!parameter.name.empty())
					{
						declareName(parameter.name, false);
					}
				}
				for (const auto& parameterName : definition.declarator.suffixes.front().oldStyleParameterNames)
				{
					declareName(parameterName, false);
				}
				if (oldStyleDefinition)
				{
					while (isDeclarationStart() && !at(TokenKind::LBrace) && !diagnostics_.shouldHalt())
					{
						const auto declarationStart = index_;
						definition.parameterDeclarations.push_back(parseDeclaration(true, false, true));
						if (index_ == declarationStart)
						{
							synchronizeExternal();
							if (index_ == declarationStart && !at(TokenKind::LBrace) && !at(TokenKind::EndOfFile))
							{
								static_cast<void>(consume());
							}
						}
					}
				}
				definition.body = parseCompoundStatement(false);
				nameScopes_.pop_back();
				unit.declarations.emplace_back(std::move(definition));
				continue;
			}

			Declaration declaration;
			declaration.location = first.location;
			declaration.specifiers = std::move(specifiers);
			declaration.isTypedef = isTypedef;
			for (;;)
			{
				InitDeclarator item;
				if (declaration.declarators.empty())
				{
					item.declarator = std::move(first);
				}
				else if (!parseDeclarator(item.declarator))
				{
					reportExpected("declarator");
					break;
				}
				if (!item.declarator.name.empty())
				{
					declareName(item.declarator.name, declaration.isTypedef);
				}
				if (match(TokenKind::Assign))
				{
					item.initializer = parseInitializer();
				}
				declaration.declarators.push_back(std::move(item));
				if (!match(TokenKind::Comma))
				{
					break;
				}
			}
			static_cast<void>(expect(TokenKind::Semicolon, "';'"));
			unit.declarations.emplace_back(std::move(declaration));
			if (index_ == start)
			{
				static_cast<void>(consume());
			}
		}
		return unit;
	}

	const Token& Parser::current() const noexcept
	{
		static const Token endToken{};
		return index_ < tokens_.size() ? tokens_[index_] : endToken;
	}

	const Token& Parser::peek(std::size_t lookahead) const noexcept
	{
		static const Token endToken{};
		const auto target = index_ + lookahead;
		return target < tokens_.size() ? tokens_[target] : endToken;
	}

	bool Parser::at(TokenKind kind) const noexcept
	{
		return current().kind == kind;
	}

	Token Parser::consume() noexcept
	{
		const auto token = current();
		if (!at(TokenKind::EndOfFile) && index_ < tokens_.size())
		{
			++index_;
		}
		return token;
	}

	bool Parser::match(TokenKind kind) noexcept
	{
		if (!at(kind))
		{
			return false;
		}
		static_cast<void>(consume());
		return true;
	}

	bool Parser::expect(TokenKind kind, std::string_view expected)
	{
		if (match(kind))
		{
			return true;
		}
		reportExpected(expected);
		return false;
	}

	bool Parser::isDeclarationStart() const
	{
		return isStorageClass(current().kind) || isTypeSpecifier(current().kind) ||
			isFunctionSpecifier(current().kind) ||
			isTypeQualifier(current().kind) || (at(TokenKind::Identifier) && isTypedefName(current().text));
	}

	bool Parser::isTypeNameStart(std::size_t lookahead) const
	{
		const auto& token = peek(lookahead);
		return isTypeSpecifier(token.kind) || isTypeQualifier(token.kind) ||
			(token.kind == TokenKind::Identifier && isTypedefName(token.text));
	}

	bool Parser::isOldStyleIdentifierList() const
	{
		std::size_t lookahead = 0;
		for (;;)
		{
			const auto& token = peek(lookahead);
			if (token.kind != TokenKind::Identifier || isTypedefName(token.text))
			{
				return false;
			}
			++lookahead;
			if (peek(lookahead).kind != TokenKind::Comma)
			{
				return peek(lookahead).kind == TokenKind::RParen;
			}
			++lookahead;
		}
	}

	bool Parser::parseDeclarationSpecifiers(DeclarationSpecifiers& specifiers, bool& isTypedef)
	{
		bool foundType = false;
		for (;;)
		{
			const auto kind = current().kind;
			if (isStorageClass(kind))
			{
				isTypedef = isTypedef || kind == TokenKind::KwTypedef;
				specifiers.tokens.push_back(kind);
				static_cast<void>(consume());
			}
			else if (isFunctionSpecifier(kind))
			{
				specifiers.tokens.push_back(kind);
				static_cast<void>(consume());
			}
			else if (kind == TokenKind::KwStruct || kind == TokenKind::KwUnion || kind == TokenKind::KwEnum)
			{
				specifiers.tokens.push_back(kind);
				specifiers.aggregates.push_back(parseAggregateSpecifier(kind));
				foundType = true;
			}
			else if (isTypeSpecifier(kind) || isTypeQualifier(kind))
			{
				specifiers.tokens.push_back(kind);
				static_cast<void>(consume());
				foundType = foundType || isTypeSpecifier(kind);
			}
			else if (!foundType && at(TokenKind::Identifier) && isTypedefName(current().text))
			{
				specifiers.typedefName = std::string(current().text);
				specifiers.tokens.push_back(consume().kind);
				foundType = true;
			}
			else
			{
				break;
			}
		}
		return foundType;
	}

	std::shared_ptr<AggregateSpecifier> Parser::parseAggregateSpecifier(TokenKind kind)
	{
		auto aggregate = std::make_shared<AggregateSpecifier>();
		aggregate->location = current().location;
		aggregate->kind = kind == TokenKind::KwStruct ? AggregateKind::Struct :
			kind == TokenKind::KwUnion ? AggregateKind::Union : AggregateKind::Enum;
		static_cast<void>(consume());
		if (at(TokenKind::Identifier))
		{
			aggregate->tag = std::string(consume().text);
		}
		if (!match(TokenKind::LBrace))
		{
			return aggregate;
		}
		aggregate->isDefinition = true;

		if (aggregate->kind == AggregateKind::Enum)
		{
			while (!at(TokenKind::RBrace) && !at(TokenKind::EndOfFile) && !diagnostics_.shouldHalt())
			{
				if (!at(TokenKind::Identifier))
				{
					reportExpected("enumerator name");
					synchronizeEnumerator();
					continue;
				}

				Enumerator enumerator;
				enumerator.location = current().location;
				enumerator.name = std::string(consume().text);
				declareName(enumerator.name, false);
				if (match(TokenKind::Assign))
				{
					enumerator.value = parseExpression(2);
				}
				aggregate->enumerators.push_back(std::move(enumerator));
				if (match(TokenKind::Comma))
				{
					continue;
				}
				if (!at(TokenKind::RBrace))
				{
					reportExpected("',' or '}'");
					synchronizeEnumerator();
				}
			}
		}
		else
		{
			while (!at(TokenKind::RBrace) && !at(TokenKind::EndOfFile) && !diagnostics_.shouldHalt())
			{
				const auto start = index_;
				if (isDeclarationStart() || at(TokenKind::Colon))
				{
					aggregate->members.push_back(parseDeclaration(true, true, false));
				}
				else
				{
					reportExpected("member declaration");
					synchronizeAggregate();
				}
				if (index_ == start)
				{
					synchronizeAggregate();
					if (index_ == start && !at(TokenKind::RBrace) && !at(TokenKind::EndOfFile))
					{
						static_cast<void>(consume());
					}
				}
			}
		}
		static_cast<void>(expect(TokenKind::RBrace, "'}'"));
		return aggregate;
	}

	bool Parser::parseDeclarator(Declarator& declarator, bool allowAbstract, bool allowOldStyleIdentifierList)
	{
		declarator.location = current().location;
		while (match(TokenKind::Star))
		{
			++declarator.directPointerDepth;
			++declarator.pointerDepth;
			while (isTypeQualifier(current().kind))
			{
				declarator.pointerQualifiers.push_back(consume().kind);
			}
		}

		if (at(TokenKind::Identifier))
		{
			declarator.name = std::string(consume().text);
		}
		else if (at(TokenKind::LParen) && (!allowAbstract || peek(1).kind == TokenKind::Star ||
			peek(1).kind == TokenKind::LParen || (peek(1).kind == TokenKind::Identifier &&
				!isTypedefName(peek(1).text))))
		{
			static_cast<void>(consume());
			Declarator nested;
			if (!parseDeclarator(nested, allowAbstract, allowOldStyleIdentifierList))
			{
				return false;
			}
			if (!expect(TokenKind::RParen, "')'"))
			{
				return false;
			}
			declarator.name = std::move(nested.name);
			declarator.pointerDepth += nested.pointerDepth;
			declarator.pointerQualifiers.insert(declarator.pointerQualifiers.end(),
				nested.pointerQualifiers.begin(), nested.pointerQualifiers.end());
			declarator.suffixes = std::move(nested.suffixes);
			declarator.nested = std::make_shared<Declarator>(std::move(nested));
		}
		else if (!allowAbstract)
		{
			return false;
		}

		for (;;)
		{
			if (match(TokenKind::LBracket))
			{
				DeclaratorSuffix suffix;
				suffix.kind = DeclaratorSuffix::Kind::Array;
				suffix.staticArray = match(TokenKind::KwStatic);
				while (isTypeQualifier(current().kind))
				{
					suffix.arrayQualifiers.push_back(consume().kind);
				}
				if (!suffix.staticArray)
				{
					suffix.staticArray = match(TokenKind::KwStatic);
					while (isTypeQualifier(current().kind))
					{
						suffix.arrayQualifiers.push_back(consume().kind);
					}
				}
				if (match(TokenKind::Star))
				{
					suffix.variableLengthUnspecified = true;
				}
				else if (!at(TokenKind::RBracket))
				{
					suffix.arrayBound = parseExpression(2);
				}
				static_cast<void>(expect(TokenKind::RBracket, "']'"));
				declarator.suffixes.push_back(std::move(suffix));
			}
			else if (match(TokenKind::LParen))
			{
				DeclaratorSuffix suffix;
				suffix.kind = DeclaratorSuffix::Kind::Function;
				suffix.hasParameterTypeList = !at(TokenKind::RParen);
				if (allowOldStyleIdentifierList && isOldStyleIdentifierList())
				{
					suffix.oldStyleIdentifierList = true;
					for (;;)
					{
						suffix.oldStyleParameterNames.emplace_back(consume().text);
						if (!match(TokenKind::Comma))
						{
							break;
						}
					}
				}
				else if (at(TokenKind::KwVoid) && peek(1).kind == TokenKind::RParen)
				{
					static_cast<void>(consume());
				}
				else if (!at(TokenKind::RParen))
				{
					for (;;)
					{
						if (match(TokenKind::Ellipsis))
						{
							suffix.variadic = true;
							break;
						}
						ParameterDeclaration parameter;
						if (!parseParameter(parameter))
						{
							reportExpected("parameter declaration");
							break;
						}
						suffix.parameters.push_back(std::move(parameter));
						if (!match(TokenKind::Comma))
						{
							break;
						}
					}
				}
				static_cast<void>(expect(TokenKind::RParen, "')'"));
				declarator.suffixes.push_back(std::move(suffix));
			}
			else
			{
				break;
			}
		}
		return true;
	}

	bool Parser::parseParameter(ParameterDeclaration& parameter)
	{
		bool isTypedef = false;
		if (!parseDeclarationSpecifiers(parameter.specifiers, isTypedef))
		{
			return false;
		}
		Declarator declarator;
		if (!parseDeclarator(declarator, true, false))
		{
			return false;
		}
		parameter.name = std::move(declarator.name);
		parameter.pointerDepth = declarator.pointerDepth;
		parameter.directPointerDepth = declarator.directPointerDepth;
		parameter.pointerQualifiers = std::move(declarator.pointerQualifiers);
		parameter.suffixes = std::move(declarator.suffixes);
		parameter.nested = std::move(declarator.nested);
		return true;
	}

	Declaration Parser::parseDeclaration(bool consumeSemicolon, bool allowBitField, bool registerNames)
	{
		Declaration declaration;
		declaration.location = current().location;
		bool isTypedef = false;
		if (!parseDeclarationSpecifiers(declaration.specifiers, isTypedef))
		{
			reportExpected("declaration specifiers");
			return declaration;
		}
		declaration.isTypedef = isTypedef;
		if (consumeSemicolon && match(TokenKind::Semicolon))
		{
			return declaration;
		}
		for (;;)
		{
			InitDeclarator item;
			if (allowBitField && at(TokenKind::Colon))
			{
				static_cast<void>(consume());
				item.bitFieldWidth = parseExpression(2);
			}
			else if (!parseDeclarator(item.declarator))
			{
				reportExpected("declarator");
				break;
			}
			else if (allowBitField && match(TokenKind::Colon))
			{
				item.bitFieldWidth = parseExpression(2);
			}
			if (match(TokenKind::Assign))
			{
				item.initializer = parseInitializer();
			}
			if (registerNames && !item.declarator.name.empty())
			{
				declareName(item.declarator.name, declaration.isTypedef);
			}
			declaration.declarators.push_back(std::move(item));
			if (!match(TokenKind::Comma))
			{
				break;
			}
		}
		if (consumeSemicolon)
		{
			static_cast<void>(expect(TokenKind::Semicolon, "';'"));
		}
		return declaration;
	}

	std::unique_ptr<Initializer> Parser::parseInitializer()
	{
		auto initializer = std::make_unique<Initializer>();
		initializer->location = current().location;
		if (match(TokenKind::LBrace))
		{
			while (!at(TokenKind::RBrace) && !at(TokenKind::EndOfFile) && !diagnostics_.shouldHalt())
			{
				std::vector<Designator> designators;
				while (at(TokenKind::Dot) || at(TokenKind::LBracket))
				{
					if (match(TokenKind::Dot))
					{
						if (at(TokenKind::Identifier))
						{
							Designator designator;
							designator.kind = DesignatorKind::Member;
							designator.member = std::string(consume().text);
							designators.push_back(std::move(designator));
						}
						else
						{
							reportExpected("member designator");
						break;
						}
					}
					else
					{
						static_cast<void>(consume());
						Designator designator;
						designator.kind = DesignatorKind::Array;
						designator.index = parseExpression(2);
						designators.push_back(std::move(designator));
						static_cast<void>(expect(TokenKind::RBracket, "']'"));
					}
				}
				if (!designators.empty())
				{
					static_cast<void>(expect(TokenKind::Assign, "'='"));
				}
				auto element = parseInitializer();
				if (element != nullptr)
				{
					element->designators = std::move(designators);
					initializer->elements.push_back(std::move(*element));
				}
				if (!match(TokenKind::Comma))
				{
					break;
				}
				if (at(TokenKind::RBrace))
				{
					break;
				}
			}
			static_cast<void>(expect(TokenKind::RBrace, "'}'"));
		}
		else
		{
			initializer->expression = parseExpression(2);
		}
		return initializer;
	}

	StatementPtr Parser::parseStatement()
	{
		const auto location = current().location;
		if (at(TokenKind::LBrace))
		{
			return parseCompoundStatement();
		}
		if (at(TokenKind::Identifier) && peek(1).kind == TokenKind::Colon)
		{
			auto statement = std::make_unique<Statement>();
			statement->kind = StatementKind::Label;
			statement->location = location;
			statement->label = std::string(consume().text);
			static_cast<void>(consume());
			statement->statements.push_back(parseStatement());
			return statement;
		}

		auto statement = std::make_unique<Statement>();
		statement->location = location;
		if (match(TokenKind::KwIf) || match(TokenKind::KwSwitch))
		{
			statement->kind = tokens_[index_ - 1].kind == TokenKind::KwIf ? StatementKind::If : StatementKind::Switch;
			static_cast<void>(expect(TokenKind::LParen, "'('"));
			statement->expression = parseExpression();
			static_cast<void>(expect(TokenKind::RParen, "')'"));
			statement->statements.push_back(parseStatement());
			if (statement->kind == StatementKind::If && match(TokenKind::KwElse))
			{
				statement->statements.push_back(parseStatement());
			}
			return statement;
		}
		if (match(TokenKind::KwWhile))
		{
			statement->kind = StatementKind::While;
			static_cast<void>(expect(TokenKind::LParen, "'('"));
			statement->expression = parseExpression();
			static_cast<void>(expect(TokenKind::RParen, "')'"));
			statement->statements.push_back(parseStatement());
			return statement;
		}
		if (match(TokenKind::KwDo))
		{
			statement->kind = StatementKind::DoWhile;
			statement->statements.push_back(parseStatement());
			static_cast<void>(expect(TokenKind::KwWhile, "'while'"));
			static_cast<void>(expect(TokenKind::LParen, "'('"));
			statement->expression = parseExpression();
			static_cast<void>(expect(TokenKind::RParen, "')'"));
			static_cast<void>(expect(TokenKind::Semicolon, "';'"));
			return statement;
		}
		if (match(TokenKind::KwFor))
		{
			statement->kind = StatementKind::For;
			nameScopes_.emplace_back();
			static_cast<void>(expect(TokenKind::LParen, "'('"));
			if (isDeclarationStart())
			{
				statement->declarations.push_back(parseDeclaration(true, false, true));
			}
			else
			{
				if (!at(TokenKind::Semicolon))
				{
					auto initializer = parseExpression();
					statement->expression = std::move(initializer);
				}
				static_cast<void>(expect(TokenKind::Semicolon, "';'"));
			}
			ExpressionPtr condition;
			if (!at(TokenKind::Semicolon))
			{
				condition = parseExpression();
			}
			statement->secondExpression = std::move(condition);
			static_cast<void>(expect(TokenKind::Semicolon, "';'"));
			ExpressionPtr increment;
			if (!at(TokenKind::RParen))
			{
				increment = parseExpression();
			}
			statement->thirdExpression = std::move(increment);
			static_cast<void>(expect(TokenKind::RParen, "')'"));
			auto body = parseStatement();
			statement->statements.push_back(std::move(body));
			nameScopes_.pop_back();
			return statement;
		}
		if (match(TokenKind::KwReturn))
		{
			statement->kind = StatementKind::Return;
			if (!at(TokenKind::Semicolon))
			{
				statement->expression = parseExpression();
			}
			static_cast<void>(expect(TokenKind::Semicolon, "';'"));
			return statement;
		}
		if (match(TokenKind::KwBreak) || match(TokenKind::KwContinue))
		{
			statement->kind = tokens_[index_ - 1].kind == TokenKind::KwBreak ? StatementKind::Break : StatementKind::Continue;
			static_cast<void>(expect(TokenKind::Semicolon, "';'"));
			return statement;
		}
		if (match(TokenKind::KwGoto))
		{
			statement->kind = StatementKind::Goto;
			if (at(TokenKind::Identifier))
			{
				statement->label = std::string(consume().text);
			}
			else
			{
				reportExpected("label name");
			}
			static_cast<void>(expect(TokenKind::Semicolon, "';'"));
			return statement;
		}
		if (match(TokenKind::KwCase))
		{
			statement->kind = StatementKind::Case;
			statement->expression = parseExpression(2);
			static_cast<void>(expect(TokenKind::Colon, "':'"));
			statement->statements.push_back(parseStatement());
			return statement;
		}
		if (match(TokenKind::KwDefault))
		{
			statement->kind = StatementKind::Default;
			static_cast<void>(expect(TokenKind::Colon, "':'"));
			statement->statements.push_back(parseStatement());
			return statement;
		}
		if (match(TokenKind::Semicolon))
		{
			return statement;
		}
		if (isDeclarationStart())
		{
			statement->kind = StatementKind::Declaration;
			statement->declarations.push_back(parseDeclaration(true, false, true));
			return statement;
		}
		statement->kind = StatementKind::Expression;
		statement->expression = parseExpression();
		static_cast<void>(expect(TokenKind::Semicolon, "';'"));
		return statement;
	}

	StatementPtr Parser::parseCompoundStatement(bool createScope)
	{
		auto statement = std::make_unique<Statement>();
		statement->kind = StatementKind::Compound;
		statement->location = current().location;
		if (createScope)
		{
			nameScopes_.emplace_back();
		}
		static_cast<void>(expect(TokenKind::LBrace, "'{'"));
		while (!at(TokenKind::RBrace) && !at(TokenKind::EndOfFile) && !diagnostics_.shouldHalt())
		{
			const auto start = index_;
			statement->statements.push_back(parseStatement());
			if (index_ == start)
			{
				reportExpected("statement");
				synchronizeStatement();
			}
		}
		static_cast<void>(expect(TokenKind::RBrace, "'}'"));
		if (createScope)
		{
			nameScopes_.pop_back();
		}
		return statement;
	}

	ExpressionPtr Parser::parseExpression(int minimumPrecedence)
	{
		auto left = parseUnaryExpression();
		while (left != nullptr)
		{
			if (at(TokenKind::Question) && precedence(TokenKind::Question) >= minimumPrecedence)
			{
				auto expression = std::make_unique<Expression>();
				expression->kind = ExpressionKind::Conditional;
				expression->location = left->location;
				expression->operation = consume().kind;
				expression->operands.push_back(std::move(left));
				expression->operands.push_back(parseExpression());
				static_cast<void>(expect(TokenKind::Colon, "':'"));
				expression->operands.push_back(parseExpression(precedence(TokenKind::Question)));
				left = std::move(expression);
				continue;
			}
			const auto operation = current().kind;
			const auto currentPrecedence = precedence(operation);
			if (currentPrecedence < minimumPrecedence)
			{
				break;
			}
			static_cast<void>(consume());
			auto right = parseExpression(currentPrecedence + (isRightAssociative(operation) ? 0 : 1));
			auto expression = std::make_unique<Expression>();
			expression->kind = ExpressionKind::Binary;
			expression->location = left->location;
			expression->operation = operation;
			expression->operands.push_back(std::move(left));
			expression->operands.push_back(std::move(right));
			left = std::move(expression);
		}
		return left;
	}

	ExpressionPtr Parser::parseUnaryExpression()
	{
		const auto location = current().location;
		if (at(TokenKind::LParen) && isTypeNameStart(1))
		{
			const auto savedIndex = index_;
			static_cast<void>(consume());
			auto typeName = parseTypeName();
			if (typeName != nullptr && match(TokenKind::RParen))
			{
				auto expression = std::make_unique<Expression>();
				expression->location = location;
				expression->typeName = std::move(typeName);
				for (auto typeToken = savedIndex + 1; typeToken + 1 < index_; ++typeToken)
				{
					if (!expression->text.empty())
					{
						expression->text.push_back(' ');
					}
					expression->text.append(tokens_[typeToken].text);
				}
				if (at(TokenKind::LBrace))
				{
					expression->kind = ExpressionKind::CompoundLiteral;
					expression->initializer = parseInitializer();
					return parsePostfixExpression(std::move(expression));
				}
				expression->kind = ExpressionKind::Cast;
				expression->operands.push_back(parseUnaryExpression());
				return expression;
			}
			index_ = savedIndex;
		}
		const auto operation = current().kind;
		if (operation == TokenKind::Plus || operation == TokenKind::Minus || operation == TokenKind::Bang ||
			operation == TokenKind::Tilde || operation == TokenKind::Star || operation == TokenKind::Ampersand ||
			operation == TokenKind::Increment || operation == TokenKind::Decrement)
		{
			static_cast<void>(consume());
			auto expression = std::make_unique<Expression>();
			expression->kind = ExpressionKind::Unary;
			expression->location = location;
			expression->operation = operation;
			expression->operands.push_back(parseUnaryExpression());
			return expression;
		}
		if (match(TokenKind::KwSizeof))
		{
			auto expression = std::make_unique<Expression>();
			expression->kind = ExpressionKind::Sizeof;
			expression->location = location;
			if (at(TokenKind::LParen) && isTypeNameStart(1))
			{
				static_cast<void>(consume());
				expression->typeName = parseTypeName();
				static_cast<void>(expect(TokenKind::RParen, "')'"));
			}
			else
			{
				expression->operands.push_back(parseUnaryExpression());
			}
			return expression;
		}
		return parsePostfixExpression();
	}

	ExpressionPtr Parser::parsePostfixExpression(ExpressionPtr expression)
	{
		if (expression == nullptr)
		{
			expression = parsePrimaryExpression();
		}
		while (expression != nullptr)
		{
			if (match(TokenKind::LBracket))
			{
				auto subscript = std::make_unique<Expression>();
				subscript->kind = ExpressionKind::Subscript;
				subscript->location = expression->location;
				subscript->operands.push_back(std::move(expression));
				subscript->operands.push_back(parseExpression());
				static_cast<void>(expect(TokenKind::RBracket, "']'"));
				expression = std::move(subscript);
			}
			else if (match(TokenKind::LParen))
			{
				auto call = std::make_unique<Expression>();
				call->kind = ExpressionKind::Call;
				call->location = expression->location;
				call->operands.push_back(std::move(expression));
				if (!at(TokenKind::RParen))
				{
					do
					{
						call->operands.push_back(parseExpression(2));
					} while (match(TokenKind::Comma));
				}
				static_cast<void>(expect(TokenKind::RParen, "')'"));
				expression = std::move(call);
			}
			else if (at(TokenKind::Dot) || at(TokenKind::Arrow))
			{
				auto member = std::make_unique<Expression>();
				member->kind = ExpressionKind::Member;
				member->location = expression->location;
				member->operation = consume().kind;
				member->operands.push_back(std::move(expression));
				if (at(TokenKind::Identifier))
				{
					member->text = std::string(consume().text);
				}
				else
				{
					reportExpected("member name");
				}
				expression = std::move(member);
			}
			else if (at(TokenKind::Increment) || at(TokenKind::Decrement))
			{
				auto postfix = std::make_unique<Expression>();
				postfix->kind = ExpressionKind::Postfix;
				postfix->location = expression->location;
				postfix->operation = consume().kind;
				postfix->operands.push_back(std::move(expression));
				expression = std::move(postfix);
			}
			else
			{
				break;
			}
		}
		return expression;
	}

	ExpressionPtr Parser::parsePrimaryExpression()
	{
		const auto token = current();
		if (match(TokenKind::Identifier) || match(TokenKind::Number) || match(TokenKind::StringLiteral) ||
			match(TokenKind::CharacterLiteral))
		{
			auto expression = std::make_unique<Expression>();
			expression->location = token.location;
			expression->text = std::string(token.text);
			switch (token.kind)
			{
			case TokenKind::Number: expression->kind = ExpressionKind::NumberLiteral; break;
			case TokenKind::StringLiteral: expression->kind = ExpressionKind::StringLiteral; break;
			case TokenKind::CharacterLiteral: expression->kind = ExpressionKind::CharacterLiteral; break;
			default: expression->kind = ExpressionKind::Identifier; break;
			}
			return expression;
		}
		if (match(TokenKind::LParen))
		{
			auto expression = parseExpression();
			static_cast<void>(expect(TokenKind::RParen, "')'"));
			return expression;
		}
		reportExpected("expression");
		if (!at(TokenKind::EndOfFile))
		{
			static_cast<void>(consume());
		}
		return std::make_unique<Expression>();
	}

	std::shared_ptr<TypeName> Parser::parseTypeName()
	{
		auto typeName = std::make_shared<TypeName>();
		bool isTypedef = false;
		if (!parseDeclarationSpecifiers(typeName->specifiers, isTypedef))
		{
			return nullptr;
		}
		if (at(TokenKind::Star) || at(TokenKind::LParen) || at(TokenKind::LBracket))
		{
			if (!parseDeclarator(typeName->abstractDeclarator, true, false))
			{
				return nullptr;
			}
			typeName->hasAbstractDeclarator = true;
		}
		return typeName;
	}

	void Parser::synchronizeAggregate()
	{
		while (!at(TokenKind::RBrace) && !at(TokenKind::EndOfFile))
		{
			if (match(TokenKind::Semicolon))
			{
				return;
			}
			static_cast<void>(consume());
		}
	}

	void Parser::synchronizeEnumerator()
	{
		while (!at(TokenKind::RBrace) && !at(TokenKind::EndOfFile))
		{
			if (match(TokenKind::Comma))
			{
				return;
			}
			static_cast<void>(consume());
		}
	}

	void Parser::synchronizeExternal()
	{
		while (!at(TokenKind::EndOfFile))
		{
			if (match(TokenKind::Semicolon))
			{
				return;
			}
			if (at(TokenKind::RBrace))
			{
				static_cast<void>(consume());
				return;
			}
			if (isDeclarationStart())
			{
				return;
			}
			static_cast<void>(consume());
		}
	}

	void Parser::synchronizeStatement()
	{
		while (!at(TokenKind::EndOfFile) && !at(TokenKind::RBrace))
		{
			if (match(TokenKind::Semicolon))
			{
				return;
			}
			static_cast<void>(consume());
		}
	}

	int Parser::precedence(TokenKind kind) const noexcept
	{
		if (kind == TokenKind::Comma) return 1;
		if (isAssignmentOperator(kind)) return 2;
		if (kind == TokenKind::Question) return 3;
		if (kind == TokenKind::LogicalOr) return 4;
		if (kind == TokenKind::LogicalAnd) return 5;
		if (kind == TokenKind::Pipe) return 6;
		if (kind == TokenKind::Caret) return 7;
		if (kind == TokenKind::Ampersand) return 8;
		if (kind == TokenKind::EqualEqual || kind == TokenKind::NotEqual) return 9;
		if (kind == TokenKind::Less || kind == TokenKind::LessEqual || kind == TokenKind::Greater ||
			kind == TokenKind::GreaterEqual) return 10;
		if (kind == TokenKind::ShiftLeft || kind == TokenKind::ShiftRight) return 11;
		if (kind == TokenKind::Plus || kind == TokenKind::Minus) return 12;
		if (kind == TokenKind::Star || kind == TokenKind::Slash || kind == TokenKind::Percent) return 13;
		return 0;
	}

	bool Parser::isRightAssociative(TokenKind kind) const noexcept
	{
		return isAssignmentOperator(kind);
	}

	void Parser::reportExpected(std::string_view expected)
	{
		const auto found = at(TokenKind::EndOfFile) ? std::string("<eof>") : std::string(current().text);
		static_cast<void>(diagnostics_.report(DiagId::ExpectedToken, current().location,
			std::string(expected), found));
	}
}
