#include "pch.h"
#include <jwlink2/driver/Driver.h>

#include <jwlink2/driver/Options.h>
#include <jwlink2/diag/Diagnostic.h>
#include <jwlink2/emit/FlatEmitter.h>
#include <jwlink2/emit/MzEmitter.h>
#include <jwlink2/emit/NeEmitter.h>
#include <jwlink2/emit/PeEmitter.h>
#include <jwlink2/emit/CoffImportLibrary.h>
#include <jwlink2/emit/ImportLibraries.h>
#include <jwlink2/parse/CoffArchive.h>
#include <jwlink2/parse/CoffObject.h>
#include <jwlink2/parse/DefFile.h>
#include <jwlink2/parse/OmfLibrary.h>
#include <jwlink2/parse/OmfObject.h>
#include <jwlink2/resolve/SymbolResolver.h>

#include <filesystem>
#include <algorithm>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

namespace jwlink2
{
	namespace
	{
		std::optional<std::vector<std::byte>> read_file(const std::filesystem::path& path)
		{
			std::ifstream input(path, std::ios::binary);
			if (!input) return std::nullopt;
			std::vector<char> chars((std::istreambuf_iterator<char>(input)), std::istreambuf_iterator<char>());
			std::vector<std::byte> bytes(chars.size());
			for (std::size_t i = 0; i < chars.size(); ++i) bytes[i] = static_cast<std::byte>(static_cast<unsigned char>(chars[i]));
			return bytes;
		}

		std::string uppercase_extension(const std::filesystem::path& path)
		{
			auto extension = path.extension().string();
			for (auto& ch : extension) if (ch >= 'a' && ch <= 'z') ch = static_cast<char>(ch - 'a' + 'A');
			return extension;
		}

		void report(LinkerContext& context, DiagCode code, std::string message, const std::filesystem::path& path)
		{
			context.diagnostics.report({Severity::Error, code, std::move(message), path.string(), std::nullopt, std::nullopt});
		}
	}

	int Driver::run(std::span<const std::string_view> arguments, DiagnosticSink sink)
	{
		LinkerContext context;
		if (!parse_options(arguments, context.options, context.diagnostics))
		{
			if (sink) for (const auto& diagnostic : context.diagnostics.records()) sink(format_diagnostic(diagnostic));
			return 1;
		}
		for (const auto code : context.options.suppressed_warnings) context.diagnostics.suppress_warning(code);

		std::vector<parse::CoffArchive> archives;
		std::optional<parse::DefFile> definition;
		if (context.options.definition_file)
		{
			auto bytes = read_file(*context.options.definition_file);
			if (!bytes) report(context, DiagCode::JWL1004, "cannot open definition file", *context.options.definition_file);
			else definition = parse::parse_def_file(*bytes, context.options.definition_file->string(), context.diagnostics);
		}
		for (const auto& path : context.options.input_paths)
		{
			if (context.options.definition_file && path == *context.options.definition_file) continue;
			auto bytes = read_file(path);
			if (!bytes) { report(context, DiagCode::JWL1004, "cannot open input file", path); continue; }
			const auto extension = uppercase_extension(path);
			if (extension == ".DEF")
			{
				definition = parse::parse_def_file(*bytes, path.string(), context.diagnostics);
				continue;
			}
			if (extension == ".LIB")
			{
				if (bytes->size() >= 8 && (*bytes)[0] == std::byte{'!'} && (*bytes)[1] == std::byte{'<'})
				{
					auto archive = parse::parse_coff_archive(*bytes, path.string(), context.diagnostics);
					if (archive) archives.push_back(std::move(*archive));
				}
				else
				{
					auto library = parse::parse_omf_library(*bytes, path.string(), context.diagnostics);
					if (library)
					{
						parse::CoffArchive archive;
						archive.library_name = path.string();
						for (const auto& member : library->members)
						{
							parse::CoffArchiveMember archive_member{member.module_name, 0, parse::CoffArchiveMemberKind::Object, member.object_bytes, std::nullopt};
							for (const auto& import_definition : member.import_definitions)
								if (!import_definition.import_name.empty()) archive_member.omf_imports.push_back(import_definition.import_name);
							archive.members.push_back(std::move(archive_member));
						}
						archives.push_back(std::move(archive));
					}
				}
			}
			else
			{
				std::optional<InputModule> module;
				if (extension == ".OBJ")
				{
					if (bytes->size() >= 2 && (*bytes)[0] == std::byte{0x80}) module = parse::parse_omf_object(*bytes, path.string(), context.diagnostics);
					else module = parse::parse_coff_object(*bytes, path.string(), context.diagnostics);
				}
				else report(context, DiagCode::JWL2001, "unrecognized input file type", path);
				if (module) context.modules.push_back(std::move(*module));
			}
		}
		if (context.diagnostics.has_errors())
		{
			if (sink) for (const auto& diagnostic : context.diagnostics.records()) sink(format_diagnostic(diagnostic));
			return 1;
		}
		const auto resolution = resolve_symbols(context, archives, definition);
		if (!resolution)
		{
			if (sink) for (const auto& diagnostic : context.diagnostics.records()) sink(format_diagnostic(diagnostic));
			return 1;
		}
		const BinaryFormat format = context.options.format.value_or(
			context.options.machine == TargetMachine::X64 ? BinaryFormat::Pe32Plus :
			(context.options.machine == TargetMachine::X86 ? BinaryFormat::Pe32 : BinaryFormat::Flat16));
		auto output = format == BinaryFormat::DosMz
			? emit::emit_mz_binary(context, *resolution)
			: (format == BinaryFormat::Ne
				? emit::emit_ne_binary(context, *resolution, definition)
				: ((format == BinaryFormat::Pe32 || format == BinaryFormat::Pe32Plus)
					? emit::emit_pe_binary(context, *resolution, definition)
					: emit::emit_flat_binary(context, *resolution, format)));
		if (!output)
		{
			if (sink) for (const auto& diagnostic : context.diagnostics.records()) sink(format_diagnostic(diagnostic));
			return 1;
		}
		if (context.options.output_path.empty())
		{
			report(context, DiagCode::JWL1002, "missing /OUT: output path", std::filesystem::path{});
			if (sink) for (const auto& diagnostic : context.diagnostics.records()) sink(format_diagnostic(diagnostic));
			return 1;
		}
		std::ofstream file(context.options.output_path, std::ios::binary | std::ios::trunc);
		if (!file)
		{
			report(context, DiagCode::JWL1005, "cannot write output file", context.options.output_path);
			if (sink) for (const auto& diagnostic : context.diagnostics.records()) sink(format_diagnostic(diagnostic));
			return 1;
		}
		file.write(reinterpret_cast<const char*>(output->data()), static_cast<std::streamsize>(output->size()));
		if (!file)
		{
			report(context, DiagCode::JWL1005, "cannot write output file", context.options.output_path);
			if (sink) for (const auto& diagnostic : context.diagnostics.records()) sink(format_diagnostic(diagnostic));
			return 1;
		}
		std::optional<std::filesystem::path> import_library_path = context.options.import_library_path;
		const bool has_ne_driver_exports = format == BinaryFormat::Ne && context.options.output_kind == OutputKind::Driver;
		if (!import_library_path &&
			((definition && !definition->exports.empty()) || has_ne_driver_exports) &&
			(context.options.output_kind == OutputKind::Dll || context.options.output_kind == OutputKind::Driver))
		{
			import_library_path = context.options.output_path;
			import_library_path->replace_extension(".lib");
		}
		if (import_library_path)
		{
			const bool has_definition_exports = definition && !definition->exports.empty();
			if (!has_definition_exports && !has_ne_driver_exports)
			{
				report(context, DiagCode::JWL5005, "import library generation requires a non-empty .def EXPORTS list", *import_library_path);
				if (sink) for (const auto& diagnostic : context.diagnostics.records()) sink(format_diagnostic(diagnostic));
				return 1;
			}
			std::optional<std::vector<std::byte>> library;
			if (format == BinaryFormat::Ne)
			{
				std::vector<emit::OmfImport> imports;
				const auto module_name = context.options.output_path.stem().string();
				if (has_definition_exports)
					for (const auto& exported : definition->exports) imports.push_back({exported.name, module_name});
				else
				{
					imports.push_back({"DriverProc", module_name});
					imports.push_back({"WEP", module_name});
				}
				library = emit::generate_omf_import_library(imports);
			}
			else if ((format == BinaryFormat::Pe32 || format == BinaryFormat::Pe32Plus) &&
				(context.options.output_kind == OutputKind::Dll || context.options.output_kind == OutputKind::Driver))
			{
				std::vector<emit::CoffImport> imports;
				const auto machine = format == BinaryFormat::Pe32 ? 0x014C : 0x8664;
				const auto module_name = context.options.output_path.filename().string();
				std::uint32_t next_ordinal = 1;
				for (const auto& exported : definition->exports)
				{
					const auto ordinal = exported.ordinal.value_or(static_cast<std::uint16_t>(next_ordinal));
					imports.push_back({exported.name, module_name, static_cast<std::uint16_t>(machine), 0,
						ordinal, parse::CoffImportType::Code,
						exported.noname ? parse::CoffImportNameType::Ordinal : parse::CoffImportNameType::Name, std::nullopt});
					next_ordinal = std::max(next_ordinal, static_cast<std::uint32_t>(ordinal) + 1);
				}
				library = emit::generate_coff_import_library(imports);
			}
			if (!library)
			{
				report(context, DiagCode::JWL5005, "failed to generate import library for the selected output format", *import_library_path);
				if (sink) for (const auto& diagnostic : context.diagnostics.records()) sink(format_diagnostic(diagnostic));
				return 1;
			}
			std::ofstream library_file(*import_library_path, std::ios::binary | std::ios::trunc);
			library_file.write(reinterpret_cast<const char*>(library->data()), static_cast<std::streamsize>(library->size()));
			if (!library_file)
			{
				report(context, DiagCode::JWL1005, "cannot write import library", *import_library_path);
				if (sink) for (const auto& diagnostic : context.diagnostics.records()) sink(format_diagnostic(diagnostic));
				return 1;
			}
		}
		if (sink) for (const auto& diagnostic : context.diagnostics.records()) sink(format_diagnostic(diagnostic));
		return 0;
	}
}
