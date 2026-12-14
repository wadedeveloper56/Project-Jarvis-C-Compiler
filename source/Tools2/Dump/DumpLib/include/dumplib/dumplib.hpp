#pragma once

#include <cstddef>
#include <filesystem>
#include <iosfwd>
#include <span>
#include <string>
#include <vector>

namespace dumplib
{
	struct FileLoadResult
	{
		std::vector<std::byte> bytes;
		std::string diagnostic;

		[[nodiscard]] explicit operator bool() const noexcept
		{
			return diagnostic.empty();
		}
	};

	[[nodiscard]] FileLoadResult LoadFile(const std::filesystem::path& path);

	void HexDump(std::span<const std::byte> bytes, std::size_t baseOffset, std::ostream& output);

	class Driver
	{
	public:
		static int run(int argc, char* argv[], std::ostream& output, std::ostream& error);
	};
}
