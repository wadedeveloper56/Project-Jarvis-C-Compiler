#pragma once

#include <cstddef>
#include <vector>

namespace jwlink2::tests
{
	[[nodiscard]] std::vector<std::byte> make_coff_object(
		bool x64 = false,
		bool include_relocation = false,
		bool unsupported_relocation = false,
		bool long_names = false);
	[[nodiscard]] std::vector<std::byte> make_coff_archive_short_import();
	[[nodiscard]] std::vector<std::byte> make_coff_archive_long_name();
	[[nodiscard]] std::vector<std::byte> make_omf_object(
		bool invalid_checksum = false,
		bool use_lidata = false,
		bool include_external = true);
	[[nodiscard]] std::vector<std::byte> make_omf_library(bool invalid_dictionary_offset = false);
}
