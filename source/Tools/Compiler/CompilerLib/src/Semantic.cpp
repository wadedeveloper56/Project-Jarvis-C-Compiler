#include "compiler/Semantic.h"

#include <algorithm>
#include <charconv>
#include <limits>
#include <string_view>
#include <vector>

namespace compiler
{
	namespace
	{
		[[nodiscard]] std::size_t stringLiteralCharacterCount(std::string_view text)
		{
			if (text.size() < 2) return 0;
			std::size_t count = 0;
			for (std::size_t index = 1; index + 1 < text.size(); ++index)
			{
				if (text[index] == '\\' && index + 2 < text.size() - 1)
				{
					const auto escaped = text[++index];
					if (escaped == 'x')
					{
						while (index + 1 < text.size() - 1 &&
							((text[index + 1] >= '0' && text[index + 1] <= '9') ||
								(text[index + 1] >= 'a' && text[index + 1] <= 'f') ||
								(text[index + 1] >= 'A' && text[index + 1] <= 'F')))
						{
							++index;
						}
					}
					else if (escaped >= '0' && escaped <= '7')
					{
						for (unsigned digit = 1; digit < 3 && index + 1 < text.size() - 1 &&
							text[index + 1] >= '0' && text[index + 1] <= '7'; ++digit)
						{
							++index;
						}
					}
				}
				++count;
			}
			return count;
		}

		[[nodiscard]] bool isFloatingLiteral(std::string_view text)
		{
			if (text.starts_with("0x") || text.starts_with("0X"))
			{
				return text.find_first_of(".pP") != std::string_view::npos;
			}
			return text.find_first_of(".eE") != std::string_view::npos;
		}

		[[nodiscard]] ScalarType floatingLiteralType(std::string_view text)
		{
			if (!text.empty() && (text.back() == 'f' || text.back() == 'F')) return ScalarType::Float;
			if (!text.empty() && (text.back() == 'l' || text.back() == 'L')) return ScalarType::LongDouble;
			return ScalarType::Double;
		}

		[[nodiscard]] bool hasSpecifier(const DeclarationSpecifiers& specifiers, TokenKind kind)
		{
			return std::find(specifiers.tokens.begin(), specifiers.tokens.end(), kind) != specifiers.tokens.end();
		}

		[[nodiscard]] bool sameType(const SemanticType& left, const SemanticType& right);
		[[nodiscard]] bool sameFunctionPrototypeType(const SemanticType& left, const SemanticType& right);
		[[nodiscard]] bool sameQualifiedType(const SemanticType& left, const SemanticType& right)
		{
			if (left.kind != right.kind || left.scalar != right.scalar || left.isUnsigned != right.isUnsigned ||
				left.isConst != right.isConst)
			{
				return false;
			}
			if (left.kind == SemanticTypeKind::Pointer || left.kind == SemanticTypeKind::Array)
			{
				return left.elementType != nullptr && right.elementType != nullptr &&
					sameQualifiedType(*left.elementType, *right.elementType) &&
					(left.kind != SemanticTypeKind::Array || !left.arrayCount.has_value() || !right.arrayCount.has_value() ||
						left.arrayCount == right.arrayCount);
			}
			if (left.kind == SemanticTypeKind::Function)
			{
				return sameFunctionPrototypeType(left, right);
			}
			return left.kind != SemanticTypeKind::Aggregate || left.aggregate == right.aggregate;
		}
		[[nodiscard]] bool sameFunctionPrototypeType(const SemanticType& left, const SemanticType& right);

		[[nodiscard]] bool isCompleteObjectType(const SemanticType& type)
		{
			return type.kind != SemanticTypeKind::Void && type.kind != SemanticTypeKind::Function &&
				type.kind != SemanticTypeKind::Unknown && type.layout.has_value() && type.layout->size > 0;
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
						!sameType(*left.parameterTypes[index], *right.parameterTypes[index])) return false;
				}
			}
			return left.kind != SemanticTypeKind::Aggregate || left.aggregate == right.aggregate;
		}

		[[nodiscard]] bool sameFunctionPrototypeType(const SemanticType& left, const SemanticType& right)
		{
			if (left.kind != SemanticTypeKind::Function || right.kind != SemanticTypeKind::Function ||
				!left.hasPrototype || !right.hasPrototype || left.returnType == nullptr || right.returnType == nullptr ||
				!sameType(*left.returnType, *right.returnType) || left.parameterTypes.size() != right.parameterTypes.size() ||
				left.variadic != right.variadic)
			{
				return false;
			}
			for (std::size_t index = 0; index < left.parameterTypes.size(); ++index)
			{
				if (left.parameterTypes[index] == nullptr || right.parameterTypes[index] == nullptr) return false;
				const auto& leftParameter = *left.parameterTypes[index];
				const auto& rightParameter = *right.parameterTypes[index];
				if (leftParameter.kind == SemanticTypeKind::Pointer && rightParameter.kind == SemanticTypeKind::Pointer &&
					leftParameter.elementType != nullptr && rightParameter.elementType != nullptr)
				{
					if (!sameQualifiedType(*leftParameter.elementType, *rightParameter.elementType)) return false;
				}
				else if (leftParameter.kind == SemanticTypeKind::Array || rightParameter.kind == SemanticTypeKind::Array ||
					!sameType(leftParameter, rightParameter))
				{
					return false;
				}
			}
			return true;
		}

		[[nodiscard]] bool compatibleFunctionDeclarations(const SemanticType& left, const SemanticType& right)
		{
			if (left.kind != SemanticTypeKind::Function || right.kind != SemanticTypeKind::Function)
			{
				return sameType(left, right);
			}
			if (left.hasPrototype && right.hasPrototype)
			{
				return sameFunctionPrototypeType(left, right);
			}
			if (!left.hasPrototype && !right.hasPrototype)
			{
				return sameType(left, right);
			}
			if (left.returnType == nullptr || right.returnType == nullptr ||
				!sameType(*left.returnType, *right.returnType)) return false;

			const auto& prototype = left.hasPrototype ? left : right;
			const auto& noPrototype = left.hasPrototype ? right : left;
			if (prototype.variadic || !noPrototype.parameterTypes.empty()) return false;
			const bool hasVoidParameter = prototype.parameterTypes.size() == 1 &&
				prototype.parameterTypes.front() != nullptr &&
				prototype.parameterTypes.front()->kind == SemanticTypeKind::Void;
			const auto parameterCount = hasVoidParameter ? 0 : prototype.parameterTypes.size();
			for (std::size_t index = 0; index < parameterCount; ++index)
			{
				if (prototype.parameterTypes[index] == nullptr) return false;
				const auto& parameter = *prototype.parameterTypes[index];
				if (parameter.kind == SemanticTypeKind::Boolean || parameter.kind == SemanticTypeKind::Array ||
					parameter.kind == SemanticTypeKind::Function ||
					(parameter.kind == SemanticTypeKind::Integer && parameter.scalar.has_value() &&
						(*parameter.scalar == ScalarType::Char || *parameter.scalar == ScalarType::Short)) ||
					(parameter.kind == SemanticTypeKind::Floating && parameter.scalar == ScalarType::Float) ||
					(parameter.kind == SemanticTypeKind::Aggregate && parameter.scalar == ScalarType::Int))
				{
					return false;
				}
			}
			return true;
		}

		[[nodiscard]] bool compatiblePointerPointees(const SemanticType& left, const SemanticType& right)
		{
			if (left.kind != SemanticTypeKind::Pointer || right.kind != SemanticTypeKind::Pointer ||
				left.elementType == nullptr || right.elementType == nullptr)
			{
				return false;
			}
			const auto& leftPointee = *left.elementType;
			const auto& rightPointee = *right.elementType;
			if (leftPointee.kind == SemanticTypeKind::Function || rightPointee.kind == SemanticTypeKind::Function)
			{
				return leftPointee.kind == SemanticTypeKind::Function &&
					rightPointee.kind == SemanticTypeKind::Function &&
					compatibleFunctionDeclarations(leftPointee, rightPointee);
			}
			if (leftPointee.kind == SemanticTypeKind::Void || rightPointee.kind == SemanticTypeKind::Void)
			{
				const auto& objectPointee = leftPointee.kind == SemanticTypeKind::Void ? rightPointee : leftPointee;
				return objectPointee.kind != SemanticTypeKind::Function && objectPointee.kind != SemanticTypeKind::Void;
			}
			return sameType(leftPointee, rightPointee);
		}

		[[nodiscard]] bool isCompleteObjectPointer(const SemanticType& type)
		{
			return type.kind == SemanticTypeKind::Pointer && type.elementType != nullptr &&
				isCompleteObjectType(*type.elementType);
		}

		[[nodiscard]] bool isArithmeticType(const SemanticType& type)
		{
			return type.kind == SemanticTypeKind::Boolean || type.kind == SemanticTypeKind::Integer ||
				type.kind == SemanticTypeKind::Floating ||
				(type.kind == SemanticTypeKind::Aggregate && type.scalar == ScalarType::Int);
		}

		[[nodiscard]] bool isIntegerType(const SemanticType& type)
		{
			return type.kind == SemanticTypeKind::Integer || type.kind == SemanticTypeKind::Boolean ||
				(type.kind == SemanticTypeKind::Aggregate && type.scalar == ScalarType::Int);
		}

		[[nodiscard]] bool isAssignmentCompatible(const SemanticType& destination, const SemanticType& source,
			const std::optional<std::int64_t>& sourceConstant)
		{
			if (destination.kind == SemanticTypeKind::Pointer && destination.elementType != nullptr &&
				destination.elementType->kind == SemanticTypeKind::Function && source.kind == SemanticTypeKind::Function)
			{
				return compatibleFunctionDeclarations(*destination.elementType, source);
			}
			if (isArithmeticType(destination) && isArithmeticType(source)) return true;
			if (destination.kind == SemanticTypeKind::Aggregate && source.kind == SemanticTypeKind::Aggregate)
			{
				return destination.aggregate != nullptr && destination.aggregate == source.aggregate;
			}
			if (destination.kind != SemanticTypeKind::Pointer || source.kind != SemanticTypeKind::Pointer ||
				destination.elementType == nullptr || source.elementType == nullptr)
			{
				return destination.kind == SemanticTypeKind::Pointer && destination.elementType != nullptr &&
					isIntegerType(source) && sourceConstant == std::optional<std::int64_t>{ 0 };
			}
			const auto& destinationPointee = *destination.elementType;
			const auto& sourcePointee = *source.elementType;
			if (sourcePointee.isConst && !destinationPointee.isConst) return false;
			if (destinationPointee.kind == SemanticTypeKind::Void || sourcePointee.kind == SemanticTypeKind::Void)
			{
				return destinationPointee.kind != SemanticTypeKind::Function &&
					sourcePointee.kind != SemanticTypeKind::Function;
			}
			if (destinationPointee.kind != sourcePointee.kind) return false;
			if (destinationPointee.kind == SemanticTypeKind::Aggregate)
			{
				return destinationPointee.aggregate != nullptr &&
					destinationPointee.aggregate == sourcePointee.aggregate;
			}
			if (destinationPointee.kind == SemanticTypeKind::Function)
			{
				return compatibleFunctionDeclarations(destinationPointee, sourcePointee);
			}
			return destinationPointee.kind == SemanticTypeKind::Integer ||
				destinationPointee.kind == SemanticTypeKind::Boolean ||
				destinationPointee.kind == SemanticTypeKind::Floating ?
				destinationPointee.scalar == sourcePointee.scalar &&
					destinationPointee.isUnsigned == sourcePointee.isUnsigned : false;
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
			if (isFloatingLiteral(expression.text))
			{
				SemanticType literalType;
				literalType.kind = SemanticTypeKind::Floating;
				literalType.scalar = floatingLiteralType(expression.text);
				literalType.layout = target_.layoutOf(*literalType.scalar);
				expression.constantValue.reset();
				expression.resolvedType = std::make_shared<SemanticType>(std::move(literalType));
				return std::nullopt;
			}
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
		const auto analyze = [this](const auto& self, Initializer& current, const SemanticType& currentType,
			bool designatorResolved) -> void
		{
			if (!designatorResolved && !current.designators.empty())
			{
				const SemanticType* designatedType = &currentType;
				bool validDesignator = true;
				for (auto& designator : current.designators)
				{
					if (designator.kind == DesignatorKind::Array)
					{
						const auto index = designator.index != nullptr ? evaluateConstant(*designator.index) : std::nullopt;
						if (index.has_value() && *index >= 0 && designatedType->kind == SemanticTypeKind::Array &&
							designatedType->elementType != nullptr &&
							(!designatedType->arrayCount.has_value() ||
								static_cast<std::uint64_t>(*index) < *designatedType->arrayCount))
						{
							designatedType = designatedType->elementType.get();
						}
						else
						{
							if (designator.index == nullptr || !index.has_value())
							{
								static_cast<void>(diagnostics_.report(DiagId::InvalidConstantExpression,
									designator.index != nullptr ? designator.index->location : current.location));
							}
							static_cast<void>(diagnostics_.report(DiagId::InvalidInitializer, current.location,
								"array designator"));
							validDesignator = false;
							break;
						}
					}
					else if (designatedType->kind == SemanticTypeKind::Aggregate && designatedType->aggregate != nullptr)
					{
						const SemanticType* memberType = nullptr;
						for (const auto& memberDeclaration : designatedType->aggregate->members)
						{
							for (const auto& member : memberDeclaration.declarators)
							{
								if (member.declarator.name == designator.member && member.declarator.resolvedType != nullptr)
								{
									memberType = member.declarator.resolvedType.get();
									break;
								}
							}
							if (memberType != nullptr) break;
						}
						if (memberType != nullptr)
						{
							designatedType = memberType;
						}
						else
						{
							static_cast<void>(diagnostics_.report(DiagId::InvalidInitializer, current.location,
								"member designator"));
							validDesignator = false;
							break;
						}
					}
					else
					{
						static_cast<void>(diagnostics_.report(DiagId::InvalidInitializer, current.location,
							"designator"));
						validDesignator = false;
						break;
					}
				}
				if (validDesignator)
				{
					self(self, current, *designatedType, true);
				}
				else if (current.expression != nullptr)
				{
					static_cast<void>(analyzeExpression(*current.expression));
				}
				return;
			}
			if (current.expression != nullptr)
			{
				static_cast<void>(analyzeExpression(*current.expression));
				if (currentType.kind == SemanticTypeKind::Array &&
					current.expression->kind == ExpressionKind::StringLiteral)
				{
					const auto* elementType = currentType.elementType.get();
					const bool isCharacterArray = elementType != nullptr &&
						elementType->kind == SemanticTypeKind::Integer && elementType->scalar == ScalarType::Char;
					const auto stringSize = stringLiteralCharacterCount(current.expression->text) + 1;
					if (!isCharacterArray || (currentType.arrayCount.has_value() &&
						*currentType.arrayCount < stringSize - 1))
					{
						static_cast<void>(diagnostics_.report(DiagId::InvalidInitializer, current.location,
							"string array"));
					}
					return;
				}
				if ((currentType.kind == SemanticTypeKind::Boolean || currentType.kind == SemanticTypeKind::Integer ||
					currentType.kind == SemanticTypeKind::Floating || currentType.kind == SemanticTypeKind::Pointer) &&
					current.expression->resolvedType != nullptr &&
					!isAssignmentCompatible(currentType, *current.expression->resolvedType,
						evaluateConstant(*current.expression)))
				{
					static_cast<void>(diagnostics_.report(DiagId::InvalidAssignmentConversion, current.location));
				}
			}
			if (current.expression == nullptr && current.elements.empty())
			{
				static_cast<void>(diagnostics_.report(DiagId::InvalidInitializer, current.location, "empty list"));
			}
			if (currentType.kind == SemanticTypeKind::Array && currentType.arrayCount.has_value() &&
				current.elements.size() > *currentType.arrayCount &&
				std::all_of(current.elements.begin(), current.elements.end(),
					[](const Initializer& element) { return element.designators.empty(); }))
			{
				static_cast<void>(diagnostics_.report(DiagId::InvalidInitializer, current.location, "array"));
			}
			if (currentType.kind != SemanticTypeKind::Array && currentType.kind != SemanticTypeKind::Aggregate &&
				current.elements.size() > 1)
			{
				static_cast<void>(diagnostics_.report(DiagId::InvalidInitializer, current.location, "scalar"));
			}
			if (currentType.kind == SemanticTypeKind::Aggregate && currentType.aggregate != nullptr)
			{
				const bool isUnion = currentType.aggregate->kind == AggregateKind::Union;
				if (isUnion && current.elements.size() > 1)
				{
					static_cast<void>(diagnostics_.report(DiagId::InvalidInitializer, current.location, "union"));
				}
				std::vector<const SemanticType*> memberTypes;
				std::vector<std::string_view> memberNames;
				for (const auto& memberDeclaration : currentType.aggregate->members)
				{
					for (const auto& member : memberDeclaration.declarators)
					{
						if (member.declarator.resolvedType != nullptr)
						{
							memberTypes.push_back(member.declarator.resolvedType.get());
							memberNames.push_back(member.declarator.name);
						}
					}
				}
				const auto allowedCount = isUnion ?
					std::min<std::size_t>(memberTypes.size(), 1) : memberTypes.size();
				if (isUnion &&
					std::any_of(current.elements.begin(), current.elements.end(),
						[](const Initializer& element) { return !element.designators.empty(); }))
				{
					for (auto& element : current.elements)
					{
						self(self, element, currentType, false);
					}
					return;
				}
				std::size_t memberCursor = 0;
				for (auto& element : current.elements)
				{
					if (!element.designators.empty())
					{
						if (element.designators.front().kind == DesignatorKind::Member && !isUnion)
						{
							const auto member = std::find(memberNames.begin(), memberNames.end(),
								element.designators.front().member);
							if (member != memberNames.end())
							{
								memberCursor = static_cast<std::size_t>(member - memberNames.begin()) + 1;
							}
						}
						self(self, element, currentType, false);
						continue;
					}
					if (memberCursor >= allowedCount)
					{
						if (!isUnion)
						{
							static_cast<void>(diagnostics_.report(DiagId::InvalidInitializer, element.location, "struct"));
						}
						self(self, element, currentType, true);
						continue;
					}
					self(self, element, *memberTypes[memberCursor], false);
					++memberCursor;
				}
				return;
			}
			const SemanticType* elementType = currentType.kind == SemanticTypeKind::Array && currentType.elementType != nullptr ?
				currentType.elementType.get() : &currentType;
			for (auto& element : current.elements)
			{
				self(self, element, element.designators.empty() ? *elementType : currentType, false);
			}
		};
		analyze(analyze, initializer, type, false);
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
			if (isCompleteObjectType(operandType))
			{
				expression.constantValue = static_cast<std::int64_t>(operandType.layout->size);
				value.constant = expression.constantValue;
			}
			else
			{
				static_cast<void>(diagnostics_.report(DiagId::InvalidSizeofOperand, expression.location));
			}
			value.type = SemanticType{};
			value.type.kind = SemanticTypeKind::Integer;
			value.type.scalar = target_.architecture() == TargetArch::Masm64 ?
				ScalarType::LongLong : ScalarType::Int;
			value.type.isUnsigned = true;
			value.type.layout = target_.layoutOf(*value.type.scalar);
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
			stringType.arrayCount = stringLiteralCharacterCount(expression.text) + 1;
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
				return isArithmeticType(type);
			};
			const auto isBinaryIntegerType = [](const SemanticType& type)
			{
				return isIntegerType(type);
			};
			const auto isBinaryScalarType = [](const SemanticType& type)
			{
				return isArithmeticType(type) || type.kind == SemanticTypeKind::Pointer;
			};
			const auto isModifiableLvalue = [this](const Expression& candidate)
			{
				if (candidate.resolvedType == nullptr || candidate.resolvedType->kind == SemanticTypeKind::Array ||
					candidate.resolvedType->kind == SemanticTypeKind::Function ||
					candidate.resolvedType->kind == SemanticTypeKind::Void || candidate.resolvedType->isConst)
				{
					return false;
				}
				if (candidate.kind == ExpressionKind::Identifier)
				{
					const auto* symbol = findSymbol(candidate.resolvedSymbol.empty() ? candidate.text : candidate.resolvedSymbol);
					return symbol != nullptr && symbol->kind == SemanticSymbolKind::Object;
				}
				return candidate.kind == ExpressionKind::Member || candidate.kind == ExpressionKind::Subscript ||
					(candidate.kind == ExpressionKind::Unary && candidate.operation == TokenKind::Star) ||
					candidate.kind == ExpressionKind::CompoundLiteral;
			};
			const auto integerRank = [](const SemanticType& type)
			{
				if (type.kind == SemanticTypeKind::Aggregate && type.scalar == ScalarType::Int) return 3;
				if (type.kind == SemanticTypeKind::Boolean || !type.scalar.has_value()) return 0;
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
			const auto promoteIntegerType = [this, &integerRank](const SemanticType& type)
			{
				if (integerRank(type) < 3 || type.kind == SemanticTypeKind::Aggregate)
				{
					SemanticType promoted;
					promoted.kind = SemanticTypeKind::Integer;
					promoted.scalar = ScalarType::Int;
					promoted.layout = target_.layoutOf(ScalarType::Int);
					const auto sourceLayout = type.layout;
					const auto intLayout = target_.layoutOf(ScalarType::Int);
					promoted.isUnsigned = type.isUnsigned && sourceLayout.has_value() && intLayout.has_value() &&
						sourceLayout->size >= intLayout->size;
					return promoted;
				}
				return type;
			};
			const auto arithmeticCommonType = [this, &integerRank, &promoteIntegerType](
				const SemanticType& left, const SemanticType& right) -> SemanticType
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
					return floatingRank(left) >= floatingRank(right) ? left : right;
				}
				const auto promotedLeft = promoteIntegerType(left);
				const auto promotedRight = promoteIntegerType(right);
				const auto leftRank = integerRank(promotedLeft);
				const auto rightRank = integerRank(promotedRight);
				if (promotedLeft.isUnsigned == promotedRight.isUnsigned)
				{
					return leftRank >= rightRank ? promotedLeft : promotedRight;
				}
				const auto& unsignedType = promotedLeft.isUnsigned ? promotedLeft : promotedRight;
				const auto& signedType = promotedLeft.isUnsigned ? promotedRight : promotedLeft;
				if (integerRank(unsignedType) >= integerRank(signedType)) return unsignedType;
				if (unsignedType.layout.has_value() && signedType.layout.has_value() &&
					signedType.layout->size > unsignedType.layout->size)
				{
					return signedType;
				}
				SemanticType unsignedResult = signedType;
				unsignedResult.isUnsigned = true;
				return unsignedResult;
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
								const auto& baseType = *expression.operands.front()->resolvedType;
								const bool hasConstAggregate = expression.operation == TokenKind::Arrow &&
									baseType.kind == SemanticTypeKind::Pointer && baseType.elementType != nullptr &&
									baseType.elementType->isConst;
								if ((expression.operation == TokenKind::Dot && baseType.isConst) || hasConstAggregate)
								{
									value.type.isConst = true;
								}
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
						type.kind == SemanticTypeKind::Floating ||
						(type.kind == SemanticTypeKind::Aggregate && type.scalar == ScalarType::Int);
				};
				const auto isUnaryScalarType = [&isUnaryArithmeticType](const SemanticType& type)
				{
					return isUnaryArithmeticType(type) || type.kind == SemanticTypeKind::Pointer;
				};
				const auto isAddressableLvalue = [this](const Expression& candidate)
				{
					if (candidate.kind == ExpressionKind::Identifier)
					{
						const auto* symbol = findSymbol(candidate.resolvedSymbol.empty() ? candidate.text : candidate.resolvedSymbol);
						return symbol != nullptr &&
							(symbol->kind == SemanticSymbolKind::Object || symbol->kind == SemanticSymbolKind::Function);
					}
					return candidate.kind == ExpressionKind::Member || candidate.kind == ExpressionKind::Subscript ||
						(candidate.kind == ExpressionKind::Unary && candidate.operation == TokenKind::Star) ||
						candidate.kind == ExpressionKind::CompoundLiteral;
				};
				bool validOperand = true;
				if (expression.operation == TokenKind::Ampersand)
				{
					validOperand = isAddressableLvalue(operand) || operand.typeName != nullptr ||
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
					if (validOperand)
					{
						value.type = operandType.kind == SemanticTypeKind::Boolean ||
							operandType.kind == SemanticTypeKind::Integer ||
							(operandType.kind == SemanticTypeKind::Aggregate && operandType.scalar == ScalarType::Int) ?
							promoteIntegerType(operandType) : operandType;
					}
					else static_cast<void>(diagnostics_.report(DiagId::InvalidUnaryOperand, expression.location,
						expression.operation == TokenKind::Plus ? "+" : "-"));
				}
				else if (expression.operation == TokenKind::Tilde)
				{
					validOperand = operandType.kind == SemanticTypeKind::Integer ||
						operandType.kind == SemanticTypeKind::Boolean ||
						(operandType.kind == SemanticTypeKind::Aggregate && operandType.scalar == ScalarType::Int);
					if (validOperand) value.type = promoteIntegerType(operandType);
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
					validOperand = isModifiableLvalue(operand) &&
						(isUnaryArithmeticType(operandType) || isCompleteObjectPointer(operandType));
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
				const bool validOperand = isModifiableLvalue(operand) &&
					(isPostfixArithmeticType(operandType) || isCompleteObjectPointer(operandType));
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
				expression.operands[0] != nullptr && expression.operands[1] != nullptr &&
				expression.operands[0]->resolvedType != nullptr && expression.operands[1]->resolvedType != nullptr)
			{
				const auto& leftType = *expression.operands[0]->resolvedType;
				const auto& rightType = *expression.operands[1]->resolvedType;
				const auto isSubscriptBase = [](const SemanticType& type)
				{
					return (type.kind == SemanticTypeKind::Array || type.kind == SemanticTypeKind::Pointer) &&
						type.elementType != nullptr;
				};
				const SemanticType* baseType = nullptr;
				if (isSubscriptBase(leftType) && isIntegerType(rightType))
				{
					baseType = &leftType;
				}
				else if (isIntegerType(leftType) && isSubscriptBase(rightType))
				{
					baseType = &rightType;
				}
				if (baseType != nullptr && isCompleteObjectType(*baseType->elementType))
				{
					value.type = *baseType->elementType;
					value.isLValue = true;
				}
				else
				{
					static_cast<void>(diagnostics_.report(DiagId::InvalidBinaryOperands, expression.location, "[]"));
				}
			}
			else if (expression.kind == ExpressionKind::Call && !expression.operands.empty() &&
				expression.operands.front() != nullptr && expression.operands.front()->resolvedType != nullptr)
			{
				expression.callArgumentTypes.clear();
				expression.callArgumentTypes.resize(expression.operands.size() - 1);
				const auto& callee = *expression.operands.front()->resolvedType;
				const SemanticType* functionType = callee.kind == SemanticTypeKind::Function ? &callee :
					callee.kind == SemanticTypeKind::Pointer && callee.elementType != nullptr &&
					callee.elementType->kind == SemanticTypeKind::Function ? callee.elementType.get() : nullptr;
				if (functionType != nullptr)
				{
					const auto argumentCount = expression.operands.size() - 1;
					const bool hasPrototype = functionType->hasPrototype;
					const bool hasVoidParameter = functionType->parameterTypes.size() == 1 &&
						functionType->parameterTypes.front() != nullptr &&
						functionType->parameterTypes.front()->kind == SemanticTypeKind::Void;
					const auto parameterCount = hasPrototype ?
						(hasVoidParameter ? 0 : functionType->parameterTypes.size()) : 0;
					bool validArguments = !hasPrototype || (functionType->variadic ?
						argumentCount >= parameterCount : argumentCount == parameterCount);
					const auto checkedCount = hasPrototype ? std::min(argumentCount, parameterCount) : 0;
					for (std::size_t index = 0; index < checkedCount; ++index)
					{
						const auto& argument = expression.operands[index + 1];
						if (argument == nullptr || argument->resolvedType == nullptr ||
							functionType->parameterTypes[index] == nullptr)
						{
							validArguments = false;
							continue;
						}
						const auto argumentConstant = evaluateConstant(*argument);
						const SemanticType* argumentType = argument->resolvedType.get();
						SemanticType decayedType;
						if (argumentType->kind == SemanticTypeKind::Array && argumentType->elementType != nullptr)
						{
							decayedType.kind = SemanticTypeKind::Pointer;
							decayedType.scalar = ScalarType::Pointer;
							decayedType.layout = target_.layoutOf(ScalarType::Pointer);
							decayedType.elementType = argumentType->elementType;
							argumentType = &decayedType;
						}
						else if (argumentType->kind == SemanticTypeKind::Function)
						{
							decayedType.kind = SemanticTypeKind::Pointer;
							decayedType.scalar = ScalarType::Pointer;
							decayedType.layout = target_.layoutOf(ScalarType::Pointer);
							decayedType.elementType = argument->resolvedType;
							argumentType = &decayedType;
						}
						if (!isAssignmentCompatible(*functionType->parameterTypes[index], *argumentType,
							argumentConstant))
						{
							validArguments = false;
						}
					}
					if (functionType->variadic || !hasPrototype)
					{
						const auto firstPromotedArgument = hasPrototype ? parameterCount : 0;
						for (std::size_t index = firstPromotedArgument; index < argumentCount; ++index)
						{
							const auto& argument = expression.operands[index + 1];
							if (argument == nullptr || argument->resolvedType == nullptr ||
								argument->resolvedType->kind == SemanticTypeKind::Void)
							{
								validArguments = false;
								continue;
							}
							SemanticType promotedType = *argument->resolvedType;
							bool needsPromotion = false;
							if (promotedType.kind == SemanticTypeKind::Array && promotedType.elementType != nullptr)
							{
								needsPromotion = true;
								SemanticType pointer;
								pointer.kind = SemanticTypeKind::Pointer;
								pointer.scalar = ScalarType::Pointer;
								pointer.layout = target_.layoutOf(ScalarType::Pointer);
								pointer.elementType = promotedType.elementType;
								promotedType = std::move(pointer);
							}
							else if (promotedType.kind == SemanticTypeKind::Function)
							{
								needsPromotion = true;
								SemanticType pointer;
								pointer.kind = SemanticTypeKind::Pointer;
								pointer.scalar = ScalarType::Pointer;
								pointer.layout = target_.layoutOf(ScalarType::Pointer);
								pointer.elementType = argument->resolvedType;
								promotedType = std::move(pointer);
							}
							else if (promotedType.kind == SemanticTypeKind::Floating &&
								promotedType.scalar == ScalarType::Float)
							{
								needsPromotion = true;
								promotedType.scalar = ScalarType::Double;
								promotedType.layout = target_.layoutOf(ScalarType::Double);
							}
							else if (promotedType.kind == SemanticTypeKind::Boolean ||
								(promotedType.kind == SemanticTypeKind::Integer && promotedType.scalar.has_value() &&
									(*promotedType.scalar == ScalarType::Char || *promotedType.scalar == ScalarType::Short)) ||
								(promotedType.kind == SemanticTypeKind::Aggregate && promotedType.scalar == ScalarType::Int))
							{
								needsPromotion = true;
								const auto sourceLayout = promotedType.layout;
								const auto intLayout = target_.layoutOf(ScalarType::Int);
								promotedType.kind = SemanticTypeKind::Integer;
								promotedType.scalar = ScalarType::Int;
								promotedType.layout = intLayout;
								promotedType.isUnsigned = promotedType.isUnsigned && sourceLayout.has_value() &&
									intLayout.has_value() && sourceLayout->size >= intLayout->size;
							}
							if (needsPromotion)
							{
								expression.callArgumentTypes[index] =
									std::make_shared<SemanticType>(std::move(promotedType));
							}
						}
					}
					if (!validArguments)
					{
						static_cast<void>(diagnostics_.report(DiagId::InvalidCallArguments, expression.location));
					}
				}
				if (functionType != nullptr && functionType->returnType != nullptr)
				{
					value.type = *functionType->returnType;
				}
			}
			else if (expression.kind == ExpressionKind::Conditional && expression.operands.size() == 3 &&
				std::all_of(expression.operands.begin(), expression.operands.end(),
					[](const ExpressionPtr& operand) { return operand != nullptr && operand->resolvedType != nullptr; }))
			{
				const auto& conditionType = *expression.operands[0]->resolvedType;
				const auto& trueType = *expression.operands[1]->resolvedType;
				const auto& falseType = *expression.operands[2]->resolvedType;
				const bool validCondition = isBinaryScalarType(conditionType);
				bool validAlternatives = true;
				if (isArithmeticType(trueType) && isArithmeticType(falseType))
				{
					value.type = arithmeticCommonType(trueType, falseType);
				}
				else if (trueType.kind == SemanticTypeKind::Void && falseType.kind == SemanticTypeKind::Void)
				{
					value.type = trueType;
				}
				else if (trueType.kind == SemanticTypeKind::Pointer && falseType.kind == SemanticTypeKind::Pointer &&
					compatiblePointerPointees(trueType, falseType))
				{
					const auto& truePointee = *trueType.elementType;
					const auto& falsePointee = *falseType.elementType;
					if (truePointee.kind == SemanticTypeKind::Void)
					{
						value.type = trueType;
					}
					else if (falsePointee.kind == SemanticTypeKind::Void)
					{
						value.type = falseType;
					}
					else
					{
						value.type = trueType;
					}
					value.type.elementType = std::make_shared<SemanticType>(*value.type.elementType);
					value.type.elementType->isConst = truePointee.isConst || falsePointee.isConst;
				}
				else if (trueType.kind == SemanticTypeKind::Pointer && isIntegerType(falseType) &&
					evaluateConstant(*expression.operands[2]) == 0)
				{
					value.type = trueType;
				}
				else if (isIntegerType(trueType) && falseType.kind == SemanticTypeKind::Pointer &&
					evaluateConstant(*expression.operands[1]) == 0)
				{
					value.type = falseType;
				}
				else if (trueType.kind == SemanticTypeKind::Aggregate && falseType.kind == SemanticTypeKind::Aggregate &&
					sameType(trueType, falseType))
				{
					value.type = trueType;
				}
				else
				{
					validAlternatives = false;
				}
				if (!validCondition || !validAlternatives)
				{
					static_cast<void>(diagnostics_.report(DiagId::InvalidBinaryOperands, expression.location, "?:"));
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
				case TokenKind::Star:
				case TokenKind::Slash:
					validOperands = isBinaryArithmeticType(leftType) && isBinaryArithmeticType(rightType);
					if (validOperands) value.type = arithmeticCommonType(leftType, rightType);
					break;
				case TokenKind::Plus:
					validOperands = isBinaryArithmeticType(leftType) && isBinaryArithmeticType(rightType);
					if (validOperands)
					{
						value.type = arithmeticCommonType(leftType, rightType);
					}
					else if (isCompleteObjectPointer(leftType) && isBinaryIntegerType(rightType))
					{
						validOperands = true;
						value.type = leftType;
					}
					else if (isBinaryIntegerType(leftType) && isCompleteObjectPointer(rightType))
					{
						validOperands = true;
						value.type = rightType;
					}
					break;
				case TokenKind::Minus:
					validOperands = isBinaryArithmeticType(leftType) && isBinaryArithmeticType(rightType);
					if (validOperands)
					{
						value.type = arithmeticCommonType(leftType, rightType);
					}
					else if (leftType.kind == SemanticTypeKind::Pointer && isBinaryIntegerType(rightType))
					{
						validOperands = isCompleteObjectPointer(leftType);
						if (validOperands) value.type = leftType;
					}
					else if (isCompleteObjectPointer(leftType) && isCompleteObjectPointer(rightType))
					{
						validOperands = sameType(*leftType.elementType, *rightType.elementType);
						if (validOperands)
						{
							value.type.kind = SemanticTypeKind::Integer;
						value.type.scalar = target_.architecture() == TargetArch::Masm16 ? ScalarType::Int :
							target_.architecture() == TargetArch::Masm32 ? ScalarType::Long : ScalarType::LongLong;
							value.type.layout = target_.layoutOf(*value.type.scalar);
						}
					}
					else
					{
						validOperands = false;
					}
					break;
				case TokenKind::Percent:
				case TokenKind::Ampersand:
				case TokenKind::Pipe:
				case TokenKind::Caret:
					validOperands = isBinaryIntegerType(leftType) && isBinaryIntegerType(rightType);
					if (validOperands) value.type = arithmeticCommonType(leftType, rightType);
					break;
				case TokenKind::ShiftLeft:
				case TokenKind::ShiftRight:
					validOperands = isBinaryIntegerType(leftType) && isBinaryIntegerType(rightType);
					if (validOperands)
					{
						value.type = promoteIntegerType(leftType);
						const auto shiftCount = evaluateConstant(*expression.operands[1]);
						if (shiftCount.has_value() && value.type.layout.has_value() && *shiftCount >= 0)
						{
							const auto widthInBytes = value.type.layout->size;
						if (widthInBytes <= static_cast<std::size_t>(std::numeric_limits<std::int64_t>::max() / 8) &&
							static_cast<std::uint64_t>(*shiftCount) >= widthInBytes * 8)
						{
							validOperands = false;
						}
						}
						else if (shiftCount.has_value() && *shiftCount < 0)
						{
							validOperands = false;
						}
						if (validOperands && expression.operation == TokenKind::ShiftLeft &&
							!value.type.isUnsigned)
						{
							const auto leftValue = evaluateConstant(*expression.operands[0]);
						if (leftValue.has_value() && *leftValue < 0)
							validOperands = false;
						else if (leftValue.has_value() && shiftCount.has_value() &&
							value.type.layout.has_value())
						{
							const auto resultBits = value.type.layout->size * 8;
							if (resultBits == 0 || resultBits > 64)
							{
								validOperands = false;
							}
							else
							{
								const auto maxSigned = (std::uint64_t{ 1 } << (resultBits - 1)) - 1;
								const auto count = static_cast<unsigned>(*shiftCount);
								if (count >= resultBits ||
									static_cast<std::uint64_t>(*leftValue) > (maxSigned >> count))
								{
									validOperands = false;
								}
							}
						}
					}
					}
					break;
				case TokenKind::Less:
				case TokenKind::Greater:
				case TokenKind::LessEqual:
				case TokenKind::GreaterEqual:
					validOperands = isBinaryArithmeticType(leftType) && isBinaryArithmeticType(rightType);
					if (validOperands)
					{
						expression.comparisonIsUnsigned = arithmeticCommonType(leftType, rightType).isUnsigned;
					}
					if (!validOperands)
					{
						validOperands = leftType.kind == SemanticTypeKind::Pointer && rightType.kind == SemanticTypeKind::Pointer &&
							leftType.elementType != nullptr && rightType.elementType != nullptr &&
							leftType.elementType->kind != SemanticTypeKind::Void &&
							leftType.elementType->kind != SemanticTypeKind::Function &&
							leftType.elementType->kind != SemanticTypeKind::Unknown &&
							rightType.elementType->kind != SemanticTypeKind::Void &&
							rightType.elementType->kind != SemanticTypeKind::Function &&
							rightType.elementType->kind != SemanticTypeKind::Unknown &&
							compatiblePointerPointees(leftType, rightType);
						if (validOperands) expression.comparisonIsUnsigned = true;
					}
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
						compatiblePointerPointees(leftType, rightType);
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
			else if (isAssignment && expression.operands.size() == 2 && expression.operands[0] != nullptr &&
				expression.operands[1] != nullptr && expression.operands[0]->resolvedType != nullptr &&
				expression.operands[1]->resolvedType != nullptr)
			{
				const auto& left = *expression.operands[0];
				const auto& leftType = *left.resolvedType;
				if (!isModifiableLvalue(left))
				{
					static_cast<void>(diagnostics_.report(DiagId::InvalidAssignmentTarget, expression.location));
				}
				else if (expression.operation == TokenKind::Assign)
				{
					auto& right = *expression.operands[1];
					if (isAssignmentCompatible(leftType, *right.resolvedType, evaluateConstant(right)))
					{
						value.type = leftType;
					}
					else
					{
						static_cast<void>(diagnostics_.report(DiagId::InvalidAssignmentConversion, expression.location));
					}
				}
				else
				{
					const auto& right = *expression.operands[1]->resolvedType;
					bool validOperands = false;
					SemanticType operationType;
					switch (expression.operation)
					{
					case TokenKind::AddAssign:
					case TokenKind::SubtractAssign:
						if (isBinaryArithmeticType(leftType) && isBinaryArithmeticType(right))
						{
							validOperands = true;
							operationType = arithmeticCommonType(leftType, right);
						}
						else if (leftType.kind == SemanticTypeKind::Pointer && leftType.elementType != nullptr &&
							isBinaryIntegerType(right))
						{
							const auto& pointedType = *leftType.elementType;
						validOperands = pointedType.kind != SemanticTypeKind::Void &&
							pointedType.kind != SemanticTypeKind::Function &&
							pointedType.kind != SemanticTypeKind::Unknown &&
							pointedType.layout.has_value() && pointedType.layout->size > 0;
						}
						break;
					case TokenKind::MultiplyAssign:
					case TokenKind::DivideAssign:
						validOperands = isBinaryArithmeticType(leftType) && isBinaryArithmeticType(right);
						if (validOperands) operationType = arithmeticCommonType(leftType, right);
						break;
					case TokenKind::ModuloAssign:
					case TokenKind::AndAssign:
					case TokenKind::OrAssign:
					case TokenKind::XorAssign:
						validOperands = isBinaryIntegerType(leftType) && isBinaryIntegerType(right);
						if (validOperands) operationType = arithmeticCommonType(leftType, right);
						break;
					case TokenKind::ShiftLeftAssign:
					case TokenKind::ShiftRightAssign:
						validOperands = isBinaryIntegerType(leftType) && isBinaryIntegerType(right);
						if (validOperands) operationType = promoteIntegerType(leftType);
						break;
					default:
						break;
					}
					if (validOperands)
					{
						value.type = leftType;
						if (operationType.kind != SemanticTypeKind::Unknown)
						{
							expression.compoundOperationType = std::make_shared<SemanticType>(std::move(operationType));
						}
					}
					else static_cast<void>(diagnostics_.report(DiagId::InvalidBinaryOperands, expression.location,
						std::to_string(static_cast<int>(expression.operation))));
				}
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
			SemanticType typedefType = symbol->type;
			typedefType.isConst = typedefType.isConst || hasSpecifier(specifiers, TokenKind::KwConst);
			return typedefType;
		}
		result.isConst = hasSpecifier(specifiers, TokenKind::KwConst);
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
					if (bound.has_value() && *bound <= 0)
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
				function.hasPrototype = suffix.hasParameterTypeList && !suffix.oldStyleIdentifierList;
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
		auto parameterType = *parameter.resolvedType;
		if (parameterType.kind == SemanticTypeKind::Array && parameterType.elementType != nullptr)
		{
			SemanticType pointer;
			pointer.kind = SemanticTypeKind::Pointer;
			pointer.scalar = ScalarType::Pointer;
			pointer.layout = target_.layoutOf(ScalarType::Pointer);
			pointer.elementType = parameterType.elementType;
			parameterType = std::move(pointer);
		}
		parameter.suffixes = std::move(declarator.suffixes);
		parameter.nested = std::move(declarator.nested);
		return parameterType;
	}

	void SemanticAnalyzer::analyzeDeclaration(Declaration& declaration, bool fileScope, bool registerSymbols)
	{
		const auto storageClassCount = std::count_if(declaration.specifiers.tokens.begin(),
			declaration.specifiers.tokens.end(), [](TokenKind kind)
			{
				return kind == TokenKind::KwAuto || kind == TokenKind::KwExtern || kind == TokenKind::KwRegister ||
					kind == TokenKind::KwStatic || kind == TokenKind::KwTypedef;
			});
		if (storageClassCount > 1)
		{
			static_cast<void>(diagnostics_.report(DiagId::InvalidTypeSpecifierCombination, declaration.location));
		}
		if (fileScope && (hasSpecifier(declaration.specifiers, TokenKind::KwAuto) ||
			hasSpecifier(declaration.specifiers, TokenKind::KwRegister)))
		{
			static_cast<void>(diagnostics_.report(DiagId::InvalidTypeSpecifierCombination, declaration.location));
		}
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
		const auto containsVariableLengthArray = [this](const auto& self, const Declarator& declarator) -> bool
		{
			for (const auto& suffix : declarator.suffixes)
			{
				if (suffix.kind == DeclaratorSuffix::Kind::Array && suffix.arrayBound != nullptr &&
					!evaluateConstant(*suffix.arrayBound).has_value()) return true;
			}
			return declarator.nested != nullptr && self(self, *declarator.nested);
		};
		if (declaration.declarators.empty() && declaration.specifiers.typedefName.empty())
		{
			return;
		}
		for (auto& item : declaration.declarators)
		{
			if (!fileScope && hasSpecifier(declaration.specifiers, TokenKind::KwExtern) &&
				item.initializer != nullptr)
			{
				static_cast<void>(diagnostics_.report(DiagId::InvalidInitializer,
					item.declarator.location, "block-scope extern declaration"));
				continue;
			}
			auto itemType = composeDeclaratorType(type, item.declarator);
			if (!fileScope && !declaration.isTypedef &&
				containsVariableLengthArray(containsVariableLengthArray, item.declarator) &&
				(hasSpecifier(declaration.specifiers, TokenKind::KwStatic) ||
					hasSpecifier(declaration.specifiers, TokenKind::KwExtern)))
			{
				static_cast<void>(diagnostics_.report(DiagId::InvalidTypeSpecifierCombination,
					item.declarator.location));
				continue;
			}
			const bool isExternDeclaration = hasSpecifier(declaration.specifiers, TokenKind::KwExtern) &&
				item.initializer == nullptr;
			const SemanticType* arrayElementType = &itemType;
			while (arrayElementType->kind == SemanticTypeKind::Array && arrayElementType->elementType != nullptr)
			{
				arrayElementType = arrayElementType->elementType.get();
			}
			if (!declaration.isTypedef && itemType.kind != SemanticTypeKind::Function &&
				(arrayElementType->kind == SemanticTypeKind::Void ||
					(itemType.kind == SemanticTypeKind::Array && arrayElementType->kind == SemanticTypeKind::Function)))
			{
				static_cast<void>(diagnostics_.report(DiagId::InvalidTypeSpecifierCombination,
					item.declarator.location));
			}
			const bool inferStringArrayBound = item.declarator.nested == nullptr &&
				item.declarator.suffixes.size() == 1 && itemType.kind == SemanticTypeKind::Array &&
				!itemType.arrayCount.has_value() && itemType.elementType != nullptr &&
				itemType.elementType->kind == SemanticTypeKind::Integer &&
				itemType.elementType->scalar == ScalarType::Char && item.initializer != nullptr &&
				item.initializer->expression != nullptr &&
				item.initializer->expression->kind == ExpressionKind::StringLiteral;
			const bool inferThreeDimensionalOuterArrayBound = item.declarator.nested == nullptr &&
				item.declarator.suffixes.size() == 3 && itemType.kind == SemanticTypeKind::Array &&
				!itemType.arrayCount.has_value() && itemType.elementType != nullptr &&
				itemType.elementType->kind == SemanticTypeKind::Array &&
				itemType.elementType->arrayCount.has_value() && itemType.elementType->elementType != nullptr &&
				itemType.elementType->elementType->kind == SemanticTypeKind::Array &&
				itemType.elementType->elementType->arrayCount.has_value() && item.initializer != nullptr &&
				item.initializer->expression == nullptr && !item.initializer->elements.empty() &&
				std::all_of(item.initializer->elements.begin(), item.initializer->elements.end(),
					[](const Initializer& outerElement)
					{
						return outerElement.designators.empty() && outerElement.expression == nullptr &&
							!outerElement.elements.empty() &&
							std::all_of(outerElement.elements.begin(), outerElement.elements.end(),
								[](const Initializer& innerElement)
								{
									return innerElement.designators.empty() && innerElement.expression == nullptr &&
										!innerElement.elements.empty();
								});
					});
			std::optional<std::size_t> inferredOuterArrayCount;
			const bool outerArrayCanInferBound = item.declarator.nested == nullptr &&
				item.declarator.suffixes.size() == 2 && itemType.kind == SemanticTypeKind::Array &&
				!itemType.arrayCount.has_value() && itemType.elementType != nullptr &&
				itemType.elementType->kind == SemanticTypeKind::Array &&
				itemType.elementType->arrayCount.has_value() && item.initializer != nullptr &&
				item.initializer->expression == nullptr && !item.initializer->elements.empty();
			if (outerArrayCanInferBound)
			{
				std::size_t nextIndex = 0;
				std::size_t inferredCount = 0;
				bool validRows = true;
				for (const auto& row : item.initializer->elements)
				{
					if (row.expression != nullptr || row.elements.empty())
					{
						validRows = false;
						break;
					}
					if (!row.designators.empty())
					{
						if (row.designators.size() != 1 || row.designators.front().kind != DesignatorKind::Array ||
							row.designators.front().index == nullptr)
						{
							validRows = false;
							break;
						}
						const auto index = evaluateConstant(*row.designators.front().index);
						if (!index.has_value() || *index < 0 ||
							static_cast<std::uint64_t>(*index) >= std::numeric_limits<std::size_t>::max())
						{
							validRows = false;
							break;
						}
						nextIndex = static_cast<std::size_t>(*index) + 1;
					}
					else
					{
						if (nextIndex == std::numeric_limits<std::size_t>::max())
						{
							validRows = false;
							break;
						}
						++nextIndex;
					}
					inferredCount = std::max(inferredCount, nextIndex);
				}
				if (validRows) inferredOuterArrayCount = inferredCount;
			}
			const bool inferOuterArrayBound = inferredOuterArrayCount.has_value();
			std::optional<std::size_t> inferredScalarArrayCount;
			const bool scalarArrayCanInferBound = item.declarator.nested == nullptr &&
				item.declarator.suffixes.size() == 1 && itemType.kind == SemanticTypeKind::Array &&
				!itemType.arrayCount.has_value() && itemType.elementType != nullptr &&
				(itemType.elementType->kind == SemanticTypeKind::Boolean ||
					itemType.elementType->kind == SemanticTypeKind::Integer ||
					itemType.elementType->kind == SemanticTypeKind::Floating ||
					itemType.elementType->kind == SemanticTypeKind::Pointer) &&
				item.initializer != nullptr && item.initializer->expression == nullptr &&
				!item.initializer->elements.empty();
			if (scalarArrayCanInferBound)
			{
				std::size_t nextIndex = 0;
				std::size_t inferredCount = 0;
				bool validEntries = true;
				for (auto& element : item.initializer->elements)
				{
					if (!element.designators.empty())
					{
						if (element.designators.size() != 1 ||
							element.designators.front().kind != DesignatorKind::Array ||
							element.designators.front().index == nullptr)
						{
							validEntries = false;
							break;
						}
						const auto index = evaluateConstant(*element.designators.front().index);
						if (!index.has_value() || *index < 0 ||
							static_cast<std::uint64_t>(*index) >= std::numeric_limits<std::size_t>::max())
						{
							validEntries = false;
							break;
						}
						nextIndex = static_cast<std::size_t>(*index) + 1;
					}
					else
					{
						if (nextIndex == std::numeric_limits<std::size_t>::max())
						{
							validEntries = false;
							break;
						}
						++nextIndex;
					}
					inferredCount = std::max(inferredCount, nextIndex);
				}
				if (validEntries) inferredScalarArrayCount = inferredCount;
			}
			const bool inferScalarArrayBound = inferredScalarArrayCount.has_value();
			const auto validateArrayBounds = [this, fileScope, registerSymbols, isExternDeclaration,
				itemHasInitializer = item.initializer != nullptr, itemName = item.declarator.name, inferStringArrayBound,
				inferScalarArrayBound, inferOuterArrayBound, inferThreeDimensionalOuterArrayBound,
				allowIncompleteArrayBound = !registerSymbols && !fileScope](const auto& self,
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
						const auto boundType = analyzeExpression(*suffix.arrayBound).type;
						if (!isIntegerType(boundType) || ((fileScope || !registerSymbols) && !bound.has_value()))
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
					else if (!suffix.variableLengthUnspecified && !allowIncompleteArrayBound &&
						!isExternDeclaration && !inferStringArrayBound && !inferScalarArrayBound &&
						!inferOuterArrayBound && !inferThreeDimensionalOuterArrayBound &&
						(fileScope || !registerSymbols || !itemHasInitializer))
					{
						const auto diagnostic = !fileScope && registerSymbols ? DiagId::InvalidObjectType :
							DiagId::InvalidConstantExpression;
						static_cast<void>(diagnostics_.report(diagnostic, declarator.location,
							diagnostic == DiagId::InvalidObjectType ? itemName : std::string{}));
					}
				}
				if (declarator.nested != nullptr)
				{
					self(self, *declarator.nested);
				}
			};
			validateArrayBounds(validateArrayBounds, item.declarator);
			if (inferStringArrayBound)
			{
				const auto& text = item.initializer->expression->text;
				itemType.arrayCount = stringLiteralCharacterCount(text) + 1;
				if (itemType.elementType->layout.has_value())
				{
					itemType.layout = TypeLayout{ *itemType.arrayCount * itemType.elementType->layout->size,
						itemType.elementType->layout->alignment };
				}
			}
			else if (inferScalarArrayBound)
			{
				itemType.arrayCount = inferredScalarArrayCount;
				if (itemType.elementType->layout.has_value() &&
					itemType.arrayCount.value() <= std::numeric_limits<std::size_t>::max() /
						itemType.elementType->layout->size)
				{
					itemType.layout = TypeLayout{ itemType.arrayCount.value() * itemType.elementType->layout->size,
						itemType.elementType->layout->alignment };
				}
			}
			else if (inferOuterArrayBound)
			{
				itemType.arrayCount = inferredOuterArrayCount;
				if (itemType.elementType->layout.has_value() && itemType.elementType->layout->size != 0 &&
					itemType.arrayCount.value() <= std::numeric_limits<std::size_t>::max() /
						itemType.elementType->layout->size)
				{
					itemType.layout = TypeLayout{ itemType.arrayCount.value() * itemType.elementType->layout->size,
						itemType.elementType->layout->alignment };
				}
			}
			else if (inferThreeDimensionalOuterArrayBound)
			{
				itemType.arrayCount = item.initializer->elements.size();
				if (itemType.elementType->layout.has_value() && itemType.elementType->layout->size != 0 &&
					itemType.arrayCount.value() <= std::numeric_limits<std::size_t>::max() /
						itemType.elementType->layout->size)
				{
					itemType.layout = TypeLayout{ itemType.arrayCount.value() * itemType.elementType->layout->size,
						itemType.elementType->layout->alignment };
				}
			}
			item.declarator.resolvedType = std::make_shared<SemanticType>(itemType);
			if (!registerSymbols)
			{
				if (item.bitFieldWidth != nullptr)
				{
					const auto widthType = analyzeExpression(*item.bitFieldWidth).type;
					const auto width = evaluateConstant(*item.bitFieldWidth);
					if (!isIntegerType(widthType) || !width.has_value())
					{
						static_cast<void>(diagnostics_.report(DiagId::InvalidConstantExpression,
							item.bitFieldWidth->location));
					}
					else if (!isIntegerType(itemType) || *width < 0 || !itemType.layout.has_value() ||
						itemType.layout->size > std::numeric_limits<std::size_t>::max() / 8 ||
						static_cast<std::uint64_t>(*width) > itemType.layout->size * 8 ||
						(*width == 0 && !item.declarator.name.empty()))
					{
						static_cast<void>(diagnostics_.report(DiagId::InvalidInitializer,
							item.bitFieldWidth->location, "bit-field width"));
					}
				}
				continue;
			}
			if (item.declarator.name.empty())
			{
				continue;
			}
			const bool isTypedef = declaration.isTypedef;
			const bool isFunction = itemType.kind == SemanticTypeKind::Function;
			const SemanticType* objectType = &itemType;
			while (objectType->kind == SemanticTypeKind::Array && objectType->elementType != nullptr)
			{
				objectType = objectType->elementType.get();
			}
			if (!isTypedef && !isFunction && !isExternDeclaration &&
				objectType->kind == SemanticTypeKind::Aggregate && !objectType->layout.has_value())
			{
				static_cast<void>(diagnostics_.report(DiagId::InvalidObjectType,
					item.declarator.location, item.declarator.name));
			}
			const bool hasExternalLinkage = !isTypedef &&
				(fileScope || hasSpecifier(declaration.specifiers, TokenKind::KwExtern) || isFunction);
			const bool hasInternalLinkage = !isTypedef && fileScope &&
				hasSpecifier(declaration.specifiers, TokenKind::KwStatic);
			if (storageClassCount <= 1 && hasSpecifier(declaration.specifiers, TokenKind::KwStatic) && !fileScope &&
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
			if (!fileScope && isExternDeclaration && !scopes_.empty())
			{
				const auto visibleExternal = scopes_.front().find(symbol.name);
				const auto linked = linkedDeclarations_.find(symbol.name);
				const SemanticSymbol* priorLinkedSymbol = visibleExternal != scopes_.front().end() &&
					visibleExternal->second.hasLinkage ? &visibleExternal->second :
					linked != linkedDeclarations_.end() ? &linked->second : nullptr;
				if (priorLinkedSymbol != nullptr && (priorLinkedSymbol->kind != symbol.kind ||
					!compatibleFunctionDeclarations(priorLinkedSymbol->type, symbol.type)))
				{
					static_cast<void>(diagnostics_.report(DiagId::ConflictingDeclaration,
						item.declarator.location, symbol.name));
					continue;
				}
				if (priorLinkedSymbol == nullptr)
				{
					linkedDeclarations_.emplace(symbol.name, symbol);
				}
			}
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
		const auto previousReturnType = currentFunctionReturnType_;
		SemanticSymbol functionSymbol;
		functionSymbol.name = function.declarator.name;
		functionSymbol.kind = SemanticSymbolKind::Function;
		functionSymbol.type = composeDeclaratorType(resolveType(function.specifiers, function.location), function.declarator);
		functionSymbol.location = function.location;
		functionSymbol.isDefinition = true;
		functionSymbol.hasLinkage = true;
		function.declarator.resolvedType = std::make_shared<SemanticType>(functionSymbol.type);
		currentFunctionReturnType_ = functionSymbol.type.kind == SemanticTypeKind::Function ?
			functionSymbol.type.returnType : nullptr;
		declareSymbol(std::move(functionSymbol), true);
		labelContexts_.emplace_back();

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
		for (const auto& [label, location] : labelContexts_.back().references)
		{
			if (std::find(labelContexts_.back().definitions.begin(), labelContexts_.back().definitions.end(), label) ==
				labelContexts_.back().definitions.end())
			{
				static_cast<void>(diagnostics_.report(DiagId::InvalidGotoTarget, location, label));
			}
		}
		labelContexts_.pop_back();
		scopes_.pop_back();
		tagScopes_.pop_back();
		currentFunctionReturnType_ = previousReturnType;
	}

	void SemanticAnalyzer::analyzeStatement(Statement& statement, bool createScope)
	{
		const bool isSwitch = statement.kind == StatementKind::Switch;
		const bool isLoop = statement.kind == StatementKind::While || statement.kind == StatementKind::DoWhile ||
			statement.kind == StatementKind::For;
		if (isSwitch)
		{
			switchContexts_.emplace_back();
			++breakableDepth_;
		}
		if (isLoop)
		{
			++loopDepth_;
			++breakableDepth_;
		}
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
			const auto previousErrorCount = diagnostics_.errorCount();
			static_cast<void>(analyzeExpression(*statement.expression));
			if (diagnostics_.errorCount() == previousErrorCount && currentFunctionReturnType_ != nullptr &&
				statement.expression->resolvedType != nullptr &&
				(currentFunctionReturnType_->kind == SemanticTypeKind::Void ||
					!isAssignmentCompatible(*currentFunctionReturnType_, *statement.expression->resolvedType,
						evaluateConstant(*statement.expression))))
			{
				static_cast<void>(diagnostics_.report(DiagId::InvalidReturnValue, statement.location));
			}
		}
		else if (statement.kind == StatementKind::Return && currentFunctionReturnType_ != nullptr &&
			currentFunctionReturnType_->kind != SemanticTypeKind::Void)
		{
				static_cast<void>(diagnostics_.report(DiagId::InvalidReturnValue, statement.location));
		}
		for (Expression* expression : { statement.expression.get(), statement.secondExpression.get(),
			statement.thirdExpression.get() })
		{
			if (expression != nullptr && statement.kind != StatementKind::Return)
			{
				const auto analyzed = analyzeExpression(*expression, statement.kind == StatementKind::Case);
				if (statement.kind == StatementKind::Case &&
					(!isIntegerType(analyzed.type) || !analyzed.constant.has_value()))
				{
					static_cast<void>(diagnostics_.report(DiagId::InvalidConstantExpression, statement.location));
				}
			}
		}
		if (statement.kind == StatementKind::Case || statement.kind == StatementKind::Default)
		{
			if (switchContexts_.empty())
			{
				static_cast<void>(diagnostics_.report(DiagId::InvalidCaseLabel, statement.location));
			}
			else if (statement.kind == StatementKind::Default)
			{
				if (switchContexts_.back().hasDefault)
				{
					static_cast<void>(diagnostics_.report(DiagId::InvalidCaseLabel, statement.location));
				}
				switchContexts_.back().hasDefault = true;
			}
			else if (statement.expression != nullptr && statement.expression->constantValue.has_value())
			{
				const auto caseValue = *statement.expression->constantValue;
				auto& caseValues = switchContexts_.back().caseValues;
				if (std::find(caseValues.begin(), caseValues.end(), caseValue) != caseValues.end())
				{
					static_cast<void>(diagnostics_.report(DiagId::InvalidCaseLabel, statement.location));
				}
				else
				{
					caseValues.push_back(caseValue);
				}
			}
		}
		if (statement.kind == StatementKind::Switch && statement.expression != nullptr &&
			statement.expression->resolvedType != nullptr && !isIntegerType(*statement.expression->resolvedType))
		{
			static_cast<void>(diagnostics_.report(DiagId::InvalidBinaryOperands, statement.location, "switch"));
		}
		if ((statement.kind == StatementKind::Break && breakableDepth_ == 0) ||
			(statement.kind == StatementKind::Continue && loopDepth_ == 0))
		{
			static_cast<void>(diagnostics_.report(DiagId::InvalidJumpStatement, statement.location));
		}
		if (statement.kind == StatementKind::Label && !labelContexts_.empty())
		{
			auto& definitions = labelContexts_.back().definitions;
			if (std::find(definitions.begin(), definitions.end(), statement.label) != definitions.end())
			{
				static_cast<void>(diagnostics_.report(DiagId::ConflictingDeclaration, statement.location, statement.label));
			}
			else
			{
				definitions.push_back(statement.label);
			}
		}
		else if (statement.kind == StatementKind::Goto && !labelContexts_.empty())
		{
			labelContexts_.back().references.emplace_back(statement.label, statement.location);
		}
		const Expression* condition = nullptr;
		switch (statement.kind)
		{
		case StatementKind::If:
		case StatementKind::While:
		case StatementKind::DoWhile:
			condition = statement.expression.get();
			break;
		case StatementKind::For:
			condition = statement.secondExpression.get();
			break;
		default:
			break;
		}
		if (condition != nullptr && condition->resolvedType != nullptr &&
			!isArithmeticType(*condition->resolvedType) &&
			condition->resolvedType->kind != SemanticTypeKind::Pointer)
		{
			static_cast<void>(diagnostics_.report(DiagId::InvalidUnaryOperand, condition->location, "condition"));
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
		if (isSwitch)
		{
			switchContexts_.pop_back();
			--breakableDepth_;
		}
		if (isLoop)
		{
			--loopDepth_;
			--breakableDepth_;
		}
	}

	void SemanticAnalyzer::analyzeAggregate(AggregateSpecifier& aggregate)
	{
		std::size_t aggregateSize = 0;
		std::size_t aggregateAlignment = 1;
		bool layoutComplete = true;
		aggregate.memberOffsets.clear();
		aggregate.memberBitOffsets.clear();
		const auto intLayout = target_.layoutOf(ScalarType::Int);
		const auto intBits = intLayout.has_value() ? intLayout->size * 8 : 0;
		const auto maximumEnumeratorValue = intBits >= 64 ? std::numeric_limits<std::int64_t>::max() :
			static_cast<std::int64_t>((std::uint64_t{ 1 } << (intBits - 1)) - 1);
		const auto minimumEnumeratorValue = intBits >= 64 ? std::numeric_limits<std::int64_t>::min() :
			-static_cast<std::int64_t>(std::uint64_t{ 1 } << (intBits - 1));
		std::optional<std::int64_t> nextEnumeratorValue = 0;
		for (auto& enumerator : aggregate.enumerators)
		{
			std::optional<std::int64_t> enumeratorValue = nextEnumeratorValue;
			bool invalidEnumeratorValue = false;
			SemanticSymbol symbol;
			symbol.name = enumerator.name;
			symbol.kind = SemanticSymbolKind::Enumerator;
			symbol.type.kind = SemanticTypeKind::Integer;
			symbol.type.scalar = ScalarType::Int;
			symbol.type.layout = target_.layoutOf(ScalarType::Int);
			symbol.location = enumerator.location;
			if (enumerator.value != nullptr)
			{
				const auto explicitValue = evaluateConstant(*enumerator.value);
				if (explicitValue.has_value())
				{
					enumeratorValue = explicitValue;
				}
				else
				{
					static_cast<void>(diagnostics_.report(DiagId::InvalidConstantExpression,
						enumerator.location));
					enumeratorValue.reset();
					invalidEnumeratorValue = true;
				}
			}
			if (!enumeratorValue.has_value())
			{
				if (!invalidEnumeratorValue)
				{
					static_cast<void>(diagnostics_.report(DiagId::InvalidConstantExpression, enumerator.location));
				}
				symbol.constantValue = 0;
			}
			else
			{
				if (*enumeratorValue < minimumEnumeratorValue || *enumeratorValue > maximumEnumeratorValue)
				{
					static_cast<void>(diagnostics_.report(DiagId::InvalidConstantExpression, enumerator.location));
				}
				symbol.constantValue = *enumeratorValue;
				nextEnumeratorValue = *enumeratorValue == std::numeric_limits<std::int64_t>::max() ?
					std::nullopt : std::optional<std::int64_t>{ *enumeratorValue + 1 };
			}
			declareSymbol(std::move(symbol), scopes_.size() == 1);
		}
		bool hasPriorNamedMember = false;
		std::optional<ScalarType> activeBitFieldType;
		std::size_t activeBitFieldOffset = 0;
		std::size_t activeBitFieldBits = 0;
		std::size_t usedBitFieldBits = 0;
		for (std::size_t memberIndex = 0; memberIndex < aggregate.members.size(); ++memberIndex)
		{
			auto& member = aggregate.members[memberIndex];
			analyzeDeclaration(member, false, false);
			for (std::size_t declaratorIndex = 0; declaratorIndex < member.declarators.size(); ++declaratorIndex)
			{
				auto& item = member.declarators[declaratorIndex];
				const SemanticType* embeddedType = item.declarator.resolvedType.get();
				while (embeddedType != nullptr && embeddedType->kind == SemanticTypeKind::Array)
				{
					embeddedType = embeddedType->elementType.get();
				}
			if (embeddedType != nullptr && embeddedType->kind == SemanticTypeKind::Aggregate &&
				embeddedType->aggregate != nullptr && embeddedType->aggregate->kind == AggregateKind::Struct &&
				std::any_of(embeddedType->aggregate->members.begin(), embeddedType->aggregate->members.end(),
					[](const Declaration& nestedMember)
					{
						return std::any_of(nestedMember.declarators.begin(), nestedMember.declarators.end(),
							[](const InitDeclarator& nestedItem)
							{
								return nestedItem.declarator.resolvedType != nullptr &&
									nestedItem.declarator.resolvedType->kind == SemanticTypeKind::Array &&
									!nestedItem.declarator.resolvedType->arrayCount.has_value();
							});
					}))
			{
				static_cast<void>(diagnostics_.report(DiagId::InvalidInitializer,
					item.declarator.location, "flexible array containing aggregate"));
				layoutComplete = false;
				continue;
			}
				const bool hasFollowingMember = declaratorIndex + 1 < member.declarators.size() ||
					std::any_of(aggregate.members.begin() + static_cast<std::ptrdiff_t>(memberIndex + 1),
						aggregate.members.end(), [](const Declaration& following)
						{
							return !following.declarators.empty();
						});
				const auto* memberType = item.declarator.resolvedType.get();
				const bool isIncompleteArrayMember = memberType != nullptr &&
					memberType->kind == SemanticTypeKind::Array && !memberType->arrayCount.has_value();
				if (isIncompleteArrayMember)
				{
					const bool validFlexibleArrayMember = aggregate.kind == AggregateKind::Struct &&
						!hasFollowingMember && hasPriorNamedMember && memberType->elementType != nullptr &&
						memberType->elementType->layout.has_value() && memberType->elementType->layout->size > 0;
					if (!validFlexibleArrayMember)
					{
						static_cast<void>(diagnostics_.report(DiagId::InvalidInitializer,
							item.declarator.location, "flexible array member"));
						layoutComplete = false;
						continue;
					}
					const auto alignment = memberType->elementType->layout->alignment;
					aggregateAlignment = std::max(aggregateAlignment, alignment);
					const auto remainder = aggregateSize % alignment;
					const auto padding = remainder == 0 ? 0 : alignment - remainder;
					if (padding > std::numeric_limits<std::size_t>::max() - aggregateSize)
					{
						layoutComplete = false;
						continue;
					}
					aggregate.memberOffsets.push_back(aggregateSize + padding);
					aggregate.memberBitOffsets.push_back(0);
					continue;
				}
				if (item.bitFieldWidth != nullptr)
				{
					if (memberType == nullptr || !memberType->scalar.has_value() || !memberType->layout.has_value())
					{
						layoutComplete = false;
						continue;
					}
					const auto width = evaluateConstant(*item.bitFieldWidth);
					const auto unitLayout = *memberType->layout;
					if (!width.has_value() || *width < 0 || unitLayout.size >
						std::numeric_limits<std::size_t>::max() / 8)
					{
						layoutComplete = false;
						continue;
					}
					const auto unitBits = unitLayout.size * 8;
					if (static_cast<std::uint64_t>(*width) > unitBits)
					{
						layoutComplete = false;
						continue;
					}
					aggregateAlignment = std::max(aggregateAlignment, unitLayout.alignment);
					if (*width == 0)
					{
						activeBitFieldType.reset();
						const auto remainder = aggregateSize % unitLayout.alignment;
						const auto padding = remainder == 0 ? 0 : unitLayout.alignment - remainder;
						if (padding > std::numeric_limits<std::size_t>::max() - aggregateSize)
						{
							layoutComplete = false;
							continue;
						}
						aggregateSize += padding;
						aggregate.memberOffsets.push_back(aggregateSize);
						aggregate.memberBitOffsets.push_back(0);
						continue;
					}
					const bool canReuseUnit = aggregate.kind == AggregateKind::Struct &&
						activeBitFieldType == memberType->scalar && usedBitFieldBits <= activeBitFieldBits &&
						static_cast<std::size_t>(*width) <= activeBitFieldBits - usedBitFieldBits;
					if (!canReuseUnit)
					{
						const auto remainder = aggregateSize % unitLayout.alignment;
						const auto padding = remainder == 0 ? 0 : unitLayout.alignment - remainder;
						if (padding > std::numeric_limits<std::size_t>::max() - aggregateSize)
						{
							layoutComplete = false;
							continue;
						}
						activeBitFieldOffset = aggregate.kind == AggregateKind::Union ? 0 : aggregateSize + padding;
						activeBitFieldBits = unitBits;
						usedBitFieldBits = 0;
						activeBitFieldType = memberType->scalar;
						if (aggregate.kind == AggregateKind::Union)
						{
							aggregateSize = std::max(aggregateSize, unitLayout.size);
						}
						else if (unitLayout.size <= std::numeric_limits<std::size_t>::max() - activeBitFieldOffset)
						{
							aggregateSize = activeBitFieldOffset + unitLayout.size;
						}
						else
						{
							layoutComplete = false;
							continue;
						}
					}
					aggregate.memberOffsets.push_back(activeBitFieldOffset);
					aggregate.memberBitOffsets.push_back(usedBitFieldBits);
					usedBitFieldBits += static_cast<std::size_t>(*width);
					if (usedBitFieldBits == activeBitFieldBits)
					{
						activeBitFieldType.reset();
					}
					continue;
				}
				activeBitFieldType.reset();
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
				aggregate.memberBitOffsets.push_back(0);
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
				if (!item.declarator.name.empty()) hasPriorNamedMember = true;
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
				!compatibleFunctionDeclarations(found->second.type, symbol.type))
			{
				static_cast<void>(diagnostics_.report(DiagId::ConflictingDeclaration, symbol.location, symbol.name));
				return;
			}
			if (found->second.type.kind == SemanticTypeKind::Function && !found->second.type.hasPrototype &&
				symbol.type.kind == SemanticTypeKind::Function && symbol.type.hasPrototype)
			{
				found->second.type = symbol.type;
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
		if (fileScope && symbol.hasLinkage)
		{
			const auto linked = linkedDeclarations_.find(symbol.name);
			if (linked != linkedDeclarations_.end() &&
				(linked->second.kind != symbol.kind ||
					!compatibleFunctionDeclarations(linked->second.type, symbol.type)))
			{
				static_cast<void>(diagnostics_.report(DiagId::ConflictingDeclaration,
					symbol.location, symbol.name));
				return;
			}
		}
		const auto [inserted, wasInserted] = scope.emplace(symbol.name, symbol);
		static_cast<void>(wasInserted);
		if (fileScope)
		{
			if (symbol.hasLinkage)
			{
				linkedDeclarations_.insert_or_assign(symbol.name, inserted->second);
			}
			globalSymbols_.push_back(inserted->second);
		}
	}

}
