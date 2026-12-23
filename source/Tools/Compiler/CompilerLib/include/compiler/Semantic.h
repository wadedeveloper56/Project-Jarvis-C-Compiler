#pragma once

#include "Ast.h"
#include "DiagnosticEngine.h"
#include "TargetInfo.h"

#include <optional>
#include <memory>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace compiler
{
	enum class SemanticTypeKind
	{
		Void,
		Boolean,
		Integer,
		Floating,
		Aggregate,
		Pointer,
		Array,
		Function,
		Unknown
	};

	struct SemanticType;
	using SemanticTypePtr = std::shared_ptr<SemanticType>;

	enum class SemanticSymbolKind
	{
		Object,
		Function,
		Typedef,
		Enumerator
	};

	struct SemanticType
	{
		SemanticTypeKind kind{ SemanticTypeKind::Unknown };
		std::optional<ScalarType> scalar;
		bool isUnsigned{};
		bool isConst{};
		std::optional<TypeLayout> layout;
		std::string alias;
		SemanticTypePtr elementType;
		SemanticTypePtr returnType;
		std::vector<SemanticTypePtr> parameterTypes;
		std::optional<std::size_t> arrayCount;
		const AggregateSpecifier* aggregate{};
		bool variadic{};
		bool hasPrototype{};
	};

	struct SemanticSymbol
	{
		std::string name;
		SemanticSymbolKind kind{ SemanticSymbolKind::Object };
		SemanticType type;
		SourceLocation location;
		bool isDefinition{};
		bool isTentativeDefinition{};
		bool hasLinkage{};
		std::optional<std::int64_t> constantValue;
	};

	struct SemanticTag
	{
		std::string name;
		AggregateKind kind{ AggregateKind::Struct };
		const AggregateSpecifier* aggregate{};
	};

	struct SemanticValue
	{
		SemanticType type;
		std::optional<std::int64_t> constant;
		bool isLValue{};
	};

	class SemanticAnalyzer
	{
	public:
		SemanticAnalyzer(const TargetInfo& target, DiagnosticEngine& diagnostics);

		[[nodiscard]] bool analyze(TranslationUnit& unit);
		[[nodiscard]] const std::vector<SemanticSymbol>& globalSymbols() const noexcept;

	private:
		using Scope = std::unordered_map<std::string, SemanticSymbol>;
		using TagScope = std::unordered_map<std::string, SemanticTag>;
		struct SwitchContext
		{
			std::vector<std::int64_t> caseValues;
			bool hasDefault{};
		};
		struct LabelContext
		{
			std::vector<std::string> definitions;
			std::vector<std::pair<std::string, SourceLocation>> references;
		};

		[[nodiscard]] SemanticType resolveType(const DeclarationSpecifiers& specifiers, SourceLocation location);
		[[nodiscard]] SemanticType composeDeclaratorType(SemanticType base, Declarator& declarator);
		[[nodiscard]] SemanticType composeParameterType(ParameterDeclaration& parameter);
		void analyzeDeclaration(Declaration& declaration, bool fileScope, bool registerSymbols = true);
		void analyzeFunction(FunctionDefinition& function);
		void analyzeStatement(Statement& statement, bool createScope = true);
		void analyzeAggregate(AggregateSpecifier& aggregate);
		[[nodiscard]] SemanticValue analyzeExpression(Expression& expression, bool requireConstant = false);
		[[nodiscard]] std::optional<std::int64_t> evaluateConstant(Expression& expression);
		void analyzeInitializer(Initializer& initializer, const SemanticType& type);
		void declareSymbol(SemanticSymbol symbol, bool fileScope);
		[[nodiscard]] const SemanticSymbol* findSymbol(std::string_view name) const noexcept;
		[[nodiscard]] const SemanticTag* findTag(std::string_view name) const noexcept;
		void declareTag(const AggregateSpecifier& aggregate);

		const TargetInfo& target_;
		DiagnosticEngine& diagnostics_;
		std::vector<Scope> scopes_;
		std::vector<TagScope> tagScopes_;
		std::vector<SwitchContext> switchContexts_;
		std::vector<LabelContext> labelContexts_;
		std::size_t loopDepth_{};
		std::size_t breakableDepth_{};
		std::vector<SemanticSymbol> globalSymbols_;
		std::unordered_map<std::string, SemanticSymbol> linkedDeclarations_;
		SemanticTypePtr currentFunctionReturnType_;
	};
}
