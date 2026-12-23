#include "pch.h"
#include <jwlink2/parse/DefFile.h>

#include <charconv>
#include <cctype>
#include <string_view>

namespace jwlink2::parse
{
	namespace
	{
		void report_syntax(DiagnosticEngine& diagnostics, std::string_view source)
		{
			diagnostics.report({Severity::Error, DiagCode::JWL1006, "invalid .def file syntax", std::string(source), std::nullopt, std::nullopt});
		}

		std::string_view trim(std::string_view value)
		{
			while (!value.empty() && std::isspace(static_cast<unsigned char>(value.front()))) value.remove_prefix(1);
			while (!value.empty() && std::isspace(static_cast<unsigned char>(value.back()))) value.remove_suffix(1);
			return value;
		}

		bool parse_ordinal(std::string_view text, std::uint16_t& ordinal)
		{
			if (text.empty()) return false;
			std::uint32_t value = 0;
			const auto result = std::from_chars(text.data(), text.data() + text.size(), value, 10);
			if (result.ec != std::errc{} || result.ptr != text.data() + text.size() || value == 0 || value > 65535) return false;
			ordinal = static_cast<std::uint16_t>(value);
			return true;
		}
	}

	std::optional<DefFile> parse_def_file(
		std::span<const std::byte> bytes,
		std::string_view source_name,
		DiagnosticEngine& diagnostics)
	{
		DefFile result;
		const auto* chars = reinterpret_cast<const char*>(bytes.data());
		std::string_view content(chars, bytes.size());
		bool saw_exports = false;
		while (!content.empty())
		{
			const auto newline = content.find_first_of("\r\n");
			auto line = trim(content.substr(0, newline));
			if (newline == std::string_view::npos) content = {};
			else
			{
				const char terminator = content[newline];
				content.remove_prefix(newline + 1);
				if (terminator == '\r' && !content.empty() && content.front() == '\n') content.remove_prefix(1);
			}
			if (line.empty() || line.front() == ';') continue;
			const auto comment = line.find(';');
			if (comment != std::string_view::npos) line = trim(line.substr(0, comment));
			if (line.empty()) continue;

			const auto space = line.find_first_of(" \t");
			const auto directive = saw_exports ? std::string_view{} : line.substr(0, space);
			auto args = saw_exports ? line : (space == std::string_view::npos ? std::string_view{} : trim(line.substr(space)));
			if (directive == "LIBRARY")
			{
				if (result.library_name || args.empty()) { report_syntax(diagnostics, source_name); return std::nullopt; }
				const auto option = args.find_first_of(" \t");
				result.library_name = std::string(args.substr(0, option));
				continue;
			}
			if (directive == "EXPORTS")
			{
				if (saw_exports) { report_syntax(diagnostics, source_name); return std::nullopt; }
				saw_exports = true;
				continue;
			}
			if (!saw_exports) { report_syntax(diagnostics, source_name); return std::nullopt; }

			DefExport export_record;
			const auto name_end = args.find_first_of(" \t");
			auto export_token = args.substr(0, name_end);
			if (export_token.empty()) { report_syntax(diagnostics, source_name); return std::nullopt; }
			auto rest = name_end == std::string_view::npos ? std::string_view{} : trim(args.substr(name_end));
			const auto alias = export_token.find('=');
			if (alias == std::string_view::npos)
			{
				export_record.name = std::string(export_token);
			}
			else
			{
				export_record.name = std::string(export_token.substr(0, alias));
				const auto internal = export_token.substr(alias + 1);
				if (export_record.name.empty() || internal.empty()) { report_syntax(diagnostics, source_name); return std::nullopt; }
				export_record.internal_name = std::string(internal);
			}
			while (!rest.empty())
			{
				const auto end = rest.find_first_of(" \t");
				const auto token = rest.substr(0, end);
				if (token.starts_with('@'))
				{
					std::uint16_t ordinal = 0;
					if (export_record.ordinal || !parse_ordinal(token.substr(1), ordinal)) { report_syntax(diagnostics, source_name); return std::nullopt; }
					export_record.ordinal = ordinal;
				}
				else if (token == "NONAME") export_record.noname = true;
				else if (token == "PRIVATE") export_record.is_private = true;
				else if (token != "DATA" && token != "CONSTANT") { report_syntax(diagnostics, source_name); return std::nullopt; }
				if (end == std::string_view::npos) break;
				rest = trim(rest.substr(end));
			}
			result.exports.push_back(std::move(export_record));
		}
		return result;
	}
}
