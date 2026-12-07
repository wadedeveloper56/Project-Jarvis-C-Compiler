#include "jwcc2/Lexer.h"
#include "jwcc2/Parser.h"
#include "jwcc2/Preprocessor.h"
#include "CppUnitTest.h"

#include <array>
#include <filesystem>
#include <iostream>
#include <string>
#include <string_view>
#include <utility>

using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace
{
	bool TestC99Tokens()
	{
		jwcc2::SourceManager sources;
		const auto file = sources.addSource("lexer.c", "inline int f(void) { return _Bool; }\n");
		const auto mapped = sources.makeMappedSource(file);
		jwcc2::DiagnosticEngine diagnostics(sources);
		jwcc2::Lexer lexer(mapped, diagnostics);
		const auto tokens = lexer.lex();
		return tokens.size() == 12 &&
			tokens[0].kind == jwcc2::TokenKind::KwInline &&
			tokens[1].kind == jwcc2::TokenKind::KwInt &&
			tokens[2].kind == jwcc2::TokenKind::Identifier &&
			tokens[7].kind == jwcc2::TokenKind::KwReturn &&
			tokens[8].kind == jwcc2::TokenKind::KwBool &&
			tokens.back().kind == jwcc2::TokenKind::EndOfFile &&
			!diagnostics.hasErrors();
	}

	bool TestLexerLocationsAndErrors()
	{
		jwcc2::SourceManager sources;
		const auto file = sources.addSource("bad.c", "int x = @;\n/* open");
		const auto mapped = sources.makeMappedSource(file);
		jwcc2::DiagnosticEngine diagnostics(sources);
		jwcc2::Lexer lexer(mapped, diagnostics);
		static_cast<void>(lexer.lex());
		const auto reported = diagnostics.diagnostics();
		return reported.size() == 2 &&
			reported[0].id == jwcc2::DiagId::InvalidCharacter &&
			sources.position(reported[0].location).line == 1 &&
			reported[1].id == jwcc2::DiagId::UnterminatedComment &&
			sources.position(reported[1].location).line == 2;
	}

	bool TestMacroExpansionAndConditionals()
	{
		jwcc2::SourceManager sources;
		const auto file = sources.addSource("macros.c",
			"#define VALUE 3\n"
			"#define ADD(a, b) ((a) + (b))\n"
			"#define TEXT(x) #x\n"
			"#define CAT(a, b) a ## b\n"
			"#define LOG(fmt, ...) call(fmt, __VA_ARGS__)\n"
			"#if defined(__STDC_VERSION__) && __STDC_VERSION__ >= 199901L && defined(__JWCC2_M64__)\n"
			"int CAT(ans, wer) = ADD(VALUE, 4);\n"
			"const char *text = TEXT(one + two);\n"
			"LOG(\"%d\", answer);\n"
			"#else\n#error wrong target\n#endif\n");
		jwcc2::CompilerOptions options;
		options.target = jwcc2::TargetArch::Masm64;
		jwcc2::DiagnosticEngine diagnostics(sources);
		jwcc2::Preprocessor preprocessor(sources, diagnostics, options);
		const auto result = preprocessor.preprocess(file);
		return !diagnostics.hasErrors() &&
			result.text.find("int answer = ((3) + (4));") != std::string::npos &&
			result.text.find("\"one + two\"") != std::string::npos &&
			result.text.find("call(\"%d\", answer)") != std::string::npos;
	}

	bool TestTargetPredefinedMacros()
	{
		constexpr std::array targets{
			std::pair{ jwcc2::TargetArch::Masm16, std::string_view("target16") },
			std::pair{ jwcc2::TargetArch::Masm32, std::string_view("target32") },
			std::pair{ jwcc2::TargetArch::Masm64, std::string_view("target64") }
		};
		constexpr std::string_view input =
			"#if defined(__JWCC2_M16__) && defined(__MSDOS__)\nint target16;\n"
			"#elif defined(__JWCC2_M32__) && defined(__i386__)\nint target32;\n"
			"#elif defined(__JWCC2_M64__) && defined(_WIN64)\nint target64;\n"
			"#else\n#error target macros missing\n#endif\n";
		for (const auto& [target, expected] : targets)
		{
			jwcc2::SourceManager sources;
			const auto file = sources.addSource("target.c", input);
			jwcc2::CompilerOptions options;
			options.target = target;
			jwcc2::DiagnosticEngine diagnostics(sources);
			jwcc2::Preprocessor preprocessor(sources, diagnostics, options);
			const auto result = preprocessor.preprocess(file);
			if (diagnostics.hasErrors() || result.text.find(expected) == std::string::npos)
			{
				return false;
			}
		}
		return true;
	}

	bool TestIncludeAndCommandLineDefines()
	{
		jwcc2::SourceManager sources;
		const auto testDirectory = std::filesystem::path(__FILE__).parent_path();
		const auto file = sources.addSource(testDirectory / "root.c",
			"#include \"fixtures/defs.h\"\nint value = HEADER_VALUE + EXTRA;\n");
		jwcc2::CompilerOptions options;
		options.defines.emplace_back("EXTRA=5");
		jwcc2::DiagnosticEngine diagnostics(sources);
		jwcc2::Preprocessor preprocessor(sources, diagnostics, options);
		const auto result = preprocessor.preprocess(file);
		return !diagnostics.hasErrors() &&
			result.text.find("int value = 7 + 5;") != std::string::npos;
	}

	bool TestPreprocessorRecoveryAndLocationMapping()
	{
		jwcc2::SourceManager sources;
		const auto file = sources.addSource("mapped.c", "#define BAD @\nBAD\n#endif\n");
		jwcc2::CompilerOptions options;
		jwcc2::DiagnosticEngine diagnostics(sources);
		jwcc2::Preprocessor preprocessor(sources, diagnostics, options);
		const auto preprocessed = preprocessor.preprocess(file);
		jwcc2::Lexer lexer(preprocessed, diagnostics);
		static_cast<void>(lexer.lex());

		bool mappedError = false;
		bool unmatchedConditional = false;
		for (const auto& diagnostic : diagnostics.diagnostics())
		{
			mappedError = mappedError || (diagnostic.id == jwcc2::DiagId::InvalidCharacter &&
				sources.position(diagnostic.location).line == 2);
			unmatchedConditional = unmatchedConditional ||
				diagnostic.id == jwcc2::DiagId::ConditionalDirectiveMismatch;
		}
		return mappedError && unmatchedConditional;
	}

	bool TestParserDeclarationsStatementsAndPrecedence()
	{
		jwcc2::SourceManager sources;
		const auto file = sources.addSource("parser.c",
			"typedef unsigned long word;\n"
			"int add(word left, word right) {\n"
			"  int sum = left + right * 2;\n"
			"  for (int i = 0; i < 3; i++) sum += i;\n"
			"  if (sum > 10) return sum; else return 10;\n"
			"}\n");
		const auto mapped = sources.makeMappedSource(file);
		jwcc2::DiagnosticEngine diagnostics(sources);
		jwcc2::Lexer lexer(mapped, diagnostics);
		const auto tokens = lexer.lex();
		jwcc2::Parser parser(tokens, diagnostics);
		const auto unit = parser.parseTranslationUnit();
		if (diagnostics.hasErrors() || unit.declarations.size() != 2 ||
			!std::holds_alternative<jwcc2::FunctionDefinition>(unit.declarations.back()))
		{
			return false;
		}

		const auto& function = std::get<jwcc2::FunctionDefinition>(unit.declarations.back());
		if (function.declarator.name != "add" || function.declarator.suffixes.empty() ||
			function.declarator.suffixes.back().parameters.size() != 2 || function.body == nullptr ||
			function.body->statements.size() != 3)
		{
			return false;
		}

		const auto& local = function.body->statements.front()->declarations.front();
		if (local.declarators.empty() || local.declarators.front().initializer == nullptr ||
			local.declarators.front().initializer->expression == nullptr)
		{
			return false;
		}
		const auto& sum = *local.declarators.front().initializer->expression;
		return sum.kind == jwcc2::ExpressionKind::Binary && sum.operation == jwcc2::TokenKind::Plus &&
			sum.operands.size() == 2 && sum.operands[1]->kind == jwcc2::ExpressionKind::Binary &&
			sum.operands[1]->operation == jwcc2::TokenKind::Star;
	}

	bool TestParserRecoversAtNextExternalDeclaration()
	{
		jwcc2::SourceManager sources;
		const auto file = sources.addSource("recovery.c", "int first int second;\n");
		const auto mapped = sources.makeMappedSource(file);
		jwcc2::DiagnosticEngine diagnostics(sources);
		jwcc2::Lexer lexer(mapped, diagnostics);
		const auto tokens = lexer.lex();
		jwcc2::Parser parser(tokens, diagnostics);
		const auto unit = parser.parseTranslationUnit();
		return diagnostics.errorCount() == 1 && unit.declarations.size() == 2 &&
			std::holds_alternative<jwcc2::Declaration>(unit.declarations[1]) &&
			std::get<jwcc2::Declaration>(unit.declarations[1]).declarators.front().declarator.name == "second";
	}

	bool TestParserC99InlineRestrictVlaAndCompoundLiteral()
	{
		jwcc2::SourceManager sources;
		const auto file = sources.addSource("c99-parser.c",
			"inline int f(int * restrict p) {\n"
			"  int n = 3;\n"
			"  int values[n];\n"
			"  return (int){ .value = n };\n"
			"}\n");
		const auto mapped = sources.makeMappedSource(file);
		jwcc2::DiagnosticEngine diagnostics(sources);
		jwcc2::Lexer lexer(mapped, diagnostics);
		const auto tokens = lexer.lex();
		jwcc2::Parser parser(tokens, diagnostics);
		const auto unit = parser.parseTranslationUnit();
		if (diagnostics.hasErrors() || unit.declarations.size() != 1 ||
			!std::holds_alternative<jwcc2::FunctionDefinition>(unit.declarations.front()))
		{
			return false;
		}

		const auto& function = std::get<jwcc2::FunctionDefinition>(unit.declarations.front());
		if (function.specifiers.tokens.empty() || function.specifiers.tokens.front() != jwcc2::TokenKind::KwInline ||
			function.declarator.suffixes.empty() ||
			function.declarator.suffixes.front().parameters.front().pointerDepth != 1 ||
			function.declarator.suffixes.front().parameters.front().pointerQualifiers !=
				std::vector{ jwcc2::TokenKind::KwRestrict } ||
			function.body == nullptr || function.body->statements.size() != 3)
		{
			return false;
		}

		const auto& vla = function.body->statements[1]->declarations.front().declarators.front().declarator;
		const auto& returned = function.body->statements.back()->expression;
		return vla.name == "values" && !vla.suffixes.empty() &&
			vla.suffixes.front().kind == jwcc2::DeclaratorSuffix::Kind::Array &&
			vla.suffixes.front().arrayBound != nullptr && returned != nullptr &&
			returned->kind == jwcc2::ExpressionKind::CompoundLiteral && returned->initializer != nullptr &&
			returned->initializer->elements.size() == 1 &&
			returned->initializer->elements.front().designators.front().member == "value";
	}

	bool TestParserPreservesAggregateMembersAndEnumerators()
	{
		jwcc2::SourceManager sources;
		const auto file = sources.addSource("aggregates.c",
			"struct Node { int value; struct Node *next; unsigned flags : 3; unsigned : 0; int matrix[2][3]; };\n"
			"union Payload { long integer; double real; };\n"
			"enum Mode { ModeA, ModeB = 4, ModeC = ModeB + 2, };\n"
			"int values[4] = { [1 + 1] = 3 };\n");
		const auto mapped = sources.makeMappedSource(file);
		jwcc2::DiagnosticEngine diagnostics(sources);
		jwcc2::Lexer lexer(mapped, diagnostics);
		const auto tokens = lexer.lex();
		jwcc2::Parser parser(tokens, diagnostics);
		const auto unit = parser.parseTranslationUnit();
		if (diagnostics.hasErrors() || unit.declarations.size() != 4)
		{
			return false;
		}

		const auto& structure = std::get<jwcc2::Declaration>(unit.declarations[0]);
		const auto& unionType = std::get<jwcc2::Declaration>(unit.declarations[1]);
		const auto& enumeration = std::get<jwcc2::Declaration>(unit.declarations[2]);
		if (structure.specifiers.aggregates.size() != 1 || unionType.specifiers.aggregates.size() != 1 ||
			enumeration.specifiers.aggregates.size() != 1)
		{
			return false;
		}

		const auto& node = *structure.specifiers.aggregates.front();
		const auto& payload = *unionType.specifiers.aggregates.front();
		const auto& mode = *enumeration.specifiers.aggregates.front();
		if (node.kind != jwcc2::AggregateKind::Struct || node.tag != "Node" || !node.isDefinition ||
			node.members.size() != 5 || payload.kind != jwcc2::AggregateKind::Union ||
			payload.members.size() != 2 || mode.kind != jwcc2::AggregateKind::Enum ||
			mode.tag != "Mode" || mode.enumerators.size() != 3)
		{
			return false;
		}

		const auto& namedBitField = node.members[2].declarators.front();
		const auto& unnamedBitField = node.members[3].declarators.front();
		const auto& matrix = node.members[4].declarators.front().declarator;
		const auto& arrayInitializer = *std::get<jwcc2::Declaration>(unit.declarations[3])
			.declarators.front().initializer;
		const auto& indexedInitializer = arrayInitializer.elements.front();
		return namedBitField.declarator.name == "flags" && namedBitField.bitFieldWidth != nullptr &&
			unnamedBitField.declarator.name.empty() && unnamedBitField.bitFieldWidth != nullptr &&
			matrix.name == "matrix" && matrix.suffixes.size() == 2 &&
			mode.enumerators[0].name == "ModeA" && mode.enumerators[0].value == nullptr &&
			mode.enumerators[1].name == "ModeB" && mode.enumerators[1].value != nullptr &&
			mode.enumerators[2].name == "ModeC" && mode.enumerators[2].value != nullptr &&
			mode.enumerators[2].value->kind == jwcc2::ExpressionKind::Binary &&
			indexedInitializer.designators.size() == 1 &&
			indexedInitializer.designators.front().kind == jwcc2::DesignatorKind::Array &&
			indexedInitializer.designators.front().index != nullptr &&
			indexedInitializer.designators.front().index->kind == jwcc2::ExpressionKind::Binary;
	}

	bool TestParserC99ArrayParameterDeclarators()
	{
		jwcc2::SourceManager sources;
		const auto file = sources.addSource("array-parameters.c",
			"int visit(int values[static const 8], int matrix[*], int (*callback)(int));\n");
		const auto mapped = sources.makeMappedSource(file);
		jwcc2::DiagnosticEngine diagnostics(sources);
		jwcc2::Lexer lexer(mapped, diagnostics);
		const auto tokens = lexer.lex();
		jwcc2::Parser parser(tokens, diagnostics);
		const auto unit = parser.parseTranslationUnit();
		if (diagnostics.hasErrors() || unit.declarations.size() != 1)
		{
			return false;
		}

		const auto& declaration = std::get<jwcc2::Declaration>(unit.declarations.front());
		const auto& function = declaration.declarators.front().declarator;
		if (function.suffixes.empty() || function.suffixes.front().parameters.size() != 3)
		{
			return false;
		}

		const auto& parameters = function.suffixes.front().parameters;
		return parameters[0].name == "values" && parameters[0].suffixes.size() == 1 &&
			parameters[0].suffixes.front().staticArray &&
			parameters[0].suffixes.front().arrayQualifiers == std::vector{ jwcc2::TokenKind::KwConst } &&
			parameters[0].suffixes.front().arrayBound != nullptr &&
			parameters[1].suffixes.front().variableLengthUnspecified &&
			parameters[2].name == "callback" && parameters[2].pointerDepth == 1 &&
			parameters[2].suffixes.size() == 1 &&
			parameters[2].suffixes.front().kind == jwcc2::DeclaratorSuffix::Kind::Function;
	}

	bool TestParserRecoversWithinAggregate()
	{
		jwcc2::SourceManager sources;
		const auto file = sources.addSource("aggregate-recovery.c",
			"struct S { int good; int broken int after; }; int tail;\n");
		const auto mapped = sources.makeMappedSource(file);
		jwcc2::DiagnosticEngine diagnostics(sources);
		jwcc2::Lexer lexer(mapped, diagnostics);
		const auto tokens = lexer.lex();
		jwcc2::Parser parser(tokens, diagnostics);
		const auto unit = parser.parseTranslationUnit();
		if (diagnostics.errorCount() != 1 || unit.declarations.size() != 2)
		{
			return false;
		}

		const auto& structure = std::get<jwcc2::Declaration>(unit.declarations.front());
		return structure.specifiers.aggregates.front()->members.size() == 3 &&
			structure.specifiers.aggregates.front()->members.back().declarators.front().declarator.name == "after" &&
			std::get<jwcc2::Declaration>(unit.declarations.back()).declarators.front().declarator.name == "tail";
	}

	bool TestParserRecoversWithinEnumeratorList()
	{
		jwcc2::SourceManager sources;
		const auto file = sources.addSource("enum-recovery.c", "enum E { First, = 2, Last }; int tail;\n");
		const auto mapped = sources.makeMappedSource(file);
		jwcc2::DiagnosticEngine diagnostics(sources);
		jwcc2::Lexer lexer(mapped, diagnostics);
		const auto tokens = lexer.lex();
		jwcc2::Parser parser(tokens, diagnostics);
		const auto unit = parser.parseTranslationUnit();
		if (diagnostics.errorCount() != 1 || unit.declarations.size() != 2)
		{
			return false;
		}

		const auto& enumeration = std::get<jwcc2::Declaration>(unit.declarations.front())
			.specifiers.aggregates.front()->enumerators;
		return enumeration.size() == 2 && enumeration.front().name == "First" &&
			enumeration.back().name == "Last" &&
			std::get<jwcc2::Declaration>(unit.declarations.back()).declarators.front().declarator.name == "tail";
	}

	bool TestParserOldStyleFunctionDefinitions()
	{
		jwcc2::SourceManager sources;
		const auto file = sources.addSource("old-style.c",
			"int sum(a, b) int a; int b; { return a + b; }\n"
			"int oldPrototype(value);\n");
		const auto mapped = sources.makeMappedSource(file);
		jwcc2::DiagnosticEngine diagnostics(sources);
		jwcc2::Lexer lexer(mapped, diagnostics);
		const auto tokens = lexer.lex();
		jwcc2::Parser parser(tokens, diagnostics);
		const auto unit = parser.parseTranslationUnit();
		if (diagnostics.hasErrors() || unit.declarations.size() != 2 ||
			!std::holds_alternative<jwcc2::FunctionDefinition>(unit.declarations.front()))
		{
			return false;
		}

		const auto& definition = std::get<jwcc2::FunctionDefinition>(unit.declarations.front());
		const auto& functionSuffix = definition.declarator.suffixes.back();
		const auto& prototype = std::get<jwcc2::Declaration>(unit.declarations.back());
		return functionSuffix.oldStyleIdentifierList && functionSuffix.oldStyleParameterNames ==
			std::vector<std::string>{ "a", "b" } && definition.parameterDeclarations.size() == 2 &&
			definition.parameterDeclarations[0].declarators.front().declarator.name == "a" &&
			definition.parameterDeclarations[1].declarators.front().declarator.name == "b" &&
			definition.body != nullptr && definition.body->statements.front()->expression->kind ==
				jwcc2::ExpressionKind::Binary &&
			std::get<jwcc2::Declaration>(unit.declarations.back()).declarators.front().declarator.name ==
				"oldPrototype" &&
			prototype.declarators.front().declarator.suffixes.front().oldStyleParameterNames ==
				std::vector<std::string>{ "value" };
	}

	bool TestParserRecoversInOldStyleParameterDeclarations()
	{
		jwcc2::SourceManager sources;
		const auto file = sources.addSource("old-style-recovery.c",
			"int recovered(value) int value { return value; } int tail;\n");
		const auto mapped = sources.makeMappedSource(file);
		jwcc2::DiagnosticEngine diagnostics(sources);
		jwcc2::Lexer lexer(mapped, diagnostics);
		const auto tokens = lexer.lex();
		jwcc2::Parser parser(tokens, diagnostics);
		const auto unit = parser.parseTranslationUnit();
		return diagnostics.errorCount() == 1 && unit.declarations.size() == 2 &&
			std::holds_alternative<jwcc2::FunctionDefinition>(unit.declarations.front()) &&
			std::get<jwcc2::FunctionDefinition>(unit.declarations.front()).parameterDeclarations.size() == 1 &&
			std::get<jwcc2::Declaration>(unit.declarations.back()).declarators.front().declarator.name == "tail";
	}

	bool TestParserNestedAbstractDeclarators()
	{
		jwcc2::SourceManager sources;
		const auto file = sources.addSource("abstract-declarators.c",
			"int (*arrayPointer)[4];\n"
			"int (*functionPointer)(int);\n"
			"int cast(void) { return (int (*)(int))0; }\n"
			"int size(void) { return sizeof(int (*)[4]); }\n");
		const auto mapped = sources.makeMappedSource(file);
		jwcc2::DiagnosticEngine diagnostics(sources);
		jwcc2::Lexer lexer(mapped, diagnostics);
		const auto tokens = lexer.lex();
		jwcc2::Parser parser(tokens, diagnostics);
		const auto unit = parser.parseTranslationUnit();
		const auto renderedDiagnostics = diagnostics.renderAll();
		const std::wstring diagnosticMessage(renderedDiagnostics.begin(), renderedDiagnostics.end());
		Assert::IsTrue(!diagnostics.hasErrors(), diagnosticMessage.c_str());
		Assert::IsTrue(unit.declarations.size() == 4);

		const auto& arrayPointer = std::get<jwcc2::Declaration>(unit.declarations[0])
			.declarators.front().declarator;
		const auto& functionPointer = std::get<jwcc2::Declaration>(unit.declarations[1])
			.declarators.front().declarator;
		const auto& cast = std::get<jwcc2::FunctionDefinition>(unit.declarations[2])
			.body->statements.front()->expression;
		const auto& size = std::get<jwcc2::FunctionDefinition>(unit.declarations[3])
			.body->statements.front()->expression;
		Assert::IsTrue(arrayPointer.pointerDepth == 1 && arrayPointer.suffixes.size() == 1 &&
			arrayPointer.suffixes.front().kind == jwcc2::DeclaratorSuffix::Kind::Array);
		Assert::IsTrue(functionPointer.pointerDepth == 1 && functionPointer.suffixes.size() == 1 &&
			functionPointer.suffixes.front().kind == jwcc2::DeclaratorSuffix::Kind::Function);
		Assert::IsTrue(cast != nullptr && cast->kind == jwcc2::ExpressionKind::Cast && cast->typeName != nullptr);
		Assert::IsTrue(cast->typeName->hasAbstractDeclarator && cast->typeName->abstractDeclarator.pointerDepth == 1 &&
			cast->typeName->abstractDeclarator.suffixes.front().kind == jwcc2::DeclaratorSuffix::Kind::Function);
		Assert::IsTrue(size != nullptr && size->kind == jwcc2::ExpressionKind::Sizeof && size->typeName != nullptr);
		Assert::IsTrue(size->typeName->hasAbstractDeclarator && size->typeName->abstractDeclarator.pointerDepth == 1 &&
			size->typeName->abstractDeclarator.suffixes.front().kind == jwcc2::DeclaratorSuffix::Kind::Array);
		return true;
	}

	bool TestParserDeclarationScopesAndStatements()
	{
		jwcc2::SourceManager sources;
		const auto file = sources.addSource("typedef-scopes.c",
			"typedef int Value;\n"
			"int use(void) { int Value; Value = 1; { typedef char Inner; Inner item; } return Value; }\n"
			"Value global;\n");
		const auto mapped = sources.makeMappedSource(file);
		jwcc2::DiagnosticEngine diagnostics(sources);
		jwcc2::Lexer lexer(mapped, diagnostics);
		const auto tokens = lexer.lex();
		jwcc2::Parser parser(tokens, diagnostics);
		const auto unit = parser.parseTranslationUnit();
		if (diagnostics.hasErrors() || unit.declarations.size() != 3 ||
			!std::holds_alternative<jwcc2::FunctionDefinition>(unit.declarations[1]))
		{
			return false;
		}

		const auto& function = std::get<jwcc2::FunctionDefinition>(unit.declarations[1]);
		const auto& body = *function.body;
		return body.statements.size() == 4 &&
			body.statements[0]->kind == jwcc2::StatementKind::Declaration &&
			body.statements[0]->declarations.front().declarators.front().declarator.name == "Value" &&
			body.statements[1]->kind == jwcc2::StatementKind::Expression &&
			body.statements[2]->kind == jwcc2::StatementKind::Compound &&
			body.statements[2]->statements.front()->kind == jwcc2::StatementKind::Declaration &&
			std::get<jwcc2::Declaration>(unit.declarations[2]).declarators.front().declarator.name == "global";
	}

	bool TestParserCompoundLiteralPostfixExpressions()
	{
		jwcc2::SourceManager sources;
		const auto file = sources.addSource("compound-literal-postfix.c",
			"struct Item { int value; };\n"
			"int access(void) { return ((struct Item){ .value = 1 }).value + (int[]){ 2, 3 }[0]; }\n");
		const auto mapped = sources.makeMappedSource(file);
		jwcc2::DiagnosticEngine diagnostics(sources);
		jwcc2::Lexer lexer(mapped, diagnostics);
		const auto tokens = lexer.lex();
		jwcc2::Parser parser(tokens, diagnostics);
		const auto unit = parser.parseTranslationUnit();
		if (diagnostics.hasErrors() || unit.declarations.size() != 2)
		{
			return false;
		}

		const auto& function = std::get<jwcc2::FunctionDefinition>(unit.declarations.back());
		const auto& result = *function.body->statements.front()->expression;
		return result.kind == jwcc2::ExpressionKind::Binary && result.operands.size() == 2 &&
			result.operands[0]->kind == jwcc2::ExpressionKind::Member &&
			result.operands[0]->operands.front()->kind == jwcc2::ExpressionKind::CompoundLiteral &&
			result.operands[1]->kind == jwcc2::ExpressionKind::Subscript &&
			result.operands[1]->operands.front()->kind == jwcc2::ExpressionKind::CompoundLiteral;
	}

	bool TestParserNestedFunctionDefinitionDeclarator()
	{
		jwcc2::SourceManager sources;
		const auto file = sources.addSource("function-returning-array-pointer.c",
			"int (*make(void))[3] { static int values[3]; return &values; }\n");
		const auto mapped = sources.makeMappedSource(file);
		jwcc2::DiagnosticEngine diagnostics(sources);
		jwcc2::Lexer lexer(mapped, diagnostics);
		const auto tokens = lexer.lex();
		jwcc2::Parser parser(tokens, diagnostics);
		const auto unit = parser.parseTranslationUnit();
		if (diagnostics.hasErrors() || unit.declarations.size() != 1 ||
			!std::holds_alternative<jwcc2::FunctionDefinition>(unit.declarations.front()))
		{
			return false;
		}

		const auto& definition = std::get<jwcc2::FunctionDefinition>(unit.declarations.front());
		return definition.declarator.name == "make" && definition.declarator.suffixes.size() == 2 &&
			definition.declarator.suffixes.front().kind == jwcc2::DeclaratorSuffix::Kind::Function &&
			definition.declarator.suffixes.back().kind == jwcc2::DeclaratorSuffix::Kind::Array &&
			definition.body != nullptr;
	}
}

namespace JWcc2Test
{
	TEST_CLASS(JWcc2Test)
	{
	public:
		TEST_METHOD(C99Tokenization)
		{
			Assert::IsTrue(TestC99Tokens());
		}

		TEST_METHOD(LexerLocationsAndErrors)
		{
			Assert::IsTrue(TestLexerLocationsAndErrors());
		}

		TEST_METHOD(MacroExpansionAndConditionals)
		{
			Assert::IsTrue(TestMacroExpansionAndConditionals());
		}

		TEST_METHOD(TargetPredefinedMacros)
		{
			Assert::IsTrue(TestTargetPredefinedMacros());
		}

		TEST_METHOD(IncludeAndCommandLineDefines)
		{
			Assert::IsTrue(TestIncludeAndCommandLineDefines());
		}

		TEST_METHOD(PreprocessorRecoveryAndLocationMapping)
		{
			Assert::IsTrue(TestPreprocessorRecoveryAndLocationMapping());
		}

		TEST_METHOD(ParserDeclarationsStatementsAndPrecedence)
		{
			Assert::IsTrue(TestParserDeclarationsStatementsAndPrecedence());
		}

		TEST_METHOD(ParserRecoversAtNextExternalDeclaration)
		{
			Assert::IsTrue(TestParserRecoversAtNextExternalDeclaration());
		}

		TEST_METHOD(ParserC99InlineRestrictVlaAndCompoundLiteral)
		{
			Assert::IsTrue(TestParserC99InlineRestrictVlaAndCompoundLiteral());
		}

		TEST_METHOD(ParserPreservesAggregateMembersAndEnumerators)
		{
			Assert::IsTrue(TestParserPreservesAggregateMembersAndEnumerators());
		}

		TEST_METHOD(ParserC99ArrayParameterDeclarators)
		{
			Assert::IsTrue(TestParserC99ArrayParameterDeclarators());
		}

		TEST_METHOD(ParserRecoversWithinAggregate)
		{
			Assert::IsTrue(TestParserRecoversWithinAggregate());
		}

		TEST_METHOD(ParserRecoversWithinEnumeratorList)
		{
			Assert::IsTrue(TestParserRecoversWithinEnumeratorList());
		}

		TEST_METHOD(ParserOldStyleFunctionDefinitions)
		{
			Assert::IsTrue(TestParserOldStyleFunctionDefinitions());
		}

		TEST_METHOD(ParserRecoversInOldStyleParameterDeclarations)
		{
			Assert::IsTrue(TestParserRecoversInOldStyleParameterDeclarations());
		}

		TEST_METHOD(ParserNestedAbstractDeclarators)
		{
			Assert::IsTrue(TestParserNestedAbstractDeclarators());
		}

		TEST_METHOD(ParserDeclarationScopesAndStatements)
		{
			Assert::IsTrue(TestParserDeclarationScopesAndStatements());
		}

		TEST_METHOD(ParserCompoundLiteralPostfixExpressions)
		{
			Assert::IsTrue(TestParserCompoundLiteralPostfixExpressions());
		}

		TEST_METHOD(ParserNestedFunctionDefinitionDeclarator)
		{
			Assert::IsTrue(TestParserNestedFunctionDefinitionDeclarator());
		}
	};
}
