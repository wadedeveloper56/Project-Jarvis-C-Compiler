#include "pch.h"
#include <CppUnitTest.h>
#include <jwlink2/emit/CoffImportLibrary.h>
#include <jwlink2/emit/PeEmitter.h>
#include <jwlink2/driver/Driver.h>
#include <jwlink2/io/Checksum.h>
#include <jwlink2/io/FormatHeaders.h>
#include <jwlink2/parse/CoffArchive.h>
#include <jwlink2/parse/OmfLibrary.h>
#include <jwlink2/resolve/SymbolResolver.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>

#include "../testkit/ObjectBuilders.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace jwlink2::tests
{
	namespace
	{
		std::vector<std::string>* driver_diagnostics = nullptr;

		void capture_driver_diagnostic(std::string_view message)
		{
			if (driver_diagnostics) driver_diagnostics->emplace_back(message);
		}

		std::uint16_t read_u16(const std::vector<std::byte>& bytes, std::size_t offset)
		{
			return static_cast<std::uint16_t>(std::to_integer<std::uint8_t>(bytes[offset])) |
				static_cast<std::uint16_t>(std::to_integer<std::uint8_t>(bytes[offset + 1]) << 8);
		}

		std::uint32_t read_u32(const std::vector<std::byte>& bytes, std::size_t offset)
		{
			return static_cast<std::uint32_t>(std::to_integer<std::uint8_t>(bytes[offset])) |
				(static_cast<std::uint32_t>(std::to_integer<std::uint8_t>(bytes[offset + 1])) << 8) |
				(static_cast<std::uint32_t>(std::to_integer<std::uint8_t>(bytes[offset + 2])) << 16) |
				(static_cast<std::uint32_t>(std::to_integer<std::uint8_t>(bytes[offset + 3])) << 24);
		}

		LinkerContext make_context(TargetMachine machine, OutputKind kind, std::string entry_name, std::string section_name = ".text")
		{
			LinkerContext context;
			context.options.machine = machine;
			context.options.output_kind = kind;
			context.options.format = machine == TargetMachine::X64 ? BinaryFormat::Pe32Plus : BinaryFormat::Pe32;
			context.options.entry_symbol = entry_name;
			context.options.output_path = kind == OutputKind::Dll ? "sample.dll" : (kind == OutputKind::Driver ? "sample.sys" : "sample.exe");

			InputModule module;
			module.module_name = "sample.obj";
			module.machine = machine;
			Section section;
			section.name = std::move(section_name);
			section.data.resize(machine == TargetMachine::X64 ? 8 : 4, std::byte{0x90});
			module.sections.push_back(std::move(section));
			Symbol entry;
			entry.name = std::move(entry_name);
			entry.binding = SymbolBinding::Global;
			entry.section = 0;
			module.symbols.push_back(std::move(entry));
			context.modules.push_back(std::move(module));
			return context;
		}

		std::optional<std::vector<std::byte>> emit_image(
			LinkerContext& context,
			const std::optional<parse::DefFile>& definition = std::nullopt)
		{
			const auto resolution = resolve_symbols(context, {}, definition);
			if (!resolution) return std::nullopt;
			return emit::emit_pe_binary(context, *resolution, definition);
		}

		std::size_t optional_header_offset(const std::vector<std::byte>& image)
		{
			return static_cast<std::size_t>(read_u32(image, 0x3C)) + 24;
		}

		std::size_t data_directory_offset(const std::vector<std::byte>& image)
		{
			const auto optional = optional_header_offset(image);
			return optional + (read_u16(image, optional) == 0x20B ? 112 : 96);
		}

		std::size_t section_headers_offset(const std::vector<std::byte>& image)
		{
			const auto nt = static_cast<std::size_t>(read_u32(image, 0x3C));
			return nt + 24 + read_u16(image, nt + 20);
		}

		std::optional<std::size_t> find_section(const std::vector<std::byte>& image, std::string_view name)
		{
			const auto nt = static_cast<std::size_t>(read_u32(image, 0x3C));
			const auto count = read_u16(image, nt + 6);
			const auto headers = section_headers_offset(image);
			for (std::size_t i = 0; i < count; ++i)
				if (std::string_view(reinterpret_cast<const char*>(image.data() + headers + i * 40), name.size()) == name)
					return headers + i * 40;
			return std::nullopt;
		}

		std::uint32_t read_u32_at_field(const std::vector<std::byte>& image, std::size_t directory_index)
		{
			return read_u32(image, data_directory_offset(image) + directory_index * 8);
		}

		bool contains_ascii(const std::vector<std::byte>& bytes, std::string_view text)
		{
			return std::search(bytes.begin(), bytes.end(), text.begin(), text.end(), [](std::byte value, char character)
				{ return std::to_integer<unsigned char>(value) == static_cast<unsigned char>(character); }) != bytes.end();
		}

		struct TempDirectory
		{
			std::filesystem::path path = std::filesystem::temp_directory_path() /
				("jwlink2-phase5-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));

			TempDirectory() { std::filesystem::create_directories(path); }
			~TempDirectory() { std::error_code error; std::filesystem::remove_all(path, error); }
		};

		void write_binary(const std::filesystem::path& path, const std::vector<std::byte>& bytes)
		{
			std::ofstream file(path, std::ios::binary | std::ios::trunc);
			file.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
		}

		std::vector<std::byte> read_binary(const std::filesystem::path& path)
		{
			std::ifstream file(path, std::ios::binary);
			std::vector<char> chars((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
			std::vector<std::byte> bytes(chars.size());
			for (std::size_t i = 0; i < chars.size(); ++i) bytes[i] = static_cast<std::byte>(static_cast<unsigned char>(chars[i]));
			return bytes;
		}

		std::optional<std::string> get_environment(const char* name)
		{
			char* value = nullptr;
			size_t length = 0;
			if (_dupenv_s(&value, &length, name) != 0 || !value) return std::nullopt;
			std::string result(value);
			std::free(value);
			return result;
		}

		std::filesystem::path find_dumpbin()
		{
			std::vector<std::filesystem::path> roots;
			if (const auto tools = get_environment("VCToolsInstallDir")) roots.emplace_back(*tools);
			if (const auto visual_studio = get_environment("VSINSTALLDIR")) roots.emplace_back(std::filesystem::path(*visual_studio) / "VC" / "Tools" / "MSVC");
			if (const auto program_files = get_environment("ProgramFiles"))
				roots.emplace_back(std::filesystem::path(*program_files) / "Microsoft Visual Studio" / "18" / "Insiders" / "VC" / "Tools" / "MSVC");
			for (const auto& root : roots)
			{
				for (const auto& host : { std::filesystem::path("bin/Hostx64/x64/dumpbin.exe"), std::filesystem::path("bin/Hostx86/x86/dumpbin.exe") })
					if (std::filesystem::exists(root / host)) return root / host;
				std::error_code error;
				if (!std::filesystem::is_directory(root, error)) continue;
				for (const auto& version : std::filesystem::directory_iterator(root, error))
					for (const auto& host : { std::filesystem::path("bin/Hostx64/x64/dumpbin.exe"), std::filesystem::path("bin/Hostx86/x86/dumpbin.exe") })
						if (std::filesystem::exists(version.path() / host)) return version.path() / host;
			}
			return {};
		}

		bool run_dumpbin(const std::filesystem::path& dumpbin, std::string_view options,
			const std::filesystem::path& input, const std::filesystem::path& output)
		{
			SECURITY_ATTRIBUTES security{ sizeof(SECURITY_ATTRIBUTES), nullptr, TRUE };
			const HANDLE output_file = CreateFileW(output.c_str(), GENERIC_WRITE, FILE_SHARE_READ, &security,
				CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
			if (output_file == INVALID_HANDLE_VALUE) return false;

			STARTUPINFOW startup{};
			startup.cb = sizeof(startup);
			startup.dwFlags = STARTF_USESTDHANDLES;
			startup.hStdInput = GetStdHandle(STD_INPUT_HANDLE);
			startup.hStdOutput = output_file;
			startup.hStdError = output_file;
			PROCESS_INFORMATION process{};
			std::wstring command = L"\"" + dumpbin.wstring() + L"\" ";
			command.append(options.begin(), options.end());
			command += L" \"" + input.wstring() + L"\"";
			const BOOL started = CreateProcessW(dumpbin.c_str(), command.data(), nullptr, nullptr, TRUE,
				CREATE_NO_WINDOW, nullptr, nullptr, &startup, &process);
			CloseHandle(output_file);
			if (!started) return false;
			WaitForSingleObject(process.hProcess, INFINITE);
			DWORD exit_code = 1;
			GetExitCodeProcess(process.hProcess, &exit_code);
			CloseHandle(process.hThread);
			CloseHandle(process.hProcess);
			return exit_code == 0;
		}
	}

	TEST_CLASS(PeEmitterTests)
	{
	public:
		TEST_METHOD(EmitsPe32AndPe32PlusGuiAndConsoleImagesWithChecksums)
		{
			static_assert(sizeof(io::Pe32OptionalHeader) == 224);
			static_assert(sizeof(io::Pe32PlusOptionalHeader) == 240);
			static_assert(sizeof(io::PeSectionHeader) == 40);
			for (const auto machine : { TargetMachine::X86, TargetMachine::X64 })
				for (const auto subsystem : { SubsystemMode::Gui, SubsystemMode::Console })
				{
					auto context = make_context(machine, OutputKind::Executable, "entry");
					context.options.subsystem = subsystem;
					const auto image = emit_image(context);
					Assert::IsTrue(image.has_value());
					Assert::AreEqual(std::uint16_t{0x5A4D}, read_u16(*image, 0));
					Assert::AreEqual(std::size_t{sizeof(io::PeDosStub)},
						static_cast<std::size_t>(read_u32(*image, 0x3C)));
					const auto optional = optional_header_offset(*image);
					Assert::AreEqual(std::size_t{sizeof(io::PeDosStub) + sizeof(io::PeSignature) + sizeof(io::CoffFileHeader)}, optional);
					Assert::AreEqual(machine == TargetMachine::X64 ? std::uint16_t{0x20B} : std::uint16_t{0x10B}, read_u16(*image, optional));
					Assert::AreEqual(subsystem == SubsystemMode::Gui ? std::uint16_t{2} : std::uint16_t{3}, read_u16(*image, optional + 68));
					Assert::AreEqual(std::uint32_t{0x1000}, read_u32(*image, optional + 32));
					Assert::AreEqual(std::uint32_t{0x200}, read_u32(*image, optional + 36));
					const auto checksum = io::compute_pe_checksum(*image, 0xD8);
					Assert::IsTrue(checksum.has_value());
					Assert::AreEqual(*checksum, read_u32(*image, 0xD8));

					const auto section = find_section(*image, ".text");
					Assert::IsTrue(section.has_value());
					Assert::AreEqual(optional + static_cast<std::size_t>(machine == TargetMachine::X64 ? sizeof(io::Pe32PlusOptionalHeader) : sizeof(io::Pe32OptionalHeader)), *section);
					Assert::AreEqual(std::uint32_t{0}, read_u32(*image, *section + 20) % 0x200);
					Assert::AreEqual(std::uint32_t{0}, read_u32(*image, *section + 12) % 0x1000);
				}
		}

		TEST_METHOD(EmitsPeImagesWithDocumentedInferredEntryPoints)
		{
			struct EntryCase
			{
				OutputKind output_kind;
				SubsystemMode subsystem;
				std::string_view candidate;
			};
			const std::array<EntryCase, 7> cases{{
				{OutputKind::Executable, SubsystemMode::Console, "mainCRTStartup"},
				{OutputKind::Executable, SubsystemMode::Console, "wmainCRTStartup"},
				{OutputKind::Executable, SubsystemMode::Console, "wmain"},
				{OutputKind::Executable, SubsystemMode::Gui, "WinMainCRTStartup"},
				{OutputKind::Executable, SubsystemMode::Gui, "wWinMainCRTStartup"},
				{OutputKind::Executable, SubsystemMode::Gui, "wWinMain"},
				{OutputKind::Driver, SubsystemMode::Native, "GsDriverEntry"}
			}};

			for (const auto& entry_case : cases)
			{
				auto context = make_context(TargetMachine::X64, entry_case.output_kind, std::string(entry_case.candidate));
				context.options.entry_symbol.reset();
				context.options.subsystem = entry_case.subsystem;
				context.modules[0].symbols[0].value = 2;

				const auto image = emit_image(context);
				Assert::IsTrue(image.has_value());
				const auto section = find_section(*image, ".text");
				Assert::IsTrue(section.has_value());
				Assert::AreEqual(read_u32(*image, *section + 12) + std::uint32_t{2},
					read_u32(*image, optional_header_offset(*image) + 16));
			}
		}

		TEST_METHOD(EmitsDllImportsExportsAndBaseRelocations)
		{
			auto context = make_context(TargetMachine::X64, OutputKind::Dll, "entry");
			context.modules[0].sections[0].data.resize(8, std::byte{0});
			Relocation relocation;
			relocation.offset = 0;
			relocation.encoding = RelocationEncoding::Absolute;
			relocation.width = 8;
			relocation.target = 0;
			context.modules[0].sections[0].relocations.push_back(relocation);

			Symbol imported;
			imported.name = "ImportedApi";
			imported.binding = SymbolBinding::Import;
			imported.import_dll_name = "KERNEL32.dll";
			context.modules[0].symbols.push_back(imported);

			parse::DefFile definition;
			parse::DefExport exported;
			exported.name = "entry";
			exported.ordinal = 1;
			definition.exports.push_back(exported);
			const auto image = emit_image(context, definition);
			Assert::IsTrue(image.has_value());

			const auto nt = static_cast<std::size_t>(read_u32(*image, 0x3C));
			Assert::AreEqual(std::uint16_t{0x8664}, read_u16(*image, nt + 4));
			Assert::AreEqual(std::uint16_t{0x2000}, static_cast<std::uint16_t>(read_u16(*image, nt + 22) & 0x2000));
			Assert::IsTrue(read_u32_at_field(*image, 0) != 0);
			Assert::IsTrue(read_u32_at_field(*image, 1) != 0);
			Assert::IsTrue(read_u32_at_field(*image, 5) != 0);
			Assert::IsTrue(find_section(*image, ".idata").has_value());
			Assert::IsTrue(find_section(*image, ".edata").has_value());
			Assert::IsTrue(find_section(*image, ".reloc").has_value());
			Assert::IsTrue(contains_ascii(*image, "KERNEL32.dll"));
			Assert::IsTrue(contains_ascii(*image, "entry"));

			const auto checksum = io::compute_pe_checksum(*image, 0xD8);
			Assert::IsTrue(checksum.has_value());
			Assert::AreEqual(*checksum, read_u32(*image, 0xD8));

			const std::array<emit::CoffImport, 1> imports{ emit::CoffImport{ "ImportedApi", "KERNEL32.dll", 0x8664 } };
			const auto library_bytes = emit::generate_coff_import_library(imports);
			Assert::IsTrue(library_bytes.has_value());
			DiagnosticEngine diagnostics;
			const auto library = parse::parse_coff_archive(*library_bytes, "sample.lib", diagnostics);
			Assert::IsTrue(library.has_value());
			Assert::IsTrue(std::any_of(library->members.begin(), library->members.end(), [](const parse::CoffArchiveMember& member)
				{ return member.kind == parse::CoffArchiveMemberKind::ShortImport && member.short_import->import_name == "ImportedApi"; }));

			const auto dumpbin = find_dumpbin();
			Assert::IsFalse(dumpbin.empty());
			TempDirectory temporary;
			const auto image_path = temporary.path / "sample.dll";
			const auto library_path = temporary.path / "sample.lib";
			const auto image_log = temporary.path / "image-dump.txt";
			const auto member_log = temporary.path / "library-members.txt";
			const auto symbol_log = temporary.path / "library-symbols.txt";
			write_binary(image_path, *image);
			write_binary(library_path, *library_bytes);
			Assert::IsTrue(run_dumpbin(dumpbin, "/headers /exports /imports", image_path, image_log));
			Assert::IsTrue(run_dumpbin(dumpbin, "/archivemembers", library_path, member_log));
			Assert::IsTrue(run_dumpbin(dumpbin, "/linkermember:2", library_path, symbol_log));
			const auto image_output = read_binary(image_log);
			const auto member_output = read_binary(member_log);
			const auto symbol_output = read_binary(symbol_log);
			Assert::IsTrue(contains_ascii(image_output, ".idata"));
			Assert::IsTrue(contains_ascii(image_output, ".edata"));
			Assert::IsTrue(contains_ascii(image_output, "ImportedApi"));
			Assert::IsTrue(contains_ascii(member_output, "i0.obj"));
			Assert::IsTrue(contains_ascii(symbol_output, "ImportedApi"));
		}

		TEST_METHOD(PreservesInputRelocationBlock)
		{
			auto context = make_context(TargetMachine::X64, OutputKind::Executable, "entry");
			context.options.output_path = "sample.exe";

			Section reloc_section;
			reloc_section.name = ".reloc";
			reloc_section.data = {
				std::byte{0x00}, std::byte{0x20}, std::byte{0x00}, std::byte{0x00},
				std::byte{0x0C}, std::byte{0x00}, std::byte{0x00}, std::byte{0x00},
				std::byte{0x00}, std::byte{0xA0}, std::byte{0x00}, std::byte{0x00}};
			reloc_section.virtual_size = reloc_section.data.size();
			const auto relocation_section_data = reloc_section.data;
			context.modules[0].sections.push_back(std::move(reloc_section));

			ResolutionResult resolution;
			resolution.live_sections = {{true, true}};
			const auto image = emit::emit_pe_binary(context, resolution);
			Assert::IsTrue(image.has_value());
			const auto directory = data_directory_offset(*image) + 5 * 8;
			const auto reloc_rva = read_u32(*image, directory);
			const auto reloc_size = read_u32(*image, directory + 4);
			Assert::AreEqual(std::uint32_t{12}, reloc_size);

			const auto section_headers = section_headers_offset(*image);
			const auto nt = static_cast<std::size_t>(read_u32(*image, 0x3C));
			const auto section_count = read_u16(*image, nt + 6);
			std::optional<std::size_t> section;
			for (std::size_t i = 0; i < section_count; ++i)
			{
				const auto candidate = section_headers + i * sizeof(io::PeSectionHeader);
				if (read_u32(*image, candidate + 12) == reloc_rva &&
					std::string_view(reinterpret_cast<const char*>(image->data() + candidate), 6) == ".reloc")
				{
					section = candidate;
					break;
				}
			}
			Assert::IsTrue(section.has_value());
			const auto raw_offset = read_u32(*image, *section + 20);
			const auto section_rva = read_u32(*image, *section + 12);
			Assert::AreEqual(section_rva, reloc_rva);
			for (std::size_t i = 0; i < 12; ++i)
				Assert::AreEqual(std::to_integer<std::uint8_t>(relocation_section_data[i]),
					std::to_integer<std::uint8_t>((*image)[raw_offset + i]));
			Assert::AreEqual(std::uint32_t{0x2000}, read_u32(*image, raw_offset));
			Assert::AreEqual(std::uint32_t{12}, read_u32(*image, raw_offset + 4));
		}

		TEST_METHOD(LinksKernelDriverImportFromShortImportLibrary)
		{
			const auto dumpbin = find_dumpbin();
			Assert::IsFalse(dumpbin.empty());
			TempDirectory temporary;
			const auto object = temporary.path / "kernel-driver.obj";
			const auto archive = temporary.path / "ntoskrnl.lib";
			const auto output = temporary.path / "kernel-driver.sys";
			const auto imports_log = temporary.path / "driver-imports.txt";
			write_binary(object, make_coff_object_with_import("KeBugCheckEx", true));
			write_binary(archive, make_coff_archive_short_import("KeBugCheckEx", "ntoskrnl.exe", true));

			const std::vector<std::string> arguments{
				object.string(), archive.string(), "/MACHINE:X64", "/DRIVER", "/ENTRY:entry", "/OUT:" + output.string() };
			std::vector<std::string_view> views;
			for (const auto& argument : arguments) views.push_back(argument);
			std::vector<std::string> diagnostics;
			driver_diagnostics = &diagnostics;
			const auto result = Driver::run(views, capture_driver_diagnostic);
			driver_diagnostics = nullptr;
			Assert::AreEqual(0, result, diagnostics.empty() ? L"Driver failed without diagnostic" : std::wstring(diagnostics.front().begin(), diagnostics.front().end()).c_str());
			Assert::IsTrue(std::filesystem::exists(output));
			Assert::IsTrue(run_dumpbin(dumpbin, "/imports", output, imports_log));
			const auto imports = read_binary(imports_log);
			Assert::IsTrue(contains_ascii(imports, "ntoskrnl.exe"));
			Assert::IsTrue(contains_ascii(imports, "KeBugCheckEx"));
		}

		TEST_METHOD(RejectsUnalignedPeBaseAndSectionAlignmentWithJwl4004)
		{
			for (const auto machine : { TargetMachine::X86, TargetMachine::X64 })
			{
				auto unaligned_base = make_context(machine, OutputKind::Executable, "entry");
				unaligned_base.options.image_base = machine == TargetMachine::X86 ? 0x401000ULL : 0x140001000ULL;
				Assert::IsFalse(emit_image(unaligned_base).has_value());
				Assert::AreEqual(static_cast<std::uint32_t>(DiagCode::JWL4004),
					static_cast<std::uint32_t>(unaligned_base.diagnostics.records().back().code));
			}

			auto invalid_alignment = make_context(TargetMachine::X64, OutputKind::Executable, "entry");
			invalid_alignment.modules[0].sections[0].alignment = 3;
			Assert::IsFalse(emit_image(invalid_alignment).has_value());
			Assert::AreEqual(static_cast<std::uint32_t>(DiagCode::JWL4004),
				static_cast<std::uint32_t>(invalid_alignment.diagnostics.records().back().code));

			auto zero_alignment = make_context(TargetMachine::X64, OutputKind::Executable, "entry");
			zero_alignment.modules[0].sections[0].alignment = 0;
			Assert::IsFalse(emit_image(zero_alignment).has_value());
			Assert::AreEqual(static_cast<std::uint32_t>(DiagCode::JWL4004),
				static_cast<std::uint32_t>(zero_alignment.diagnostics.records().back().code));
		}

		TEST_METHOD(AcceptsAlignedPeBaseAndPowerOfTwoSectionAlignment)
		{
			for (const auto machine : { TargetMachine::X86, TargetMachine::X64 })
			{
				auto context = make_context(machine, OutputKind::Executable, "entry");
				context.options.image_base = machine == TargetMachine::X86 ? 0x410000ULL : 0x140010000ULL;
				context.modules[0].sections[0].alignment = 16;
				Assert::IsTrue(emit_image(context).has_value());
				Assert::AreEqual(std::size_t{0}, context.diagnostics.error_count());
			}
		}

		TEST_METHOD(DriverWritesPe32AndPe32PlusDllAndImportLibrary)
		{
			TempDirectory temporary;
			const auto definition = temporary.path / "sample.def";
			{
				std::ofstream file(definition);
				file << "LIBRARY sample\nEXPORTS\n entry\n";
			}

			for (const bool x64 : { false, true })
			{
				const auto object = temporary.path / (x64 ? "sample64.obj" : "sample32.obj");
				const auto output = temporary.path / (x64 ? "sample64.dll" : "sample32.dll");
				const auto import_library = temporary.path / (x64 ? "sample64.lib" : "sample32.lib");
				write_binary(object, make_coff_object(x64));
				const std::vector<std::string> arguments{
					object.string(), "/DLL", x64 ? "/MACHINE:X64" : "/MACHINE:X86", "/ENTRY:entry",
					"/DEF:" + definition.string(), "/OUT:" + output.string(), "/IMPLIB:" + import_library.string() };
				std::vector<std::string_view> views;
				for (const auto& argument : arguments) views.push_back(argument);
				Assert::AreEqual(0, Driver::run(views));

				const auto image = read_binary(output);
				Assert::IsTrue(image.size() > 0x100);
				Assert::AreEqual(x64 ? std::uint16_t{0x20B} : std::uint16_t{0x10B}, read_u16(image, optional_header_offset(image)));
				const auto checksum = io::compute_pe_checksum(image, 0xD8);
				Assert::IsTrue(checksum.has_value());
				Assert::AreEqual(*checksum, read_u32(image, 0xD8));

				DiagnosticEngine diagnostics;
				const auto archive_bytes = read_binary(import_library);
				const auto archive = parse::parse_coff_archive(archive_bytes, import_library.string(), diagnostics);
				Assert::IsTrue(archive.has_value());
				Assert::IsTrue(std::any_of(archive->members.begin(), archive->members.end(), [x64](const parse::CoffArchiveMember& member)
					{ return member.short_import && member.short_import->machine == (x64 ? 0x8664 : 0x014C); }));
			}
		}

		TEST_METHOD(AutomaticallyWritesCompanionImportLibrariesForDllsAndPeDrivers)
		{
			TempDirectory temporary;
			const auto definition = temporary.path / "sample.def";
			{
				std::ofstream file(definition);
				file << "LIBRARY sample\nEXPORTS\n entry\n";
			}

			for (const bool x64 : { false, true })
				for (const auto kind : { OutputKind::Dll, OutputKind::Driver })
				{
					const auto suffix = kind == OutputKind::Dll ? "dll" : "sys";
					const auto stem = std::string(kind == OutputKind::Dll ? "plugin" : "driver") + (x64 ? "64" : "32");
					const auto object = temporary.path / (stem + ".obj");
					const auto output = temporary.path / (stem + "." + suffix);
					const auto import_library = temporary.path / (stem + ".lib");
					write_binary(object, make_coff_object(x64));
					const std::vector<std::string> arguments{
						object.string(), kind == OutputKind::Dll ? "/DLL" : "/DRIVER",
						x64 ? "/MACHINE:X64" : "/MACHINE:X86", "/ENTRY:entry",
						"/DEF:" + definition.string(), "/OUT:" + output.string() };
					std::vector<std::string_view> views;
					for (const auto& argument : arguments) views.push_back(argument);
					Assert::AreEqual(0, Driver::run(views));
					Assert::IsTrue(std::filesystem::exists(output));
					Assert::IsTrue(std::filesystem::exists(import_library));

					DiagnosticEngine diagnostics;
					const auto archive_bytes = read_binary(import_library);
					const auto archive = parse::parse_coff_archive(archive_bytes, import_library.string(), diagnostics);
					Assert::IsTrue(archive.has_value());
					Assert::IsTrue(std::any_of(archive->members.begin(), archive->members.end(), [x64](const parse::CoffArchiveMember& member)
						{ return member.short_import && member.short_import->machine == (x64 ? 0x8664 : 0x014C) && member.short_import->import_name == "entry"; }));
				}
		}

		TEST_METHOD(DriverWritesPeImportLibraryWhenExplicitlyRequested)
		{
			TempDirectory temporary;
			const auto definition = temporary.path / "driver.def";
			{
				std::ofstream file(definition);
				file << "LIBRARY driver\nEXPORTS\n entry\n";
			}
			const auto object = temporary.path / "driver.obj";
			const auto output = temporary.path / "driver.sys";
			const auto import_library = temporary.path / "driver-imports.lib";
			write_binary(object, make_coff_object(true));
			const std::vector<std::string> arguments{
				object.string(), "/DRIVER", "/MACHINE:X64", "/ENTRY:entry", "/DEF:" + definition.string(),
				"/OUT:" + output.string(), "/IMPLIB:" + import_library.string() };
			std::vector<std::string_view> views;
			for (const auto& argument : arguments) views.push_back(argument);
			Assert::AreEqual(0, Driver::run(views));
			Assert::IsTrue(std::filesystem::exists(import_library));

			DiagnosticEngine diagnostics;
			const auto archive = parse::parse_coff_archive(read_binary(import_library), import_library.string(), diagnostics);
			Assert::IsTrue(archive.has_value());
			Assert::IsTrue(std::any_of(archive->members.begin(), archive->members.end(), [](const parse::CoffArchiveMember& member)
				{ return member.short_import && member.short_import->import_name == "entry" && member.short_import->machine == 0x8664; }));
		}

		TEST_METHOD(AutomaticallyWritesOmfImportLibraryForNeDll)
		{
			TempDirectory temporary;
			const auto object = temporary.path / "plugin.obj";
			const auto definition = temporary.path / "plugin.def";
			const auto output = temporary.path / "plugin.exe";
			const auto import_library = temporary.path / "plugin.lib";
			write_binary(object, make_omf_object(false, false, false));
			{
				std::ofstream file(definition);
				file << "LIBRARY plugin\nEXPORTS\n entry\n";
			}
			const std::vector<std::string> arguments{
				object.string(), "/MACHINE:NE16", "/DLL", "/DEF:" + definition.string(), "/OUT:" + output.string() };
			std::vector<std::string_view> views;
			for (const auto& argument : arguments) views.push_back(argument);
			Assert::AreEqual(0, Driver::run(views));
			Assert::IsTrue(std::filesystem::exists(import_library));

			DiagnosticEngine diagnostics;
			const auto library = parse::parse_omf_library(read_binary(import_library), import_library.string(), diagnostics);
			Assert::IsTrue(library.has_value());
			Assert::IsTrue(library->members.size() == 1);
			Assert::IsTrue(library->members[0].import_definitions[0].import_name == "entry");
		}

		TEST_METHOD(EmitsWdmDriverWithDiscardableInitAndNativeSubsystem)
		{
			for (const auto machine : { TargetMachine::X86, TargetMachine::X64 })
			{
				auto context = make_context(machine, OutputKind::Driver, "DriverEntry", ".INIT");
				context.options.entry_symbol.reset();
				context.options.driver_wdm = true;
				const auto image = emit_image(context);
				Assert::IsTrue(image.has_value());
				const auto optional = optional_header_offset(*image);
				Assert::AreEqual(std::uint16_t{1}, read_u16(*image, optional + 68));
				Assert::AreEqual(std::uint16_t{0x2000}, static_cast<std::uint16_t>(read_u16(*image, optional + 70) & 0x2000));
				const auto init = find_section(*image, ".INIT");
				Assert::IsTrue(init.has_value());
				Assert::AreEqual(std::uint32_t{0x02000000}, read_u32(*image, *init + 36) & 0x02000000);
				const auto checksum = io::compute_pe_checksum(*image, 0xD8);
				Assert::IsTrue(checksum.has_value());
				Assert::AreEqual(*checksum, read_u32(*image, 0xD8));
			}
		}

		TEST_METHOD(ReportsMissingDriverEntryWithJwl5004)
		{
			auto context = make_context(TargetMachine::X64, OutputKind::Driver, "NotDriverEntry");
			context.options.entry_symbol.reset();
			Assert::IsFalse(resolve_symbols(context).has_value());
			Assert::AreEqual(static_cast<std::uint32_t>(DiagCode::JWL5004),
				static_cast<std::uint32_t>(context.diagnostics.records().back().code));
		}
	};
}
