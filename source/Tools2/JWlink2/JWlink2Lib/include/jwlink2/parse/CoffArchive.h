#pragma once

#include <jwlink2/diag/DiagnosticEngine.h>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace jwlink2::parse
{
	enum class CoffArchiveMemberKind : std::uint8_t
	{
		LinkerMember,
		LongNameTable,
		Object,
		ShortImport,
	};

	enum class CoffImportType : std::uint8_t
	{
		Code,
		Data,
		Const,
		Reserved,
	};

	enum class CoffImportNameType : std::uint8_t
	{
		Ordinal,
		Name,
		NoPrefix,
		Undecorate,
		ExportAs,
		Reserved5,
		Reserved6,
		Reserved7,
	};

	struct CoffShortImport
	{
		std::uint16_t machine = 0;
		std::uint32_t timestamp = 0;
		std::uint16_t ordinal_or_hint = 0;
		CoffImportType import_type = CoffImportType::Code;
		CoffImportNameType name_type = CoffImportNameType::Ordinal;
		std::string import_name;
		std::string dll_name;
		std::optional<std::string> export_as_name;
	};

	struct CoffArchiveMember
	{
		std::string name;
		std::uint64_t header_offset = 0;
		CoffArchiveMemberKind kind = CoffArchiveMemberKind::Object;
		std::vector<std::byte> bytes;
		std::optional<CoffShortImport> short_import;
		std::vector<std::string> omf_imports;
	};

	struct CoffArchiveSymbol
	{
		std::string name;
		std::uint64_t member_header_offset = 0;
	};

	struct CoffArchive
	{
		std::string library_name;
		std::vector<CoffArchiveMember> members;
		std::vector<CoffArchiveSymbol> symbols;
	};

	[[nodiscard]] std::optional<CoffArchive> parse_coff_archive(
		std::span<const std::byte> bytes,
		std::string_view library_name,
		DiagnosticEngine& diagnostics);
}
