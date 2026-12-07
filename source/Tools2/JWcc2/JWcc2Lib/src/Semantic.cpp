#include "jwcc2/Semantic.h"

#include <algorithm>
#include <charconv>
#include <limits>
#include <string_view>
#include <vector>

namespace jwcc2
{
	namespace
	{
		[[nodiscard]] bool hasSpecifier(const DeclarationSpecifiers& specifiers, TokenKind kind)
		{
			return std::find(specifiers.tokens.begin(), specifiers.tokens.end(), kind) != specifiers.tokens.end();
		}

		[[nodiscard]] bool sameType(const SemanticType& left, const SemanticType& right)
		{
			if (left.kind != right.kind || left.scalar != right.scalar || left.isUnsigned != right.isUnsigned)
			{
				return false;
			}
			if (left.kind == SemanticTypeKind::Pointer || left.kind == SemanticTypeKind::Array)
			{
				return left.elementType != nullptr && right.elementType != nullptr &&
					sameType(*left.elementType, *right.elementType) &&
					(left.kind != SemanticTypeKind::Array || !left.arrayCount.has_value() || !right.arrayCount.has_value() ||
						left.arrayCount == right.arrayCount);
			}
			if (left.kind == SemanticTypeKind::Function)
			{
				if (left.returnType == nullptr || right.returnType == nullptr ||
					!sameType(*left.returnType, *right.returnType) || left.parameterTypes.size() != right.parameterTypes.size() ||
					left.variadic != right.variadic)
				{
					return false;
				}
				for (std::size_t index = 0; index < left.parameterTypes.size(); ++index)
				{
					if (left.parameterTypes[index] == nullptr || right.parameterTypes[index] == nullptr ||
						!sameType(*left.parameterTypes[index], *right.parameterTypes[index]))
					{
						return false;
					}
				}
			}
			return left.kind != SemanticTypeKind::Aggregate || left.aggregate == right.aggregate;
		}
	}

	SemanticAnalyzer::SemanticAnalyzer(const TargetInfo& target, DiagnosticEngine& diagnostics)
		: target_(target), diagnostics_(diagnostics)
	{
		scopes_.emplace_back();
		tagScopes_.emplace_back();
	}

	const SemanticSymbol* SemanticAnalyzer::findSymbol(std::string_view name) const noexcept
	{
		for (auto scope = scopes_.rbegin(); scope != scopes_.rend(); ++scope)
		{
			const auto found = scope->find(std::string(name));
			if (found != scope->end())
			{
				return &found->second;
			}
		}
		return nullptr;
	}

	const SemanticTag* SemanticAnalyzer::findTag(std::string_view name) const noexcept
	{
		for (auto scope = tagScopes_.rbegin(); scope != tagScopes_.rend(); ++scope)
		{
			const auto found = scope->find(std::string{ name });
			if (found != scope->end())
			{
				return &found->second;
			}
		}
		return nullptr;
	}

	void SemanticAnalyzer::declareTag(const AggregateSpecifier& aggregate)
	{
		if (aggregate.tag.empty())
		{
			return;
		}
		auto& scope = tagScopes_.back();
		const auto found = scope.find(aggregate.tag);
		if (found != scope.end() && found->second.aggregate != &aggregate &&
			(found->second.kind != aggregate.kind ||
				(found->second.aggregate != nullptr && found->second.aggregate->isDefinition && aggregate.isDefinition)))
		{
			static_cast<void>(diagnostics_.report(DiagId::ConflictingDeclaration, aggregate.location, aggregate.tag));
			return;
		}
		if (found == scope.end() || aggregate.isDefinition)
		{
			scope.insert_or_assign(aggregate.tag, SemanticTag{ aggregate.tag, aggregate.kind, &aggregate });
		}
	}

	bool SemanticAnalyzer::analyze(TranslationUnit& unit)
	{
		for (auto& declaration : unit.declarations)
		{
			if (diagnostics_.shouldHalt())
			{
				break;
			}
			if (auto* objectDeclaration = std::get_if<Declaration>(&declaration))
			{
				analyzeDeclaration(*objectDeclaration, true);
			}
			else
			{
				analyzeFunction(std::get<FunctionDefinition>(declaration));
			}
		}
		return !diagnostics_.hasErrors();
	}

	std::optional<std::int64_t> SemanticAnalyzer::evaluateConstant(Expression& expression)
	{
		const auto parseInteger = [](std::string_view text) -> std::optional<std::int64_t>
		{
			while (!text.empty() && (text.back() == 'u' || text.back() == 'U' || text.back() == 'l' || text.back() == 'L'))
			{
				text.remove_suffix(1);
			}
			int base = 10;
			if (text.starts_with("0x") || text.starts_with("0X"))
			{
				text.remove_prefix(2);
				base = 16;
			}
			else if (text.size() > 1 && text.front() == '0')
			{
				text.remove_prefix(1);
				base = 8;
			}
			if (text.empty())
			{
				return 0;
			}
			std::int64_t value{};
			const auto parsed = std::from_chars(text.data(), text.data() + text.size(), value, base);
			return parsed.ec == std::errc{} && parsed.ptr == text.data() + text.size() ?
				std::optional<std::int64_t>(value) : std::nullopt;
		};
		if (expression.kind == ExpressionKind::NumberLiteral)
		{
			expression.constantValue = parseInteger(expression.text);
			SemanticType literalType;
			literalType.kind = SemanticTypeKind::Integer;
			literalType.scalar = ScalarType::Int;
			literalType.layout = target_.layoutOf(ScalarType::Int);
			expression.resolvedType = std::make_shared<SemanticType>(std::move(literalType));
			return expression.constantValue;
		}
		if (expression.kind == ExpressionKind::CharacterLiteral && expression.text.size() >= 3)
		{
			expression.constantValue = static_cast<unsigned char>(expression.text[1]);
			SemanticType literalType;
			literalType.kind = SemanticTypeKind::Integer;
			literalType.scalar = ScalarType::Int;
			literalType.layout = target_.layoutOf(ScalarType::Int);
			expression.resolvedType = std::make_shared<SemanticType>(std::move(literalType));
			return expression.constantValue;
		}
		if (expression.kind == ExpressionKind::Identifier)
		{
			const auto* symbol = findSymbol(expression.text);
			if (symbol != nullptr)
			{
				expression.resolvedSymbol = symbol->name;
				expression.resolvedType = std::make_shared<SemanticType>(symbol->type);
				if (symbol->kind == SemanticSymbolKind::Enumerator)
				{
					expression.constantValue = symbol->constantValue;
					return symbol->constantValue;
				}
			}
			return std::nullopt;
		}
		if (expression.kind == ExpressionKind::Unary && expression.operands.size() == 1 && expression.operands[0] != nullptr)
		{
			const auto operand = evaluateConstant(*expression.operands[0]);
			if (!operand.has_value())
			{
				return std::nullopt;
			}
			switch (expression.operation)
			{
			case TokenKind::Plus: expression.constantValue = *operand; break;
			case TokenKind::Minus:
				if (*operand == std::numeric_limits<std::int64_t>::min()) return std::nullopt;
				expression.constantValue = -*operand;
				break;
			case TokenKind::Bang: expression.constantValue = *operand == 0; break;
			case TokenKind::Tilde: expression.constantValue = ~*operand; break;
			default: return std::nullopt;
			}
			return expression.constantValue;
		}
		if (expression.kind == ExpressionKind::Binary && expression.operands.size() == 2 &&
			expression.operands[0] != nullptr && expression.operands[1] != nullptr)
		{
			const auto left = evaluateConstant(*expression.operands[0]);
			const auto right = evaluateConstant(*expression.operands[1]);
			if (!left.has_value() || !right.has_value())
			{
				return std::nullopt;
			}
			switch (expression.operation)
			{
			case TokenKind::Plus:
				if ((*right > 0 && *left > std::numeric_limits<std::int64_t>::max() - *right) ||
					(*right < 0 && *left < std::numeric_limits<std::int64_t>::min() - *right)) return std::nullopt;
				expression.constantValue = *left + *right;
				break;
			case TokenKind::Minus:
				if ((*right < 0 && *left > std::numeric_limits<std::int64_t>::max() + *right) ||
					(*right > 0 && *left < std::numeric_limits<std::int64_t>::min() + *right)) return std::nullopt;
				expression.constantValue = *left - *right;
				break;
			case TokenKind::Star:
				if (*left != 0 && (*left == -1 ? *right == std::numeric_limits<std::int64_t>::min() :
					*right > std::numeric_limits<std::int64_t>::max() / *left ||
					*right < std::numeric_limits<std::int64_t>::min() / *left)) return std::nullopt;
				expression.constantValue = *left * *right;
				break;
			case TokenKind::Slash:
				if (*right == 0 || (*left == std::numeric_limits<std::int64_t>::min() && *right == -1)) return std::nullopt;
				expression.constantValue = *left / *right;
				break;
			case TokenKind::Percent:
				if (*right == 0 || (*left == std::numeric_limits<std::int64_t>::min() && *right == -1)) return std::nullopt;
				expression.constantValue = *left % *right;
				break;
			case TokenKind::ShiftLeft:
				if (*right < 0 || *right >= 63 || *left < 0 ||
					*left > (std::numeric_limits<std::int64_t>::max() >> *right)) return std::nullopt;
				expression.constantValue = *left << *right;
				break;
			case TokenKind::ShiftRight: if (*right >= 0 && *right < 63) expression.constantValue = *left >> *right; else return std::nullopt; break;
			case TokenKind::Less: expression.constantValue = *left < *right; break;
			case TokenKind::Greater: expression.constantValue = *left > *right; break;
			case TokenKind::LessEqual: expression.constantValue = *left <= *right; break;
			case TokenKind::GreaterEqual: expression.constantValue = *left >= *right; break;
			case TokenKind::EqualEqual: expression.constantValue = *left == *right; break;
			case TokenKind::NotEqual: expression.constantValue = *left != *right; break;
			case TokenKind::Ampersand: expression.constantValue = *left & *right; break;
			case TokenKind::Caret: expression.constantValue = *left ^ *right; break;
			case TokenKind::Pipe: expression.constantValue = *left | *right; break;
			case TokenKind::LogicalAnd: expression.constantValue = *left != 0 && *right != 0; break;
			case TokenKind::LogicalOr: expression.constantValue = *left != 0 || *right != 0; break;
			default: return std::nullopt;
			}
			if (expression.operation == TokenKind::Less || expression.operation == TokenKind::Greater ||
				expression.operation == TokenKind::LessEqual || expression.operation == TokenKind::GreaterEqual ||
				expression.operation == TokenKind::EqualEqual || expression.operation == TokenKind::NotEqual ||
				expression.operation == TokenKind::LogicalAnd || expression.operation == TokenKind::LogicalOr ||
				expression.operation == TokenKind::Bang)
			{
				SemanticType resultType;
				resultType.kind = SemanticTypeKind::Integer;
				resultType.scalar = ScalarType::Int;
				resultType.layout = target_.layoutOf(ScalarType::Int);
				expression.resolvedType = std::make_shared<SemanticType>(std::move(resultType));
			}
			return expression.constantValue;
		}
		if (expression.kind == ExpressionKind::Conditional && expression.operands.size() == 3 &&
			expression.operands[0] != nullptr && expression.operands[1] != nullptr && expression.operands[2] != nullptr)
		{
			const auto condition = evaluateConstant(*expression.operands[0]);
			return condition.has_value() ? evaluateConstant(*expression.operands[*condition == 0 ? 2 : 1]) : std::nullopt;
		}
		return std::nullopt;
	}

	void SemanticAnalyzer::analyzeInitializer(Initializer& initializer, const SemanticType& type)
	{
		if (initializer.expression != nullptr)
		{
			static_cast<void>(analyzeExpression(*initializer.expression));
		}
		for (auto& designator : initializer.designators)
		{
			if (designator.index != nullptr)
			{
				if (!evaluateConstant(*designator.index).has_value())
				{
					static_cast<void>(diagnostics_.report(DiagId::InvalidConstantExpression,
						designator.index->location));
				}
			}
		}
		if (type.kind == SemanticTypeKind::Array && type.arrayCount.has_value() &&
			initializer.elements.size() > *type.arrayCount)
		{
			static_cast<void>(diagnostics_.report(DiagId::InvalidInitializer, initializer.location, "array"));
		}
		if (type.kind != SemanticTypeKind::Array && type.kind != SemanticTypeKind::Aggregate &&
			initializer.elements.size() > 1)
		{
			static_cast<void>(diagnostics_.report(DiagId::InvalidInitializer, initializer.location, "scalar"));
		}
		const SemanticType* elementType = type.kind == SemanticTypeKind::Array && type.elementType != nullptr ?
			type.elementType.get() : &type;
		for (auto& element : initializer.elements)
		{
			analyzeInitializer(element, *elementType);
		}
	}

	SemanticValue SemanticAnalyzer::analyzeExpression(Expression& expression, bool requireConstant)
	{
		SemanticValue value;
		value.type.kind = SemanticTypeKind::Integer;
		value.type.scalar = ScalarType::Int;
		value.type.layout = target_.layoutOf(ScalarType::Int);
		if (expression.kind == ExpressionKind::Identifier)
		{
			const auto* symbol = findSymbol(expression.text);
			if (symbol != nullptr)
			{
				expression.resolvedSymbol = symbol->name;
				expression.resolvedType = std::make_shared<SemanticType>(symbol->type);
				value.type = symbol->type;
				value.isLValue = symbol->kind == SemanticSymbolKind::Object;
				if (symbol->kind == SemanticSymbolKind::Enumerator)
				{
					value.constant = symbol->constantValue;
				}
			}
			else
			{
				static_cast<void>(diagnostics_.report(DiagId::UndeclaredIdentifier,
					expression.location, expression.text));
			}
		}
		else if (expression.kind == ExpressionKind::Sizeof)
		{
			SemanticType operandType;
			if (expression.typeName != nullptr)
			{
				operandType = resolveType(expression.typeName->specifiers, expression.location);
				if (expression.typeName->hasAbstractDeclarator)
				{
					operandType = composeDeclaratorType(std::move(operandType),
						expression.typeName->abstractDeclarator);
				}
			}
			else if (!expression.operands.empty() && expression.operands.front() != nullptr)
			{
				operandType = analyzeExpression(*expression.operands.front()).type;
			}
			if (operandType.layout.has_value())
			{
				expression.constantValue = static_cast<std::int64_t>(operandType.layout->size);
				value.constant = expression.constantValue;
			}
			value.type = SemanticType{};
			value.type.kind = SemanticTypeKind::Integer;
			value.type.scalar = ScalarType::Int;
			value.type.layout = target_.layoutOf(ScalarType::Int);
			expression.resolvedType = std::make_shared<SemanticType>(value.type);
		}
		else if (expression.kind == ExpressionKind::NumberLiteral ||
			expression.kind == ExpressionKind::CharacterLiteral)
		{
			value.constant = evaluateConstant(expression);
			if (expression.resolvedType != nullptr)
			{
				value.type = *expression.resolvedType;
			}
		}
		else if (expression.kind == ExpressionKind::StringLiteral)
		{
			SemanticType character;
			character.kind = SemanticTypeKind::Integer;
			character.scalar = ScalarType::Char;
			character.layout = target_.layoutOf(ScalarType::Char);
			SemanticType stringType;
			stringType.kind = SemanticTypeKind::Array;
			stringType.elementType = std::make_shared<SemanticType>(std::move(character));
			stringType.arrayCount = expression.text.size() >= 2 ? expression.text.size() - 1 : 0;
			stringType.layout = TypeLayout{ *stringType.arrayCount, 1 };
			value.type = stringType;
			value.isLValue = true;
			expression.resolvedType = std::make_shared<SemanticType>(std::move(stringType));
		}
		else
		{
			const bool isAssignment = expression.kind == ExpressionKind::Binary &&
				(expression.operation == TokenKind::Assign || expression.operation == TokenKind::AddAssign ||
					expression.operation == TokenKind::SubtractAssign || expression.operation == TokenKind::MultiplyAssign ||
					expression.operation == TokenKind::DivideAssign || expression.operation == TokenKind::ModuloAssign ||
					expression.operation == TokenKind::AndAssign || expression.operation == TokenKind::OrAssign ||
					expression.operation == TokenKind::XorAssign || expression.operation == TokenKind::ShiftLeftAssign ||
					expression.operation == TokenKind::ShiftRightAssign);
			const auto isBinaryArithmeticType = [](const SemanticType& type)
			{
				return type.kind == SemanticTypeKind::Boolean || type.kind == SemanticTypeKind::Integer ||
					type.kind == SemanticTypeKind::Floating ||
					(type.kind == SemanticTypeKind::Aggregate && type.scalar == ScalarType::Int);
			};
			const auto isBinaryIntegerType = [&isBinaryArithmeticType](const SemanticType& type)
			{
				return type.kind == SemanticTypeKind::Integer || type.kind == SemanticTypeKind::Boolean ||
					(type.kind == SemanticTypeKind::Aggregate && type.scalar == ScalarType::Int);
			};
			const auto isBinaryScalarType = [&isBinaryArithmeticType](const SemanticType& type)
			{
				return isBinaryArithmeticType(type) || type.kind == SemanticTypeKind::Pointer;
			};
			const auto arithmeticCommonType = [this](const SemanticType& left, const SemanticType& right) -> SemanticType
			{
				if (left.kind == SemanticTypeKind::Floating || right.kind == SemanticTypeKind::Floating)
				{
					const auto floatingRank = [](const SemanticType& type)
					{
						if (type.kind != SemanticTypeKind::Floating || !type.scalar.has_value()) return -1;
						switch (*type.scalar)
						{
						case ScalarType::Float: return 0;
						case ScalarType::Double: return 1;
					case ScalarType::LongDouble: return 2;
					default: return -1;
						}
					};
					const auto& selected = floatingRank(left) >= floatingRank(right) ? left : right;
					return selected;
				}
				const auto integerRank = [](const SemanticType& type)
				{
					if (type.kind == SemanticTypeKind::Boolean ||
						(type.kind == SemanticTypeKind::Aggregate && type.scalar == ScalarType::Int)) return 0;
					if (!type.scalar.has_value()) return -1;
					switch (*type.scalar)
					{
					case ScalarType::Bool: return 0;
					case ScalarType::Char: return 1;
					case ScalarType::Short: return 2;
					case ScalarType::Int: return 3;
					case ScalarType::Long: return 4;
				case ScalarType::LongLong: return 5;
				default: return -1;
					}
				};
				const auto leftRank = integerRank(left);
				const auto rightRank = integerRank(right);
				const auto& selected = leftRank >= rightRank ? left : right;
				if (leftRank == rightRank && leftRank >= 0 && left.isUnsigned != right.isUnsigned)
				{
					const auto& unsignedType = left.isUnsigned ? left : right;
					if (unsignedType.kind != SemanticTypeKind::Aggregate) return unsignedType;
				}
				if (selected.kind != SemanticTypeKind::Boolean && selected.kind != SemanticTypeKind::Aggregate) return selected;
				SemanticType promoted;
				promoted.kind = SemanticTypeKind::Integer;
				promoted.scalar = ScalarType::Int;
				promoted.layout = target_.layoutOf(ScalarType::Int);
				return promoted;
			};
			for (auto& operand : expression.operands)
			{
				if (operand != nullptr)
				{
					static_cast<void>(analyzeExpression(*operand));
				}
			}
			if (expression.kind == ExpressionKind::CompoundLiteral && expression.typeName != nullptr)
			{
				value.type = resolveType(expression.typeName->specifiers, expression.location);
				if (expression.typeName->hasAbstractDeclarator)
				{
					value.type = composeDeclaratorType(std::move(value.type), expression.typeName->abstractDeclarator);
				}
				if (expression.initializer != nullptr)
				{
					analyzeInitializer(*expression.initializer, value.type);
				}
				value.isLValue = true;
				expression.resolvedType = std::make_shared<SemanticType>(value.type);
			}
			else if (expression.kind == ExpressionKind::Cast && expression.typeName != nullptr)
			{
				value.type = resolveType(expression.typeName->specifiers, expression.location);
				if (expression.typeName->hasAbstractDeclarator)
				{
					value.type = composeDeclaratorType(std::move(value.type), expression.typeName->abstractDeclarator);
				}
				const auto isCastScalarType = [](const SemanticType& type)
				{
					return type.kind == SemanticTypeKind::Boolean || type.kind == SemanticTypeKind::Integer ||
						type.kind == SemanticTypeKind::Floating || type.kind == SemanticTypeKind::Pointer;
				};
				const bool hasOperandType = expression.operands.size() == 1 && expression.operands.front() != nullptr &&
					expression.operands.front()->resolvedType != nullptr;
				const bool targetKnown = value.type.kind != SemanticTypeKind::Unknown;
				const bool validTarget = value.type.kind == SemanticTypeKind::Void || isCastScalarType(value.type);
				const bool validOperand = hasOperandType && (value.type.kind == SemanticTypeKind::Void ||
					isCastScalarType(*expression.operands.front()->resolvedType) ||
					expression.operands.front()->resolvedType->kind == SemanticTypeKind::Array ||
					expression.operands.front()->resolvedType->kind == SemanticTypeKind::Function);
				if (targetKnown && (!validTarget || (hasOperandType && !validOperand)))
				{
					static_cast<void>(diagnostics_.report(DiagId::InvalidCast, expression.location));
				}
			}
			value.constant = evaluateConstant(expression);
			if (expression.kind == ExpressionKind::Member && expression.operands.size() == 1 &&
				expression.operands.front() != nullptr && expression.operands.front()->resolvedType != nullptr)
			{
				const SemanticType* aggregateType = expression.operands.front()->resolvedType.get();
				if (expression.operation == TokenKind::Arrow && aggregateType->kind == SemanticTypeKind::Pointer &&
					aggregateType->elementType != nullptr)
				{
					aggregateType = aggregateType->elementType.get();
				}
				if (aggregateType->kind == SemanticTypeKind::Aggregate && aggregateType->aggregate != nullptr)
				{
					for (const auto& memberDeclaration : aggregateType->aggregate->members)
					{
						for (const auto& member : memberDeclaration.declarators)
						{
							if (member.declarator.name == expression.text && member.declarator.resolvedType != nullptr)
							{
								value.type = *member.declarator.resolvedType;
								value.isLValue = true;
							}
						}
					}
				}
			}
			else if (expression.kind == ExpressionKind::Unary && expression.operands.size() == 1 &&
				expression.operands.front() != nullptr && expression.operands.front()->resolvedType != nullptr)
			{
				const auto& operand = *expression.operands.front();
				const auto& operandType = *expression.operands.front()->resolvedType;
				const auto isUnaryArithmeticType = [](const SemanticType& type)
				{
					return type.kind == SemanticTypeKind::Boolean || type.kind == SemanticTypeKind::Integer ||
						type.kind == SemanticTypeKind::Floating;
				};
				const auto isUnaryScalarType = [&isUnaryArithmeticType](const SemanticType& type)
				{
					return isUnaryArithmeticType(type) || type.kind == SemanticTypeKind::Pointer;
				};
				const auto isLvalueCandidate = [this](const Expression& candidate)
				{
					if (candidate.kind == ExpressionKind::Identifier)
					{
						const auto* symbol = findSymbol(candidate.resolvedSymbol.empty() ? candidate.text : candidate.resolvedSymbol);
						return symbol != nullptr &&
							(symbol->kind == SemanticSymbolKind::Object || symbol->kind == SemanticSymbolKind::Function);
					}
					return candidate.kind == ExpressionKind::Member || candidate.kind == ExpressionKind::Subscript ||
						(candidate.kind == ExpressionKind::Unary && candidate.operation == TokenKind::Star);
				};
				bool validOperand = true;
				if (expression.operation == TokenKind::Ampersand)
				{
					validOperand = isLvalueCandidate(operand) || operand.typeName != nullptr ||
						operand.kind == ExpressionKind::CompoundLiteral;
					if (!validOperand)
					{
						static_cast<void>(diagnostics_.report(DiagId::InvalidUnaryOperand, expression.location, "&"));
					}
					SemanticType pointer;
					pointer.kind = SemanticTypeKind::Pointer;
					pointer.scalar = ScalarType::Pointer;
					pointer.layout = target_.layoutOf(ScalarType::Pointer);
					pointer.elementType = std::make_shared<SemanticType>(operandType);
					value.type = std::move(pointer);
				}
				else if (expression.operation == TokenKind::Star)
				{
					validOperand = operandType.kind == SemanticTypeKind::Pointer && operandType.elementType != nullptr &&
						operandType.elementType->kind != SemanticTypeKind::Void;
					if (validOperand)
					{
						value.type = *operandType.elementType;
						value.isLValue = value.type.kind != SemanticTypeKind::Function;
					}
					else
					{
						static_cast<void>(diagnostics_.report(DiagId::InvalidUnaryOperand, expression.location, "*"));
					}
				}
				else if (expression.operation == TokenKind::Plus || expression.operation == TokenKind::Minus)
				{
					validOperand = isUnaryArithmeticType(operandType);
					if (validOperand) value.type = operandType;
					else static_cast<void>(diagnostics_.report(DiagId::InvalidUnaryOperand, expression.location,
						expression.operation == TokenKind::Plus ? "+" : "-"));
				}
				else if (expression.operation == TokenKind::Tilde)
				{
					validOperand = operandType.kind == SemanticTypeKind::Integer ||
						operandType.kind == SemanticTypeKind::Boolean;
					if (validOperand) value.type = operandType;
					else static_cast<void>(diagnostics_.report(DiagId::InvalidUnaryOperand, expression.location, "~"));
				}
				else if (expression.operation == TokenKind::Bang)
				{
					validOperand = isUnaryScalarType(operandType);
					value.type.kind = SemanticTypeKind::Integer;
					value.type.scalar = ScalarType::Int;
					value.type.layout = target_.layoutOf(ScalarType::Int);
					if (!validOperand)
					{
						static_cast<void>(diagnostics_.report(DiagId::InvalidUnaryOperand, expression.location, "!"));
					}
				}
				else if (expression.operation == TokenKind::Increment || expression.operation == TokenKind::Decrement)
				{
					validOperand = isLvalueCandidate(operand) &&
						(isUnaryArithmeticType(operandType) || operandType.kind == SemanticTypeKind::Pointer);
					if (validOperand) value.type = operandType;
					else static_cast<void>(diagnostics_.report(DiagId::InvalidUnaryOperand, expression.location,
						expression.operation == TokenKind::Increment ? "++" : "--"));
				}
			}
			else if (expression.kind == ExpressionKind::Postfix && expression.operands.size() == 1 &&
				expression.operands.front() != nullptr && expression.operands.front()->resolvedType != nullptr)
			{
				const auto& operand = *expression.operands.front();
				const auto& operandType = *expression.operands.front()->resolvedType;
				const auto isPostfixArithmeticType = [](const SemanticType& type)
				{
					return type.kind == SemanticTypeKind::Boolean || type.kind == SemanticTypeKind::Integer ||
						type.kind == SemanticTypeKind::Floating;
				};
				const auto isLvalueCandidate = [this](const Expression& candidate)
				{
					if (candidate.kind == ExpressionKind::Identifier)
					{
						const auto* symbol = findSymbol(candidate.resolvedSymbol.empty() ? candidate.text : candidate.resolvedSymbol);
						return symbol != nullptr &&
							(symbol->kind == SemanticSymbolKind::Object || symbol->kind == SemanticSymbolKind::Function);
					}
					return candidate.kind == ExpressionKind::Member || candidate.kind == ExpressionKind::Subscript ||
						(candidate.kind == ExpressionKind::Unary && candidate.operation == TokenKind::Star);
				};
				const bool validOperand = isLvalueCandidate(operand) &&
					(isPostfixArithmeticType(operandType) || operandType.kind == SemanticTypeKind::Pointer);
				if (validOperand)
				{
					value.type = operandType;
				}
				else
				{
					static_cast<void>(diagnostics_.report(DiagId::InvalidUnaryOperand, expression.location,
						expression.operation == TokenKind::Increment ? "++" : "--"));
				}
			}
			if (expression.kind == ExpressionKind::Subscript && expression.operands.size() == 2 &&
				expression.operands[0] != nullptr && expression.operands[0]->resolvedType != nullptr)
			{
				const auto& baseType = *expression.operands[0]->resolvedType;
				if ((baseType.kind == SemanticTypeKind::Array || baseType.kind == SemanticTypeKind::Pointer) &&
					baseType.elementType != nullptr)
				{
					value.type = *baseType.elementType;
					value.isLValue = true;
				}
			}
			else if (expression.kind == ExpressionKind::Call && !expression.operands.empty() &&
				expression.operands.front() != nullptr && expression.operands.front()->resolvedType != nullptr)
			{
				const auto& callee = *expression.operands.front()->resolvedType;
				if (callee.kind == SemanticTypeKind::Function && callee.returnType != nullptr)
				{
					value.type = *callee.returnType;
				}
				else if (callee.kind == SemanticTypeKind::Pointer && callee.elementType != nullptr &&
					callee.elementType->kind == SemanticTypeKind::Function && callee.elementType->returnType != nullptr)
				{
					value.type = *callee.elementType->returnType;
				}
			}
			else if (expression.kind == ExpressionKind::Binary && !isAssignment && expression.operands.size() == 2 &&
				expression.operands[0] != nullptr && expression.operands[1] != nullptr &&
				expression.operands[0]->resolvedType != nullptr && expression.operands[1]->resolvedType != nullptr)
			{
				const auto& leftType = *expression.operands[0]->resolvedType;
				const auto& rightType = *expression.operands[1]->resolvedType;
				bool validOperands = true;
				switch (expression.operation)
				{
				case TokenKind::Plus:
				case TokenKind::Minus:
				case TokenKind::Star:
				case TokenKind::Slash:
					validOperands = isBinaryArithmeticType(leftType) && isBinaryArithmeticType(rightType);
					if (validOperands) value.type = arithmeticCommonType(leftType, rightType);
					break;
				case TokenKind::Percent:
				case TokenKind::Ampersand:
				case TokenKind::Pipe:
				case TokenKind::Caret:
				case TokenKind::ShiftLeft:
				case TokenKind::ShiftRight:
					validOperands = isBinaryIntegerType(leftType) && isBinaryIntegerType(rightType);
					if (validOperands) value.type = arithmeticCommonType(leftType, rightType);
					break;
				case TokenKind::Less:
				case TokenKind::Greater:
				case TokenKind::LessEqual:
				case TokenKind::GreaterEqual:
					validOperands = isBinaryArithmeticType(leftType) && isBinaryArithmeticType(rightType);
					if (validOperands)
					{
						value.type.kind = SemanticTypeKind::Integer;
						value.type.scalar = ScalarType::Int;
						value.type.layout = target_.layoutOf(ScalarType::Int);
					}
					break;
				case TokenKind::EqualEqual:
				case TokenKind::NotEqual:
					validOperands = (isBinaryArithmeticType(leftType) && isBinaryArithmeticType(rightType)) ||
						(leftType.kind == SemanticTypeKind::Pointer && rightType.kind == SemanticTypeKind::Pointer &&
							sameType(leftType, rightType));
					if (validOperands)
					{
						value.type.kind = SemanticTypeKind::Integer;
						value.type.scalar = ScalarType::Int;
						value.type.layout = target_.layoutOf(ScalarType::Int);
					}
					break;
				case TokenKind::LogicalAnd:
				case TokenKind::LogicalOr:
					validOperands = isBinaryScalarType(leftType) && isBinaryScalarType(rightType);
					if (validOperands)
					{
						value.type.kind = SemanticTypeKind::Integer;
						value.type.scalar = ScalarType::Int;
						value.type.layout = target_.layoutOf(ScalarType::Int);
					}
					break;
				case TokenKind::Comma:
					value.type = rightType;
					break;
				default:
					break;
				}
				if (!validOperands)
				{
					const auto operation = std::to_string(static_cast<int>(expression.operation));
					static_cast<void>(diagnostics_.report(DiagId::InvalidBinaryOperands, expression.location, operation));
				}
			}
			else if (isAssignment && expression.operands.size() >= 1 && expression.operands.front() != nullptr &&
				expression.operands.front()->resolvedType != nullptr)
			{
				value.type = *expression.operands.front()->resolvedType;
			}
			expression.resolvedType = std::make_shared<SemanticType>(value.type);
		}
		if (requireConstant)
		{
			value.constant = evaluateConstant(expression);
		}
		return value;
	}

	const std::vector<SemanticSymbol>& SemanticAnalyzer::globalSymbols() const noexcept
	{
		return globalSymbols_;
	}

	SemanticType SemanticAnalyzer::resolveType(const DeclarationSpecifiers& specifiers, SourceLocation location)
	{
		SemanticType result;
		if (!specifiers.typedefName.empty())
		{
			const auto* symbol = findSymbol(specifiers.typedefName);
			if (symbol == nullptr || symbol->kind != SemanticSymbolKind::Typedef)
			{
				static_cast<void>(diagnostics_.report(DiagId::UnknownTypeName, location, specifiers.typedefName));
				return result;
			}
			return symbol->type;
		}
		for (const auto& aggregate : specifiers.aggregates)
		{
			if (aggregate != nullptr)
			{
				if (aggregate->isDefinition || (!aggregate->tag.empty() && findTag(aggregate->tag) == nullptr))
				{
					declareTag(*aggregate);
				}
				if (aggregate->kind != AggregateKind::Enum)
				{
					result.kind = SemanticTypeKind::Aggregate;
					const auto* tag = aggregate->tag.empty() ? nullptr : findTag(aggregate->tag);
					result.aggregate = tag != nullptr ? tag->aggregate : aggregate.get();
					if (result.aggregate != nullptr && result.aggregate->size.has_value())
					{
						result.layout = TypeLayout{ *result.aggregate->size, result.aggregate->alignment };
					}
					return result;
				}
			}
		}
		std::size_t boolCount = 0;
		std::size_t charCount = 0;
		std::size_t shortCount = 0;
		std::size_t intCount = 0;
		std::size_t longCount = 0;
		std::size_t signedCount = 0;
		std::size_t unsignedCount = 0;
		std::size_t floatCount = 0;
		std::size_t doubleCount = 0;
		std::size_t voidCount = 0;
		std::size_t aggregateCount = 0;
		for (const auto token : specifiers.tokens)
		{
			switch (token)
			{
			case TokenKind::KwBool: ++boolCount; break;
			case TokenKind::KwChar: ++charCount; break;
			case TokenKind::KwShort: ++shortCount; break;
			case TokenKind::KwInt: ++intCount; break;
			case TokenKind::KwLong: ++longCount; break;
			case TokenKind::KwSigned: ++signedCount; break;
			case TokenKind::KwUnsigned: ++unsignedCount; break;
			case TokenKind::KwFloat: ++floatCount; break;
			case TokenKind::KwDouble: ++doubleCount; break;
			case TokenKind::KwVoid: ++voidCount; break;
			case TokenKind::KwStruct:
			case TokenKind::KwUnion:
			case TokenKind::KwEnum: ++aggregateCount; break;
			default: break;
			}
		}

		const auto typeSpecifierCount = boolCount + charCount + shortCount + intCount + longCount +
			floatCount + doubleCount + voidCount + aggregateCount;
		const bool hasSign = signedCount != 0 || unsignedCount != 0;
		const bool integerFamilyValid = charCount <= 1 && shortCount <= 1 && intCount <= 1 && longCount <= 2 &&
			!(charCount != 0 && (shortCount != 0 || intCount != 0 || longCount != 0)) &&
			!(shortCount != 0 && longCount != 0) &&
			(shortCount != 0 || intCount != 0 || longCount != 0 || charCount != 0 || hasSign);
		const bool aggregateSpecifier = aggregateCount == 1 && specifiers.aggregates.size() == 1 &&
			specifiers.aggregates.front() != nullptr;
		const bool enumSpecifier = aggregateSpecifier && specifiers.aggregates.front()->kind == AggregateKind::Enum;
		const bool valid = signedCount <= 1 && unsignedCount <= 1 && !(signedCount != 0 && unsignedCount != 0) &&
			((boolCount == 1 && !hasSign && typeSpecifierCount == 1) ||
			(integerFamilyValid && !boolCount && !floatCount && !doubleCount && !voidCount && aggregateCount == 0) ||
			(floatCount == 1 && !hasSign && typeSpecifierCount == 1) ||
			(doubleCount == 1 && !hasSign && (typeSpecifierCount == 1 || (longCount == 1 && typeSpecifierCount == 2))) ||
			(voidCount == 1 && typeSpecifierCount == 1) ||
			(aggregateCount == 1 && typeSpecifierCount == 1 && !hasSign && aggregateSpecifier));
		if (!valid)
		{
			static_cast<void>(diagnostics_.report(DiagId::InvalidTypeSpecifierCombination, location));
			return result;
		}

		if (boolCount != 0)
		{
			result.kind = SemanticTypeKind::Boolean;
			result.scalar = ScalarType::Bool;
		}
		else if (voidCount != 0)
		{
			result.kind = SemanticTypeKind::Void;
		}
		else if (floatCount != 0 || doubleCount != 0)
		{
			result.kind = SemanticTypeKind::Floating;
			result.scalar = floatCount != 0 ? ScalarType::Float : longCount != 0 ? ScalarType::LongDouble : ScalarType::Double;
		}
		else if (aggregateCount != 0)
		{
			result.kind = SemanticTypeKind::Aggregate;
			if (enumSpecifier)
			{
				result.scalar = ScalarType::Int;
				result.layout = target_.layoutOf(ScalarType::Int);
			}
		}
		else
		{
			result.kind = SemanticTypeKind::Integer;
			result.scalar = charCount != 0 ? ScalarType::Char : shortCount != 0 ? ScalarType::Short :
				longCount == 2 ? ScalarType::LongLong : longCount == 1 ? ScalarType::Long : ScalarType::Int;
			result.isUnsigned = unsignedCount != 0;
		}
		if (result.scalar.has_value())
		{
			result.layout = target_.layoutOf(*result.scalar);
		}
		return result;
	}

	SemanticType SemanticAnalyzer::composeDeclaratorType(SemanticType base, Declarator& declarator)
	{
		std::vector<DeclaratorSuffix*> operations;
		const auto collectOperations = [&operations](const auto& self, Declarator& current) -> void
		{
			if (current.nested != nullptr)
			{
				self(self, *current.nested);
			}
			for (auto& suffix : current.suffixes)
			{
				operations.push_back(&suffix);
			}
			for (std::size_t index = 0; index < current.directPointerDepth; ++index)
			{
				operations.push_back(nullptr);
			}
		};
		collectOperations(collectOperations, declarator);
		SemanticType result = std::move(base);
		for (auto operation = operations.rbegin(); operation != operations.rend(); ++operation)
		{
			if (*operation == nullptr)
			{
				SemanticType pointer;
				pointer.kind = SemanticTypeKind::Pointer;
				pointer.scalar = ScalarType::Pointer;
				pointer.layout = target_.layoutOf(ScalarType::Pointer);
				pointer.elementType = std::make_shared<SemanticType>(std::move(result));
				result = std::move(pointer);
				continue;
			}
			auto& suffix = **operation;
			if (suffix.kind == DeclaratorSuffix::Kind::Array)
			{
				SemanticType array;
				array.kind = SemanticTypeKind::Array;
				array.elementType = std::make_shared<SemanticType>(std::move(result));
				const auto elementType = array.elementType;
				if (suffix.arrayBound != nullptr)
				{
					const auto bound = evaluateConstant(*suffix.arrayBound);
					if (bound.has_value() && *bound < 0)
					{
						static_cast<void>(diagnostics_.report(DiagId::InvalidConstantExpression,
							suffix.arrayBound->location));
					}
					else if (bound.has_value())
					{
						array.arrayCount = static_cast<std::size_t>(*bound);
						if (elementType->layout.has_value() && elementType->layout->size != 0 &&
							array.arrayCount.value() <= std::numeric_limits<std::size_t>::max() /
								elementType->layout->size)
						{
							array.layout = TypeLayout{ array.arrayCount.value() * elementType->layout->size,
								elementType->layout->alignment };
						}
					}
					else
					{
						array.arrayCount.reset();
					}
				}
				result = std::move(array);
			}
			else
			{
				SemanticType function;
				function.kind = SemanticTypeKind::Function;
				function.returnType = std::make_shared<SemanticType>(std::move(result));
				function.variadic = suffix.variadic;
				for (auto& parameter : suffix.parameters)
				{
					function.parameterTypes.push_back(std::make_shared<SemanticType>(composeParameterType(parameter)));
				}
				result = std::move(function);
			}
		}
		return result;
	}

	SemanticType SemanticAnalyzer::composeParameterType(ParameterDeclaration& parameter)
	{
		Declarator declarator;
		declarator.pointerDepth = parameter.pointerDepth;
		declarator.directPointerDepth = parameter.directPointerDepth;
		declarator.pointerQualifiers = parameter.pointerQualifiers;
		declarator.suffixes = std::move(parameter.suffixes);
		declarator.nested = std::move(parameter.nested);
		parameter.resolvedType = std::make_shared<SemanticType>(
			composeDeclaratorType(resolveType(parameter.specifiers, {}), declarator));
		parameter.suffixes = std::move(declarator.suffixes);
		parameter.nested = std::move(declarator.nested);
		return *parameter.resolvedType;
	}

	void SemanticAnalyzer::analyzeDeclaration(Declaration& declaration, bool fileScope, bool registerSymbols)
	{
		for (const auto& aggregate : declaration.specifiers.aggregates)
		{
			if (aggregate != nullptr)
			{
				if (aggregate->isDefinition)
				{
					declareTag(*aggregate);
					analyzeAggregate(*aggregate);
				}
				else if (!aggregate->tag.empty() &&
					(findTag(aggregate->tag) == nullptr || declaration.declarators.empty()))
				{
					declareTag(*aggregate);
				}
			}
		}
		const auto type = resolveType(declaration.specifiers, declaration.location);
		if (declaration.declarators.empty() && declaration.specifiers.typedefName.empty())
		{
			return;
		}
		for (auto& item : declaration.declarators)
		{
			const auto validateArrayBounds = [this, fileScope, registerSymbols](const auto& self,
				Declarator& declarator) -> void
			{
				for (auto& suffix : declarator.suffixes)
				{
					if (suffix.kind != DeclaratorSuffix::Kind::Array)
					{
						continue;
					}
					if (suffix.arrayBound != nullptr)
					{
						const auto bound = evaluateConstant(*suffix.arrayBound);
						if ((fileScope || !registerSymbols) && !bound.has_value())
						{
							static_cast<void>(diagnostics_.report(DiagId::InvalidConstantExpression,
								suffix.arrayBound->location));
						}
						else if (bound.has_value() && *bound < 0)
						{
							static_cast<void>(diagnostics_.report(DiagId::InvalidConstantExpression,
								suffix.arrayBound->location));
						}
					}
					else if (!suffix.variableLengthUnspecified && (fileScope || !registerSymbols))
					{
						static_cast<void>(diagnostics_.report(DiagId::InvalidConstantExpression,
							declarator.location));
					}
				}
				if (declarator.nested != nullptr)
				{
					self(self, *declarator.nested);
				}
			};
			validateArrayBounds(validateArrayBounds, item.declarator);
			const auto itemType = composeDeclaratorType(type, item.declarator);
			item.declarator.resolvedType = std::make_shared<SemanticType>(itemType);
			if (!registerSymbols)
			{
				if (item.bitFieldWidth != nullptr)
				{
					static_cast<void>(evaluateConstant(*item.bitFieldWidth));
				}
				continue;
			}
			if (item.declarator.name.empty())
			{
				continue;
			}
			const bool isTypedef = declaration.isTypedef;
			const bool isFunction = itemType.kind == SemanticTypeKind::Function;
			const bool hasExternalLinkage = !isTypedef &&
				(fileScope || hasSpecifier(declaration.specifiers, TokenKind::KwExtern) || isFunction);
			const bool hasInternalLinkage = !isTypedef && fileScope &&
				hasSpecifier(declaration.specifiers, TokenKind::KwStatic);
			if (hasSpecifier(declaration.specifiers, TokenKind::KwStatic) && !fileScope &&
				hasSpecifier(declaration.specifiers, TokenKind::KwExtern))
			{
				static_cast<void>(diagnostics_.report(DiagId::ConflictingDeclaration,
					item.declarator.location, item.declarator.name));
			}
			SemanticSymbol symbol;
			symbol.name = item.declarator.name;
			symbol.type = itemType;
			symbol.kind = isTypedef ? SemanticSymbolKind::Typedef :
				symbol.type.kind == SemanticTypeKind::Function ? SemanticSymbolKind::Function : SemanticSymbolKind::Object;
			if (isTypedef)
			{
				symbol.type.alias = symbol.name;
			}
			symbol.location = item.declarator.location;
			symbol.hasLinkage = hasExternalLinkage || hasInternalLinkage;
			symbol.isTentativeDefinition = fileScope && !isFunction && !isTypedef && item.initializer == nullptr;
			symbol.isDefinition = !isFunction && !isTypedef && item.initializer != nullptr;
			item.declarator.resolvedType = std::make_shared<SemanticType>(symbol.type);
			if (item.initializer != nullptr)
			{
				analyzeInitializer(*item.initializer, symbol.type);
				symbol.isDefinition = !isFunction && !isTypedef;
				symbol.isTentativeDefinition = false;
			}
			declareSymbol(std::move(symbol), fileScope);
		}
	}

	void SemanticAnalyzer::analyzeFunction(FunctionDefinition& function)
	{
		SemanticSymbol functionSymbol;
		functionSymbol.name = function.declarator.name;
		functionSymbol.kind = SemanticSymbolKind::Function;
		functionSymbol.type = composeDeclaratorType(resolveType(function.specifiers, function.location), function.declarator);
		functionSymbol.location = function.location;
		functionSymbol.isDefinition = true;
		functionSymbol.hasLinkage = true;
		function.declarator.resolvedType = std::make_shared<SemanticType>(functionSymbol.type);
		declareSymbol(std::move(functionSymbol), true);

		scopes_.emplace_back();
		tagScopes_.emplace_back();
		if (function.declarator.suffixes.empty() ||
			function.declarator.suffixes.front().kind != DeclaratorSuffix::Kind::Function)
		{
			static_cast<void>(diagnostics_.report(DiagId::InvalidFunctionDeclarator, function.location,
				function.declarator.name));
		}
		else
		{
			for (auto& parameter : function.declarator.suffixes.front().parameters)
			{
				const auto parameterType = composeParameterType(parameter);
				if (!parameter.name.empty())
				{
					SemanticSymbol symbol;
					symbol.name = parameter.name;
					symbol.kind = SemanticSymbolKind::Object;
					symbol.type = parameterType;
					symbol.location = function.location;
					declareSymbol(std::move(symbol), false);
				}
			}
		}
		for (auto& declaration : function.parameterDeclarations)
		{
			analyzeDeclaration(declaration, false);
		}
		for (const auto& aggregate : function.specifiers.aggregates)
		{
			if (aggregate != nullptr)
			{
				declareTag(*aggregate);
				if (aggregate->isDefinition)
				{
					analyzeAggregate(*aggregate);
				}
			}
		}
		if (function.body != nullptr)
		{
			analyzeStatement(*function.body, false);
		}
		scopes_.pop_back();
		tagScopes_.pop_back();
	}

	void SemanticAnalyzer::analyzeStatement(Statement& statement, bool createScope)
	{
		const bool ownsScope = createScope &&
			(statement.kind == StatementKind::Compound || statement.kind == StatementKind::For ||
				statement.kind == StatementKind::Case || statement.kind == StatementKind::Default ||
				statement.kind == StatementKind::Label);
		if (ownsScope)
		{
			scopes_.emplace_back();
			tagScopes_.emplace_back();
		}
		if (statement.kind == StatementKind::Return && statement.expression != nullptr)
		{
			static_cast<void>(analyzeExpression(*statement.expression));
		}
		for (Expression* expression : { statement.expression.get(), statement.secondExpression.get(),
			statement.thirdExpression.get() })
		{
			if (expression != nullptr && statement.kind != StatementKind::Return)
			{
				static_cast<void>(analyzeExpression(*expression));
			}
		}
		for (auto& declaration : statement.declarations)
		{
			analyzeDeclaration(declaration, false);
		}
		for (auto& child : statement.statements)
		{
			if (child != nullptr)
			{
				analyzeStatement(*child);
			}
		}
		if (ownsScope)
		{
			scopes_.pop_back();
			tagScopes_.pop_back();
		}
	}

	void SemanticAnalyzer::analyzeAggregate(AggregateSpecifier& aggregate)
	{
		std::size_t aggregateSize = 0;
		std::size_t aggregateAlignment = 1;
		bool layoutComplete = true;
		aggregate.memberOffsets.clear();
		std::int64_t nextEnumeratorValue = 0;
		for (auto& enumerator : aggregate.enumerators)
		{
			SemanticSymbol symbol;
			symbol.name = enumerator.name;
			symbol.kind = SemanticSymbolKind::Enumerator;
			symbol.type.kind = SemanticTypeKind::Integer;
			symbol.type.scalar = ScalarType::Int;
			symbol.type.layout = target_.layoutOf(ScalarType::Int);
			symbol.location = enumerator.location;
			symbol.constantValue = nextEnumeratorValue;
			if (enumerator.value != nullptr)
			{
				const auto explicitValue = evaluateConstant(*enumerator.value);
				if (explicitValue.has_value())
				{
					nextEnumeratorValue = *explicitValue;
				}
				else
				{
					static_cast<void>(diagnostics_.report(DiagId::InvalidConstantExpression,
						enumerator.location));
				}
			}
			symbol.constantValue = nextEnumeratorValue;
			declareSymbol(std::move(symbol), scopes_.size() == 1);
			++nextEnumeratorValue;
		}
		for (auto& member : aggregate.members)
		{
			analyzeDeclaration(member, false, false);
			for (auto& item : member.declarators)
			{
				if (item.declarator.resolvedType == nullptr || !item.declarator.resolvedType->layout.has_value())
				{
					layoutComplete = false;
					continue;
				}
				const auto layout = *item.declarator.resolvedType->layout;
				aggregateAlignment = std::max(aggregateAlignment, layout.alignment);
				const auto remainder = aggregateSize % layout.alignment;
				const auto padding = remainder == 0 ? 0 : layout.alignment - remainder;
				if (padding > std::numeric_limits<std::size_t>::max() - aggregateSize)
				{
					layoutComplete = false;
					continue;
				}
				const auto offset = aggregate.kind == AggregateKind::Union ? 0 : aggregateSize + padding;
				aggregate.memberOffsets.push_back(offset);
				if (aggregate.kind == AggregateKind::Union)
				{
					aggregateSize = std::max(aggregateSize, layout.size);
				}
				else if (layout.size <= std::numeric_limits<std::size_t>::max() - offset)
				{
					aggregateSize = offset + layout.size;
				}
				else
				{
					layoutComplete = false;
				}
			}
		}
		if (layoutComplete)
		{
			const auto remainder = aggregateSize % aggregateAlignment;
			if (remainder != 0 && aggregateAlignment - remainder <=
				std::numeric_limits<std::size_t>::max() - aggregateSize)
			{
				aggregateSize += aggregateAlignment - remainder;
			}
			else if (remainder != 0)
			{
				layoutComplete = false;
			}
		}
		if (layoutComplete)
		{
			aggregate.size = aggregateSize;
			aggregate.alignment = aggregateAlignment;
		}
		else
		{
			aggregate.size.reset();
		}
	}

	void SemanticAnalyzer::declareSymbol(SemanticSymbol symbol, bool fileScope)
	{
		if (scopes_.empty())
		{
			scopes_.emplace_back();
		}
		auto& scope = scopes_.back();
		const auto found = scope.find(symbol.name);
		if (found != scope.end())
		{
			if (found->second.kind != symbol.kind ||
				(found->second.isDefinition && symbol.isDefinition) ||
				!sameType(found->second.type, symbol.type))
			{
				static_cast<void>(diagnostics_.report(DiagId::ConflictingDeclaration, symbol.location, symbol.name));
				return;
			}
			if (symbol.isDefinition)
			{
				found->second.isDefinition = true;
				found->second.isTentativeDefinition = false;
				found->second.location = symbol.location;
			}
			else if (symbol.isTentativeDefinition && !found->second.isDefinition)
			{
				found->second.isTentativeDefinition = true;
			}
			found->second.hasLinkage = found->second.hasLinkage || symbol.hasLinkage;
			return;
		}
		const auto [inserted, wasInserted] = scope.emplace(symbol.name, symbol);
		static_cast<void>(wasInserted);
		if (fileScope)
		{
			globalSymbols_.push_back(inserted->second);
		}
	}

}
