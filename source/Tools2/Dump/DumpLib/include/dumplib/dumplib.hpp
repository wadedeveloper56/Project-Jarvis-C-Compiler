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

	enum class ParseStatus : std::uint8_t
	{
		Success,
		Unsupported,
		Malformed
	};

	struct ParseResult
	{
		ParseStatus status{ ParseStatus::Success };
		FileFormat format{ FileFormat::Unknown };
		std::string diagnostic;
	};

	struct DosHeader
	{
		std::uint16_t magic{};
		std::uint16_t bytesInLastPage{};
		std::uint16_t pagesInFile{};
		std::uint16_t relocationCount{};
		std::uint16_t headerParagraphs{};
		std::uint16_t minimumExtraParagraphs{};
		std::uint16_t maximumExtraParagraphs{};
		std::uint16_t initialSs{};
		std::uint16_t initialSp{};
		std::uint16_t checksum{};
		std::uint16_t initialIp{};
		std::uint16_t initialCs{};
		std::uint16_t relocationTableOffset{};
		std::uint16_t overlayNumber{};
		std::uint32_t peHeaderOffset{};
	};

	struct CoffFileHeader
	{
		std::uint16_t machine{};
		std::uint16_t sectionCount{};
		std::uint32_t symbolTableOffset{};
		std::uint32_t symbolCount{};
		std::uint16_t optionalHeaderSize{};
		std::uint16_t characteristics{};
	};

	struct CoffSectionHeader
	{
		std::string name;
		std::uint32_t virtualSize{};
		std::uint32_t virtualAddress{};
		std::uint32_t rawDataSize{};
		std::uint32_t rawDataOffset{};
		std::uint32_t relocationOffset{};
		std::uint32_t lineNumberOffset{};
		std::uint16_t relocationCount{};
		std::uint16_t lineNumberCount{};
		std::uint32_t characteristics{};
	};

	struct CoffSymbol
	{
		std::string name;
		std::uint32_t value{};
		std::int16_t sectionNumber{};
		std::uint16_t type{};
		std::uint8_t storageClass{};
		std::uint8_t auxiliaryRecordCount{};
	};

	struct DataDirectory
	{
		std::uint32_t virtualAddress{};
		std::uint32_t size{};
	};

	struct CoffObject
	{
		CoffFileHeader header;
		std::vector<CoffSectionHeader> sections;
		std::vector<CoffSymbol> symbols;
	};

	enum class OptionalHeaderKind : std::uint8_t
	{
		None,
		Pe32,
		Pe32Plus
	};

	struct PeImage
	{
		DosHeader dosHeader;
		std::uint32_t peHeaderOffset{};
		CoffFileHeader coffHeader;
		OptionalHeaderKind optionalHeaderKind{ OptionalHeaderKind::None };
		std::uint64_t imageBase{};
		std::uint32_t sizeOfHeaders{};
		std::vector<DataDirectory> dataDirectories;
		std::vector<CoffSectionHeader> sections;
		std::vector<CoffSymbol> symbols;
		std::uint64_t overlayOffset{};
		std::uint64_t overlaySize{};
	};

	[[nodiscard]] ParseResult ParseCoffPe(std::span<const std::byte> bytes, std::ostream& output);
	[[nodiscard]] ParseResult ParseCoffArchive(std::span<const std::byte> bytes, std::ostream& output);
	[[nodiscard]] ParseResult ParseOmf(std::span<const std::byte> bytes, std::ostream& output);
}
