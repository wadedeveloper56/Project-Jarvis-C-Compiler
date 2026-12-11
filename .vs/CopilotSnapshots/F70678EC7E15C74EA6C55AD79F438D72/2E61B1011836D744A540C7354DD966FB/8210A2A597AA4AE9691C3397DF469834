#include "pch.h"
#include "CppUnitTest.h"
#include "JWrc2Lib.h"
#include "Preprocessor.h"
#include "ResourceLexer.h"
#include "ResourceParser.h"
#include "ResourceWriter.h"

#include <array>
#include <iomanip>
#include <sstream>

using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace JWrc2Test
{
	TEST_CLASS(JWrc2Test)
	{
	public:
		TEST_METHOD(RunAcceptsRcCompatibleOptions)
		{
			const std::filesystem::path directory = std::filesystem::temp_directory_path() /
				("jwrc2_options_" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
			std::filesystem::create_directories(directory);
			const std::filesystem::path input = directory / "input.rc";
			const std::filesystem::path output = directory / "output.res";
			{
				std::ofstream source(input, std::ios::binary);
				source << "1 RCDATA BEGIN 1 END\n";
			}
			const std::array<std::string, 13> owned_args{
				"/fo", output.string(), "/i", directory.string(), "/d", "DEBUG=1", "/r", "/v",
				"--target", "pe64", "--bind", "program.exe", input.string()
			};
			std::array<std::string_view, 13> args;
			for (std::size_t index = 0; index < args.size(); ++index) args[index] = owned_args[index];

			const int result = jwrc2::run(args);
			std::error_code error;
			std::filesystem::remove_all(directory, error);
			Assert::AreEqual(0, result);
		}

		TEST_METHOD(ParserStoresOptionsAndDefaultsOutputExtension)
		{
			const std::array<std::string_view, 6> args{
				"input.rc", "--target=pe32", "/isdk", "/dTRACE", "/v", "/r"
			};
			const jwrc2::ParseResult result = jwrc2::parse_arguments(args);

			Assert::IsTrue(static_cast<bool>(result));
			Assert::AreEqual(0, result.options->input_file.compare("input.rc"));
			Assert::AreEqual(0, result.options->output_file->compare("input.res"));
			Assert::AreEqual(0, result.options->include_paths.at(0).compare("sdk"));
			Assert::AreEqual(0, result.options->definitions.at("TRACE").compare("1"));
			Assert::AreEqual(static_cast<int>(jwrc2::Target::pe32), static_cast<int>(*result.options->target));
			Assert::IsTrue(result.options->resource_only);
			Assert::IsTrue(result.options->verbose);
		}

		TEST_METHOD(ParserRequiresInputAndTarget)
		{
			const std::array<std::string_view, 1> args{ "input.rc" };
			const jwrc2::ParseResult result = jwrc2::parse_arguments(args);

			Assert::IsFalse(static_cast<bool>(result));
			Assert::IsFalse(result.error.empty());
			Assert::AreEqual(2, jwrc2::run(args));
		}

		TEST_METHOD(PreprocessorExpandsMacrosConditionalsAndBuiltins)
		{
			const std::string source =
				"#define BASE 100\n"
				"#define SCALE(x) ((x) * 2)\n"
				"#ifdef ENABLED\n"
				"VALUE SCALE(BASE) // trailing comment\n"
				"#else\n"
				"WRONG\n"
				"#endif\n"
				"#ifndef MISSING\n"
				"RESULT (IDOK | DS_SETFONT)\n"
				"#endif\n"
				"TEXT \"BASE\" /* comment */\n";
			jwrc2::PreprocessorOptions options;
			options.definitions.emplace("ENABLED", "1");
			const jwrc2::PreprocessOutput result = jwrc2::preprocess_source(source, "memory.rc", options);

			Assert::IsTrue(result.succeeded());
			Assert::IsTrue(result.text.find("VALUE ((100) * 2)") != std::string::npos);
			Assert::IsTrue(result.text.find("RESULT (1 | 0x0040L)") != std::string::npos);
			Assert::IsTrue(result.text.find("WRONG") == std::string::npos);
			Assert::IsTrue(result.text.find("TEXT \"BASE\"") != std::string::npos);
			Assert::IsTrue(result.line_locations.size() > 0);
		}

		TEST_METHOD(PreprocessorSearchesIncludeDirectories)
		{
			const std::filesystem::path directory = std::filesystem::temp_directory_path() /
				("jwrc2_preprocessor_" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
			std::filesystem::create_directories(directory);
			{
				std::ofstream included(directory / "defs.h", std::ios::binary);
				included << "#define INCLUDED_VALUE 42\n";
			}
			{
				std::ofstream root(directory / "main.rc", std::ios::binary);
				root << "#include <defs.h>\nINCLUDED_VALUE\n";
			}

			jwrc2::PreprocessorOptions options;
			options.include_paths.push_back(directory);
			const jwrc2::PreprocessOutput result = jwrc2::preprocess_file(directory / "main.rc", options);
			std::error_code error;
			std::filesystem::remove_all(directory, error);

			Assert::IsTrue(result.succeeded());
			Assert::IsTrue(result.text.find("42") != std::string::npos);
		}

		TEST_METHOD(LexerRecognizesNumbersStringsAndSourceLocations)
		{
			const std::string source = "RESOURCE 0x20UL\nL\"wide\"";
			const std::array<jwrc2::SourceLocation, 2> locations{
				jwrc2::SourceLocation{ "root.rc", 4, 1 },
				jwrc2::SourceLocation{ "included.h", 18, 1 }
			};
			const jwrc2::LexOutput result = jwrc2::lex_source(source, "fallback.rc", locations);

			Assert::IsTrue(result.succeeded());
			Assert::AreEqual(static_cast<int>(jwrc2::TokenKind::identifier), static_cast<int>(result.tokens[0].kind));
			Assert::AreEqual(0, result.tokens[0].text.compare("RESOURCE"));
			Assert::AreEqual(static_cast<int>(jwrc2::TokenKind::number), static_cast<int>(result.tokens[1].kind));
			Assert::AreEqual(0, result.tokens[1].text.compare("0x20UL"));
			Assert::AreEqual(static_cast<int>(jwrc2::TokenKind::string_literal), static_cast<int>(result.tokens[3].kind));
			Assert::IsTrue(result.tokens[3].wide);
			Assert::AreEqual(18U, static_cast<unsigned int>(result.tokens[3].location.line));
			Assert::IsTrue(result.tokens[3].location.file.string().find("included.h") != std::string::npos);
		}

		TEST_METHOD(ParserBuildsRawAndNumericCustomResources)
		{
			const std::string source =
				"101 RCDATA BEGIN 1, 0x1234, 0x12345678L END\n"
				"7 10 BEGIN 9 END\n";
			const jwrc2::LexOutput lexed = jwrc2::lex_source(source, "parser.rc");
			const jwrc2::ResourceParseOutput parsed = jwrc2::parse_resource_script(lexed.tokens);

			Assert::IsTrue(lexed.succeeded());
			Assert::IsTrue(parsed.succeeded());
			Assert::AreEqual(2U, static_cast<unsigned int>(parsed.document.resources.size()));
			Assert::AreEqual(static_cast<int>(10), static_cast<int>(std::get<std::uint16_t>(parsed.document.resources[0].type)));
			const auto& raw = std::get<jwrc2::RawResource>(parsed.document.resources[0].payload);
			Assert::AreEqual(3U, static_cast<unsigned int>(raw.elements.size()));
			Assert::AreEqual(static_cast<int>(jwrc2::RawElementWidth::word), static_cast<int>(raw.elements[1].width));
			Assert::AreEqual(static_cast<int>(jwrc2::RawElementWidth::dword), static_cast<int>(raw.elements[2].width));
			Assert::AreEqual(static_cast<int>(10), static_cast<int>(std::get<std::uint16_t>(parsed.document.resources[1].type)));
		}

		TEST_METHOD(ParserAcceptsExampleMenuAndMemoryAttributes)
		{
			const std::string source =
				"DrawMenu MENU MOVEABLE PRELOAD BEGIN\n"
				"POPUP \"&File\" BEGIN\nMENUITEM \"E&xit\", 1\nEND\n"
				"POPUP \"&Move\" BEGIN\nMENUITEM SEPARATOR\nEND\nEND\n";
			const auto lexed = jwrc2::lex_source(source, "draw.rc");
			const auto parsed = jwrc2::parse_resource_script(lexed.tokens);
			Assert::IsTrue(parsed.succeeded());
			const auto& resource = parsed.document.resources[0];
			Assert::AreEqual(0x0070U, static_cast<unsigned int>(resource.metadata.memory_flags));
			const auto& menu = std::get<jwrc2::MenuResource>(resource.payload);
			Assert::AreEqual(static_cast<int>(jwrc2::MenuItemKind::separator), static_cast<int>(menu.items[1].children[0].kind));
			Assert::AreEqual(0x0800U, menu.items[1].children[0].flags);
		}

		TEST_METHOD(ParserAcceptsWin16ExampleResourceDeclarations)
		{
			const std::string source =
				"DrawIcon ICON draw.ico\n"
				"IDM_ROTATE_LEFT BITMAP MOVEABLE DISCARDABLE left.bmp\n";
			const auto lexed = jwrc2::lex_source(source, "draw.rc");
			const auto parsed = jwrc2::parse_resource_script(lexed.tokens);
			if (!parsed.succeeded())
			{
				Logger::WriteMessage(parsed.diagnostics[0].message.c_str());
			}
			Assert::IsTrue(parsed.succeeded());
			Assert::AreEqual(2U, static_cast<unsigned int>(parsed.document.resources.size()));
			Assert::AreEqual(3U, static_cast<unsigned int>(std::get<std::uint16_t>(parsed.document.resources[0].type)));
			Assert::AreEqual(0x1030U, static_cast<unsigned int>(parsed.document.resources[1].metadata.memory_flags));
		}

		TEST_METHOD(ParserPreservesLanguageAcrossResources)
		{
			const std::string source =
				"LANGUAGE 9, 1\n"
				"1 RCDATA BEGIN 1 END\n"
				"STRINGTABLE BEGIN\n1 \"A\"\nEND\n";
			const auto lexed = jwrc2::lex_source(source, "language.rc");
			const auto parsed = jwrc2::parse_resource_script(lexed.tokens);
			Assert::IsTrue(parsed.succeeded());
			Assert::AreEqual(2U, static_cast<unsigned int>(parsed.document.resources.size()));
			Assert::AreEqual(0x0409U, static_cast<unsigned int>(parsed.document.resources[0].metadata.language_id));
			Assert::AreEqual(0x0409U, static_cast<unsigned int>(parsed.document.resources[1].metadata.language_id));
		}

		TEST_METHOD(ParserResolvesEquAndAngleBracketCustomTypes)
		{
			const std::string source =
				"CUSTOM_ID EQU 42\n"
				"1 CUSTOM_ID BEGIN 7 END\n"
				"2 <MYCUSTOM> BEGIN 8 END\n";
			const auto lexed = jwrc2::lex_source(source, "custom.rc");
			const auto parsed = jwrc2::parse_resource_script(lexed.tokens);
			if (!parsed.succeeded())
			{
				Logger::WriteMessage(parsed.diagnostics[0].message.c_str());
			}
			Assert::IsTrue(parsed.succeeded());
			Assert::AreEqual(2U, static_cast<unsigned int>(parsed.document.resources.size()));
			Assert::AreEqual(42U, static_cast<unsigned int>(std::get<std::uint16_t>(parsed.document.resources[0].type)));
			Assert::AreEqual(0, std::get<std::string>(parsed.document.resources[1].type).compare("MYCUSTOM"));
		}

		TEST_METHOD(ParserBuildsNestedMenu)
		{
			const std::string source =
				"5 MENU BEGIN\n"
				"POPUP \"&File\" BEGIN\n"
				"MENUITEM \"E&xit\", 1\n"
				"END\nEND\n";
			const jwrc2::LexOutput lexed = jwrc2::lex_source(source, "menu.rc");
			const jwrc2::ResourceParseOutput parsed = jwrc2::parse_resource_script(lexed.tokens);

			Assert::IsTrue(lexed.succeeded());
			Assert::IsTrue(parsed.succeeded());
			Assert::AreEqual(1U, static_cast<unsigned int>(parsed.document.resources.size()));
			const auto& menu = std::get<jwrc2::MenuResource>(parsed.document.resources[0].payload);
			Assert::AreEqual(1U, static_cast<unsigned int>(menu.items.size()));
			Assert::AreEqual(static_cast<int>(jwrc2::MenuItemKind::popup), static_cast<int>(menu.items[0].kind));
			Assert::AreEqual(1U, static_cast<unsigned int>(menu.items[0].children.size()));
			Assert::AreEqual(1U, menu.items[0].children[0].command_id);
		}

		TEST_METHOD(ResourceWriterEmitsNeAndPeRawRecords)
		{
			jwrc2::ResourceDefinition resource;
			resource.type = std::uint16_t{ 10 };
			resource.name = std::uint16_t{ 1 };
			resource.payload = jwrc2::RawResource{
				{
					{ std::int64_t{ 0x1234 }, jwrc2::RawElementWidth::word, false },
					{ std::int64_t{ 0x12345678 }, jwrc2::RawElementWidth::dword, false }
				}
			};
			jwrc2::ResourceDocument document;
			document.resources.push_back(resource);

			const auto ne = jwrc2::write_resource_file(document, jwrc2::Target::ne, "input.rc");
			Assert::IsTrue(ne.succeeded());
			const std::vector<std::uint8_t> expected_ne{
				0xff, 0x0a, 0x00, 0xff, 0x01, 0x00, 0x30, 0x10,
				0x06, 0x00, 0x00, 0x00, 0x34, 0x12, 0x78, 0x56, 0x34, 0x12
			};
			Assert::AreEqual(static_cast<unsigned int>(expected_ne.size()), static_cast<unsigned int>(ne.bytes.size()));
			for (std::size_t index = 0; index < expected_ne.size(); ++index)
			{
				Assert::AreEqual(static_cast<unsigned int>(expected_ne[index]), static_cast<unsigned int>(ne.bytes[index]));
			}

			const auto pe = jwrc2::write_resource_file(document, jwrc2::Target::pe32, "input.rc");
			Assert::IsTrue(pe.succeeded());
			Assert::AreEqual(72U, static_cast<unsigned int>(pe.bytes.size()));
			Assert::AreEqual(6U, static_cast<unsigned int>(pe.bytes[32]));
			Assert::AreEqual(32U, static_cast<unsigned int>(pe.bytes[36]));
			Assert::AreEqual(0x34U, static_cast<unsigned int>(pe.bytes[64]));
			Assert::AreEqual(0x12U, static_cast<unsigned int>(pe.bytes[65]));
		}

		TEST_METHOD(ResourceWriterExpandsIcoAndCurContainersForPe)
		{
			const std::filesystem::path directory = std::filesystem::temp_directory_path() /
				("jwrc2_icons_" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
			std::filesystem::create_directories(directory);
			const std::vector<std::uint8_t> ico{
				0, 0, 1, 0, 1, 0, 16, 16, 0, 0, 1, 0, 32, 0, 4, 0, 0, 0, 22, 0, 0, 0, 0xaa, 0xbb, 0xcc, 0xdd
			};
			const std::vector<std::uint8_t> cur{
				0, 0, 2, 0, 1, 0, 32, 32, 0, 0, 5, 0, 6, 0, 4, 0, 0, 0, 22, 0, 0, 0, 0x11, 0x22, 0x33, 0x44
			};
			{
				std::ofstream icon_file(directory / "image.ico", std::ios::binary);
				icon_file.write(reinterpret_cast<const char*>(ico.data()), static_cast<std::streamsize>(ico.size()));
				std::ofstream cursor_file(directory / "image.cur", std::ios::binary);
				cursor_file.write(reinterpret_cast<const char*>(cur.data()), static_cast<std::streamsize>(cur.size()));
			}
			jwrc2::ResourceDefinition icon;
			icon.type = std::uint16_t{ 3 };
			icon.name = std::uint16_t{ 100 };
			icon.payload = jwrc2::FileResource{ "image.ico" };
			jwrc2::ResourceDefinition cursor;
			cursor.type = std::uint16_t{ 1 };
			cursor.name = std::uint16_t{ 200 };
			cursor.payload = jwrc2::FileResource{ "image.cur" };
			jwrc2::ResourceDocument document;
			document.resources = { icon, cursor };

			const auto result = jwrc2::write_resource_file(document, jwrc2::Target::pe32, directory / "input.rc");
			std::error_code error;
			std::filesystem::remove_all(directory, error);
			Assert::IsTrue(result.succeeded());
			Assert::AreEqual(212U, static_cast<unsigned int>(result.bytes.size()));
			Assert::AreEqual(3U, static_cast<unsigned int>(result.bytes[42]));
			Assert::AreEqual(1U, static_cast<unsigned int>(result.bytes[46]));
			Assert::AreEqual(0xaaU, static_cast<unsigned int>(result.bytes[64]));
			Assert::AreEqual(14U, static_cast<unsigned int>(result.bytes[78]));
			Assert::AreEqual(16U, static_cast<unsigned int>(result.bytes[106]));
			Assert::AreEqual(1U, static_cast<unsigned int>(result.bytes[118]));
			Assert::AreEqual(1U, static_cast<unsigned int>(result.bytes[130]));
			Assert::AreEqual(0x11U, static_cast<unsigned int>(result.bytes[156]));
			Assert::AreEqual(12U, static_cast<unsigned int>(result.bytes[170]));
			Assert::AreEqual(32U, static_cast<unsigned int>(result.bytes[198]));
			Assert::AreEqual(5U, static_cast<unsigned int>(result.bytes[202]));
			Assert::AreEqual(6U, static_cast<unsigned int>(result.bytes[204]));
		}

		TEST_METHOD(ResourceWriterMatchesWin16IconAndCursorRecordLayout)
		{
			const std::filesystem::path directory = std::filesystem::temp_directory_path() /
				("jwrc2_ne_icon_" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
			std::filesystem::create_directories(directory);
			std::vector<std::uint8_t> dib(48, 0);
			dib[0] = 40;
			dib[4] = 1;
			dib[8] = 2;
			dib[12] = 1;
			dib[14] = 32;
			dib[20] = 4;
			dib[40] = 0x33;
			dib[41] = 0x22;
			dib[42] = 0x11;
			dib[43] = 0xff;
			std::vector<std::uint8_t> ico{ 0, 0, 1, 0, 1, 0, 1, 0, 1, 0, 1, 0, 32, 0, 48, 0, 0, 0, 22, 0, 0, 0 };
			ico.insert(ico.end(), dib.begin(), dib.end());
			std::vector<std::uint8_t> cur{ 0, 0, 2, 0, 1, 0, 1, 0, 1, 0, 2, 0, 32, 0, 48, 0, 0, 0, 22, 0, 0, 0 };
			cur.insert(cur.end(), dib.begin(), dib.end());
			{
				std::ofstream icon_file(directory / "image.ico", std::ios::binary);
				icon_file.write(reinterpret_cast<const char*>(ico.data()), static_cast<std::streamsize>(ico.size()));
				std::ofstream cursor_file(directory / "image.cur", std::ios::binary);
				cursor_file.write(reinterpret_cast<const char*>(cur.data()), static_cast<std::streamsize>(cur.size()));
			}
			jwrc2::ResourceDefinition icon;
			icon.type = std::uint16_t{ 3 };
			icon.name = std::uint16_t{ 100 };
			icon.payload = jwrc2::FileResource{ "image.ico" };
			jwrc2::ResourceDocument icon_document;
			icon_document.resources.push_back(icon);
			jwrc2::ResourceDefinition cursor;
			cursor.type = std::uint16_t{ 1 };
			cursor.name = std::uint16_t{ 200 };
			cursor.payload = jwrc2::FileResource{ "image.cur" };
			jwrc2::ResourceDocument cursor_document;
			cursor_document.resources.push_back(cursor);

			const auto icon_result = jwrc2::write_resource_file(icon_document, jwrc2::Target::ne, directory / "icon.rc");
			const auto cursor_result = jwrc2::write_resource_file(cursor_document, jwrc2::Target::ne, directory / "cursor.rc");
			std::error_code error;
			std::filesystem::remove_all(directory, error);
			const std::vector<std::uint8_t> expected_icon{
				0xff, 0x03, 0x00, 0xff, 0x01, 0x00, 0x10, 0x10, 0x30, 0x00, 0x00, 0x00,
				0x28, 0x00, 0x00, 0x00, 0x01, 0x00, 0x00, 0x00, 0x02, 0x00, 0x00, 0x00,
				0x01, 0x00, 0x20, 0x00, 0x00, 0x00, 0x00, 0x00, 0x04, 0x00, 0x00, 0x00,
				0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
				0x00, 0x00, 0x00, 0x00, 0x33, 0x22, 0x11, 0xff, 0x00, 0x00, 0x00, 0x00,
				0xff, 0x0e, 0x00, 0xff, 0x64, 0x00, 0x30, 0x10, 0x14, 0x00, 0x00, 0x00,
				0x00, 0x00, 0x01, 0x00, 0x01, 0x00, 0x01, 0x00, 0x01, 0x00, 0x01, 0x00,
				0x20, 0x00, 0x30, 0x00, 0x00, 0x00, 0x01, 0x00
			};
			const std::vector<std::uint8_t> expected_cursor{
				0xff, 0x01, 0x00, 0xff, 0x01, 0x00, 0x10, 0x10, 0x34, 0x00, 0x00, 0x00,
				0x02, 0x00, 0x20, 0x00, 0x28, 0x00, 0x00, 0x00, 0x01, 0x00, 0x00, 0x00,
				0x02, 0x00, 0x00, 0x00, 0x01, 0x00, 0x20, 0x00, 0x00, 0x00, 0x00, 0x00,
				0x04, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
				0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x33, 0x22, 0x11, 0xff,
				0x00, 0x00, 0x00, 0x00, 0xff, 0x0c, 0x00, 0xff, 0xc8, 0x00, 0x30, 0x10,
				0x14, 0x00, 0x00, 0x00, 0x00, 0x00, 0x02, 0x00, 0x01, 0x00, 0x01, 0x00,
				0x02, 0x00, 0x01, 0x00, 0x20, 0x00, 0x34, 0x00, 0x00, 0x00, 0x01, 0x00
			};
			Assert::IsTrue(icon_result.succeeded());
			Assert::IsTrue(cursor_result.succeeded());
			Assert::AreEqual(static_cast<unsigned int>(expected_icon.size()), static_cast<unsigned int>(icon_result.bytes.size()));
			Assert::AreEqual(static_cast<unsigned int>(expected_cursor.size()), static_cast<unsigned int>(cursor_result.bytes.size()));
			for (std::size_t index = 0; index < expected_icon.size(); ++index)
				Assert::AreEqual(static_cast<unsigned int>(expected_icon[index]), static_cast<unsigned int>(icon_result.bytes[index]));
			for (std::size_t index = 0; index < expected_cursor.size(); ++index)
				Assert::AreEqual(static_cast<unsigned int>(expected_cursor[index]), static_cast<unsigned int>(cursor_result.bytes[index]));
		}

		TEST_METHOD(ResourceWriterMatchesWin16TwentyFourBitIconReference)
		{
			const std::filesystem::path directory = std::filesystem::temp_directory_path() /
				("jwrc2_ne_24bit_icon_" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
			std::filesystem::create_directories(directory);
			std::vector<std::uint8_t> image(48, 0);
			image[0] = 40;
			image[4] = 1;
			image[8] = 2;
			image[12] = 1;
			image[14] = 24;
			image[20] = 4;
			image[40] = 0x33;
			image[41] = 0x22;
			image[42] = 0x11;
			image[43] = 0xff;
			std::vector<std::uint8_t> ico{ 0, 0, 1, 0, 1, 0, 1, 1, 0, 0, 1, 0, 24, 0, 48, 0, 0, 0, 22, 0, 0, 0 };
			ico.insert(ico.end(), image.begin(), image.end());
			{
				std::ofstream icon_file(directory / "image.ico", std::ios::binary);
				icon_file.write(reinterpret_cast<const char*>(ico.data()), static_cast<std::streamsize>(ico.size()));
			}
			jwrc2::ResourceDefinition icon;
			icon.type = std::uint16_t{ 3 };
			icon.name = std::uint16_t{ 200 };
			icon.payload = jwrc2::FileResource{ "image.ico" };
			jwrc2::ResourceDocument document;
			document.resources.push_back(icon);
			const auto result = jwrc2::write_resource_file(document, jwrc2::Target::ne, directory / "icon.rc");
			std::error_code error;
			std::filesystem::remove_all(directory, error);
			const std::vector<std::uint8_t> expected{
				0xff, 3, 0, 0xff, 1, 0, 0x10, 0x10, 0x30, 0, 0, 0,
				0x28, 0, 0, 0, 1, 0, 0, 0, 2, 0, 0, 0, 1, 0, 0x18, 0, 0, 0, 0, 0,
				4, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
				0, 0, 0, 0, 0x33, 0x22, 0x11, 0xff, 0, 0, 0, 0,
				0xff, 0x0e, 0, 0xff, 0xc8, 0, 0x30, 0x10, 0x14, 0, 0, 0,
				0, 0, 1, 0, 1, 0, 1, 1, 0, 0, 1, 0, 0x18, 0, 0x30, 0, 0, 0, 1, 0
			};
			Assert::IsTrue(result.succeeded());
			Assert::AreEqual(static_cast<unsigned int>(expected.size()), static_cast<unsigned int>(result.bytes.size()));
			for (std::size_t index = 0; index < expected.size(); ++index)
				Assert::AreEqual(static_cast<unsigned int>(expected[index]), static_cast<unsigned int>(result.bytes[index]));
		}

		TEST_METHOD(ResourceWriterMatchesWin16SixteenBitIconReference)
		{
			const std::filesystem::path directory = std::filesystem::temp_directory_path() /
				("jwrc2_ne_16bit_icon_" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
			std::filesystem::create_directories(directory);
			std::vector<std::uint8_t> image(48, 0);
			image[0] = 40;
			image[4] = 1;
			image[8] = 2;
			image[12] = 1;
			image[14] = 16;
			image[20] = 4;
			image[41] = 0x7c;
			std::vector<std::uint8_t> ico{ 0, 0, 1, 0, 1, 0, 1, 1, 0, 0, 1, 0, 16, 0, 48, 0, 0, 0, 22, 0, 0, 0 };
			ico.insert(ico.end(), image.begin(), image.end());
			{
				std::ofstream icon_file(directory / "image.ico", std::ios::binary);
				icon_file.write(reinterpret_cast<const char*>(ico.data()), static_cast<std::streamsize>(ico.size()));
			}
			jwrc2::ResourceDefinition icon;
			icon.type = std::uint16_t{ 3 };
			icon.name = std::uint16_t{ 200 };
			icon.payload = jwrc2::FileResource{ "image.ico" };
			jwrc2::ResourceDocument document;
			document.resources.push_back(icon);
			const auto result = jwrc2::write_resource_file(document, jwrc2::Target::ne, directory / "icon.rc");
			std::error_code error;
			std::filesystem::remove_all(directory, error);
			std::vector<std::uint8_t> expected{
				0xff, 3, 0, 0xff, 1, 0, 0x10, 0x10, 0x30, 0, 0, 0
			};
			expected.insert(expected.end(), image.begin(), image.end());
			expected.insert(expected.end(), {
				0xff, 0x0e, 0, 0xff, 0xc8, 0, 0x30, 0x10, 0x14, 0, 0, 0,
				0, 0, 1, 0, 1, 0, 1, 1, 0, 0, 1, 0, 16, 0, 0x30, 0, 0, 0, 1, 0
			});
			Assert::IsTrue(result.succeeded());
			Assert::AreEqual(static_cast<unsigned int>(expected.size()), static_cast<unsigned int>(result.bytes.size()));
			for (std::size_t index = 0; index < expected.size(); ++index)
				Assert::AreEqual(static_cast<unsigned int>(expected[index]), static_cast<unsigned int>(result.bytes[index]));
		}

		TEST_METHOD(ResourceWriterMatchesWin16EightBitPaletteIconReference)
		{
			const std::filesystem::path directory = std::filesystem::temp_directory_path() /
				("jwrc2_ne_8bit_icon_" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
			std::filesystem::create_directories(directory);
			std::vector<std::uint8_t> image(56, 0);
			image[0] = 40;
			image[4] = 1;
			image[8] = 2;
			image[12] = 1;
			image[14] = 8;
			image[20] = 8;
			image[32] = 2;
			image[42] = 0xff;
			image[44] = 0xff;
			image[48] = 1;
			std::vector<std::uint8_t> ico{ 0, 0, 1, 0, 1, 0, 1, 1, 2, 0, 1, 0, 8, 0, 56, 0, 0, 0, 22, 0, 0, 0 };
			ico.insert(ico.end(), image.begin(), image.end());
			{
				std::ofstream icon_file(directory / "image.ico", std::ios::binary);
				icon_file.write(reinterpret_cast<const char*>(ico.data()), static_cast<std::streamsize>(ico.size()));
			}
			jwrc2::ResourceDefinition icon;
			icon.type = std::uint16_t{ 3 };
			icon.name = std::uint16_t{ 200 };
			icon.payload = jwrc2::FileResource{ "image.ico" };
			jwrc2::ResourceDocument document;
			document.resources.push_back(icon);
			const auto result = jwrc2::write_resource_file(document, jwrc2::Target::ne, directory / "icon.rc");
			std::error_code error;
			std::filesystem::remove_all(directory, error);
			const std::vector<std::uint8_t> expected{
				0xff, 3, 0, 0xff, 1, 0, 0x10, 0x10, 0x38, 0, 0, 0,
				0x28, 0, 0, 0, 1, 0, 0, 0, 2, 0, 0, 0, 1, 0, 8, 0, 0, 0, 0, 0,
				8, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 2, 0, 0, 0,
				0, 0, 0, 0, 0, 0, 0xff, 0, 0xff, 0, 0, 0, 1, 0, 0, 0,
				0, 0, 0, 0, 0xff, 0x0e, 0, 0xff, 0xc8, 0, 0x30, 0x10, 0x14, 0, 0, 0,
				0, 0, 1, 0, 1, 0, 1, 1, 2, 0, 1, 0, 8, 0, 0x38, 0, 0, 0, 1, 0
			};
			Assert::IsTrue(result.succeeded());
			Assert::AreEqual(static_cast<unsigned int>(expected.size()), static_cast<unsigned int>(result.bytes.size()));
			for (std::size_t index = 0; index < expected.size(); ++index)
				Assert::AreEqual(static_cast<unsigned int>(expected[index]), static_cast<unsigned int>(result.bytes[index]));
		}

		TEST_METHOD(ResourceWriterMatchesWin16FourBitPaletteIconReference)
		{
			const std::filesystem::path directory = std::filesystem::temp_directory_path() /
				("jwrc2_ne_4bit_icon_" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
			std::filesystem::create_directories(directory);
			std::vector<std::uint8_t> image(120, 0);
			image[0] = 40;
			image[4] = 1;
			image[8] = 2;
			image[12] = 1;
			image[14] = 4;
			image[20] = 8;
			image[32] = 16;
			image[42] = 0xff;
			image[44] = 0xff;
			image[49] = 0xff;
			image[52] = 0xff;
			image[56] = 0xff;
			image[57] = 0xff;
			image[58] = 0xff;
			image[104] = 0x10;
			image[108] = 0x80;
			std::vector<std::uint8_t> ico{ 0, 0, 1, 0, 1, 0, 1, 1, 16, 0, 1, 0, 4, 0, 120, 0, 0, 0, 22, 0, 0, 0 };
			ico.insert(ico.end(), image.begin(), image.end());
			{
				std::ofstream icon_file(directory / "image.ico", std::ios::binary);
				icon_file.write(reinterpret_cast<const char*>(ico.data()), static_cast<std::streamsize>(ico.size()));
			}
			jwrc2::ResourceDefinition icon;
			icon.type = std::uint16_t{ 3 };
			icon.name = std::uint16_t{ 200 };
			icon.payload = jwrc2::FileResource{ "image.ico" };
			jwrc2::ResourceDocument document;
			document.resources.push_back(icon);
			const auto result = jwrc2::write_resource_file(document, jwrc2::Target::ne, directory / "icon.rc");
			std::error_code error;
			std::filesystem::remove_all(directory, error);
			std::vector<std::uint8_t> expected{
				0xff, 3, 0, 0xff, 1, 0, 0x10, 0x10, 0x78, 0, 0, 0
			};
			std::vector<std::uint8_t> expected_image(120, 0);
			expected_image[0] = 40;
			expected_image[4] = 1;
			expected_image[8] = 2;
			expected_image[12] = 1;
			expected_image[14] = 4;
			expected_image[20] = 8;
			expected_image[32] = 16;
			expected_image[42] = 0xff;
			expected_image[44] = 0xff;
			expected_image[49] = 0xff;
			expected_image[52] = 0xff;
			expected_image[56] = 0xff;
			expected_image[57] = 0xff;
			expected_image[58] = 0xff;
			expected_image[104] = 0x10;
			expected_image[108] = 0x80;
			expected.insert(expected.end(), expected_image.begin(), expected_image.end());
			expected.insert(expected.end(), {
				0xff, 0x0e, 0, 0xff, 0xc8, 0, 0x30, 0x10, 0x14, 0, 0, 0,
				0, 0, 1, 0, 1, 0, 1, 1, 16, 0, 1, 0, 4, 0, 0x78, 0, 0, 0, 1, 0
			});
			Assert::IsTrue(result.succeeded());
			Assert::AreEqual(static_cast<unsigned int>(expected.size()), static_cast<unsigned int>(result.bytes.size()));
			for (std::size_t index = 0; index < expected.size(); ++index)
				Assert::AreEqual(static_cast<unsigned int>(expected[index]), static_cast<unsigned int>(result.bytes[index]));
		}

		TEST_METHOD(ResourceWriterMatchesWin16MonochromeIconReference)
		{
			const std::filesystem::path directory = std::filesystem::temp_directory_path() /
				("jwrc2_ne_1bit_icon_" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
			std::filesystem::create_directories(directory);
			std::vector<std::uint8_t> image(56, 0);
			image[0] = 40;
			image[4] = 1;
			image[8] = 2;
			image[12] = 1;
			image[14] = 1;
			image[20] = 8;
			image[32] = 2;
			image[45] = 0xff;
			image[46] = 0xff;
			image[47] = 0xff;
			image[48] = 0x80;
			std::vector<std::uint8_t> ico{ 0, 0, 1, 0, 1, 0, 1, 1, 2, 0, 1, 0, 1, 0, 56, 0, 0, 0, 22, 0, 0, 0 };
			ico.insert(ico.end(), image.begin(), image.end());
			{
				std::ofstream icon_file(directory / "image.ico", std::ios::binary);
				icon_file.write(reinterpret_cast<const char*>(ico.data()), static_cast<std::streamsize>(ico.size()));
			}
			jwrc2::ResourceDefinition icon;
			icon.type = std::uint16_t{ 3 };
			icon.name = std::uint16_t{ 200 };
			icon.payload = jwrc2::FileResource{ "image.ico" };
			jwrc2::ResourceDocument document;
			document.resources.push_back(icon);
			const auto result = jwrc2::write_resource_file(document, jwrc2::Target::ne, directory / "icon.rc");
			std::error_code error;
			std::filesystem::remove_all(directory, error);
			std::vector<std::uint8_t> expected{
				0xff, 3, 0, 0xff, 1, 0, 0x10, 0x10, 0x38, 0, 0, 0
			};
			expected.insert(expected.end(), image.begin(), image.end());
			expected.insert(expected.end(), {
				0xff, 0x0e, 0, 0xff, 0xc8, 0, 0x30, 0x10, 0x14, 0, 0, 0,
				0, 0, 1, 0, 1, 0, 1, 1, 2, 0, 1, 0, 1, 0, 0x38, 0, 0, 0, 1, 0
			});
			Assert::IsTrue(result.succeeded());
			Assert::AreEqual(static_cast<unsigned int>(expected.size()), static_cast<unsigned int>(result.bytes.size()));
			for (std::size_t index = 0; index < expected.size(); ++index)
				Assert::AreEqual(static_cast<unsigned int>(expected[index]), static_cast<unsigned int>(result.bytes[index]));
		}

		TEST_METHOD(ResourceWriterMatchesWin16MonochromeCursorReference)
		{
			const std::filesystem::path directory = std::filesystem::temp_directory_path() /
				("jwrc2_ne_1bit_cursor_" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
			std::filesystem::create_directories(directory);
			std::vector<std::uint8_t> image(56, 0);
			image[0] = 40;
			image[4] = 1;
			image[8] = 2;
			image[12] = 1;
			image[14] = 1;
			image[20] = 8;
			image[32] = 2;
			image[45] = 0xff;
			image[46] = 0xff;
			image[47] = 0xff;
			image[48] = 0x80;
			std::vector<std::uint8_t> cur{ 0, 0, 2, 0, 1, 0, 1, 0, 1, 0, 2, 0, 1, 0, 56, 0, 0, 0, 22, 0, 0, 0 };
			cur.insert(cur.end(), image.begin(), image.end());
			{
				std::ofstream cursor_file(directory / "image.cur", std::ios::binary);
				cursor_file.write(reinterpret_cast<const char*>(cur.data()), static_cast<std::streamsize>(cur.size()));
			}
			jwrc2::ResourceDefinition cursor;
			cursor.type = std::uint16_t{ 1 };
			cursor.name = std::uint16_t{ 200 };
			cursor.payload = jwrc2::FileResource{ "image.cur" };
			jwrc2::ResourceDocument document;
			document.resources.push_back(cursor);
			const auto result = jwrc2::write_resource_file(document, jwrc2::Target::ne, directory / "cursor.rc");
			std::error_code error;
			std::filesystem::remove_all(directory, error);
			std::vector<std::uint8_t> expected{
				0xff, 1, 0, 0xff, 1, 0, 0x10, 0x10, 0x3c, 0, 0, 0, 2, 0, 1, 0
			};
			expected.insert(expected.end(), image.begin(), image.end());
			expected.insert(expected.end(), {
				0xff, 0x0c, 0, 0xff, 0xc8, 0, 0x30, 0x10, 0x14, 0, 0, 0,
				0, 0, 2, 0, 1, 0, 1, 0, 2, 0, 1, 0, 1, 0, 0x3c, 0, 0, 0, 1, 0
			});
			Assert::IsTrue(result.succeeded());
			Assert::AreEqual(static_cast<unsigned int>(expected.size()), static_cast<unsigned int>(result.bytes.size()));
			for (std::size_t index = 0; index < expected.size(); ++index)
				Assert::AreEqual(static_cast<unsigned int>(expected[index]), static_cast<unsigned int>(result.bytes[index]));
		}

		TEST_METHOD(ResourceWriterMatchesWin16EightBitPaletteCursorReference)
		{
			const std::filesystem::path directory = std::filesystem::temp_directory_path() /
				("jwrc2_ne_8bit_cursor_" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
			std::filesystem::create_directories(directory);
			std::vector<std::uint8_t> image(56, 0);
			image[0] = 40;
			image[4] = 1;
			image[8] = 2;
			image[12] = 1;
			image[14] = 8;
			image[20] = 8;
			image[32] = 2;
			image[42] = 0xff;
			image[44] = 0xff;
			image[48] = 1;
			std::vector<std::uint8_t> cur{ 0, 0, 2, 0, 1, 0, 1, 0, 1, 0, 2, 0, 8, 0, 56, 0, 0, 0, 22, 0, 0, 0 };
			cur.insert(cur.end(), image.begin(), image.end());
			{
				std::ofstream cursor_file(directory / "image.cur", std::ios::binary);
				cursor_file.write(reinterpret_cast<const char*>(cur.data()), static_cast<std::streamsize>(cur.size()));
			}
			jwrc2::ResourceDefinition cursor;
			cursor.type = std::uint16_t{ 1 };
			cursor.name = std::uint16_t{ 200 };
			cursor.payload = jwrc2::FileResource{ "image.cur" };
			jwrc2::ResourceDocument document;
			document.resources.push_back(cursor);
			const auto result = jwrc2::write_resource_file(document, jwrc2::Target::ne, directory / "cursor.rc");
			std::error_code error;
			std::filesystem::remove_all(directory, error);
			std::vector<std::uint8_t> expected{
				0xff, 1, 0, 0xff, 1, 0, 0x10, 0x10, 0x3c, 0, 0, 0, 2, 0, 8, 0
			};
			expected.insert(expected.end(), image.begin(), image.end());
			expected.insert(expected.end(), {
				0xff, 0x0c, 0, 0xff, 0xc8, 0, 0x30, 0x10, 0x14, 0, 0, 0,
				0, 0, 2, 0, 1, 0, 1, 0, 2, 0, 1, 0, 8, 0, 0x3c, 0, 0, 0, 1, 0
			});
			Assert::IsTrue(result.succeeded());
			Assert::AreEqual(static_cast<unsigned int>(expected.size()), static_cast<unsigned int>(result.bytes.size()));
			for (std::size_t index = 0; index < expected.size(); ++index)
				Assert::AreEqual(static_cast<unsigned int>(expected[index]), static_cast<unsigned int>(result.bytes[index]));
		}

		TEST_METHOD(ResourceWriterMatchesWin16FourBitPaletteCursorReference)
		{
			const std::filesystem::path directory = std::filesystem::temp_directory_path() /
				("jwrc2_ne_4bit_cursor_" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
			std::filesystem::create_directories(directory);
			std::vector<std::uint8_t> image(120, 0);
			image[0] = 40;
			image[4] = 1;
			image[8] = 2;
			image[12] = 1;
			image[14] = 4;
			image[20] = 8;
			image[32] = 16;
			image[42] = 0xff;
			image[44] = 0xff;
			image[49] = 0xff;
			image[52] = 0xff;
			image[56] = 0xff;
			image[57] = 0xff;
			image[58] = 0xff;
			image[104] = 0x10;
			image[108] = 0x80;
			std::vector<std::uint8_t> cur{ 0, 0, 2, 0, 1, 0, 1, 0, 1, 0, 2, 0, 4, 0, 120, 0, 0, 0, 22, 0, 0, 0 };
			cur.insert(cur.end(), image.begin(), image.end());
			{
				std::ofstream cursor_file(directory / "image.cur", std::ios::binary);
				cursor_file.write(reinterpret_cast<const char*>(cur.data()), static_cast<std::streamsize>(cur.size()));
			}
			jwrc2::ResourceDefinition cursor;
			cursor.type = std::uint16_t{ 1 };
			cursor.name = std::uint16_t{ 200 };
			cursor.payload = jwrc2::FileResource{ "image.cur" };
			jwrc2::ResourceDocument document;
			document.resources.push_back(cursor);
			const auto result = jwrc2::write_resource_file(document, jwrc2::Target::ne, directory / "cursor.rc");
			std::error_code error;
			std::filesystem::remove_all(directory, error);
			std::vector<std::uint8_t> expected{
				0xff, 1, 0, 0xff, 1, 0, 0x10, 0x10, 0x7c, 0, 0, 0, 2, 0, 4, 0
			};
			expected.insert(expected.end(), image.begin(), image.end());
			expected.insert(expected.end(), {
				0xff, 0x0c, 0, 0xff, 0xc8, 0, 0x30, 0x10, 0x14, 0, 0, 0,
				0, 0, 2, 0, 1, 0, 1, 0, 2, 0, 1, 0, 4, 0, 0x7c, 0, 0, 0, 1, 0
			});
			Assert::IsTrue(result.succeeded());
			Assert::AreEqual(static_cast<unsigned int>(expected.size()), static_cast<unsigned int>(result.bytes.size()));
			for (std::size_t index = 0; index < expected.size(); ++index)
				Assert::AreEqual(static_cast<unsigned int>(expected[index]), static_cast<unsigned int>(result.bytes[index]));
		}

		TEST_METHOD(ResourceWriterMatchesWin16TwentyFourBitCursorReference)
		{
			const std::filesystem::path directory = std::filesystem::temp_directory_path() /
				("jwrc2_ne_24bit_cursor_" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
			std::filesystem::create_directories(directory);
			std::vector<std::uint8_t> image(48, 0);
			image[0] = 40;
			image[4] = 1;
			image[8] = 2;
			image[12] = 1;
			image[14] = 24;
			image[20] = 4;
			image[40] = 0x33;
			image[41] = 0x22;
			image[42] = 0x11;
			image[43] = 0xff;
			std::vector<std::uint8_t> cur{ 0, 0, 2, 0, 1, 0, 1, 0, 1, 0, 2, 0, 24, 0, 48, 0, 0, 0, 22, 0, 0, 0 };
			cur.insert(cur.end(), image.begin(), image.end());
			{
				std::ofstream cursor_file(directory / "image.cur", std::ios::binary);
				cursor_file.write(reinterpret_cast<const char*>(cur.data()), static_cast<std::streamsize>(cur.size()));
			}
			jwrc2::ResourceDefinition cursor;
			cursor.type = std::uint16_t{ 1 };
			cursor.name = std::uint16_t{ 200 };
			cursor.payload = jwrc2::FileResource{ "image.cur" };
			jwrc2::ResourceDocument document;
			document.resources.push_back(cursor);
			const auto result = jwrc2::write_resource_file(document, jwrc2::Target::ne, directory / "cursor.rc");
			std::error_code error;
			std::filesystem::remove_all(directory, error);
			const std::vector<std::uint8_t> expected{
				0xff, 1, 0, 0xff, 1, 0, 0x10, 0x10, 0x34, 0, 0, 0, 2, 0, 0x18, 0,
				0x28, 0, 0, 0, 1, 0, 0, 0, 2, 0, 0, 0, 1, 0, 0x18, 0, 0, 0, 0, 0, 4, 0, 0, 0,
				0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0x33, 0x22, 0x11, 0xff, 0, 0, 0, 0,
				0xff, 0x0c, 0, 0xff, 0xc8, 0, 0x30, 0x10, 0x14, 0, 0, 0, 0, 0, 2, 0,
				1, 0, 1, 0, 2, 0, 1, 0, 0x18, 0, 0x34, 0, 0, 0, 1, 0
			};
			Assert::IsTrue(result.succeeded());
			Assert::AreEqual(static_cast<unsigned int>(expected.size()), static_cast<unsigned int>(result.bytes.size()));
			for (std::size_t index = 0; index < expected.size(); ++index)
				Assert::AreEqual(static_cast<unsigned int>(expected[index]), static_cast<unsigned int>(result.bytes[index]));
		}

		TEST_METHOD(ResourceWriterMatchesWin16SixteenBitCursorReference)
		{
			const std::filesystem::path directory = std::filesystem::temp_directory_path() /
				("jwrc2_ne_16bit_cursor_" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
			std::filesystem::create_directories(directory);
			std::vector<std::uint8_t> image(48, 0);
			image[0] = 40;
			image[4] = 1;
			image[8] = 2;
			image[12] = 1;
			image[14] = 16;
			image[20] = 4;
			image[41] = 0x7c;
			std::vector<std::uint8_t> cur{ 0, 0, 2, 0, 1, 0, 1, 0, 1, 0, 2, 0, 16, 0, 48, 0, 0, 0, 22, 0, 0, 0 };
			cur.insert(cur.end(), image.begin(), image.end());
			{
				std::ofstream cursor_file(directory / "image.cur", std::ios::binary);
				cursor_file.write(reinterpret_cast<const char*>(cur.data()), static_cast<std::streamsize>(cur.size()));
			}
			jwrc2::ResourceDefinition cursor;
			cursor.type = std::uint16_t{ 1 };
			cursor.name = std::uint16_t{ 200 };
			cursor.payload = jwrc2::FileResource{ "image.cur" };
			jwrc2::ResourceDocument document;
			document.resources.push_back(cursor);
			const auto result = jwrc2::write_resource_file(document, jwrc2::Target::ne, directory / "cursor.rc");
			std::error_code error;
			std::filesystem::remove_all(directory, error);
			std::vector<std::uint8_t> expected{
				0xff, 1, 0, 0xff, 1, 0, 0x10, 0x10, 0x34, 0, 0, 0, 2, 0, 16, 0
			};
			expected.insert(expected.end(), image.begin(), image.end());
			expected.insert(expected.end(), {
				0xff, 0x0c, 0, 0xff, 0xc8, 0, 0x30, 0x10, 0x14, 0, 0, 0,
				0, 0, 2, 0, 1, 0, 1, 0, 2, 0, 1, 0, 16, 0, 0x34, 0, 0, 0, 1, 0
			});
			Assert::IsTrue(result.succeeded());
			Assert::AreEqual(static_cast<unsigned int>(expected.size()), static_cast<unsigned int>(result.bytes.size()));
			for (std::size_t index = 0; index < expected.size(); ++index)
				Assert::AreEqual(static_cast<unsigned int>(expected[index]), static_cast<unsigned int>(result.bytes[index]));
		}

		TEST_METHOD(ResourceWriterAssignsWin16MultiImageIdsWithoutGroupCollision)
		{
			const std::filesystem::path directory = std::filesystem::temp_directory_path() /
				("jwrc2_ne_multi_icon_" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
			std::filesystem::create_directories(directory);
			std::vector<std::uint8_t> image(48, 0);
			image[0] = 40;
			image[4] = 1;
			image[8] = 2;
			image[12] = 1;
			image[14] = 32;
			image[20] = 4;
			image[40] = 0x33;
			image[41] = 0x22;
			image[42] = 0x11;
			image[43] = 0xff;
			std::vector<std::uint8_t> ico{ 0, 0, 1, 0, 2, 0 };
			for (std::uint32_t offset : { 38U, 86U })
			{
				ico.insert(ico.end(), { 1, 1, 1, 0, 1, 0, 32, 0, 48, 0, 0, 0 });
				for (std::size_t shift = 0; shift < 4; ++shift)
					ico.push_back(static_cast<std::uint8_t>(offset >> (shift * 8)));
			}
			ico.insert(ico.end(), image.begin(), image.end());
			ico.insert(ico.end(), image.begin(), image.end());
			{
				std::ofstream icon_file(directory / "multi.ico", std::ios::binary);
				icon_file.write(reinterpret_cast<const char*>(ico.data()), static_cast<std::streamsize>(ico.size()));
			}
			jwrc2::ResourceDefinition icon;
			icon.type = std::uint16_t{ 3 };
			icon.name = std::uint16_t{ 1 };
			icon.payload = jwrc2::FileResource{ "multi.ico" };
			jwrc2::ResourceDocument document;
			document.resources.push_back(icon);
			const auto result = jwrc2::write_resource_file(document, jwrc2::Target::ne, directory / "icon.rc");
			std::error_code error;
			std::filesystem::remove_all(directory, error);
			const std::array<std::uint8_t, 6> first_image_record{ 0xff, 0x03, 0x00, 0xff, 0x01, 0x00 };
			const std::array<std::uint8_t, 6> second_image_record{ 0xff, 0x03, 0x00, 0xff, 0x02, 0x00 };
			const std::array<std::uint8_t, 6> group_record{ 0xff, 0x0e, 0x00, 0xff, 0x01, 0x00 };
			Assert::IsTrue(result.succeeded());
			Assert::IsTrue(std::search(result.bytes.begin(), result.bytes.end(), first_image_record.begin(), first_image_record.end()) != result.bytes.end());
			Assert::IsTrue(std::search(result.bytes.begin(), result.bytes.end(), second_image_record.begin(), second_image_record.end()) != result.bytes.end());
			Assert::IsTrue(std::search(result.bytes.begin(), result.bytes.end(), group_record.begin(), group_record.end()) != result.bytes.end());
		}

		TEST_METHOD(ResourceWriterMatchesWin16MultiImageCursorReference)
		{
			const std::filesystem::path directory = std::filesystem::temp_directory_path() /
				("jwrc2_ne_multi_cursor_" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
			std::filesystem::create_directories(directory);
			std::vector<std::uint8_t> image1(48, 0);
			image1[0] = 40;
			image1[4] = 1;
			image1[8] = 2;
			image1[12] = 1;
			image1[14] = 32;
			image1[20] = 4;
			image1[40] = 0x33;
			image1[41] = 0x22;
			image1[42] = 0x11;
			image1[43] = 0xff;
			std::vector<std::uint8_t> cur{ 0, 0, 2, 0, 2, 0 };
			for (std::size_t index = 0; index < 2; ++index)
			{
				cur.insert(cur.end(), { 1, 0, 1, 0 });
				cur.insert(cur.end(), { 2, 0, 32, 0, 48, 0, 0, 0 });
				const std::uint32_t offset = static_cast<std::uint32_t>(38 + index * 48);
				for (std::size_t shift = 0; shift < 4; ++shift)
					cur.push_back(static_cast<std::uint8_t>(offset >> (shift * 8)));
			}
			cur.insert(cur.end(), image1.begin(), image1.end());
			cur.insert(cur.end(), image1.begin(), image1.end());
			{
				std::ofstream cursor_file(directory / "multi.cur", std::ios::binary);
				cursor_file.write(reinterpret_cast<const char*>(cur.data()), static_cast<std::streamsize>(cur.size()));
			}
			jwrc2::ResourceDefinition cursor;
			cursor.type = std::uint16_t{ 1 };
			cursor.name = std::uint16_t{ 200 };
			cursor.payload = jwrc2::FileResource{ "multi.cur" };
			jwrc2::ResourceDocument document;
			document.resources.push_back(cursor);
			const auto result = jwrc2::write_resource_file(document, jwrc2::Target::ne, directory / "cursor.rc");
			std::error_code error;
			std::filesystem::remove_all(directory, error);
			const std::vector<std::uint8_t> expected{
				0xff, 0x01, 0, 0xff, 0x01, 0, 0x10, 0x10, 0x34, 0, 0, 0, 0x02, 0, 0x20, 0,
				0x28, 0, 0, 0, 1, 0, 0, 0, 2, 0, 0, 0, 1, 0, 0x20, 0, 0, 0, 0, 0, 4, 0, 0, 0,
				0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0x33, 0x22, 0x11, 0xff, 0, 0, 0, 0,
				0xff, 0x01, 0, 0xff, 0x02, 0, 0x10, 0x10, 0x34, 0, 0, 0, 0x02, 0, 0x20, 0,
				0x28, 0, 0, 0, 1, 0, 0, 0, 2, 0, 0, 0, 1, 0, 0x20, 0, 0, 0, 0, 0, 4, 0, 0, 0,
				0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0x33, 0x22, 0x11, 0xff, 0, 0, 0, 0,
				0xff, 0x0c, 0, 0xff, 0xc8, 0, 0x30, 0x10, 0x22, 0, 0, 0, 0, 0, 2, 0,
				2, 0, 1, 0, 2, 0, 1, 0, 0x20, 0, 0x34, 0, 0, 0, 1, 0,
				1, 0, 2, 0, 1, 0, 0x20, 0, 0x34, 0, 0, 0, 2, 0
			};
			Assert::IsTrue(result.succeeded());
			Assert::AreEqual(static_cast<unsigned int>(expected.size()), static_cast<unsigned int>(result.bytes.size()));
			for (std::size_t index = 0; index < expected.size(); ++index)
				Assert::AreEqual(static_cast<unsigned int>(expected[index]), static_cast<unsigned int>(result.bytes[index]));
		}

		TEST_METHOD(ResourceWriterRejectsMalformedIconContainers)
		{
			const std::filesystem::path directory = std::filesystem::temp_directory_path() /
				("jwrc2_bad_icon_" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
			std::filesystem::create_directories(directory);
			{
				std::ofstream icon_file(directory / "bad.ico", std::ios::binary);
				const std::array<std::uint8_t, 6> malformed{ 0, 0, 1, 0, 1, 0 };
				icon_file.write(reinterpret_cast<const char*>(malformed.data()), static_cast<std::streamsize>(malformed.size()));
			}
			jwrc2::ResourceDefinition icon;
			icon.type = std::uint16_t{ 3 };
			icon.name = std::uint16_t{ 100 };
			icon.payload = jwrc2::FileResource{ "bad.ico" };
			jwrc2::ResourceDocument document;
			document.resources.push_back(icon);
			const auto malformed = jwrc2::write_resource_file(document, jwrc2::Target::pe32, directory / "input.rc");
			std::error_code error;
			std::filesystem::remove_all(directory, error);
			Assert::IsFalse(malformed.succeeded());
			Assert::AreEqual(32U, static_cast<unsigned int>(malformed.bytes.size()));
		}

		TEST_METHOD(ResourceWriterPreservesWin16NamedResourceReferences)
		{
			jwrc2::ResourceDefinition resource;
			resource.type = std::string{ "CUSTOMTYPE" };
			resource.name = std::string{ "CUSTOMNAME" };
			resource.payload = jwrc2::RawResource{
				{
					{ std::int64_t{ 0x1234 }, jwrc2::RawElementWidth::word, false }
				}
			};
			jwrc2::ResourceDocument document;
			document.resources.push_back(resource);

			const auto result = jwrc2::write_resource_file(document, jwrc2::Target::ne, "named.rc");
			const std::array<std::uint8_t, 10> type_text{ 'C', 'U', 'S', 'T', 'O', 'M', 'T', 'Y', 'P', 'E' };
			const std::array<std::uint8_t, 10> name_text{ 'C', 'U', 'S', 'T', 'O', 'M', 'N', 'A', 'M', 'E' };
			Assert::IsTrue(result.succeeded());
			Assert::IsTrue(std::search(result.bytes.begin(), result.bytes.end(), type_text.begin(), type_text.end()) != result.bytes.end());
			Assert::IsTrue(std::search(result.bytes.begin(), result.bytes.end(), name_text.begin(), name_text.end()) != result.bytes.end());
		}

		TEST_METHOD(ResourceWriterMatchesWin16MenuReference)
		{
			jwrc2::MenuItem exit_item;
			exit_item.text = "Exit";
			exit_item.command_id = 2;
			jwrc2::MenuItem file_popup;
			file_popup.kind = jwrc2::MenuItemKind::popup;
			file_popup.text = "File";
			file_popup.children.push_back(exit_item);
			jwrc2::ResourceDefinition resource;
			resource.type = std::uint16_t{ 4 };
			resource.name = std::uint16_t{ 1 };
			resource.payload = jwrc2::MenuResource{ false, { file_popup } };
			jwrc2::ResourceDocument document;
			document.resources.push_back(resource);

			const auto result = jwrc2::write_resource_file(document, jwrc2::Target::ne, "menu.rc");
			const std::vector<std::uint8_t> expected{
				0xff, 0x04, 0x00, 0xff, 0x01, 0x00, 0x30, 0x10, 0x14, 0x00, 0x00, 0x00,
				0x00, 0x00, 0x00, 0x00, 0x90, 0x00, 0x46, 0x69, 0x6c, 0x65, 0x00,
				0x80, 0x00, 0x02, 0x00, 0x45, 0x78, 0x69, 0x74, 0x00
			};
			Assert::IsTrue(result.succeeded());
			Assert::AreEqual(static_cast<unsigned int>(expected.size()), static_cast<unsigned int>(result.bytes.size()));
			for (std::size_t index = 0; index < expected.size(); ++index)
			{
				Assert::AreEqual(static_cast<unsigned int>(expected[index]), static_cast<unsigned int>(result.bytes[index]));
			}
		}

		TEST_METHOD(ResourceWriterMatchesWin16NamedAndAttributeReferences)
		{
			const std::string source =
				"\"Named Resource\" \"Custom Type\" MOVEABLE PRELOAD BEGIN 0x1234 END\n"
				"2 RCDATA FIXED IMPURE DISCARDABLE BEGIN 1 END\n";
			const auto lexed = jwrc2::lex_source(source, "names.rc");
			const auto parsed = jwrc2::parse_resource_script(lexed.tokens);
			Assert::IsTrue(parsed.succeeded());
			const auto result = jwrc2::write_resource_file(parsed.document, jwrc2::Target::ne, "names.rc");
			const std::vector<std::uint8_t> expected{
				'C', 'u', 's', 't', 'o', 'm', ' ', 'T', 'y', 'p', 'e', 0,
				'N', 'a', 'm', 'e', 'd', ' ', 'R', 'e', 's', 'o', 'u', 'r', 'c', 'e', 0,
				0x70, 0, 2, 0, 0, 0, 0x34, 0x12,
				0xff, 0x0a, 0, 0xff, 2, 0, 0, 0x10, 2, 0, 0, 0, 1, 0
			};
			Assert::IsTrue(result.succeeded());
			Assert::AreEqual(static_cast<unsigned int>(expected.size()), static_cast<unsigned int>(result.bytes.size()));
			for (std::size_t index = 0; index < expected.size(); ++index)
				Assert::AreEqual(static_cast<unsigned int>(expected[index]), static_cast<unsigned int>(result.bytes[index]));
		}

		TEST_METHOD(ResourceWriterMatchesWin16RawReference)
		{
			jwrc2::ResourceDefinition resource;
			resource.type = std::uint16_t{ 10 };
			resource.name = std::uint16_t{ 1 };
			resource.payload = jwrc2::RawResource{
				{
					{ std::int64_t{ 1 }, jwrc2::RawElementWidth::word, false },
					{ std::int64_t{ 0x1234 }, jwrc2::RawElementWidth::word, false },
					{ std::int64_t{ 0x12345678 }, jwrc2::RawElementWidth::dword, false },
					{ std::string{ "A" }, jwrc2::RawElementWidth::word, false },
					{ std::string{ "B" }, jwrc2::RawElementWidth::word, true }
				}
			};
			jwrc2::ResourceDocument document;
			document.resources.push_back(resource);
			const auto result = jwrc2::write_resource_file(document, jwrc2::Target::ne, "raw.rc");
			const std::vector<std::uint8_t> expected{
				0xff, 0x0a, 0x00, 0xff, 0x01, 0x00, 0x30, 0x10, 0x0a, 0x00, 0x00, 0x00,
				0x01, 0x00, 0x34, 0x12, 0x78, 0x56, 0x34, 0x12, 0x41, 0x42
			};
			Assert::IsTrue(result.succeeded());
			Assert::AreEqual(static_cast<unsigned int>(expected.size()), static_cast<unsigned int>(result.bytes.size()));
			for (std::size_t index = 0; index < expected.size(); ++index)
			{
				Assert::AreEqual(static_cast<unsigned int>(expected[index]), static_cast<unsigned int>(result.bytes[index]));
			}
		}

		TEST_METHOD(ResourceWriterMatchesWin16AcceleratorReference)
		{
			const std::string source =
				"1 ACCELERATORS BEGIN\n"
				"    \"A\", 100\n"
				"    0x70, 101, VIRTKEY, CONTROL\n"
				"END\n";
			const auto lexed = jwrc2::lex_source(source, "accelerator.rc");
			const auto parsed = jwrc2::parse_resource_script(lexed.tokens);
			Assert::IsTrue(parsed.succeeded());
			const auto result = jwrc2::write_resource_file(parsed.document, jwrc2::Target::ne, "accelerator.rc");
			const std::vector<std::uint8_t> expected{
				0xff, 0x09, 0, 0xff, 0x01, 0, 0x30, 0, 10, 0, 0, 0,
				0, 0x41, 0, 100, 0, 0x89, 0x70, 0, 101, 0
			};
			Assert::IsTrue(result.succeeded());
			Assert::AreEqual(static_cast<unsigned int>(expected.size()), static_cast<unsigned int>(result.bytes.size()));
			for (std::size_t index = 0; index < expected.size(); ++index)
				Assert::AreEqual(static_cast<unsigned int>(expected[index]), static_cast<unsigned int>(result.bytes[index]));
		}

		TEST_METHOD(RunCompilesRawResourceFile)
		{
			const std::filesystem::path directory = std::filesystem::temp_directory_path() /
				("jwrc2_run_" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
			std::filesystem::create_directories(directory);
			const std::filesystem::path input = directory / "input.rc";
			const std::filesystem::path output = directory / "output.res";
			{
				std::ofstream source(input, std::ios::binary);
				source << "1 RCDATA BEGIN 0x1234 END\n";
			}
			const std::array<std::string, 4> owned_args{
				"--target", "ne", input.string(), "/fo" + output.string()
			};
			std::array<std::string_view, 4> args{
				owned_args[0], owned_args[1], owned_args[2], owned_args[3]
			};
			const int result = jwrc2::run(args);
			std::ifstream compiled(output, std::ios::binary);
			const std::vector<char> file_bytes{
				std::istreambuf_iterator<char>(compiled), std::istreambuf_iterator<char>() };
			std::error_code error;
			std::filesystem::remove_all(directory, error);

			Assert::AreEqual(0, result);
			Assert::AreEqual(14U, static_cast<unsigned int>(file_bytes.size()));
			Assert::AreEqual(0x34U, static_cast<unsigned int>(static_cast<std::uint8_t>(file_bytes[12])));
			Assert::AreEqual(0x12U, static_cast<unsigned int>(static_cast<std::uint8_t>(file_bytes[13])));
		}

		TEST_METHOD(ResourceWriterSplitsStringTablesAndWritesAccelerators)
		{
			jwrc2::ResourceDefinition strings;
			strings.type = std::uint16_t{ 6 };
			strings.payload = jwrc2::StringTableResource{ { { 1, "A" }, { 17, "B" } } };
			jwrc2::ResourceDefinition accelerators;
			accelerators.type = std::uint16_t{ 9 };
			accelerators.name = std::uint16_t{ 2 };
			accelerators.payload = jwrc2::AcceleratorTable{
				{ { std::uint16_t{ 65 }, 100, 1 } }
			};
			jwrc2::ResourceDocument document;
			document.resources = { strings, accelerators };

			const auto output = jwrc2::write_resource_file(document, jwrc2::Target::ne, "input.rc");
			Assert::IsTrue(output.succeeded());
			const std::array<std::uint8_t, 6> string_block_one{ 0xff, 0x06, 0x00, 0xff, 0x01, 0x00 };
			const std::array<std::uint8_t, 6> string_block_two{ 0xff, 0x06, 0x00, 0xff, 0x02, 0x00 };
			const std::array<std::uint8_t, 6> accelerator_type{ 0xff, 0x09, 0x00, 0xff, 0x02, 0x00 };
			Assert::IsTrue(std::search(output.bytes.begin(), output.bytes.end(), string_block_one.begin(), string_block_one.end()) != output.bytes.end());
			Assert::IsTrue(std::search(output.bytes.begin(), output.bytes.end(), string_block_two.begin(), string_block_two.end()) != output.bytes.end());
			Assert::IsTrue(std::search(output.bytes.begin(), output.bytes.end(), accelerator_type.begin(), accelerator_type.end()) != output.bytes.end());
		}

		TEST_METHOD(ResourceWriterMatchesWin16SparseStringTableReference)
		{
			const std::string source =
				"STRINGTABLE BEGIN\n"
				"    0 \"zero\"\n"
				"    1 \"A\"\n"
				"    15 \"last\"\n"
				"    16 \"next\"\n"
				"    18 \"\"\n"
				"    31 \"end\"\n"
				"    256 \"block17\"\n"
				"END\n";
			const auto lexed = jwrc2::lex_source(source, "strings.rc");
			const auto parsed = jwrc2::parse_resource_script(lexed.tokens);
			Assert::IsTrue(parsed.succeeded());
			const auto result = jwrc2::write_resource_file(parsed.document, jwrc2::Target::ne, "strings.rc");
			std::vector<std::uint8_t> expected;
			const auto append_word = [&](std::uint16_t value) {
				expected.push_back(static_cast<std::uint8_t>(value));
				expected.push_back(static_cast<std::uint8_t>(value >> 8));
			};
			const auto append_block = [&](std::uint16_t block, const std::array<std::string_view, 16>& entries) {
				expected.insert(expected.end(), { 0xff, 0x06, 0, 0xff });
				append_word(block);
				append_word(0x1030);
				append_word(0);
				expected.insert(expected.end(), { 0, 0 });
				const std::size_t size_offset = expected.size() - 4;
				for (std::string_view entry : entries)
				{
					expected.push_back(static_cast<std::uint8_t>(entry.size()));
					expected.insert(expected.end(), entry.begin(), entry.end());
				}
				const std::uint32_t size = static_cast<std::uint32_t>(expected.size() - (size_offset + 4));
				for (unsigned shift = 0; shift < 4; ++shift)
					expected[size_offset + shift] = static_cast<std::uint8_t>(size >> (shift * 8));
			};
			std::array<std::string_view, 16> block_one{};
			block_one[0] = "zero";
			block_one[1] = "A";
			block_one[15] = "last";
			std::array<std::string_view, 16> block_two{};
			block_two[0] = "next";
			block_two[2] = "";
			block_two[15] = "end";
			std::array<std::string_view, 16> block_seventeen{};
			block_seventeen[0] = "block17";
			append_block(1, block_one);
			append_block(2, block_two);
			append_block(17, block_seventeen);
			Assert::IsTrue(result.succeeded());
			Assert::AreEqual(static_cast<unsigned int>(expected.size()), static_cast<unsigned int>(result.bytes.size()));
			for (std::size_t index = 0; index < expected.size(); ++index)
				Assert::AreEqual(static_cast<unsigned int>(expected[index]), static_cast<unsigned int>(result.bytes[index]));
		}

		TEST_METHOD(ResourceWriterMatchesWin16DialogReference)
		{
			const std::string source =
				"1 DIALOG 1, 2, 100, 50\n"
				"STYLE 0x00C00000\n"
				"CAPTION \"Hi\"\n"
				"BEGIN\n"
				"    PUSHBUTTON \"OK\", 1, 4, 5, 40, 14\n"
				"END\n";
			const auto lexed = jwrc2::lex_source(source, "dialog.rc");
			const auto parsed = jwrc2::parse_resource_script(lexed.tokens);
			Assert::IsTrue(parsed.succeeded());
			const auto result = jwrc2::write_resource_file(parsed.document, jwrc2::Target::ne, "dialog.rc");
			const std::vector<std::uint8_t> expected{
				0xff, 5, 0, 0xff, 1, 0, 0x30, 0x10, 0x25, 0, 0, 0,
				0, 0, 0xc0, 0, 1, 1, 0, 2, 0, 100, 0, 50, 0,
				0, 0, 'H', 'i', 0,
				4, 0, 5, 0, 40, 0, 14, 0, 1, 0, 0x00, 0x00, 0x01, 0x50, 0x80, 'O', 'K', 0, 0
			};
			Assert::IsTrue(result.succeeded());
			Assert::AreEqual(static_cast<unsigned int>(expected.size()), static_cast<unsigned int>(result.bytes.size()));
			for (std::size_t index = 0; index < expected.size(); ++index)
				Assert::AreEqual(static_cast<unsigned int>(expected[index]), static_cast<unsigned int>(result.bytes[index]));
		}

		TEST_METHOD(ResourceWriterMatchesWin16DialogExReference)
		{
			const std::string source =
				"1 DIALOGEX 1, 2, 100, 50\n"
				"STYLE 0x00C00000\n"
				"CAPTION \"Hi\"\n"
				"BEGIN\n"
				"    PUSHBUTTON \"OK\", 1, 4, 5, 40, 14\n"
				"END\n";
			const auto lexed = jwrc2::lex_source(source, "dialogex.rc");
			const auto parsed = jwrc2::parse_resource_script(lexed.tokens);
			Assert::IsTrue(parsed.succeeded());
			Assert::IsTrue(std::get<jwrc2::DialogResource>(parsed.document.resources[0].payload).extended);
			const auto result = jwrc2::write_resource_file(parsed.document, jwrc2::Target::ne, "dialogex.rc");
			const std::vector<std::uint8_t> expected{
				0xff, 5, 0, 0xff, 1, 0, 0x30, 0x10, 0x25, 0, 0, 0,
				0, 0, 0xc0, 0, 1, 1, 0, 2, 0, 100, 0, 50, 0,
				0, 0, 'H', 'i', 0,
				4, 0, 5, 0, 40, 0, 14, 0, 1, 0, 0, 0, 1, 0x50, 0x80, 'O', 'K', 0, 0
			};
			Assert::IsTrue(result.succeeded());
			Assert::AreEqual(static_cast<unsigned int>(expected.size()), static_cast<unsigned int>(result.bytes.size()));
			for (std::size_t index = 0; index < expected.size(); ++index)
				Assert::AreEqual(static_cast<unsigned int>(expected[index]), static_cast<unsigned int>(result.bytes[index]));
		}

		TEST_METHOD(ResourceWriterMatchesWin16DialogFontReference)
		{
			const std::string source =
				"1 DIALOG 0, 0, 40, 20\n"
				"STYLE 0x00C00000\n"
				"CAPTION \"Font\"\n"
				"FONT 8, \"MS Sans Serif\"\n"
				"BEGIN\nEND\n";
			const auto lexed = jwrc2::lex_source(source, "font.rc");
			const auto parsed = jwrc2::parse_resource_script(lexed.tokens);
			Assert::IsTrue(parsed.succeeded());
			const auto result = jwrc2::write_resource_file(parsed.document, jwrc2::Target::ne, "font.rc");
			const std::vector<std::uint8_t> expected{
				0xff, 5, 0, 0xff, 1, 0, 0x30, 0x10, 0x24, 0, 0, 0,
				0x40, 0, 0xc0, 0, 0, 0, 0, 0, 0, 40, 0, 20, 0, 0, 0,
				'F', 'o', 'n', 't', 0, 8, 0,
				'M', 'S', ' ', 'S', 'a', 'n', 's', ' ', 'S', 'e', 'r', 'i', 'f', 0
			};
			Assert::IsTrue(result.succeeded());
			Assert::AreEqual(static_cast<unsigned int>(expected.size()), static_cast<unsigned int>(result.bytes.size()));
			for (std::size_t index = 0; index < expected.size(); ++index)
				Assert::AreEqual(static_cast<unsigned int>(expected[index]), static_cast<unsigned int>(result.bytes[index]));
		}

		TEST_METHOD(ResourceWriterMatchesWin16DialogIdentifierReference)
		{
			const std::string source =
				"1 DIALOG 0, 0, 40, 20\n"
				"STYLE 0x80C80000\n"
				"MENU 7\n"
				"CLASS \"CUSTOMDLG\"\n"
				"CAPTION \"IDs\"\n"
				"BEGIN\nEND\n";
			const auto lexed = jwrc2::lex_source(source, "identifiers.rc");
			const auto parsed = jwrc2::parse_resource_script(lexed.tokens);
			Assert::IsTrue(parsed.succeeded());
			const auto result = jwrc2::write_resource_file(parsed.document, jwrc2::Target::ne, "identifiers.rc");
			const std::vector<std::uint8_t> expected{
				0xff, 5, 0, 0xff, 1, 0, 0x30, 0x10, 0x1e, 0, 0, 0,
				0, 0, 0xc8, 0x80, 0, 0, 0, 0, 0, 40, 0, 20, 0,
				0xff, 7, 0, 'C', 'U', 'S', 'T', 'O', 'M', 'D', 'L', 'G', 0, 'I', 'D', 's', 0
			};
			Assert::IsTrue(result.succeeded());
			Assert::AreEqual(static_cast<unsigned int>(expected.size()), static_cast<unsigned int>(result.bytes.size()));
			for (std::size_t index = 0; index < expected.size(); ++index)
				Assert::AreEqual(static_cast<unsigned int>(expected[index]), static_cast<unsigned int>(result.bytes[index]));
		}

		TEST_METHOD(RunCompilesNestedMenu)
		{
			const std::filesystem::path directory = std::filesystem::temp_directory_path() /
				("jwrc2_menu_" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
			std::filesystem::create_directories(directory);
			const std::filesystem::path input = directory / "menu.rc";
			const std::filesystem::path output = directory / "menu.res";
			{
				std::ofstream source(input, std::ios::binary);
				source << "1 MENU BEGIN\nPOPUP \"File\" BEGIN\nMENUITEM \"Exit\", 2\nEND\nEND\n";
			}
			const std::array<std::string, 4> owned_args{ "--target", "pe32", input.string(), "/fo" + output.string() };
			std::array<std::string_view, 4> args;
			for (std::size_t index = 0; index < args.size(); ++index) args[index] = owned_args[index];
			const int result = jwrc2::run(args);
			const bool exists = std::filesystem::exists(output);
			std::error_code error;
			std::filesystem::remove_all(directory, error);

			Assert::AreEqual(0, result);
			Assert::IsTrue(exists);
		}

		TEST_METHOD(ResourceWriterSerializesPeDialogAndControls)
		{
			jwrc2::DialogResource dialog;
			dialog.x = 1;
			dialog.y = 2;
			dialog.width = 100;
			dialog.height = 50;
			dialog.style = 0x40;
			dialog.caption = "Test";
			dialog.controls.push_back({ "BUTTON", "OK", 1, 4, 5, 40, 14, 0x50010000, 0, {} });
			jwrc2::ResourceDefinition resource;
			resource.type = std::uint16_t{ 5 };
			resource.name = std::uint16_t{ 1 };
			resource.payload = dialog;
			jwrc2::ResourceDocument document;
			document.resources.push_back(resource);

			const auto output = jwrc2::write_resource_file(document, jwrc2::Target::pe32, "input.rc");
			Assert::IsTrue(output.succeeded());
			Assert::IsTrue(output.bytes.size() > 80);
			Assert::AreEqual(0x40U, static_cast<unsigned int>(output.bytes[64]));
			Assert::AreEqual(1U, static_cast<unsigned int>(output.bytes[72]));
		}

		TEST_METHOD(ResourceWriterSerializesPeVersionInfo)
		{
			jwrc2::VersionInfoResource info;
			info.fixed_file_info[0] = 0xFEEF04BD;
			info.fixed_file_info[1] = 0x00010000;
			info.children.push_back({ "StringFileInfo", false, {}, {}, { { "040904B0", false, {}, {}, {
				{ "FileDescription", true, {}, "Example", {} }
			} } } });
			jwrc2::ResourceDefinition resource;
			resource.type = std::uint16_t{ 16 };
			resource.name = std::uint16_t{ 1 };
			resource.payload = info;
			jwrc2::ResourceDocument document;
			document.resources.push_back(resource);

			const auto output = jwrc2::write_resource_file(document, jwrc2::Target::pe32, "input.rc");
			Assert::IsTrue(output.succeeded());
			Assert::IsTrue(output.bytes.size() > 100);
			Assert::AreEqual(0xBDU, static_cast<unsigned int>(output.bytes[104]));
			Assert::AreEqual(0x04U, static_cast<unsigned int>(output.bytes[105]));
		}

		TEST_METHOD(ResourceWriterRejectsNeVersionInfo)
		{
			jwrc2::ResourceDefinition resource;
			resource.type = std::uint16_t{ 16 };
			resource.name = std::uint16_t{ 1 };
			resource.payload = jwrc2::VersionInfoResource{};
			jwrc2::ResourceDocument document;
			document.resources.push_back(resource);

			const auto output = jwrc2::write_resource_file(document, jwrc2::Target::ne, "input.rc");
			Assert::IsFalse(output.succeeded());
			Assert::AreEqual(1U, static_cast<unsigned int>(output.diagnostics.size()));
			Assert::AreEqual(0, output.diagnostics[0].message.compare("VERSIONINFO is not supported for NE resources"));
		}

		TEST_METHOD(ParserAndWriterHandleDialogExFontHelpAndCreationData)
		{
			const std::string source =
				"1 DIALOGEX 0, 0, 100, 50\n"
				"STYLE 0x40\nHELPID 77\nFONT 9, \"Arial\", 400, 1, 0\n"
				"BEGIN\nCONTROL \"X\", 2, \"BUTTON\", 0x50010000, 1, 2, 20, 10, 0 NOT(1, 2)\nEND\n";
			const auto lexed = jwrc2::lex_source(source, "dialog.rc");
			const auto parsed = jwrc2::parse_resource_script(lexed.tokens);
			if (!parsed.succeeded()) Logger::WriteMessage(parsed.diagnostics[0].message.c_str());
			Assert::IsTrue(parsed.succeeded());
			const auto& dialog = std::get<jwrc2::DialogResource>(parsed.document.resources[0].payload);
			Assert::IsTrue(dialog.extended);
			Assert::AreEqual(77U, dialog.help_id);
			Assert::IsTrue(dialog.font.has_value());
			Assert::AreEqual(2U, static_cast<unsigned int>(dialog.controls[0].creation_data.size()));

			const auto pe = jwrc2::write_resource_file(parsed.document, jwrc2::Target::pe32, "dialog.rc");
			Assert::IsTrue(pe.succeeded());
			Assert::IsTrue(pe.bytes.size() > 100);
			const std::array<std::uint8_t, 4> help_id{ 77, 0, 0, 0 };
			Assert::IsTrue(std::search(pe.bytes.begin(), pe.bytes.end(), help_id.begin(), help_id.end()) != pe.bytes.end());
			const std::array<std::uint8_t, 10> pe_creation_data{ 'X', 0, 0, 0, 4, 0, 1, 0, 2, 0 };
			Assert::IsTrue(std::search(pe.bytes.begin(), pe.bytes.end(), pe_creation_data.begin(), pe_creation_data.end()) != pe.bytes.end());

			const auto ne = jwrc2::write_resource_file(parsed.document, jwrc2::Target::ne, "dialog.rc");
			Assert::IsTrue(ne.succeeded());
			const std::array<std::uint8_t, 7> ne_creation_data{ 'X', 0, 4, 1, 0, 2, 0 };
			Assert::IsTrue(std::search(ne.bytes.begin(), ne.bytes.end(), ne_creation_data.begin(), ne_creation_data.end()) != ne.bytes.end());
		}

		TEST_METHOD(ResourceWriterRejectsOversizedDialogCreationData)
		{
			jwrc2::DialogResource dialog;
			jwrc2::DialogControl control;
			control.creation_data.push_back({ std::string(255, 'A'), jwrc2::RawElementWidth::word, false });
			dialog.controls.push_back(control);
			jwrc2::ResourceDefinition resource;
			resource.type = std::uint16_t{ 5 };
			resource.name = std::uint16_t{ 1 };
			resource.payload = dialog;
			jwrc2::ResourceDocument document;
			document.resources.push_back(resource);

			const auto ne = jwrc2::write_resource_file(document, jwrc2::Target::ne, "dialog.rc");
			Assert::IsFalse(ne.succeeded());
			Assert::AreEqual(0, ne.diagnostics[0].message.compare("Win16 dialog control creation data cannot exceed 255 bytes"));

			control.creation_data[0].value = std::string(65535, 'A');
			dialog.controls[0] = control;
			document.resources[0].payload = dialog;
			const auto pe = jwrc2::write_resource_file(document, jwrc2::Target::pe32, "dialog.rc");
			Assert::IsFalse(pe.succeeded());
			Assert::AreEqual(0, pe.diagnostics[0].message.compare("dialog control creation data cannot exceed 65535 bytes"));
		}
	};
}
