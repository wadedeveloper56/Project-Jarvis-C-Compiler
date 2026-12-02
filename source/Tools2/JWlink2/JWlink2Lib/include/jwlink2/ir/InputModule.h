#pragma once

#include <jwlink2/ir/Section.h>
#include <jwlink2/ir/Symbol.h>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace jwlink2
{
	enum class TargetMachine : std::uint16_t
	{
		I86,
		X86,
		X64,
	};

	struct InputModule
	{
		std::filesystem::path source_path;
		std::string module_name;
		TargetMachine machine = TargetMachine::I86;
		std::vector<Section> sections;
		std::vector<Symbol> symbols;
		std::vector<OmfFixupRecord> omf_fixup_records;
		bool from_archive = false;
		std::string archive_member_name;
	};

	struct ArchiveMember
	{
		std::string name;
		std::vector<std::byte> bytes;
	};

	struct Archive
	{
		std::filesystem::path source_path;
		std::string library_name;
		std::vector<ArchiveMember> members;
	};
}
