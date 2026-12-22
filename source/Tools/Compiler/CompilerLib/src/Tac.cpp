#include "compiler/Tac.h"

#include <algorithm>
#include <charconv>
#include <limits>
#include <utility>

namespace compiler
{
	namespace
	{
		[[nodiscard]] bool decodeStringLiteral(const std::string& text, std::vector<std::int64_t>& characters)
		{
			if (text.size() < 2 || text.front() != '"' || text.back() != '"') return false;
			for (std::size_t index = 1; index + 1 < text.size(); ++index)
			{
				unsigned char value = static_cast<unsigned char>(text[index]);
				if (value == '\\')
				{
					if (++index + 1 >= text.size()) return false;
					const char escape = text[index];
					switch (escape)
					{
					case '\\': value = '\\'; break;
					case '\'': value = '\''; break;
					case '"': value = '"'; break;
					case '?': value = '?'; break;
					case 'a': value = '\a'; break;
					case 'b': value = '\b'; break;
					case 'f': value = '\f'; break;
					case 'n': value = '\n'; break;
					case 'r': value = '\r'; break;
					case 't': value = '\t'; break;
				case 'v': value = '\v'; break;
				case 'x':
				{
					const auto firstDigit = index + 1;
					while (index + 1 < text.size() - 1 &&
						((text[index + 1] >= '0' && text[index + 1] <= '9') ||
							(text[index + 1] >= 'a' && text[index + 1] <= 'f') ||
							(text[index + 1] >= 'A' && text[index + 1] <= 'F')))
					{
						++index;
					}
					if (index == firstDigit) return false;
					unsigned int parsed{};
					const auto result = std::from_chars(text.data() + firstDigit, text.data() + index + 1, parsed, 16);
					if (result.ec != std::errc{} || parsed > 255) return false;
					value = static_cast<unsigned char>(parsed);
					break;
				}
				default:
					if (escape < '0' || escape > '7') return false;
				{
					unsigned int parsed = static_cast<unsigned int>(escape - '0');
					for (unsigned digit = 1; digit < 3 && index + 1 < text.size() - 1 &&
						text[index + 1] >= '0' && text[index + 1] <= '7'; ++digit)
					{
						parsed = parsed * 8 + static_cast<unsigned int>(text[++index] - '0');
					}
					if (parsed > 255) return false;
					value = static_cast<unsigned char>(parsed);
				}
				}
				}
				characters.push_back(value);
			}
			characters.push_back(0);
			return true;
		}

		[[nodiscard]] bool hasSpecifier(const DeclarationSpecifiers& specifiers, TokenKind kind)
		{
			return std::find(specifiers.tokens.begin(), specifiers.tokens.end(), kind) != specifiers.tokens.end();
		}

		[[nodiscard]] std::optional<std::int64_t> constantInitializerValue(const Initializer& initializer)
		{
			if (initializer.expression != nullptr && initializer.elements.empty())
			{
				return initializer.expression->constantValue;
			}
			if (initializer.designators.empty() && initializer.expression == nullptr && initializer.elements.size() == 1)
			{
				return constantInitializerValue(initializer.elements.front());
			}
			return std::nullopt;
		}

		[[nodiscard]] std::optional<std::size_t> scalarElementCount(const SemanticType& type)
		{
			if (type.kind == SemanticTypeKind::Boolean || type.kind == SemanticTypeKind::Integer ||
				type.kind == SemanticTypeKind::Floating || type.kind == SemanticTypeKind::Pointer)
			{
				return 1;
			}
			if (type.kind == SemanticTypeKind::Aggregate && type.aggregate != nullptr &&
				type.aggregate->kind == AggregateKind::Struct)
			{
				std::size_t count = 0;
				for (const auto& memberDeclaration : type.aggregate->members)
				{
					for (const auto& member : memberDeclaration.declarators)
					{
						if (member.declarator.resolvedType == nullptr) return std::nullopt;
						const auto& memberType = *member.declarator.resolvedType;
						if (memberType.kind != SemanticTypeKind::Boolean && memberType.kind != SemanticTypeKind::Integer &&
							memberType.kind != SemanticTypeKind::Floating && memberType.kind != SemanticTypeKind::Pointer)
						{
							return std::nullopt;
						}
						if (count == std::numeric_limits<std::size_t>::max()) return std::nullopt;
						++count;
					}
				}
				return count;
			}
			if (type.kind != SemanticTypeKind::Array || type.elementType == nullptr || !type.arrayCount.has_value())
			{
				return std::nullopt;
			}
			const auto nestedCount = scalarElementCount(*type.elementType);
			if (!nestedCount.has_value() ||
				(*nestedCount != 0 && *type.arrayCount > std::numeric_limits<std::size_t>::max() / *nestedCount))
			{
				return std::nullopt;
			}
			return *type.arrayCount * *nestedCount;
		}

		[[nodiscard]] bool flattenAggregateInitializer(const Initializer& initializer, const SemanticType& type,
			std::vector<std::int64_t>& values, bool allowArrayDesignator = false);

		[[nodiscard]] bool flattenArrayInitializer(const Initializer& initializer, const SemanticType& type,
			std::vector<std::int64_t>& values)
		{
			if (initializer.expression != nullptr || type.kind != SemanticTypeKind::Array || type.elementType == nullptr ||
			!type.arrayCount.has_value() ||
			(initializer.elements.size() > *type.arrayCount &&
				std::all_of(initializer.elements.begin(), initializer.elements.end(),
					[](const Initializer& element) { return element.designators.empty(); })))
			{
				return false;
			}

			const auto start = values.size();
			const auto scalarCount = scalarElementCount(*type.elementType);
			if (!scalarCount.has_value() ||
				(*scalarCount != 0 && *type.arrayCount >
					(std::numeric_limits<std::size_t>::max() - start) / *scalarCount))
			{
				return false;
			}
			if (type.elementType->kind == SemanticTypeKind::Boolean ||
				type.elementType->kind == SemanticTypeKind::Integer ||
				type.elementType->kind == SemanticTypeKind::Floating ||
				type.elementType->kind == SemanticTypeKind::Pointer)
			{
				values.resize(start + *type.arrayCount, 0);
				for (std::size_t index = 0; index < initializer.elements.size(); ++index)
				{
					const auto value = constantInitializerValue(initializer.elements[index]);
					if (!value.has_value()) return false;
					values[start + index] = *value;
				}
				return true;
			}
			if (type.elementType->kind == SemanticTypeKind::Aggregate)
			{
				values.resize(start + *type.arrayCount * *scalarCount, 0);
				std::size_t nextIndex = 0;
				for (const auto& element : initializer.elements)
				{
					std::size_t index = nextIndex;
					if (!element.designators.empty())
					{
						if (element.designators.size() != 1 ||
							element.designators.front().kind != DesignatorKind::Array ||
							element.designators.front().index == nullptr ||
							!element.designators.front().index->constantValue.has_value() ||
							*element.designators.front().index->constantValue < 0 ||
							static_cast<std::uint64_t>(*element.designators.front().index->constantValue) >=
								static_cast<std::uint64_t>(*type.arrayCount))
						{
							return false;
						}
						index = static_cast<std::size_t>(*element.designators.front().index->constantValue);
					}
					std::vector<std::int64_t> elementValues;
					if (!flattenAggregateInitializer(element, *type.elementType, elementValues, true) ||
						elementValues.size() > *scalarCount)
					{
						return false;
					}
					std::copy(elementValues.begin(), elementValues.end(),
						values.begin() + start + index * *scalarCount);
					nextIndex = index + 1;
				}
				return true;
			}

			if (type.elementType->kind != SemanticTypeKind::Array) return false;
			values.resize(start + *type.arrayCount * *scalarCount, 0);
			const bool hasChainedDesignator = std::any_of(initializer.elements.begin(), initializer.elements.end(),
				[](const Initializer& element) { return element.designators.size() > 1; });
			const bool hasPositionalElement = std::any_of(initializer.elements.begin(), initializer.elements.end(),
				[](const Initializer& element) { return element.designators.empty(); });
			if (hasChainedDesignator && hasPositionalElement)
			{
				std::size_t nextScalarOffset = 0;
				for (const auto& element : initializer.elements)
				{
					if (element.designators.empty())
					{
						if (element.expression == nullptr && !element.elements.empty())
						{
							if (nextScalarOffset % *scalarCount != 0 ||
								nextScalarOffset > *type.arrayCount * *scalarCount - *scalarCount)
							{
								return false;
							}
							std::vector<std::int64_t> rowValues;
							if (!flattenArrayInitializer(element, *type.elementType, rowValues) ||
								rowValues.size() > *scalarCount)
							{
								return false;
							}
							std::copy(rowValues.begin(), rowValues.end(), values.begin() + start + nextScalarOffset);
							nextScalarOffset += *scalarCount;
							continue;
						}
						const auto value = constantInitializerValue(element);
						if (!value.has_value() || nextScalarOffset >= *type.arrayCount * *scalarCount) return false;
						values[start + nextScalarOffset++] = *value;
						continue;
					}
					if (element.designators.size() == 1)
					{
						const auto& designator = element.designators.front();
						if (designator.kind != DesignatorKind::Array || designator.index == nullptr ||
							!designator.index->constantValue.has_value() || *designator.index->constantValue < 0 ||
							static_cast<std::uint64_t>(*designator.index->constantValue) >=
								static_cast<std::uint64_t>(*type.arrayCount))
						{
							return false;
						}
						const auto rowIndex = static_cast<std::size_t>(*designator.index->constantValue);
						std::vector<std::int64_t> rowValues;
						if (!flattenArrayInitializer(element, *type.elementType, rowValues) ||
							rowValues.size() > *scalarCount)
						{
							return false;
						}
						std::copy(rowValues.begin(), rowValues.end(),
							values.begin() + start + rowIndex * *scalarCount);
						nextScalarOffset = (rowIndex + 1) * *scalarCount;
						continue;
					}
					if (element.designators.size() < 2) return false;
					const SemanticType* designatedType = &type;
					std::size_t designatedOffset = start;
					for (const auto& designator : element.designators)
					{
						if (designator.kind != DesignatorKind::Array || designatedType->kind != SemanticTypeKind::Array ||
							designator.index == nullptr || !designator.index->constantValue.has_value() ||
							*designator.index->constantValue < 0 || !designatedType->arrayCount.has_value() ||
							static_cast<std::uint64_t>(*designator.index->constantValue) >=
								static_cast<std::uint64_t>(*designatedType->arrayCount) || designatedType->elementType == nullptr)
						{
							return false;
						}
						const auto subobjectCount = scalarElementCount(*designatedType->elementType);
						if (!subobjectCount.has_value() ||
							(*subobjectCount != 0 && static_cast<std::size_t>(*designator.index->constantValue) >
								(std::numeric_limits<std::size_t>::max() - designatedOffset) / *subobjectCount))
						{
							return false;
						}
						designatedOffset += static_cast<std::size_t>(*designator.index->constantValue) * *subobjectCount;
						designatedType = designatedType->elementType.get();
					}
					if ((designatedType->kind != SemanticTypeKind::Boolean &&
						designatedType->kind != SemanticTypeKind::Integer &&
						designatedType->kind != SemanticTypeKind::Floating &&
						designatedType->kind != SemanticTypeKind::Pointer) ||
						designatedOffset < start ||
						designatedOffset >= start + *type.arrayCount * *scalarCount)
					{
						return false;
					}
					const auto value = constantInitializerValue(element);
					if (!value.has_value()) return false;
					values[designatedOffset] = *value;
					nextScalarOffset = designatedOffset - start + 1;
				}
				return true;
			}
			std::size_t nextIndex = 0;
			for (const auto& element : initializer.elements)
			{
				std::size_t index = nextIndex;
				if (!element.designators.empty())
				{
					if (element.designators.size() > 1)
					{
						const SemanticType* designatedType = &type;
						std::size_t designatedOffset = start;
						for (const auto& designator : element.designators)
						{
							if (designator.kind != DesignatorKind::Array || designatedType->kind != SemanticTypeKind::Array ||
								designator.index == nullptr || !designator.index->constantValue.has_value() ||
								*designator.index->constantValue < 0 || !designatedType->arrayCount.has_value() ||
								static_cast<std::uint64_t>(*designator.index->constantValue) >=
									static_cast<std::uint64_t>(*designatedType->arrayCount) || designatedType->elementType == nullptr)
							{
								return false;
							}
							const auto subobjectCount = scalarElementCount(*designatedType->elementType);
							if (!subobjectCount.has_value() ||
								(*subobjectCount != 0 && static_cast<std::size_t>(*designator.index->constantValue) >
									(std::numeric_limits<std::size_t>::max() - designatedOffset) / *subobjectCount))
							{
								return false;
							}
							designatedOffset += static_cast<std::size_t>(*designator.index->constantValue) * *subobjectCount;
							designatedType = designatedType->elementType.get();
						}
						if (designatedType->kind != SemanticTypeKind::Boolean &&
							designatedType->kind != SemanticTypeKind::Integer &&
							designatedType->kind != SemanticTypeKind::Floating &&
							designatedType->kind != SemanticTypeKind::Pointer)
						{
							return false;
						}
						const auto value = constantInitializerValue(element);
						if (!value.has_value() || designatedOffset >= values.size()) return false;
						values[designatedOffset] = *value;
						continue;
					}
					if (element.designators.size() != 1 ||
						element.designators.front().kind != DesignatorKind::Array ||
						element.designators.front().index == nullptr ||
						!element.designators.front().index->constantValue.has_value() ||
						*element.designators.front().index->constantValue < 0 ||
						static_cast<std::uint64_t>(*element.designators.front().index->constantValue) >=
							static_cast<std::uint64_t>(*type.arrayCount))
					{
						return false;
					}
					index = static_cast<std::size_t>(*element.designators.front().index->constantValue);
				}
				const auto rowStart = start + index * *scalarCount;
				std::vector<std::int64_t> rowValues;
				if (!flattenArrayInitializer(element, *type.elementType, rowValues) ||
					rowValues.size() > *scalarCount)
				{
					return false;
				}
				std::copy(rowValues.begin(), rowValues.end(), values.begin() + rowStart);
				nextIndex = index + 1;
			}
			values.resize(start + *type.arrayCount * *scalarCount, 0);
			return true;
		}

		[[nodiscard]] bool flattenAggregateInitializer(const Initializer& initializer, const SemanticType& type,
			std::vector<std::int64_t>& values, bool allowArrayDesignator)
		{
			if (initializer.expression != nullptr || type.kind != SemanticTypeKind::Aggregate || type.aggregate == nullptr ||
				type.aggregate->kind != AggregateKind::Struct ||
				(!initializer.designators.empty() && (!allowArrayDesignator || initializer.designators.size() != 1 ||
					initializer.designators.front().kind != DesignatorKind::Array)))
			{
				return false;
			}

			std::vector<const SemanticType*> memberTypes;
			for (const auto& memberDeclaration : type.aggregate->members)
			{
				for (const auto& member : memberDeclaration.declarators)
				{
					if (member.declarator.resolvedType == nullptr) return false;
					const auto& memberType = *member.declarator.resolvedType;
					if (memberType.kind != SemanticTypeKind::Boolean && memberType.kind != SemanticTypeKind::Integer &&
						memberType.kind != SemanticTypeKind::Floating && memberType.kind != SemanticTypeKind::Pointer)
					{
						return false;
					}
					memberTypes.push_back(&memberType);
				}
			}
			if (initializer.elements.size() > memberTypes.size()) return false;

			const auto start = values.size();
			values.resize(start + memberTypes.size(), 0);
			std::size_t nextIndex = 0;
			for (const auto& element : initializer.elements)
			{
				std::size_t index = nextIndex;
				if (!element.designators.empty())
				{
					if (element.designators.size() != 1 ||
						element.designators.front().kind != DesignatorKind::Member)
					{
						return false;
					}
					const auto member = std::find_if(type.aggregate->members.begin(), type.aggregate->members.end(),
						[&element](const Declaration& memberDeclaration)
						{
							return std::any_of(memberDeclaration.declarators.begin(), memberDeclaration.declarators.end(),
								[&element](const InitDeclarator& memberDeclarator)
								{
									return memberDeclarator.declarator.name == element.designators.front().member;
								});
						});
					if (member == type.aggregate->members.end()) return false;
					std::size_t memberIndex = 0;
					bool foundMember = false;
					for (const auto& memberDeclaration : type.aggregate->members)
					{
						for (const auto& memberDeclarator : memberDeclaration.declarators)
						{
							if (memberDeclarator.declarator.name == element.designators.front().member)
							{
								index = memberIndex;
								foundMember = true;
								break;
							}
							++memberIndex;
						}
						if (foundMember) break;
					}
					if (!foundMember) return false;
				}
				if (index >= memberTypes.size()) return false;
				const auto value = constantInitializerValue(element);
				if (!value.has_value()) return false;
				values[start + index] = *value;
				nextIndex = index + 1;
			}
			return true;
		}

		[[nodiscard]] std::optional<TacInstruction::MemberAccess> memberAccessAt(
			const SemanticType& type, std::size_t requestedIndex)
		{
			const auto* aggregateType = &type;
			if (aggregateType->kind == SemanticTypeKind::Pointer && aggregateType->elementType != nullptr)
			{
				aggregateType = aggregateType->elementType.get();
			}
			if (aggregateType->kind != SemanticTypeKind::Aggregate || aggregateType->aggregate == nullptr ||
				requestedIndex >= aggregateType->aggregate->memberOffsets.size() ||
				requestedIndex >= aggregateType->aggregate->memberBitOffsets.size())
			{
				return std::nullopt;
			}

			std::size_t memberIndex = 0;
			for (const auto& declaration : aggregateType->aggregate->members)
			{
				for (const auto& item : declaration.declarators)
				{
					if (memberIndex == requestedIndex)
					{
						TacInstruction::MemberAccess access;
						access.byteOffset = aggregateType->aggregate->memberOffsets[memberIndex];
						access.bitOffset = aggregateType->aggregate->memberBitOffsets[memberIndex];
						access.isBitField = item.bitFieldWidth != nullptr;
						if (access.isBitField)
						{
							if (item.declarator.resolvedType == nullptr ||
								!item.declarator.resolvedType->layout.has_value()) return std::nullopt;
							access.storageSize = item.declarator.resolvedType->layout->size;
							if (item.bitFieldWidth->constantValue == std::nullopt ||
								*item.bitFieldWidth->constantValue < 0)
							{
								return std::nullopt;
							}
							access.bitWidth = static_cast<std::size_t>(*item.bitFieldWidth->constantValue);
						}
						return access;
					}
					++memberIndex;
				}
			}
			return std::nullopt;
		}

		[[nodiscard]] std::optional<TacInstruction::MemberAccess> memberAccessByName(
			const SemanticType& type, std::string_view name)
		{
			const auto* aggregateType = &type;
			if (aggregateType->kind == SemanticTypeKind::Pointer && aggregateType->elementType != nullptr)
			{
				aggregateType = aggregateType->elementType.get();
			}
			if (aggregateType->kind != SemanticTypeKind::Aggregate || aggregateType->aggregate == nullptr)
			{
				return std::nullopt;
			}

			std::size_t memberIndex = 0;
			for (const auto& declaration : aggregateType->aggregate->members)
			{
				for (const auto& item : declaration.declarators)
				{
					if (item.declarator.name == name)
					{
						return memberAccessAt(*aggregateType, memberIndex);
					}
					++memberIndex;
				}
			}
			return std::nullopt;
		}

		[[nodiscard]] const InitDeclarator* aggregateMemberAt(const SemanticType& type, std::size_t requestedIndex)
		{
			if (type.kind != SemanticTypeKind::Aggregate || type.aggregate == nullptr) return nullptr;
			std::size_t memberIndex = 0;
			for (const auto& declaration : type.aggregate->members)
			{
				for (const auto& item : declaration.declarators)
				{
					if (memberIndex++ == requestedIndex) return &item;
				}
			}
			return nullptr;
		}

		[[nodiscard]] bool storeIntegerBytes(std::int64_t value, const SemanticType& type,
			std::vector<std::uint8_t>& data, std::size_t offset)
		{
			if (!type.layout.has_value() || type.layout->size > sizeof(std::uint64_t) ||
				offset > data.size() || type.layout->size > data.size() - offset)
			{
				return false;
			}
			const auto bits = static_cast<std::uint64_t>(value);
			for (std::size_t index = 0; index < type.layout->size; ++index)
			{
				data[offset + index] = static_cast<std::uint8_t>(bits >> (index * 8));
			}
			return true;
		}

		[[nodiscard]] bool storeBitFieldBytes(std::int64_t value, const SemanticType& type,
			const TacInstruction::MemberAccess& access, std::vector<std::uint8_t>& data, std::size_t offset)
		{
			if (!type.layout.has_value() || type.layout->size > sizeof(std::uint64_t) ||
				offset > data.size() || type.layout->size > data.size() - offset || access.bitWidth == 0)
			{
				return false;
			}
			const auto unitBits = type.layout->size * 8;
			if (access.bitOffset > unitBits || access.bitWidth > unitBits - access.bitOffset)
			{
				return false;
			}
			std::uint64_t unit = 0;
			for (std::size_t index = 0; index < type.layout->size; ++index)
			{
				unit |= static_cast<std::uint64_t>(data[offset + index]) << (index * 8);
			}
			const auto fieldMask = access.bitWidth == 64 ? std::numeric_limits<std::uint64_t>::max() :
				(std::uint64_t{ 1 } << access.bitWidth) - 1;
			const auto shiftedMask = fieldMask << access.bitOffset;
			unit = (unit & ~shiftedMask) |
				((static_cast<std::uint64_t>(value) & fieldMask) << access.bitOffset);
			for (std::size_t index = 0; index < type.layout->size; ++index)
			{
				data[offset + index] = static_cast<std::uint8_t>(unit >> (index * 8));
			}
			return true;
		}

		[[nodiscard]] bool serializeInitializerBody(const Initializer& initializer, const SemanticType& type,
			std::vector<std::uint8_t>& data, std::size_t offset);

		[[nodiscard]] bool serializeInitializerItem(const Initializer& initializer, const SemanticType& containerType,
			std::vector<std::uint8_t>& data, std::size_t baseOffset, std::size_t positionalIndex)
		{
			const SemanticType* selectedType = &containerType;
			std::size_t selectedOffset = baseOffset;
			std::optional<TacInstruction::MemberAccess> selectedMember;
			if (initializer.designators.empty())
			{
				if (containerType.kind == SemanticTypeKind::Array && containerType.elementType != nullptr &&
					containerType.arrayCount.has_value() && positionalIndex < *containerType.arrayCount &&
					containerType.elementType->layout.has_value())
				{
					selectedType = containerType.elementType.get();
					selectedOffset += positionalIndex * selectedType->layout->size;
				}
				else if (containerType.kind == SemanticTypeKind::Aggregate)
				{
					const auto* item = aggregateMemberAt(containerType, positionalIndex);
					selectedMember = memberAccessAt(containerType, positionalIndex);
					if (item == nullptr || item->declarator.resolvedType == nullptr || !selectedMember.has_value()) return false;
					selectedType = item->declarator.resolvedType.get();
					selectedOffset += selectedMember->byteOffset;
				}
			}
			else
			{
				for (const auto& designator : initializer.designators)
				{
					if (designator.kind == DesignatorKind::Array && selectedType->kind == SemanticTypeKind::Array &&
						selectedType->elementType != nullptr && selectedType->elementType->layout.has_value() &&
						selectedType->arrayCount.has_value() && designator.index != nullptr &&
						designator.index->constantValue.has_value() && *designator.index->constantValue >= 0 &&
						static_cast<std::uint64_t>(*designator.index->constantValue) <
							static_cast<std::uint64_t>(*selectedType->arrayCount))
					{
						const auto index = static_cast<std::size_t>(*designator.index->constantValue);
						selectedOffset += index * selectedType->elementType->layout->size;
						selectedType = selectedType->elementType.get();
						selectedMember.reset();
					}
					else if (designator.kind == DesignatorKind::Member &&
						selectedType->kind == SemanticTypeKind::Aggregate && selectedType->aggregate != nullptr)
					{
						std::size_t memberIndex = 0;
						const InitDeclarator* member = nullptr;
						for (const auto& declaration : selectedType->aggregate->members)
						{
							for (const auto& candidate : declaration.declarators)
							{
								if (candidate.declarator.name == designator.member)
								{
									member = &candidate;
									break;
								}
								++memberIndex;
							}
							if (member != nullptr) break;
						}
						selectedMember = memberAccessAt(*selectedType, memberIndex);
						if (member == nullptr || member->declarator.resolvedType == nullptr || !selectedMember.has_value())
						{
							return false;
						}
						selectedOffset += selectedMember->byteOffset;
						selectedType = member->declarator.resolvedType.get();
					}
					else
					{
						return false;
					}

				}
			}

			if (selectedMember.has_value() && selectedMember->isBitField)
			{
				const auto value = constantInitializerValue(initializer);
				return value.has_value() && storeBitFieldBytes(*value, *selectedType, *selectedMember, data, selectedOffset);
			}
			return serializeInitializerBody(initializer, *selectedType, data, selectedOffset);
		}

		[[nodiscard]] bool serializeInitializerBody(const Initializer& initializer, const SemanticType& type,
			std::vector<std::uint8_t>& data, std::size_t offset)
		{
			if (type.kind == SemanticTypeKind::Boolean || type.kind == SemanticTypeKind::Integer ||
				type.kind == SemanticTypeKind::Pointer)
			{
				if (initializer.expression == nullptr)
				{
					return initializer.elements.size() == 1 &&
						serializeInitializerBody(initializer.elements.front(), type, data, offset);
				}
				return initializer.expression->constantValue.has_value() &&
					storeIntegerBytes(*initializer.expression->constantValue, type, data, offset);
			}
			if (type.kind == SemanticTypeKind::Array && type.elementType != nullptr && type.arrayCount.has_value())
			{
				if (initializer.expression != nullptr && initializer.expression->kind == ExpressionKind::StringLiteral &&
					type.elementType->kind == SemanticTypeKind::Integer && type.elementType->scalar == ScalarType::Char)
				{
					std::vector<std::int64_t> characters;
					if (!decodeStringLiteral(initializer.expression->text, characters) ||
						characters.size() > *type.arrayCount + 1 || offset > data.size() || *type.arrayCount > data.size() - offset)
					{
						return false;
					}
					const auto count = std::min(characters.size(), *type.arrayCount);
					for (std::size_t index = 0; index < count; ++index)
					{
						data[offset + index] = static_cast<std::uint8_t>(characters[index]);
					}
					return true;
				}
				if (initializer.expression != nullptr || !type.elementType->layout.has_value()) return false;
				std::size_t nextIndex = 0;
				for (const auto& element : initializer.elements)
				{
					std::size_t index = nextIndex;
					if (!element.designators.empty() && element.designators.front().kind == DesignatorKind::Array &&
						element.designators.front().index != nullptr && element.designators.front().index->constantValue.has_value() &&
						*element.designators.front().index->constantValue >= 0)
					{
						index = static_cast<std::size_t>(*element.designators.front().index->constantValue);
					}
					if (index >= *type.arrayCount) return false;
					if (!serializeInitializerItem(element, type, data, offset, index)) return false;
					nextIndex = index + 1;
				}
				return true;
			}
			if (type.kind == SemanticTypeKind::Aggregate && type.aggregate != nullptr)
			{
				if (initializer.expression != nullptr ||
					(type.aggregate->kind == AggregateKind::Union && initializer.elements.size() > 1)) return false;
				std::size_t nextIndex = 0;
				for (const auto& element : initializer.elements)
				{
					std::size_t index = nextIndex;
					if (!element.designators.empty() && element.designators.front().kind == DesignatorKind::Member)
					{
						const auto access = memberAccessByName(type, element.designators.front().member);
						if (!access.has_value()) return false;
						for (std::size_t candidateIndex = 0;
							candidateIndex < type.aggregate->memberOffsets.size(); ++candidateIndex)
						{
							const auto* candidate = aggregateMemberAt(type, candidateIndex);
							if (candidate != nullptr && candidate->declarator.name == element.designators.front().member)
							{
								index = candidateIndex;
								break;
							}
						}
					}
					if (index >= type.aggregate->memberOffsets.size() ||
						!serializeInitializerItem(element, type, data, offset, index)) return false;
					nextIndex = index + 1;
				}
				return true;
			}
			return false;
		}

		[[nodiscard]] bool containsAggregate(const SemanticType& type)
		{
			if (type.kind == SemanticTypeKind::Aggregate) return true;
			return type.kind == SemanticTypeKind::Array && type.elementType != nullptr &&
				containsAggregate(*type.elementType);
		}
	}

	void TacLowerer::lowerGlobalDeclaration(const Declaration& declaration, TacModule& module)
	{
		for (const auto& item : declaration.declarators)
		{
			const auto type = item.declarator.resolvedType;
			if (type == nullptr || type->kind == SemanticTypeKind::Function || declaration.isTypedef ||
				item.declarator.name.empty()) continue;
			TacGlobal global;
			global.name = item.declarator.name;
			global.type = *type;
			global.hasInternalLinkage = hasSpecifier(declaration.specifiers, TokenKind::KwStatic);
			global.isExternalDeclaration = hasSpecifier(declaration.specifiers, TokenKind::KwExtern) &&
				item.initializer == nullptr;
			global.isZeroInitialized = !global.isExternalDeclaration && item.initializer == nullptr;
			if (item.initializer != nullptr)
			{
				if (containsAggregate(*type))
				{
					if (!type->layout.has_value())
					{
						module.complete = false;
					}
					else
					{
						global.initializerData.resize(type->layout->size, 0);
						if (!serializeInitializerBody(*item.initializer, *type, global.initializerData, 0))
						{
							module.complete = false;
							global.initializerData.clear();
						}
					}
				}
				if (type->kind == SemanticTypeKind::Array && type->elementType != nullptr &&
					type->elementType->kind == SemanticTypeKind::Array &&
					item.initializer->expression == nullptr && !item.initializer->elements.empty())
				{
					if (!flattenArrayInitializer(*item.initializer, *type, global.initializerElements))
					{
						if (global.initializerData.empty()) module.complete = false;
						global.initializerElements.clear();
					}
				}
				else if (type->kind == SemanticTypeKind::Array && type->elementType != nullptr &&
					type->elementType->kind == SemanticTypeKind::Aggregate &&
					item.initializer->expression == nullptr && !item.initializer->elements.empty())
				{
					if (!flattenArrayInitializer(*item.initializer, *type, global.initializerElements))
					{
						if (global.initializerData.empty()) module.complete = false;
						global.initializerElements.clear();
					}
				}
				else if (type->kind == SemanticTypeKind::Aggregate &&
					item.initializer->expression == nullptr && !item.initializer->elements.empty())
				{
					if (!flattenAggregateInitializer(*item.initializer, *type, global.initializerElements))
					{
						if (global.initializerData.empty()) module.complete = false;
						global.initializerElements.clear();
					}
				}
				else if (type->kind == SemanticTypeKind::Array && type->elementType != nullptr &&
					(type->elementType->kind == SemanticTypeKind::Boolean ||
						type->elementType->kind == SemanticTypeKind::Integer ||
						type->elementType->kind == SemanticTypeKind::Floating ||
						type->elementType->kind == SemanticTypeKind::Pointer) &&
					item.initializer->expression == nullptr && !item.initializer->elements.empty())
				{
					if (!type->arrayCount.has_value() ||
						(item.initializer->elements.size() > *type->arrayCount &&
							std::all_of(item.initializer->elements.begin(), item.initializer->elements.end(),
								[](const Initializer& element) { return element.designators.empty(); })))
					{
						module.complete = false;
					}
					else
					{
						global.initializerElements.resize(*type->arrayCount, 0);
						std::size_t nextIndex = 0;
						for (const auto& element : item.initializer->elements)
						{
							std::size_t index = nextIndex;
							if (!element.designators.empty())
							{
								if (element.designators.size() != 1 ||
									element.designators.front().kind != DesignatorKind::Array ||
									element.designators.front().index == nullptr ||
									!element.designators.front().index->constantValue.has_value() ||
									*element.designators.front().index->constantValue < 0 ||
									static_cast<std::uint64_t>(*element.designators.front().index->constantValue) >=
										static_cast<std::uint64_t>(*type->arrayCount))
								{
									module.complete = false;
									global.initializerElements.clear();
									break;
								}
								index = static_cast<std::size_t>(
									*element.designators.front().index->constantValue);
							}
							if (index >= *type->arrayCount)
							{
								module.complete = false;
								global.initializerElements.clear();
								break;
							}
							const auto value = constantInitializerValue(element);
							if (!value.has_value())
							{
								module.complete = false;
								global.initializerElements.clear();
								break;
							}
							global.initializerElements[index] = *value;
							nextIndex = index + 1;
						}
					}
				}
				else if (type->kind == SemanticTypeKind::Array && type->elementType != nullptr &&
					type->elementType->kind == SemanticTypeKind::Integer &&
					type->elementType->scalar == ScalarType::Char && item.initializer->expression != nullptr &&
					item.initializer->expression->kind == ExpressionKind::StringLiteral)
				{
					if (!decodeStringLiteral(item.initializer->expression->text, global.initializerBytes) ||
						(type->arrayCount.has_value() && global.initializerBytes.size() - 1 > *type->arrayCount))
					{
						module.complete = false;
					}
					else if (type->arrayCount.has_value())
					{
						// Preserve bounded char-array initializer behavior:
						// if the decoded literal only exceeds the bound due to the implicit terminator,
						// drop that trailing '\0' and then pad/truncate to the declared bound.
						if (global.initializerBytes.size() > *type->arrayCount)
						{
							global.initializerBytes.pop_back();
						}
						global.initializerBytes.resize(*type->arrayCount, 0);
					}
				}
				else
				{
					if (type->kind == SemanticTypeKind::Boolean || type->kind == SemanticTypeKind::Integer ||
						type->kind == SemanticTypeKind::Floating || type->kind == SemanticTypeKind::Pointer)
					{
						global.initializerValue = constantInitializerValue(*item.initializer);
						if (type->kind == SemanticTypeKind::Floating && item.initializer->expression != nullptr)
						{
							global.initializerFloatingValue = item.initializer->expression->text;
						}
					}
					if (!global.initializerValue.has_value() && global.initializerFloatingValue.empty()) module.complete = false;
				}
				global.isZeroInitialized = false;
			}
			const auto existing = std::find_if(module.globals.begin(), module.globals.end(),
				[&global](const TacGlobal& candidate) { return candidate.name == global.name; });
			if (existing == module.globals.end())
			{
				module.globals.push_back(std::move(global));
			}
			else if (existing->isExternalDeclaration || item.initializer != nullptr)
			{
				*existing = std::move(global);
			}
		}
	}

	std::string TacLowerer::newTemporary()
	{
		return "%t" + std::to_string(nextTemporary_++);
	}

	std::string TacLowerer::newLabel()
	{
		return "%L" + std::to_string(nextLabel_++);
	}

	std::string TacLowerer::lowerAddress(const Expression& expression, TacFunction& function)
	{
		const SemanticType type = expression.resolvedType != nullptr ? *expression.resolvedType : SemanticType{};
		if (expression.kind == ExpressionKind::Identifier)
		{
			const auto address = newTemporary();
			emit(function, TacOpcode::Address, address,
				expression.resolvedSymbol.empty() ? expression.text : expression.resolvedSymbol,
				{}, {}, type, expression.location);
			return address;
		}
		if (expression.kind == ExpressionKind::Unary && expression.operation == TokenKind::Star &&
			!expression.operands.empty() && expression.operands.front() != nullptr)
		{
			return lowerExpression(*expression.operands.front(), function);
		}
		if (expression.kind == ExpressionKind::CompoundLiteral && expression.initializer != nullptr &&
			expression.resolvedType != nullptr)
		{
			const auto address = newTemporary();
			emit(function, TacOpcode::Address, address, "compound-literal-" + address.substr(2), {}, {}, type, expression.location);
			lowerInitializer(*expression.initializer, address, *expression.resolvedType, function);
			return address;
		}
		if (expression.kind == ExpressionKind::Member && expression.operands.size() == 1 &&
			expression.operands[0] != nullptr)
		{
			const auto& baseType = expression.operands[0]->resolvedType != nullptr ?
				*expression.operands[0]->resolvedType : type;
			const auto memberAccess = memberAccessByName(baseType, expression.text);
			const auto base = expression.operation == TokenKind::Arrow ?
				lowerExpression(*expression.operands[0], function) :
				lowerAddress(*expression.operands[0], function);
			const auto address = newTemporary();
			emit(function, TacOpcode::Binary, address, base, expression.text, "member-address", type,
				expression.location);
			if (memberAccess.has_value())
			{
				function.instructions.back().memberAccess = *memberAccess;
			}
			else
			{
				function.complete = false;
			}
			return address;
		}
		if (expression.kind == ExpressionKind::Subscript && expression.operands.size() == 2 &&
			expression.operands[0] != nullptr && expression.operands[1] != nullptr)
		{
			const auto& left = *expression.operands[0];
			const auto& right = *expression.operands[1];
			const auto isPointerOrArray = [](const Expression& operand)
			{
				return operand.resolvedType != nullptr &&
					(operand.resolvedType->kind == SemanticTypeKind::Pointer ||
						operand.resolvedType->kind == SemanticTypeKind::Array);
			};
			const Expression* baseExpression = &left;
			const Expression* indexExpression = &right;
			if (!isPointerOrArray(left) && isPointerOrArray(right))
			{
				baseExpression = &right;
				indexExpression = &left;
			}
			const auto base = lowerExpression(*baseExpression, function);
			const auto index = lowerExpression(*indexExpression, function);
			const auto address = newTemporary();
			emit(function, TacOpcode::Binary, address, base, index, "index-address", type, expression.location);
			return address;
		}
		function.complete = false;
		return {};
	}

	void TacLowerer::lowerInitializer(const Initializer& initializer, const std::string& address,
		const SemanticType& type, TacFunction& function)
	{
		if (initializer.expression == nullptr ||
			(type.kind == SemanticTypeKind::Array && initializer.expression->kind == ExpressionKind::StringLiteral))
		{
			emit(function, TacOpcode::ZeroInitialize, {}, address, {}, {}, type, initializer.location);
		}
		if (initializer.expression != nullptr)
		{
			if (type.kind == SemanticTypeKind::Array &&
				initializer.expression->kind == ExpressionKind::StringLiteral)
			{
				std::vector<std::int64_t> characters;
				if (type.elementType == nullptr || type.elementType->kind != SemanticTypeKind::Integer ||
					type.elementType->scalar != ScalarType::Char ||
					!decodeStringLiteral(initializer.expression->text, characters) ||
					(type.arrayCount.has_value() && characters.size() > *type.arrayCount + 1))
				{
					function.complete = false;
					return;
				}
				if (type.arrayCount.has_value() && characters.size() == *type.arrayCount + 1)
				{
					characters.pop_back();
				}
				for (std::size_t index = 0; index < characters.size(); ++index)
				{
					const auto elementAddress = newTemporary();
					emit(function, TacOpcode::Binary, elementAddress, address, std::to_string(index),
						"initializer-address", *type.elementType, initializer.location);
					const auto value = newTemporary();
					emit(function, TacOpcode::Constant, value, std::to_string(characters[index]), {},
						"string-character", *type.elementType, initializer.location);
					emit(function, TacOpcode::Store, {}, elementAddress, value, {}, *type.elementType,
						initializer.location);
				}
				return;
			}
			const auto value = lowerExpression(*initializer.expression, function);
			emit(function, TacOpcode::Store, {}, address, value, {}, type, initializer.location);
			return;
		}
		const bool isArray = type.kind == SemanticTypeKind::Array && type.elementType != nullptr;
		const SemanticType* elementType = isArray ? type.elementType.get() : &type;
		std::size_t index = 0;
		for (const auto& element : initializer.elements)
		{
			if (element.designators.size() > 1)
			{
				std::string designatedAddress = address;
				const SemanticType* designatedType = &type;
				bool validPath = true;
				for (const auto& designator : element.designators)
				{
					const SemanticType* selectedType = nullptr;
					std::string operand;
					std::string operation;
					std::optional<TacInstruction::MemberAccess> selectedMemberAccess;
					if (designator.kind == DesignatorKind::Member &&
						designatedType->kind == SemanticTypeKind::Aggregate && designatedType->aggregate != nullptr)
					{
						for (const auto& declaration : designatedType->aggregate->members)
						{
							for (const auto& declarator : declaration.declarators)
							{
								if (declarator.declarator.name == designator.member &&
									declarator.declarator.resolvedType != nullptr)
								{
									selectedType = declarator.declarator.resolvedType.get();
									break;
								}
							}
							if (selectedType != nullptr) break;
						}
						operand = designator.member;
						operation = "member-address";
						selectedMemberAccess = memberAccessByName(*designatedType, designator.member);
						if (!selectedMemberAccess.has_value())
						{
							validPath = false;
							break;
						}
					}
					else if (designator.kind == DesignatorKind::Array &&
						designatedType->kind == SemanticTypeKind::Array && designatedType->elementType != nullptr &&
						designator.index != nullptr && designator.index->constantValue.has_value())
					{
						selectedType = designatedType->elementType.get();
						operand = std::to_string(*designator.index->constantValue);
						operation = "initializer-address";
					}
					if (selectedType == nullptr)
					{
						validPath = false;
						break;
					}
					const auto nextAddress = newTemporary();
					emit(function, TacOpcode::Binary, nextAddress, designatedAddress, operand, operation,
						*selectedType, element.location);
					if (selectedMemberAccess.has_value())
					{
						function.instructions.back().memberAccess = *selectedMemberAccess;
					}
					designatedAddress = nextAddress;
					designatedType = selectedType;
				}
				if (validPath)
				{
					lowerInitializer(element, designatedAddress, *designatedType, function);
				}
				else
				{
					function.complete = false;
				}
				continue;
			}
			std::string member;
			const SemanticType* selectedType = elementType;
			if (!element.designators.empty())
			{
				const auto& designator = element.designators.front();
				if (designator.kind == DesignatorKind::Array && designator.index != nullptr &&
					designator.index->constantValue.has_value())
				{
					index = static_cast<std::size_t>(*designator.index->constantValue);
				}
				else if (designator.kind == DesignatorKind::Member)
				{
					member = designator.member;
					if (type.kind == SemanticTypeKind::Aggregate && type.aggregate != nullptr)
					{
						for (const auto& declaration : type.aggregate->members)
						{
							for (const auto& declarator : declaration.declarators)
							{
								if (declarator.declarator.name == member && declarator.declarator.resolvedType != nullptr)
								{
									selectedType = declarator.declarator.resolvedType.get();
								}
							}
						}
					}
				}
			}
			if (!member.empty() && type.kind == SemanticTypeKind::Aggregate)
			{
				bool foundMember = false;
				if (type.aggregate != nullptr)
				{
					for (const auto& declaration : type.aggregate->members)
					{
						for (const auto& declarator : declaration.declarators)
						{
							if (declarator.declarator.name == member && declarator.declarator.resolvedType != nullptr)
							{
								selectedType = declarator.declarator.resolvedType.get();
								foundMember = true;
							}
						}
					}
				}
				if (!foundMember)
				{
					function.complete = false;
					continue;
				}
				const auto elementAddress = newTemporary();
				emit(function, TacOpcode::Binary, elementAddress, address, member,
					"member-address", *selectedType, element.location);
				lowerInitializer(element, elementAddress, *selectedType, function);
				continue;
			}
			if (member.empty() && !isArray && type.kind == SemanticTypeKind::Aggregate)
			{
				if (type.aggregate == nullptr)
				{
					function.complete = false;
					continue;
				}
				std::size_t memberIndex = 0;
				bool foundMember = false;
				for (const auto& declaration : type.aggregate->members)
				{
					for (const auto& declarator : declaration.declarators)
					{
						if (declarator.declarator.resolvedType == nullptr) continue;
						if (memberIndex++ == index)
						{
							selectedType = declarator.declarator.resolvedType.get();
							foundMember = true;
							break;
						}
					}
					if (foundMember) break;
				}
				if (!foundMember)
				{
					function.complete = false;
					continue;
				}
				const auto elementAddress = newTemporary();
				const auto access = memberAccessAt(type, index++);
				if (!access.has_value())
				{
					function.complete = false;
					continue;
				}
				emit(function, TacOpcode::Binary, elementAddress, address, std::to_string(index - 1),
					"member-address", *selectedType, element.location);
				function.instructions.back().memberAccess = *access;
				lowerInitializer(element, elementAddress, *selectedType, function);
				continue;
			}
			if (member.empty() && !isArray && type.kind != SemanticTypeKind::Aggregate)
			{
				if (index++ != 0)
				{
					function.complete = false;
					continue;
				}
				lowerInitializer(element, address, *elementType, function);
				continue;
			}
			const auto elementAddress = newTemporary();
			emit(function, TacOpcode::Binary, elementAddress, address,
				member.empty() ? std::to_string(index++) : member,
				member.empty() ? "initializer-address" : "member-address", *selectedType, element.location);
			if (!member.empty())
			{
				const auto access = memberAccessByName(type, member);
				if (!access.has_value())
				{
					function.complete = false;
					continue;
				}
				function.instructions.back().memberAccess = *access;
			}
			lowerInitializer(element, elementAddress, *selectedType, function);
		}
	}

	void TacLowerer::emit(TacFunction& function, TacOpcode opcode, std::string result, std::string first,
		std::string second, std::string operation, const SemanticType& type, SourceLocation location)
	{
		function.instructions.push_back({ opcode, std::move(result), std::move(first), std::move(second),
			std::move(operation), type, location });
	}

	std::string TacLowerer::lowerExpression(const Expression& expression, TacFunction& function)
	{
		const SemanticType type = expression.resolvedType != nullptr ? *expression.resolvedType : SemanticType{};
		if (expression.kind == ExpressionKind::NumberLiteral || expression.kind == ExpressionKind::CharacterLiteral)
		{
			const auto result = newTemporary();
			if (type.kind == SemanticTypeKind::Floating)
			{
				emit(function, TacOpcode::Constant, result, expression.text, {}, "float-constant", type, expression.location);
			}
			else
			{
				const auto value = expression.constantValue.has_value() ? std::to_string(*expression.constantValue) :
					expression.text;
				emit(function, TacOpcode::Constant, result, value, {}, {}, type, expression.location);
			}
			return result;
		}
		if (expression.kind == ExpressionKind::StringLiteral)
		{
			const auto result = newTemporary();
			std::vector<std::int64_t> decoded;
			if (!decodeStringLiteral(expression.text, decoded))
			{
				function.complete = false;
				return result;
			}
			TacFunction::StringLiteral literal;
			literal.name = function.name + "_str_" + result.substr(2);
			literal.bytes.reserve(decoded.size());
			for (const auto value : decoded) literal.bytes.push_back(static_cast<std::uint8_t>(value));
			function.stringLiterals.push_back(std::move(literal));
			emit(function, TacOpcode::Constant, result, function.stringLiterals.back().name, {}, "string", type, expression.location);
			return result;
		}
		if (expression.kind == ExpressionKind::Identifier)
		{
			const auto address = lowerAddress(expression, function);
			if (type.kind == SemanticTypeKind::Function || type.kind == SemanticTypeKind::Array)
			{
				return address;
			}
			const auto result = newTemporary();
			emit(function, TacOpcode::Load, result, address, {}, {}, type, expression.location);
			return result;
		}
		if (expression.kind == ExpressionKind::Subscript && expression.operands.size() == 2 &&
			expression.operands[0] != nullptr && expression.operands[1] != nullptr)
		{
			const auto address = lowerAddress(expression, function);
			const auto result = newTemporary();
			emit(function, TacOpcode::Load, result, address, {}, {}, type, expression.location);
			return result;
		}
		if (expression.kind == ExpressionKind::CompoundLiteral && expression.initializer != nullptr &&
			expression.typeName != nullptr)
		{
			const auto address = newTemporary();
			emit(function, TacOpcode::Address, address, "compound-literal-" + address.substr(2), {}, {}, type, expression.location);
			lowerInitializer(*expression.initializer, address, type, function);
			if (type.kind == SemanticTypeKind::Boolean || type.kind == SemanticTypeKind::Integer ||
				type.kind == SemanticTypeKind::Floating || type.kind == SemanticTypeKind::Pointer)
			{
				const auto result = newTemporary();
				emit(function, TacOpcode::Load, result, address, {}, {}, type, expression.location);
				return result;
			}
			return address;
		}
		if (expression.kind == ExpressionKind::Binary && expression.operands.size() == 2 &&
			expression.operands[0] != nullptr && expression.operands[1] != nullptr)
		{
			if (expression.operation == TokenKind::LogicalAnd || expression.operation == TokenKind::LogicalOr)
			{
				const auto result = newTemporary();
				const auto rhsLabel = newLabel();
				const auto shortLabel = newLabel();
				const auto endLabel = newLabel();
				const auto left = lowerExpression(*expression.operands[0], function);
				const auto trueTarget = expression.operation == TokenKind::LogicalAnd ? rhsLabel : shortLabel;
				const auto falseTarget = expression.operation == TokenKind::LogicalAnd ? shortLabel : rhsLabel;
				emit(function, TacOpcode::Branch, {}, left, trueTarget, falseTarget, {}, expression.location);
				emit(function, TacOpcode::Label, {}, shortLabel, {}, {}, {}, expression.location);
				const auto shortValue = newTemporary();
				emit(function, TacOpcode::Constant, shortValue,
					expression.operation == TokenKind::LogicalAnd ? "0" : "1", {}, {}, type, expression.location);
				emit(function, TacOpcode::Binary, result, shortValue, {}, "copy", type, expression.location);
				emit(function, TacOpcode::Jump, {}, endLabel, {}, {}, {}, expression.location);
				emit(function, TacOpcode::Label, {}, rhsLabel, {}, {}, {}, expression.location);
				const auto right = lowerExpression(*expression.operands[1], function);
				emit(function, TacOpcode::Unary, result, right, {}, "booleanize", type, expression.location);
				emit(function, TacOpcode::Label, {}, endLabel, {}, {}, {}, expression.location);
				return result;
			}
			if (expression.operation == TokenKind::Comma)
			{
				static_cast<void>(lowerExpression(*expression.operands[0], function));
				return lowerExpression(*expression.operands[1], function);
			}
			if (expression.operation == TokenKind::Assign || expression.operation == TokenKind::AddAssign ||
				expression.operation == TokenKind::SubtractAssign || expression.operation == TokenKind::MultiplyAssign ||
				expression.operation == TokenKind::DivideAssign || expression.operation == TokenKind::ModuloAssign ||
				expression.operation == TokenKind::AndAssign || expression.operation == TokenKind::OrAssign ||
				expression.operation == TokenKind::XorAssign || expression.operation == TokenKind::ShiftLeftAssign ||
				expression.operation == TokenKind::ShiftRightAssign)
			{
				const auto address = lowerAddress(*expression.operands[0], function);
				auto value = lowerExpression(*expression.operands[1], function);
				if (expression.operation != TokenKind::Assign)
				{
					const auto operationType = expression.compoundOperationType != nullptr ?
						*expression.compoundOperationType : type;
					const auto previous = newTemporary();
					emit(function, TacOpcode::Load, previous, address, {}, {}, type, expression.location);
					const auto combined = newTemporary();
					TokenKind operation = TokenKind::EndOfFile;
					switch (expression.operation)
					{
					case TokenKind::AddAssign: operation = TokenKind::Plus; break;
					case TokenKind::SubtractAssign: operation = TokenKind::Minus; break;
					case TokenKind::MultiplyAssign: operation = TokenKind::Star; break;
					case TokenKind::DivideAssign: operation = TokenKind::Slash; break;
					case TokenKind::ModuloAssign: operation = TokenKind::Percent; break;
					case TokenKind::AndAssign: operation = TokenKind::Ampersand; break;
					case TokenKind::OrAssign: operation = TokenKind::Pipe; break;
					case TokenKind::XorAssign: operation = TokenKind::Caret; break;
					case TokenKind::ShiftLeftAssign: operation = TokenKind::ShiftLeft; break;
					case TokenKind::ShiftRightAssign: operation = TokenKind::ShiftRight; break;
				default: break;
					}
					emit(function, TacOpcode::Binary, combined, previous, value,
						std::to_string(static_cast<int>(operation)),
						operationType, expression.location);
					if (expression.compoundOperationType != nullptr &&
						(expression.compoundOperationType->scalar != type.scalar ||
							expression.compoundOperationType->isUnsigned != type.isUnsigned))
					{
						const auto converted = newTemporary();
						emit(function, TacOpcode::Unary, converted, combined, {}, "cast", type, expression.location);
						value = converted;
					}
					else
					{
						value = combined;
					}
				}
				emit(function, TacOpcode::Store, {}, address, value, {}, type, expression.location);
				return value;
			}
			const auto left = lowerExpression(*expression.operands[0], function);
			const auto right = lowerExpression(*expression.operands[1], function);
			const auto result = newTemporary();
			emit(function, TacOpcode::Binary, result, left, right, std::to_string(static_cast<int>(expression.operation)),
				type, expression.location);
			function.instructions.back().comparisonIsUnsigned = expression.comparisonIsUnsigned;
			if (expression.operation == TokenKind::Minus && expression.operands[0]->resolvedType != nullptr &&
				expression.operands[1]->resolvedType != nullptr &&
				expression.operands[0]->resolvedType->kind == SemanticTypeKind::Pointer &&
				expression.operands[1]->resolvedType->kind == SemanticTypeKind::Pointer &&
				expression.operands[0]->resolvedType->elementType != nullptr &&
				expression.operands[0]->resolvedType->elementType->layout.has_value())
			{
				function.instructions.back().pointerDifferenceStride =
					expression.operands[0]->resolvedType->elementType->layout->size;
			}
			if (expression.operation == TokenKind::Plus && expression.operands[0]->resolvedType != nullptr &&
				expression.operands[1]->resolvedType != nullptr &&
				expression.operands[0]->resolvedType->kind != SemanticTypeKind::Pointer &&
				expression.operands[1]->resolvedType->kind == SemanticTypeKind::Pointer)
			{
				function.instructions.back().pointerAdditionOffsetIsFirst = true;
			}
			return result;
		}
		if (expression.kind == ExpressionKind::Unary && expression.operands.size() == 1 &&
			expression.operands[0] != nullptr)
		{
			if (expression.operation == TokenKind::Ampersand)
			{
				return lowerAddress(*expression.operands[0], function);
			}
			if (expression.operation == TokenKind::Star)
			{
				const auto address = lowerAddress(expression, function);
				const auto result = newTemporary();
				emit(function, TacOpcode::Load, result, address, {}, {}, type, expression.location);
				return result;
			}
			if (expression.operation == TokenKind::Increment || expression.operation == TokenKind::Decrement)
			{
				const auto address = lowerAddress(*expression.operands[0], function);
				const auto previous = newTemporary();
				emit(function, TacOpcode::Load, previous, address, {}, {}, type, expression.location);
				const auto one = newTemporary();
				emit(function, TacOpcode::Constant, one, "1", {}, {}, type, expression.location);
				const auto result = newTemporary();
				emit(function, TacOpcode::Binary, result, previous, one,
					std::to_string(static_cast<int>(expression.operation == TokenKind::Increment ?
						TokenKind::Plus : TokenKind::Minus)), type, expression.location);
				emit(function, TacOpcode::Store, {}, address, result, {}, type, expression.location);
				return result;
			}
			const auto operand = lowerExpression(*expression.operands[0], function);
			const auto result = newTemporary();
			emit(function, TacOpcode::Unary, result, operand, {}, std::to_string(static_cast<int>(expression.operation)),
				type, expression.location);
			return result;
		}

		if (expression.kind == ExpressionKind::Cast && expression.operands.size() == 1 &&
			expression.operands[0] != nullptr)
		{
			const auto operand = lowerExpression(*expression.operands[0], function);
			const auto result = newTemporary();
			emit(function, TacOpcode::Unary, result, operand, {}, "cast", type, expression.location);
			return result;
		}
		if (expression.kind == ExpressionKind::Conditional && expression.operands.size() == 3 &&
			std::all_of(expression.operands.begin(), expression.operands.end(),
				[](const ExpressionPtr& operand) { return operand != nullptr; }))
		{
			const auto condition = lowerExpression(*expression.operands[0], function);
			const auto trueLabel = newLabel();
			const auto falseLabel = newLabel();
			const auto endLabel = newLabel();
			const auto result = newTemporary();
			emit(function, TacOpcode::Branch, {}, condition, trueLabel, falseLabel, {}, expression.location);
			emit(function, TacOpcode::Label, {}, trueLabel, {}, {}, {}, expression.location);
			const auto trueValue = lowerExpression(*expression.operands[1], function);
			emit(function, TacOpcode::Binary, result, trueValue, {}, "copy", type, expression.location);
			emit(function, TacOpcode::Jump, {}, endLabel, {}, {}, {}, expression.location);
			emit(function, TacOpcode::Label, {}, falseLabel, {}, {}, {}, expression.location);
			const auto falseValue = lowerExpression(*expression.operands[2], function);
			emit(function, TacOpcode::Binary, result, falseValue, {}, "copy", type, expression.location);
			emit(function, TacOpcode::Label, {}, endLabel, {}, {}, {}, expression.location);
			return result;
		}
		if (expression.kind == ExpressionKind::Postfix && expression.operands.size() == 1 &&
			expression.operands[0] != nullptr)
		{
			const auto address = lowerAddress(*expression.operands[0], function);
			const auto oldValue = newTemporary();
			emit(function, TacOpcode::Load, oldValue, address, {}, {}, type, expression.location);
			const auto one = newTemporary();
			emit(function, TacOpcode::Constant, one, "1", {}, {}, type, expression.location);
			const auto newValue = newTemporary();
			emit(function, TacOpcode::Binary, newValue, oldValue, one,
				std::to_string(static_cast<int>(expression.operation == TokenKind::Increment ?
					TokenKind::Plus : TokenKind::Minus)), type, expression.location);
			emit(function, TacOpcode::Store, {}, address, newValue, {}, type, expression.location);
			return oldValue;
		}
		if (expression.kind == ExpressionKind::Member && expression.operands.size() == 1 &&
			expression.operands[0] != nullptr)
		{
			if (expression.resolvedType == nullptr)
			{
				function.complete = false;
				return {};
			}
			const auto base = expression.operation == TokenKind::Arrow ?
				lowerExpression(*expression.operands[0], function) :
				lowerAddress(*expression.operands[0], function);
			const auto address = newTemporary();
			emit(function, TacOpcode::Binary, address, base, expression.text, "member-address", type,
				expression.location);
			const auto result = newTemporary();
			emit(function, TacOpcode::Load, result, address, {}, {}, type, expression.location);
			return result;
		}
		if (expression.kind == ExpressionKind::Subscript && expression.operands.size() == 2 &&
			expression.operands[0] != nullptr && expression.operands[1] != nullptr)
		{
			const auto address = lowerAddress(expression, function);
			const auto result = newTemporary();
			emit(function, TacOpcode::Load, result, address, {}, {}, type, expression.location);
			return result;
		}
		if (expression.kind == ExpressionKind::Call && !expression.operands.empty() && expression.operands.front() != nullptr)
		{
			const auto callee = lowerExpression(*expression.operands.front(), function);
			std::string arguments;
			for (std::size_t index = 1; index < expression.operands.size(); ++index)
			{
				if (expression.operands[index] != nullptr)
				{
					if (!arguments.empty()) arguments += ",";
					auto argument = lowerExpression(*expression.operands[index], function);
					const auto argumentIndex = index - 1;
					if (argumentIndex < expression.callArgumentTypes.size() &&
						expression.callArgumentTypes[argumentIndex] != nullptr)
					{
						const auto& promotedType = *expression.callArgumentTypes[argumentIndex];
						const auto result = newTemporary();
						emit(function, TacOpcode::Unary, result, argument, {}, "default-argument-promotion",
							promotedType, expression.operands[index]->location);
						argument = result;
					}
					arguments += argument;
				}
			}
			const auto result = newTemporary();
			emit(function, TacOpcode::Call, result, callee, arguments, {}, type, expression.location);
			return result;
		}
		if (expression.kind == ExpressionKind::Sizeof && expression.constantValue.has_value())
		{
			const auto result = newTemporary();
			emit(function, TacOpcode::Constant, result, std::to_string(*expression.constantValue), {}, {}, type,
				expression.location);
			return result;
		}
		function.complete = false;
		return {};
	}

	void TacLowerer::lowerStatement(const Statement& statement, TacFunction& function)
	{
		if (statement.kind == StatementKind::Compound)
		{
			for (const auto& child : statement.statements)
			{
				if (child != nullptr) lowerStatement(*child, function);
			}
			return;
		}
		if (statement.kind == StatementKind::Declaration)
		{
			lowerDeclarations(statement.declarations, function);
			return;
		}
		if (statement.kind == StatementKind::If && !statement.statements.empty() && statement.expression != nullptr)
		{
			const auto condition = lowerExpression(*statement.expression, function);
			const auto thenLabel = newLabel();
			const auto endLabel = newLabel();
			const auto elseLabel = statement.statements.size() > 1 ? newLabel() : endLabel;
			emit(function, TacOpcode::Branch, {}, condition, thenLabel, elseLabel, {}, statement.location);
			emit(function, TacOpcode::Label, {}, thenLabel, {}, {}, {}, statement.location);
			lowerStatement(*statement.statements.front(), function);
			if (statement.statements.size() > 1)
			{
				emit(function, TacOpcode::Jump, {}, endLabel, {}, {}, {}, statement.location);
				emit(function, TacOpcode::Label, {}, elseLabel, {}, {}, {}, statement.location);
				lowerStatement(*statement.statements[1], function);
			}
			emit(function, TacOpcode::Label, {}, endLabel, {}, {}, {}, statement.location);
			return;
		}
		if (statement.kind == StatementKind::While && !statement.statements.empty() && statement.expression != nullptr)
		{
			const auto conditionLabel = newLabel();
			const auto bodyLabel = newLabel();
			const auto endLabel = newLabel();
			emit(function, TacOpcode::Label, {}, conditionLabel, {}, {}, {}, statement.location);
			const auto condition = lowerExpression(*statement.expression, function);
			emit(function, TacOpcode::Branch, {}, condition, bodyLabel, endLabel, {}, statement.location);
			emit(function, TacOpcode::Label, {}, bodyLabel, {}, {}, {}, statement.location);
			breakTargets_.push_back(endLabel);
			continueTargets_.push_back(conditionLabel);
			lowerStatement(*statement.statements.front(), function);
			continueTargets_.pop_back();
			breakTargets_.pop_back();
			emit(function, TacOpcode::Jump, {}, conditionLabel, {}, {}, {}, statement.location);
			emit(function, TacOpcode::Label, {}, endLabel, {}, {}, {}, statement.location);
			return;
		}
		if (statement.kind == StatementKind::DoWhile && !statement.statements.empty() && statement.expression != nullptr)
		{
			const auto bodyLabel = newLabel();
			const auto conditionLabel = newLabel();
			const auto endLabel = newLabel();
			emit(function, TacOpcode::Label, {}, bodyLabel, {}, {}, {}, statement.location);
			breakTargets_.push_back(endLabel);
			continueTargets_.push_back(conditionLabel);
			lowerStatement(*statement.statements.front(), function);
			continueTargets_.pop_back();
			breakTargets_.pop_back();
			emit(function, TacOpcode::Label, {}, conditionLabel, {}, {}, {}, statement.location);
			const auto condition = lowerExpression(*statement.expression, function);
			emit(function, TacOpcode::Branch, {}, condition, bodyLabel, endLabel, {}, statement.location);
			emit(function, TacOpcode::Label, {}, endLabel, {}, {}, {}, statement.location);
			return;
		}
		if (statement.kind == StatementKind::For && !statement.statements.empty())
		{
			lowerDeclarations(statement.declarations, function);
			if (statement.expression != nullptr)
			{
				static_cast<void>(lowerExpression(*statement.expression, function));
			}
			const auto conditionLabel = newLabel();
			const auto bodyLabel = newLabel();
			const auto incrementLabel = newLabel();
			const auto endLabel = newLabel();
			emit(function, TacOpcode::Label, {}, conditionLabel, {}, {}, {}, statement.location);
			if (statement.secondExpression != nullptr)
			{
				const auto condition = lowerExpression(*statement.secondExpression, function);
				emit(function, TacOpcode::Branch, {}, condition, bodyLabel, endLabel, {}, statement.location);
			}
			else
			{
				emit(function, TacOpcode::Jump, {}, bodyLabel, {}, {}, {}, statement.location);
			}
			emit(function, TacOpcode::Label, {}, bodyLabel, {}, {}, {}, statement.location);
			breakTargets_.push_back(endLabel);
			continueTargets_.push_back(incrementLabel);
			lowerStatement(*statement.statements.front(), function);
			continueTargets_.pop_back();
			breakTargets_.pop_back();
			emit(function, TacOpcode::Label, {}, incrementLabel, {}, {}, {}, statement.location);
			if (statement.thirdExpression != nullptr)
			{
				static_cast<void>(lowerExpression(*statement.thirdExpression, function));
			}
			emit(function, TacOpcode::Jump, {}, conditionLabel, {}, {}, {}, statement.location);
			emit(function, TacOpcode::Label, {}, endLabel, {}, {}, {}, statement.location);
			return;
		}
		if (statement.kind == StatementKind::Switch && statement.expression != nullptr &&
			!statement.statements.empty())
		{
			struct SwitchCase
			{
				const Statement* statement{};
				std::string label;
				bool isDefault{};
			};
			std::vector<SwitchCase> cases;
			const auto collectCases = [&cases, this](const auto& self,
				const Statement& current) -> void
			{
				if (current.kind == StatementKind::Switch)
				{
					return;
				}
				if (current.kind == StatementKind::Case || current.kind == StatementKind::Default)
				{
					cases.push_back({ &current, newLabel(), current.kind == StatementKind::Default });
				}
				for (const auto& child : current.statements)
				{
					if (child != nullptr) self(self, *child);
				}
			};
			collectCases(collectCases, *statement.statements.front());
			const auto endLabel = newLabel();
			const auto defaultItem = std::find_if(cases.begin(), cases.end(),
				[](const SwitchCase& item) { return item.isDefault; });
			const auto defaultLabel = defaultItem != cases.end() ? defaultItem->label : endLabel;
			const auto value = lowerExpression(*statement.expression, function);
			SemanticType comparisonType;
			comparisonType.kind = SemanticTypeKind::Integer;
			comparisonType.scalar = ScalarType::Int;
			std::vector<const SwitchCase*> dispatchCases;
			for (const auto& item : cases)
			{
				if (!item.isDefault) dispatchCases.push_back(&item);
			}
			for (std::size_t caseIndex = 0; caseIndex < dispatchCases.size(); ++caseIndex)
			{
				const auto& item = *dispatchCases[caseIndex];
				if (item.statement->expression == nullptr || !item.statement->expression->constantValue.has_value())
				{
					function.complete = false;
					continue;
				}
				const auto caseValue = newTemporary();
				const auto caseText = std::to_string(*item.statement->expression->constantValue);
				emit(function, TacOpcode::Constant, caseValue,
					caseText, {}, {}, comparisonType, item.statement->location);
				const auto equal = newTemporary();
				emit(function, TacOpcode::Binary, equal, value, caseValue,
					std::to_string(static_cast<int>(TokenKind::EqualEqual)), comparisonType, item.statement->location);
				const auto nextCheck = caseIndex + 1 < dispatchCases.size() ? newLabel() : defaultLabel;
				emit(function, TacOpcode::Branch, {}, equal, item.label, nextCheck, {}, item.statement->location);
				if (caseIndex + 1 < dispatchCases.size())
				{
					emit(function, TacOpcode::Label, {}, nextCheck, {}, {}, {}, item.statement->location);
				}
			}
			emit(function, TacOpcode::Jump, {}, defaultLabel, {}, {}, {}, statement.location);
			auto& activeLabels = switchLabels_.emplace_back();
			for (const auto& item : cases)
			{
				activeLabels.emplace_back(item.statement, item.label);
			}
			breakTargets_.push_back(endLabel);
			lowerStatement(*statement.statements.front(), function);
			breakTargets_.pop_back();
			switchLabels_.pop_back();
			emit(function, TacOpcode::Label, {}, endLabel, {}, {}, {}, statement.location);
			return;
		}
		if (statement.kind == StatementKind::Case || statement.kind == StatementKind::Default)
		{
			for (auto labels = switchLabels_.rbegin(); labels != switchLabels_.rend(); ++labels)
			{
				const auto found = std::find_if(labels->begin(), labels->end(), [&statement](const auto& item)
				{
					return item.first == &statement;
				});
				if (found != labels->end())
				{
					emit(function, TacOpcode::Label, {}, found->second, {}, {}, {}, statement.location);
					for (const auto& child : statement.statements)
					{
						if (child != nullptr) lowerStatement(*child, function);
					}
					return;
				}
			}
			function.complete = false;
			return;
		}
		if ((statement.kind == StatementKind::Break || statement.kind == StatementKind::Continue) &&
			(statement.kind == StatementKind::Break ? !breakTargets_.empty() : !continueTargets_.empty()))
		{
			const auto& targets = statement.kind == StatementKind::Break ? breakTargets_ : continueTargets_;
			const auto& target = targets.back();
			emit(function, TacOpcode::Jump, {}, target, {}, {}, {}, statement.location);
			return;
		}
		if (statement.kind == StatementKind::Label && !statement.statements.empty())
		{
			const auto label = "label:" + statement.label;
			emit(function, TacOpcode::Label, {}, label, {}, {}, {}, statement.location);
			lowerStatement(*statement.statements.front(), function);
			return;
		}
		if (statement.kind == StatementKind::Goto)
		{
			emit(function, TacOpcode::Jump, {}, "label:" + statement.label, {}, {}, {}, statement.location);
			return;
		}
		if (statement.kind == StatementKind::Expression && statement.expression != nullptr)
		{
			static_cast<void>(lowerExpression(*statement.expression, function));
			return;
		}
		if (statement.kind == StatementKind::Return)
		{
			const auto value = statement.expression != nullptr ? lowerExpression(*statement.expression, function) : std::string{};
			SemanticType type;
			if (statement.expression != nullptr && statement.expression->resolvedType != nullptr)
			{
				type = *statement.expression->resolvedType;
			}
			else if (function.type.kind == SemanticTypeKind::Function && function.type.returnType != nullptr)
			{
				type = *function.type.returnType;
			}
			emit(function, TacOpcode::Return, {}, value, {}, {}, type, statement.location);
			return;
		}
		function.complete = false;
	}

	void TacLowerer::lowerDeclarations(const std::vector<Declaration>& declarations, TacFunction& function)
	{
		for (const auto& declaration : declarations)
		{
			for (const auto& item : declaration.declarators)
			{
				if (item.initializer != nullptr && item.declarator.resolvedType != nullptr)
				{
					Expression name;
					name.kind = ExpressionKind::Identifier;
					name.text = item.declarator.name;
					name.resolvedSymbol = item.declarator.name;
					name.resolvedType = item.declarator.resolvedType;
					name.location = item.declarator.location;
					lowerInitializer(*item.initializer, lowerAddress(name, function),
						*item.declarator.resolvedType, function);
				}
			}
		}
	}

	TacModule TacLowerer::lower(const TranslationUnit& unit)
	{
		TacModule module;
		for (const auto& declaration : unit.declarations)
		{
			if (const auto* objectDeclaration = std::get_if<Declaration>(&declaration))
			{
				lowerGlobalDeclaration(*objectDeclaration, module);
				continue;
			}
			const auto* definition = std::get_if<FunctionDefinition>(&declaration);
			if (definition == nullptr || definition->body == nullptr)
			{
				continue;
			}
			TacFunction function;
			function.name = definition->declarator.name;
			function.type = definition->declarator.resolvedType != nullptr ?
				*definition->declarator.resolvedType : SemanticType{};
			function.hasInternalLinkage = hasSpecifier(definition->specifiers, TokenKind::KwStatic);
			if (!definition->declarator.suffixes.empty() &&
				definition->declarator.suffixes.front().kind == DeclaratorSuffix::Kind::Function)
			{
				const auto& functionSuffix = definition->declarator.suffixes.front();
				if (functionSuffix.oldStyleIdentifierList)
				{
					for (const auto& parameterName : functionSuffix.oldStyleParameterNames)
					{
						for (const auto& oldStyleDeclaration : definition->parameterDeclarations)
						{
							for (const auto& parameterItem : oldStyleDeclaration.declarators)
							{
								if (parameterItem.declarator.name == parameterName &&
									parameterItem.declarator.resolvedType != nullptr)
								{
									function.parameters.emplace_back(parameterName, *parameterItem.declarator.resolvedType);
								}
							}
						}
					}
				}
				else
				{
					for (const auto& parameter : functionSuffix.parameters)
					{
						if (!parameter.name.empty() && parameter.resolvedType != nullptr)
						{
							function.parameters.emplace_back(parameter.name, *parameter.resolvedType);
						}
					}
				}
			}
			nextTemporary_ = 0;
			nextLabel_ = 0;
			breakTargets_.clear();
			continueTargets_.clear();
			switchLabels_.clear();
			lowerStatement(*definition->body, function);
			module.complete = module.complete && function.complete;
			module.functions.push_back(std::move(function));
		}
		return module;
	}
}
