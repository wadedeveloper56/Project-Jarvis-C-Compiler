#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <iosfwd>
#include <optional>
#include <span>
#include <string>
#include <string_view>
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

	enum class FileFormat : std::uint8_t
	{
		Unknown,
		Pe,
		CoffObject,
		CoffArchive,
		Omf
	};

	enum class DetectionStatus : std::uint8_t
	{
		Detected,
		Unknown,
		Malformed
	};

	struct FormatDetection
	{
		DetectionStatus status{ DetectionStatus::Unknown };
		FileFormat format{ FileFormat::Unknown };
		std::optional<std::uint16_t> machine;
		std::uint64_t headerOffset{};
		std::string diagnostic;
	};

	[[nodiscard]] FormatDetection DetectFormat(std::span<const std::byte> bytes);
	[[nodiscard]] std::string_view FormatName(FileFormat format) noexcept;
}
