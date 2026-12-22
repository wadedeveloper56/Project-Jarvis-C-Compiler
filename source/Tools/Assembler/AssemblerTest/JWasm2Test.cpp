#include "pch.h"
#include "CppUnitTest.h"

#include "diagnostics.hpp"
#include "driver.hpp"
#include "options.hpp"
#include "omf_emitter.hpp"
#include "coff_emitter.hpp"
#include "assembler.hpp"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace assemblerTest
{
    TEST_CLASS(CommandLineTests)
    {
    public:
        TEST_METHOD(DriverAssemblesOrderedInputsToFlatOutput)
        {
            const auto directory = std::filesystem::temp_directory_path() /
                ("assembler-driver-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
            std::filesystem::create_directories(directory);
            const auto first = directory / "first.asm";
            const auto second = directory / "second.asm";
            const auto include_directory = directory / "include";
            std::filesystem::create_directories(include_directory);
            const auto include_file = include_directory / "values.inc";
            const auto output = directory / "program.bin";
            {
                std::ofstream file(first);
                file << "VALUE EQU 1\ndb VALUE\n";
            }
            {
                std::ofstream file(second);
                file << "INCLUDE \"values.inc\"\ndb FEATURE\n";
            }
            {
                std::ofstream file(include_file);
                file << "db VALUE\n";
            }

            std::array<std::string, 9> arguments{
                "assembler", "-o", output.string(), "-I", include_directory.string(),
                "-D", "FEATURE=3", first.string(), second.string() };
            std::array<char*, 9> argv{};
            for (std::size_t i = 0; i < arguments.size(); ++i)
                argv[i] = arguments[i].data();

            const auto result = assemblerlib::Driver::run(static_cast<int>(argv.size()), argv.data());
            Assert::AreEqual(0, result);
            std::ifstream bytes_file(output, std::ios::binary);
            const std::vector<std::uint8_t> bytes(std::istreambuf_iterator<char>(bytes_file), {});
            Assert::IsTrue((bytes == std::vector<std::uint8_t>{ 0x01, 0x01, 0x03 }));
            bytes_file.close();
            std::filesystem::remove_all(directory);
        }

        TEST_METHOD(DriverWritesSectionRelativeMapWithFlatOutput)
        {
            const auto directory = std::filesystem::temp_directory_path() /
                ("assembler-map-driver-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
            std::filesystem::create_directories(directory);
            const auto input = directory / "mapped.asm";
            const auto output = directory / "mapped.bin";
            const auto map = directory / "mapped.map";
            {
                std::ofstream file(input);
                file << "PUBLIC ENTRY\nENTRY:\ndb 0x90\nEND ENTRY\n";
            }
            std::array<std::string, 8> arguments{
                "assembler", "-o", output.string(), "-map", map.string(), input.string(), "-32", "-W0" };
            std::vector<char*> argv;
            for (auto& argument : arguments) argv.push_back(argument.data());

            Assert::AreEqual(0, assemblerlib::Driver::run(static_cast<int>(argv.size()), argv.data()));
            std::ifstream bytes_file(output, std::ios::binary);
            const std::vector<std::uint8_t> bytes(std::istreambuf_iterator<char>(bytes_file), {});
            Assert::IsTrue((bytes == std::vector<std::uint8_t>{ 0x90 }));
            std::ifstream map_file(map, std::ios::binary);
            const std::string map_text(std::istreambuf_iterator<char>(map_file), {});
            Assert::IsTrue(map_text.find("Module: mapped.asm") != std::string::npos);
            Assert::IsTrue(map_text.find("FLAT") != std::string::npos);
            Assert::IsTrue(map_text.find("ENTRY") != std::string::npos);
            Assert::IsTrue(map_text.find("Entry point: ENTRY (FLAT:00000000)") != std::string::npos);
            Assert::IsTrue(map_text.find("00000000") != std::string::npos);
            Assert::IsTrue(map_text.find("load addresses and RVAs are unavailable before linking") != std::string::npos);
            map_file.close();
            bytes_file.close();
            std::filesystem::remove_all(directory);
        }

        TEST_METHOD(DriverLeavesBothMapAndBinaryUntouchedWhenAssemblyFails)
        {
            const auto directory = std::filesystem::temp_directory_path() /
                ("assembler-map-failure-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
            std::filesystem::create_directories(directory);
            const auto input = directory / "invalid.asm";
            const auto output = directory / "existing.bin";
            const auto map = directory / "existing.map";
            {
                std::ofstream file(input);
                file << "jmp MISSING\n";
            }
            {
                std::ofstream file(output, std::ios::binary);
                file << "binary-preserved";
            }
            {
                std::ofstream file(map, std::ios::binary);
                file << "map-preserved";
            }
            std::array<std::string, 6> arguments{
                "assembler", "-o", output.string(), "-map", map.string(), input.string() };
            std::vector<char*> argv;
            for (auto& argument : arguments) argv.push_back(argument.data());

            Assert::AreNotEqual(0, assemblerlib::Driver::run(static_cast<int>(argv.size()), argv.data()));
            std::ifstream binary_file(output, std::ios::binary);
            const std::string binary_text(std::istreambuf_iterator<char>(binary_file), {});
            std::ifstream map_file(map, std::ios::binary);
            const std::string map_text(std::istreambuf_iterator<char>(map_file), {});
            Assert::AreEqual(std::string("binary-preserved"), binary_text);
            Assert::AreEqual(std::string("map-preserved"), map_text);
            map_file.close();
            binary_file.close();
            std::filesystem::remove_all(directory);
        }

        TEST_METHOD(DriverWritesRelocatable16BitOmfOutput)
        {
            const auto directory = std::filesystem::temp_directory_path() /
                ("assembler-omf-driver-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
            std::filesystem::create_directories(directory);
            const auto input = directory / "input.asm";
            const auto output = directory / "output.obj";
            {
                std::ofstream file(input);
                file << "db 0x90\nstart:\nret\nEND start\n";
            }
            std::array<std::string, 7> arguments{
                "assembler", "-16", "-f", "obj", "-o", output.string(), input.string() };
            std::vector<char*> argv;
            for (auto& argument : arguments) argv.push_back(argument.data());

            Assert::AreEqual(0, assemblerlib::Driver::run(static_cast<int>(argv.size()), argv.data()));
            std::ifstream object_file(output, std::ios::binary);
            const std::vector<std::uint8_t> bytes(std::istreambuf_iterator<char>(object_file), {});
            Assert::IsTrue(bytes.size() > 4);
            Assert::AreEqual(std::uint8_t(0x80), bytes.front());
            Assert::IsTrue(std::find(bytes.begin(), bytes.end(), std::uint8_t(0xA0)) != bytes.end());
            Assert::AreEqual(std::uint8_t(0x8A), bytes[bytes.size() - 10]);
            Assert::AreEqual(std::uint8_t(0xC1), bytes[bytes.size() - 7]);
            Assert::AreEqual(std::uint8_t(0x01), bytes[bytes.size() - 3]);
            object_file.close();
            std::filesystem::remove_all(directory);
        }

        TEST_METHOD(DriverWritesRelocatableCoffOutputFor32And64BitModes)
        {
            const auto directory = std::filesystem::temp_directory_path() /
                ("assembler-coff-driver-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
            std::filesystem::create_directories(directory);
            const auto input = directory / "input.asm";
            {
                std::ofstream file(input);
                file << "EXTERN TARGET:PROC\ncall TARGET\n";
            }
            for (const auto& mode : { std::string("-32"), std::string("-64") })
            {
                const auto output = directory / (mode == "-32" ? "output32.obj" : "output64.obj");
                std::array<std::string, 7> arguments{
                    "assembler", mode, "-f", "obj", "-o", output.string(), input.string() };
                std::vector<char*> argv;
                for (auto& argument : arguments) argv.push_back(argument.data());
                Assert::AreEqual(0, assemblerlib::Driver::run(static_cast<int>(argv.size()), argv.data()));
                std::ifstream object_file(output, std::ios::binary);
                const std::vector<std::uint8_t> bytes(std::istreambuf_iterator<char>(object_file), {});
                Assert::IsTrue(bytes.size() > 64);
                Assert::AreEqual(std::uint8_t(mode == "-32" ? 0x4C : 0x64), bytes[0]);
                Assert::AreEqual(std::uint8_t(mode == "-32" ? 0x01 : 0x86), bytes[1]);
                object_file.close();
            }
            std::filesystem::remove_all(directory);
        }

        TEST_METHOD(DriverWritesSectionRelativeMapWithObjectOutput)
        {
            const auto directory = std::filesystem::temp_directory_path() /
                ("assembler-object-map-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
            std::filesystem::create_directories(directory);
            const auto input = directory / "input.asm";
            const auto output = directory / "output.obj";
            const auto map = directory / "output.map";
            {
                std::ofstream file(input);
                file << "PUBLIC ENTRY\nENTRY:\nnop\n";
            }
            std::array<std::string, 9> arguments{
                "assembler", "-16", "-f", "obj", "-o", output.string(),
                "-map", map.string(), input.string() };
            std::vector<char*> argv;
            for (auto& argument : arguments) argv.push_back(argument.data());

            Assert::AreEqual(0, assemblerlib::Driver::run(static_cast<int>(argv.size()), argv.data()));
            std::ifstream output_file(output, std::ios::binary);
            const std::vector<std::uint8_t> contents(std::istreambuf_iterator<char>(output_file), {});
            Assert::IsTrue(contents.size() > 4);
            Assert::AreEqual(std::uint8_t(0x80), contents.front());
            std::ifstream map_file(map, std::ios::binary);
            const std::string map_text(std::istreambuf_iterator<char>(map_file), {});
            Assert::IsTrue(map_text.find("Module: input.asm") != std::string::npos);
            Assert::IsTrue(map_text.find("FLAT") != std::string::npos);
            Assert::IsTrue(map_text.find("ENTRY") != std::string::npos);
            Assert::IsTrue(map_text.find("Addresses are section-relative offsets") != std::string::npos);
            map_file.close();
            output_file.close();
            std::filesystem::remove_all(directory);
        }

        TEST_METHOD(DriverRejectsMissingOutputArgumentAndUnreadableInput)
        {
            const auto directory = std::filesystem::temp_directory_path() /
                ("assembler-driver-errors-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
            std::filesystem::create_directories(directory);
            const auto input = directory / "input.asm";
            const auto output = directory / "output.bin";
            {
                std::ofstream file(input);
                file << "nop\n";
            }

            auto run = [](std::vector<std::string> arguments)
            {
                std::vector<char*> argv;
                argv.reserve(arguments.size());
                for (auto& argument : arguments) argv.push_back(argument.data());
                return assemblerlib::Driver::run(static_cast<int>(argv.size()), argv.data());
            };
            Assert::AreNotEqual(0, run({ "assembler", input.string() }));
            Assert::AreNotEqual(0, run({ "assembler", "-o", output.string(), (directory / "missing.asm").string() }));
            Assert::IsFalse(std::filesystem::exists(output));
            std::filesystem::remove_all(directory);
        }

        TEST_METHOD(ParseSupportedOptions)
        {
            const std::array<std::string_view, 17> arguments{
                "-16", "-f", "obj", "-o", "out.obj", "-map", "out.map", "-I", "include", "-D", "FEATURE=7",
                "-D", "DEFAULT", "-W3", "-WX", "-wd4001", "input.asm" };
            assemblerlib::Options options;
            assemblerlib::DiagnosticEngine diagnostics;

            Assert::IsTrue(assemblerlib::parse_options(arguments, options, diagnostics));
            Assert::IsTrue(options.bitness == 16);
            Assert::IsTrue(options.output_format == assemblerlib::OutputFormat::Object);
            Assert::IsTrue(options.output_file == "out.obj");
            Assert::IsTrue(options.map_file == "out.map");
            Assert::IsTrue(options.include_directories.at(0) == "include");
            Assert::IsTrue(options.defines.at("FEATURE") == "7");
            Assert::IsTrue(options.defines.at("DEFAULT") == "1");
            Assert::IsTrue(options.warning_level == 3);
            Assert::IsTrue(options.warnings_as_errors);
            Assert::IsTrue(static_cast<std::uint16_t>(options.disabled_warnings.at(0)) == 4001);
        }

        TEST_METHOD(ParseOutputFormatKeepsBinaryAsDefaultAndRejectsUnknownValues)
        {
            const std::array<std::string_view, 1> arguments{ "input.asm" };
            assemblerlib::Options options;
            assemblerlib::DiagnosticEngine diagnostics;
            Assert::IsTrue(assemblerlib::parse_options(arguments, options, diagnostics));
            Assert::IsTrue(options.output_format == assemblerlib::OutputFormat::FlatBinary);

            const std::array<std::string_view, 3> invalid_arguments{ "-f", "exe", "input.asm" };
            assemblerlib::Options invalid_options;
            assemblerlib::DiagnosticEngine invalid_diagnostics;
            Assert::IsFalse(assemblerlib::parse_options(invalid_arguments, invalid_options, invalid_diagnostics));
            Assert::IsTrue(invalid_diagnostics.diagnostics().back().code == assemblerlib::DiagCode::InvalidOptionValue);
        }

        TEST_METHOD(InvalidOptionEmitsA1xxxDiagnostic)
        {
            const std::array<std::string_view, 2> arguments{ "-unknown", "input.asm" };
            assemblerlib::Options options;
            assemblerlib::DiagnosticEngine diagnostics;

            Assert::IsFalse(assemblerlib::parse_options(arguments, options, diagnostics));
            Assert::IsTrue(diagnostics.error_count() == 1);
            Assert::IsTrue(static_cast<std::uint16_t>(diagnostics.diagnostics().at(0).code) == 1001);
            Assert::IsTrue(assemblerlib::format_diagnostic(diagnostics.diagnostics().at(0)).find(
                "<command line>(1,1): error A1001: invalid option: -unknown") != std::string::npos);
        }

        TEST_METHOD(MissingOptionValueEmitsA1xxxDiagnostic)
        {
            const std::array<std::string_view, 1> arguments{ "-o" };
            assemblerlib::Options options;
            assemblerlib::DiagnosticEngine diagnostics;

            Assert::IsFalse(assemblerlib::parse_options(arguments, options, diagnostics));
            Assert::IsTrue(static_cast<std::uint16_t>(diagnostics.diagnostics().at(0).code) == 1002);
        }

        TEST_METHOD(ParsesTargetModesHelpAndWarningLevels)
        {
            const std::array<std::string_view, 3> modes{ "-16", "-32", "-64" };
            const std::array<std::uint8_t, 3> bitness{ 16, 32, 64 };
            for (std::size_t i = 0; i < modes.size(); ++i)
            {
                const std::array<std::string_view, 2> arguments{ modes[i], "input.asm" };
                assemblerlib::Options options;
                assemblerlib::DiagnosticEngine diagnostics;
                Assert::IsTrue(assemblerlib::parse_options(arguments, options, diagnostics));
                Assert::IsTrue(options.bitness == bitness[i]);
            }

            const std::array<std::string_view, 1> help_arguments{ "--help" };
            assemblerlib::Options help_options;
            assemblerlib::DiagnosticEngine help_diagnostics;
            Assert::IsTrue(assemblerlib::parse_options(help_arguments, help_options, help_diagnostics));
            Assert::IsTrue(help_options.help_requested);

            const std::array<std::string_view, 5> warning_options{ "-W0", "-W1", "-W2", "-W3", "-W4" };
            for (std::uint8_t level = 0; level < warning_options.size(); ++level)
            {
                const std::array<std::string_view, 2> arguments{ warning_options[level], "input.asm" };
                assemblerlib::Options options;
                assemblerlib::DiagnosticEngine diagnostics;
                Assert::IsTrue(assemblerlib::parse_options(arguments, options, diagnostics));
                Assert::IsTrue(options.warning_level == level);
            }
        }

        TEST_METHOD(DriverShowsDetailedUsageWhenNoArgumentsAreProvided)
        {
            std::ostringstream output;
            auto* previous_output = std::cout.rdbuf(output.rdbuf());
            std::array<std::string, 1> arguments{ "assembler" };
            std::array<char*, 1> argv{ arguments[0].data() };
            const auto result = assemblerlib::Driver::run(static_cast<int>(argv.size()), argv.data());
            std::cout.rdbuf(previous_output);

            Assert::AreEqual(1, result);
            const auto help = output.str();
            for (const auto* option : { "-16, -32, -64", "-f bin|obj", "-o <file>", "-map <file>",
                "-I <dir>", "-D <sym>[=val]", "-W0 through -W4", "-WX", "-wd<num>", "--help", "Examples:" })
                Assert::IsTrue(help.find(option) != std::string::npos);
        }
        TEST_METHOD(WarningCodeCanBeSuppressed)
        {
            const std::array<std::string_view, 2> arguments{ "-wdA4001", "input.asm" };
            assemblerlib::Options options;
            assemblerlib::DiagnosticEngine diagnostics;

            Assert::IsTrue(assemblerlib::parse_options(arguments, options, diagnostics));
            assemblerlib::apply_diagnostic_options(options, diagnostics);
            diagnostics.report(assemblerlib::DiagCode::TruncatedValue,
                assemblerlib::Severity::Warning, "truncated immediate");

            Assert::IsTrue(diagnostics.diagnostics().empty());
            Assert::IsFalse(diagnostics.has_errors());
        }

        TEST_METHOD(WarningsAsErrorsPromotesEnabledWarnings)
        {
            const std::array<std::string_view, 2> arguments{ "-WX", "input.asm" };
            assemblerlib::Options options;
            assemblerlib::DiagnosticEngine diagnostics;

            Assert::IsTrue(assemblerlib::parse_options(arguments, options, diagnostics));
            assemblerlib::apply_diagnostic_options(options, diagnostics);
            diagnostics.report(assemblerlib::DiagCode::RedundantPrefix,
                assemblerlib::Severity::Warning, "redundant prefix");

            Assert::IsTrue(diagnostics.error_count() == 1);
            Assert::IsTrue(diagnostics.diagnostics().at(0).severity == assemblerlib::Severity::Error);
            Assert::IsTrue(diagnostics.has_errors());
        }

        TEST_METHOD(WarningLevelZeroFiltersWarnings)
        {
            const std::array<std::string_view, 2> arguments{ "-W0", "input.asm" };
            assemblerlib::Options options;
            assemblerlib::DiagnosticEngine diagnostics;

            Assert::IsTrue(assemblerlib::parse_options(arguments, options, diagnostics));
            assemblerlib::apply_diagnostic_options(options, diagnostics);
            diagnostics.report(assemblerlib::DiagCode::RedundantPrefix,
                assemblerlib::Severity::Warning, "redundant prefix");

            Assert::IsTrue(diagnostics.diagnostics().empty());
        }

        TEST_METHOD(DiagnosticPreservesSourceAndMacroExpansion)
        {
            assemblerlib::DiagnosticEngine diagnostics;
            assemblerlib::SourceLocation location;
            location.file = "input.asm";
            location.line = 12;
            location.column = 4;
            location.macro_stack.push_back({ "MAKE", "macros.inc", 3, 1 });
            diagnostics.report(assemblerlib::DiagCode::UndefinedSymbol,
                assemblerlib::Severity::Error, "undefined symbol : missing", location);

            const auto& diagnostic = diagnostics.diagnostics().at(0);
            Assert::IsTrue(diagnostic.location.line == 12);
            Assert::IsTrue(diagnostic.location.column == 4);
            Assert::IsTrue(diagnostic.location.macro_stack.at(0).macro_name == "MAKE");
            Assert::IsTrue(assemblerlib::format_diagnostic(diagnostic) ==
                "input.asm(12,4): error A2005: undefined symbol : missing\n  expanded from macro MAKE at macros.inc(3,1)");
        }
    };
}