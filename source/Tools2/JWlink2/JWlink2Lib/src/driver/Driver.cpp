#include <jwlink2/driver/Driver.h>

#include <jwlink2/driver/Options.h>
#include <jwlink2/diag/Diagnostic.h>
#include <jwlink2/emit/FlatEmitter.h>
#include <jwlink2/parse/CoffArchive.h>
#include <jwlink2/parse/CoffObject.h>
#include <jwlink2/parse/DefFile.h>
#include <jwlink2/parse/OmfLibrary.h>
#include <jwlink2/parse/OmfObject.h>
#include <jwlink2/resolve/SymbolResolver.h>

#include <filesystem>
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
						for (const auto& member : library->members) archive.members.push_back({member.module_name, 0, parse::CoffArchiveMemberKind::Object, member.object_bytes, std::nullopt});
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
		if (context.options.import_library_path)
		{
			report(context, DiagCode::JWL5005, "import library generation is not supported by the flat binary emitter", *context.options.import_library_path);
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
			context.options.machine == TargetMachine::X64 ? BinaryFormat::Flat64 :
			(context.options.machine == TargetMachine::I86 ? BinaryFormat::Flat16 : BinaryFormat::Flat32));
		auto output = emit::emit_flat_binary(context, *resolution, format);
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
		if (sink) for (const auto& diagnostic : context.diagnostics.records()) sink(format_diagnostic(diagnostic));
		return 0;
	}
}
