#include "pch.h"

#include <dumplib/dumplib.hpp>

#include <algorithm>
#include <bit>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <ostream>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

namespace dumplib
{
	namespace
	{
		constexpr std::uint64_t dosHeaderSize = 64;
		constexpr std::uint64_t coffHeaderSize = 20;
		constexpr std::uint64_t sectionHeaderSize = 40;
		constexpr std::uint64_t coffSymbolSize = 18;
		constexpr std::uint32_t maxEntriesToReport = 4096;
		constexpr std::uint32_t maxImportLibraries = 64;
		constexpr std::uint32_t maxImportsPerLibrary = 64;

		bool HasRange(std::span<const std::byte> bytes, std::uint64_t offset, std::uint64_t length) noexcept
		{
			const std::uint64_t size = static_cast<std::uint64_t>(bytes.size());
			return offset <= size && length <= size - offset;
		}

		std::uint8_t ReadU8(std::span<const std::byte> bytes, std::uint64_t offset) noexcept
		{
			return std::to_integer<std::uint8_t>(bytes[static_cast<std::size_t>(offset)]);
		}

		std::uint16_t ReadU16(std::span<const std::byte> bytes, std::uint64_t offset) noexcept
		{
			return static_cast<std::uint16_t>(ReadU8(bytes, offset) |
				(static_cast<std::uint16_t>(ReadU8(bytes, offset + 1)) << 8));
		}

		std::uint32_t ReadU32(std::span<const std::byte> bytes, std::uint64_t offset) noexcept
		{
			return static_cast<std::uint32_t>(ReadU8(bytes, offset)) |
				(static_cast<std::uint32_t>(ReadU8(bytes, offset + 1)) << 8) |
				(static_cast<std::uint32_t>(ReadU8(bytes, offset + 2)) << 16) |
				(static_cast<std::uint32_t>(ReadU8(bytes, offset + 3)) << 24);
		}

		std::uint64_t ReadU64(std::span<const std::byte> bytes, std::uint64_t offset) noexcept
		{
			return static_cast<std::uint64_t>(ReadU32(bytes, offset)) |
				(static_cast<std::uint64_t>(ReadU32(bytes, offset + 4)) << 32);
		}

		std::string ReadFixedString(std::span<const std::byte> bytes, std::uint64_t offset, std::size_t length)
		{
			std::string value;
			for (std::size_t index = 0; index < length; ++index)
			{
				const std::uint8_t character = ReadU8(bytes, offset + index);
				if (character == 0)
				{
					break;
				}
				value.push_back(static_cast<char>(character));
			}
			return value;
		}

		ParseResult Failure(FileFormat format, ParseStatus status, std::string diagnostic)
		{
			return { status, format, std::move(diagnostic) };
		}

		bool ParseDosHeader(std::span<const std::byte> bytes, DosHeader& dos, std::string& diagnostic)
		{
			if (!HasRange(bytes, 0, dosHeaderSize))
			{
				diagnostic = "Truncated DOS header.";
				return false;
			}
			dos.magic = ReadU16(bytes, 0);
			dos.bytesInLastPage = ReadU16(bytes, 2);
			dos.pagesInFile = ReadU16(bytes, 4);
			dos.relocationCount = ReadU16(bytes, 6);
			dos.headerParagraphs = ReadU16(bytes, 8);
			dos.minimumExtraParagraphs = ReadU16(bytes, 10);
			dos.maximumExtraParagraphs = ReadU16(bytes, 12);
			dos.initialSs = ReadU16(bytes, 14);
			dos.initialSp = ReadU16(bytes, 16);
			dos.checksum = ReadU16(bytes, 18);
			dos.initialIp = ReadU16(bytes, 20);
			dos.initialCs = ReadU16(bytes, 22);
			dos.relocationTableOffset = ReadU16(bytes, 24);
			dos.overlayNumber = ReadU16(bytes, 26);
			dos.peHeaderOffset = ReadU32(bytes, 60);
			if (dos.magic != 0x5A4D)
			{
				diagnostic = "Invalid DOS MZ signature.";
				return false;
			}
			return true;
		}

		bool ParseCoffHeader(std::span<const std::byte> bytes, std::uint64_t offset,
			CoffFileHeader& header, std::string& diagnostic)
		{
			if (!HasRange(bytes, offset, coffHeaderSize))
			{
				diagnostic = "Truncated COFF file header.";
				return false;
			}
			header.machine = ReadU16(bytes, offset);
			header.sectionCount = ReadU16(bytes, offset + 2);
			header.symbolTableOffset = ReadU32(bytes, offset + 8);
			header.symbolCount = ReadU32(bytes, offset + 12);
			header.optionalHeaderSize = ReadU16(bytes, offset + 16);
			header.characteristics = ReadU16(bytes, offset + 18);
			return true;
		}

		bool ParseSections(std::span<const std::byte> bytes, std::uint64_t sectionOffset,
			const CoffFileHeader& header, std::vector<CoffSectionHeader>& sections, std::string& diagnostic)
		{
			const std::uint64_t tableLength = static_cast<std::uint64_t>(header.sectionCount) * sectionHeaderSize;
			if (!HasRange(bytes, sectionOffset, tableLength))
			{
				diagnostic = "COFF section table extends beyond the input.";
				return false;
			}
			sections.reserve(header.sectionCount);
			for (std::uint16_t index = 0; index < header.sectionCount; ++index)
			{
				const std::uint64_t offset = sectionOffset + static_cast<std::uint64_t>(index) * sectionHeaderSize;
				CoffSectionHeader section;
				section.name = ReadFixedString(bytes, offset, 8);
				section.virtualSize = ReadU32(bytes, offset + 8);
				section.virtualAddress = ReadU32(bytes, offset + 12);
				section.rawDataSize = ReadU32(bytes, offset + 16);
				section.rawDataOffset = ReadU32(bytes, offset + 20);
				section.relocationOffset = ReadU32(bytes, offset + 24);
				section.lineNumberOffset = ReadU32(bytes, offset + 28);
				section.relocationCount = ReadU16(bytes, offset + 32);
				section.lineNumberCount = ReadU16(bytes, offset + 34);
				section.characteristics = ReadU32(bytes, offset + 36);
				if (section.rawDataSize != 0 && !HasRange(bytes, section.rawDataOffset, section.rawDataSize))
				{
					diagnostic = "Section raw data extends beyond the input.";
					return false;
				}
				if (section.relocationCount != 0 && !HasRange(bytes, section.relocationOffset,
					static_cast<std::uint64_t>(section.relocationCount) * 10))
				{
					diagnostic = "Section relocation table extends beyond the input.";
					return false;
				}
				if (section.lineNumberCount != 0 && !HasRange(bytes, section.lineNumberOffset,
					static_cast<std::uint64_t>(section.lineNumberCount) * 6))
				{
					diagnostic = "Section line-number table extends beyond the input.";
					return false;
				}
				sections.push_back(std::move(section));
			}
			return true;
		}

		struct CoffStringTable
		{
			std::uint64_t offset{};
			std::uint32_t size{};
		};

		bool LoadStringTable(std::span<const std::byte> bytes, const CoffFileHeader& header,
			std::uint64_t headerEnd, CoffStringTable& table, std::string& diagnostic)
		{
			if (header.symbolCount == 0)
			{
				return true;
			}
			if (header.symbolTableOffset < headerEnd)
			{
				diagnostic = "COFF symbol table overlaps its headers.";
				return false;
			}
			const std::uint64_t symbolBytes = static_cast<std::uint64_t>(header.symbolCount) * coffSymbolSize;
			if (!HasRange(bytes, header.symbolTableOffset, symbolBytes))
			{
				diagnostic = "COFF symbol table extends beyond the input.";
				return false;
			}
			table.offset = static_cast<std::uint64_t>(header.symbolTableOffset) + symbolBytes;
			if (!HasRange(bytes, table.offset, 4))
			{
				diagnostic = "COFF string table length is missing or truncated.";
				return false;
			}
			table.size = ReadU32(bytes, table.offset);
			if (table.size < 4 || !HasRange(bytes, table.offset, table.size))
			{
				diagnostic = "COFF string table has an invalid length.";
				return false;
			}
			return true;
		}

		bool ReadStringTableName(std::span<const std::byte> bytes, const CoffStringTable& table,
			std::uint32_t stringOffset, std::string& name, std::string& diagnostic)
		{
			if (stringOffset < 4 || stringOffset >= table.size)
			{
				diagnostic = "COFF string-table offset is out of range.";
				return false;
			}
			const std::uint64_t start = table.offset + stringOffset;
			const std::uint64_t available = std::min<std::uint64_t>(table.size - stringOffset, 4096);
			for (std::uint64_t index = 0; index < available; ++index)
			{
				const auto character = ReadU8(bytes, start + index);
				if (character == 0)
				{
					return true;
				}
				name.push_back(static_cast<char>(character));
			}
			diagnostic = "COFF string-table name is not null terminated within the supported limit.";
			return false;
		}

		bool ParseSymbols(std::span<const std::byte> bytes, const CoffFileHeader& header,
			std::uint64_t headerEnd, std::vector<CoffSectionHeader>& sections,
			std::vector<CoffSymbol>& symbols, bool& truncated, std::string& diagnostic)
		{
			truncated = false;
			if (header.symbolCount == 0)
			{
				return true;
			}
			CoffStringTable table;
			if (!LoadStringTable(bytes, header, headerEnd, table, diagnostic))
			{
				return false;
			}

			std::uint32_t recordIndex = 0;
			while (recordIndex < header.symbolCount && symbols.size() < maxEntriesToReport)
			{
				const std::uint64_t offset = static_cast<std::uint64_t>(header.symbolTableOffset) +
					static_cast<std::uint64_t>(recordIndex) * coffSymbolSize;
				CoffSymbol symbol;
				if (ReadU32(bytes, offset) == 0)
				{
					if (!ReadStringTableName(bytes, table, ReadU32(bytes, offset + 4), symbol.name, diagnostic))
					{
						return false;
					}
				}
				else
				{
					symbol.name = ReadFixedString(bytes, offset, 8);
				}
				symbol.value = ReadU32(bytes, offset + 8);
				symbol.sectionNumber = std::bit_cast<std::int16_t>(ReadU16(bytes, offset + 12));
				symbol.type = ReadU16(bytes, offset + 14);
				symbol.storageClass = ReadU8(bytes, offset + 16);
				symbol.auxiliaryRecordCount = ReadU8(bytes, offset + 17);
				if (symbol.auxiliaryRecordCount > header.symbolCount - recordIndex - 1)
				{
					diagnostic = "COFF auxiliary symbol count exceeds the symbol table.";
					return false;
				}
				symbols.push_back(std::move(symbol));
				recordIndex += 1 + symbols.back().auxiliaryRecordCount;
			}
			truncated = recordIndex < header.symbolCount;

			for (CoffSectionHeader& section : sections)
			{
				if (section.name.size() < 2 || section.name[0] != '/')
				{
					continue;
				}
				std::uint32_t stringOffset = 0;
				const char* first = section.name.data() + 1;
				const char* last = section.name.data() + section.name.size();
				const auto conversion = std::from_chars(first, last, stringOffset);
				if (conversion.ec == std::errc{} && conversion.ptr == last)
				{
					std::string name;
					if (!ReadStringTableName(bytes, table, stringOffset, name, diagnostic))
					{
						return false;
					}
					section.name = std::move(name);
				}
			}
			return true;
		}

		bool ParseOptionalHeader(std::span<const std::byte> bytes, std::uint64_t offset,
			const CoffFileHeader& coff, PeImage& image, std::string& diagnostic)
		{
			const std::uint64_t size = coff.optionalHeaderSize;
			if (size < 2 || !HasRange(bytes, offset, size))
			{
				diagnostic = "Truncated PE optional header.";
				return false;
			}
			const std::uint16_t magic = ReadU16(bytes, offset);
			std::uint64_t directoryCountOffset = 0;
			std::uint64_t directoriesOffset = 0;
			if (magic == 0x010B)
			{
				image.optionalHeaderKind = OptionalHeaderKind::Pe32;
				if (size < 96)
				{
					diagnostic = "PE32 optional header is too small.";
					return false;
				}
				image.imageBase = ReadU32(bytes, offset + 28);
				directoryCountOffset = 92;
				directoriesOffset = 96;
			}
			else if (magic == 0x020B)
			{
				image.optionalHeaderKind = OptionalHeaderKind::Pe32Plus;
				if (size < 112)
				{
					diagnostic = "PE32+ optional header is too small.";
					return false;
				}
				image.imageBase = ReadU64(bytes, offset + 24);
				directoryCountOffset = 108;
				directoriesOffset = 112;
			}
			else
			{
				diagnostic = "Unsupported PE optional-header magic.";
				return false;
			}

			image.sizeOfHeaders = ReadU32(bytes, offset + 60);
			const std::uint32_t count = ReadU32(bytes, offset + directoryCountOffset);
			if (count > (size - directoriesOffset) / 8)
			{
				diagnostic = "PE data-directory table exceeds the optional header.";
				return false;
			}
			image.dataDirectories.reserve(count);
			for (std::uint32_t index = 0; index < count; ++index)
			{
				const std::uint64_t entry = offset + directoriesOffset + static_cast<std::uint64_t>(index) * 8;
				image.dataDirectories.push_back({ ReadU32(bytes, entry), ReadU32(bytes, entry + 4) });
			}
			return true;
		}

		bool RvaToOffset(std::span<const std::byte> bytes, const PeImage& image, std::uint32_t rva,
			std::uint64_t length, std::uint64_t& offset, std::uint64_t& available) noexcept
		{
			if (rva < image.sizeOfHeaders)
			{
				available = static_cast<std::uint64_t>(image.sizeOfHeaders) - rva;
				if (length <= available && HasRange(bytes, rva, length))
				{
					offset = rva;
					return true;
				}
				return false;
			}
			for (const CoffSectionHeader& section : image.sections)
			{
				if (rva < section.virtualAddress)
				{
					continue;
				}
				const std::uint64_t delta = static_cast<std::uint64_t>(rva) - section.virtualAddress;
				if (delta >= section.rawDataSize)
				{
					continue;
				}
				available = static_cast<std::uint64_t>(section.rawDataSize) - delta;
				offset = static_cast<std::uint64_t>(section.rawDataOffset) + delta;
				return length <= available && HasRange(bytes, offset, length);
			}
			return false;
		}

		bool ReadRvaString(std::span<const std::byte> bytes, const PeImage& image, std::uint32_t rva,
			std::string& value, std::string& diagnostic)
		{
			std::uint64_t offset = 0;
			std::uint64_t available = 0;
			if (!RvaToOffset(bytes, image, rva, 1, offset, available))
			{
				diagnostic = "PE string RVA cannot be mapped to file data.";
				return false;
			}
			const std::uint64_t limit = std::min<std::uint64_t>(available, 4096);
			for (std::uint64_t index = 0; index < limit; ++index)
			{
				const auto character = ReadU8(bytes, offset + index);
				if (character == 0)
				{
					return true;
				}
				value.push_back(static_cast<char>(character));
			}
			diagnostic = "PE string is not null terminated within its mapped data.";
			return false;
		}

		bool ParseExports(std::span<const std::byte> bytes, const PeImage& image,
			std::ostream& output, std::string& diagnostic)
		{
			if (image.dataDirectories.empty() ||
				(image.dataDirectories[0].virtualAddress == 0 && image.dataDirectories[0].size == 0))
			{
				output << "Exports: none\n";
				return true;
			}
			const DataDirectory& directory = image.dataDirectories[0];
			if (directory.virtualAddress == 0 || directory.size < 40)
			{
				diagnostic = "PE export directory has an invalid RVA or size.";
				return false;
			}
			std::uint64_t dirOffset = 0;
			std::uint64_t available = 0;
			if (!RvaToOffset(bytes, image, directory.virtualAddress, 40, dirOffset, available))
			{
				diagnostic = "PE export directory cannot be mapped to file data.";
				return false;
			}

			const std::uint32_t dllNameRva = ReadU32(bytes, dirOffset + 12);
			const std::uint32_t ordinalBase = ReadU32(bytes, dirOffset + 16);
			const std::uint32_t functionCount = ReadU32(bytes, dirOffset + 20);
			const std::uint32_t nameCount = ReadU32(bytes, dirOffset + 24);
			const std::uint32_t functionRva = ReadU32(bytes, dirOffset + 28);
			const std::uint32_t namesRva = ReadU32(bytes, dirOffset + 32);
			const std::uint32_t ordinalsRva = ReadU32(bytes, dirOffset + 36);
			if (nameCount > functionCount)
			{
				diagnostic = "PE export name count exceeds the function count.";
				return false;
			}
			std::uint64_t functionOffset = 0;
			std::uint64_t namesOffset = 0;
			std::uint64_t ordinalOffset = 0;
			if ((functionCount != 0 && !RvaToOffset(bytes, image, functionRva,
					static_cast<std::uint64_t>(functionCount) * 4, functionOffset, available)) ||
				(nameCount != 0 && (!RvaToOffset(bytes, image, namesRva,
					static_cast<std::uint64_t>(nameCount) * 4, namesOffset, available) ||
					!RvaToOffset(bytes, image, ordinalsRva,
					static_cast<std::uint64_t>(nameCount) * 2, ordinalOffset, available))))
			{
				diagnostic = "PE export tables cannot be mapped to file data.";
				return false;
			}
			std::string dllName;
			if (dllNameRva != 0 && !ReadRvaString(bytes, image, dllNameRva, dllName, diagnostic))
			{
				return false;
			}
			output << "Exports:\n  Module: " << dllName << "\n  Ordinal base: " << ordinalBase
				<< "\n  Function count: " << functionCount << "\n  Named export count: " << nameCount << '\n';
			const std::uint32_t count = std::min(nameCount, maxEntriesToReport);
			const std::uint64_t directoryEnd = static_cast<std::uint64_t>(directory.virtualAddress) + directory.size;
			for (std::uint32_t index = 0; index < count; ++index)
			{
				const std::uint32_t nameRva = ReadU32(bytes, namesOffset + static_cast<std::uint64_t>(index) * 4);
				const std::uint16_t ordinalIndex = ReadU16(bytes, ordinalOffset + static_cast<std::uint64_t>(index) * 2);
				if (ordinalIndex >= functionCount)
				{
					diagnostic = "PE export ordinal index exceeds the function table.";
					return false;
				}
				std::string name;
				if (!ReadRvaString(bytes, image, nameRva, name, diagnostic))
				{
					return false;
				}
				const std::uint32_t targetRva = ReadU32(bytes,
					functionOffset + static_cast<std::uint64_t>(ordinalIndex) * 4);
				output << "  Export: " << name << " ordinal "
					<< (static_cast<std::uint64_t>(ordinalBase) + ordinalIndex) << " RVA " << targetRva;
				if (targetRva >= directory.virtualAddress && targetRva < directoryEnd)
				{
					std::string forwarder;
					if (!ReadRvaString(bytes, image, targetRva, forwarder, diagnostic))
					{
						return false;
					}
					output << " forwarder " << forwarder;
				}
				output << '\n';
			}
			if (nameCount > count)
			{
				output << "  Export listing limited to " << maxEntriesToReport << " entries.\n";
			}
			return true;
		}

		bool ParseImportThunks(std::span<const std::byte> bytes, const PeImage& image,
			std::uint32_t thunkRva, const std::string& library, std::ostream& output,
			std::string& diagnostic)
		{
			const std::uint32_t width = image.optionalHeaderKind == OptionalHeaderKind::Pe32Plus ? 8 : 4;
			std::uint64_t offset = 0;
			std::uint64_t available = 0;
			if (thunkRva == 0 || !RvaToOffset(bytes, image, thunkRva, width, offset, available))
			{
				diagnostic = "PE import thunk table cannot be mapped to file data.";
				return false;
			}
			const std::uint64_t maxCount = std::min<std::uint64_t>(available / width, maxImportsPerLibrary);
			bool terminated = false;
			for (std::uint64_t index = 0; index < maxCount; ++index)
			{
				const std::uint64_t value = width == 8
					? ReadU64(bytes, offset + index * width)
					: ReadU32(bytes, offset + index * width);
				if (value == 0)
				{
					terminated = true;
					break;
				}
				const std::uint64_t ordinalFlag = width == 8 ? 0x8000000000000000ULL : 0x80000000ULL;
				if ((value & ordinalFlag) != 0)
				{
					output << "    Import: " << library << "!ordinal " << (value & 0xFFFF) << '\n';
					continue;
				}
				if (value > std::numeric_limits<std::uint32_t>::max() - 2ULL)
				{
					diagnostic = "PE import-by-name RVA exceeds the supported range.";
					return false;
				}
				std::uint64_t hintOffset = 0;
				if (!RvaToOffset(bytes, image, static_cast<std::uint32_t>(value), 2, hintOffset, available))
				{
					diagnostic = "PE import hint/name record cannot be mapped to file data.";
					return false;
				}
				std::string name;
				if (!ReadRvaString(bytes, image, static_cast<std::uint32_t>(value + 2), name, diagnostic))
				{
					return false;
				}
				output << "    Import: " << library << '!' << name
					<< " (hint " << ReadU16(bytes, hintOffset) << ")\n";
			}
			if (!terminated && available / width <= maxImportsPerLibrary)
			{
				diagnostic = "PE import thunk table has no null terminator.";
				return false;
			}
			if (!terminated)
			{
				output << "    Import listing limited to " << maxImportsPerLibrary << " entries.\n";
			}
			return true;
		}

		bool ParseImports(std::span<const std::byte> bytes, const PeImage& image,
			std::ostream& output, std::string& diagnostic)
		{
			if (image.dataDirectories.size() < 2 ||
				(image.dataDirectories[1].virtualAddress == 0 && image.dataDirectories[1].size == 0))
			{
				output << "Imports: none\n";
				return true;
			}
			const DataDirectory& directory = image.dataDirectories[1];
			if (directory.virtualAddress == 0 || directory.size < 20)
			{
				diagnostic = "PE import directory has an invalid RVA or size.";
				return false;
			}
			std::uint64_t tableOffset = 0;
			std::uint64_t available = 0;
			if (!RvaToOffset(bytes, image, directory.virtualAddress, directory.size, tableOffset, available))
			{
				diagnostic = "PE import descriptor table cannot be mapped to file data.";
				return false;
			}
			const std::uint64_t descriptorCount = directory.size / 20;
			const std::uint64_t count = std::min<std::uint64_t>(descriptorCount, maxImportLibraries);
			output << "Imports:\n";
			bool terminated = false;
			for (std::uint64_t index = 0; index < count; ++index)
			{
				const std::uint64_t offset = tableOffset + index * 20;
				const std::uint32_t lookupRva = ReadU32(bytes, offset);
				const std::uint32_t nameRva = ReadU32(bytes, offset + 12);
				const std::uint32_t addressRva = ReadU32(bytes, offset + 16);
				if (lookupRva == 0 && ReadU32(bytes, offset + 4) == 0 &&
					ReadU32(bytes, offset + 8) == 0 && nameRva == 0 && addressRva == 0)
				{
					terminated = true;
					break;
				}
				std::string library;
				if (nameRva == 0 || !ReadRvaString(bytes, image, nameRva, library, diagnostic))
				{
					if (diagnostic.empty())
					{
						diagnostic = "PE import descriptor has no library name.";
					}
					return false;
				}
				output << "  Library: " << library << '\n';
				const std::uint32_t thunkRva = lookupRva != 0 ? lookupRva : addressRva;
				if (!ParseImportThunks(bytes, image, thunkRva, library, output, diagnostic))
				{
					return false;
				}
			}
			if (!terminated && descriptorCount <= maxImportLibraries)
			{
				diagnostic = "PE import descriptor table has no null terminator.";
				return false;
			}
			if (!terminated)
			{
				output << "  Import descriptor listing limited to " << maxImportLibraries << " entries.\n";
			}
			return true;
		}

		ParseResult ParseCoff(std::span<const std::byte> bytes, std::ostream& output)
		{
			CoffObject object;
			std::string diagnostic;
			if (!ParseCoffHeader(bytes, 0, object.header, diagnostic))
			{
				return Failure(FileFormat::CoffObject, ParseStatus::Malformed, std::move(diagnostic));
			}
			const std::uint64_t optionalSize = object.header.optionalHeaderSize;
			if (!HasRange(bytes, coffHeaderSize, optionalSize))
			{
				return Failure(FileFormat::CoffObject, ParseStatus::Malformed,
					"COFF optional header extends beyond the input.");
			}
			const std::uint64_t sectionOffset = coffHeaderSize + optionalSize;
			if (!ParseSections(bytes, sectionOffset, object.header, object.sections, diagnostic))
			{
				return Failure(FileFormat::CoffObject, ParseStatus::Malformed, std::move(diagnostic));
			}
			const std::uint64_t headerEnd = sectionOffset +
				static_cast<std::uint64_t>(object.header.sectionCount) * sectionHeaderSize;
			bool symbolsTruncated = false;
			if (!ParseSymbols(bytes, object.header, headerEnd, object.sections,
				object.symbols, symbolsTruncated, diagnostic))
			{
				return Failure(FileFormat::CoffObject, ParseStatus::Malformed, std::move(diagnostic));
			}
			output << "COFF File Header\n"
				<< "  Machine: " << object.header.machine << '\n'
				<< "  Sections: " << object.header.sectionCount << '\n'
				<< "  Symbol table offset: " << object.header.symbolTableOffset << '\n'
				<< "  Symbol count: " << object.header.symbolCount << '\n'
				<< "  Optional header size: " << object.header.optionalHeaderSize << '\n'
				<< "  Characteristics: " << object.header.characteristics << '\n';
			for (std::size_t index = 0; index < object.sections.size(); ++index)
			{
				const auto& section = object.sections[index];
				output << "Section[" << index << "]: " << section.name << '\n'
					<< "  Virtual address: " << section.virtualAddress << '\n'
					<< "  Virtual size: " << section.virtualSize << '\n'
					<< "  Raw data offset: " << section.rawDataOffset << '\n'
					<< "  Raw data size: " << section.rawDataSize << '\n'
					<< "  Characteristics: " << section.characteristics << '\n';
				if (section.rawDataSize != 0)
				{
					output << "Section data: " << section.name << '\n';
					HexDump(bytes.subspan(static_cast<std::size_t>(section.rawDataOffset),
						static_cast<std::size_t>(section.rawDataSize)), section.rawDataOffset, output);
				}
			}
			output << "Symbols: " << object.symbols.size() << " parsed\n";
			for (const CoffSymbol& symbol : object.symbols)
			{
				output << "  Symbol: " << symbol.name << " value " << symbol.value
					<< " section " << symbol.sectionNumber << " type " << symbol.type
					<< " storage class " << static_cast<unsigned int>(symbol.storageClass) << '\n';
			}
			if (symbolsTruncated)
			{
				output << "  Symbol listing limited to " << maxEntriesToReport << " entries.\n";
			}
			return { ParseStatus::Success, FileFormat::CoffObject, {} };
		}

		ParseResult ParsePe(std::span<const std::byte> bytes, std::ostream& output)
		{
			PeImage image;
			std::string diagnostic;
			if (!ParseDosHeader(bytes, image.dosHeader, diagnostic))
			{
				return Failure(FileFormat::Pe, ParseStatus::Malformed, std::move(diagnostic));
			}
			if (image.dosHeader.peHeaderOffset == 0)
			{
				return Failure(FileFormat::Pe, ParseStatus::Unsupported, "MZ image has no PE header.");
			}
			if (image.dosHeader.peHeaderOffset < dosHeaderSize ||
				!HasRange(bytes, image.dosHeader.peHeaderOffset, 4))
			{
				return Failure(FileFormat::Pe, ParseStatus::Malformed, "Invalid or truncated PE header offset.");
			}
			image.peHeaderOffset = image.dosHeader.peHeaderOffset;
			if (ReadU32(bytes, image.peHeaderOffset) != 0x00004550)
			{
				return Failure(FileFormat::Pe, ParseStatus::Unsupported, "PE signature is absent at e_lfanew.");
			}
			const std::uint64_t coffOffset = static_cast<std::uint64_t>(image.peHeaderOffset) + 4;
			if (!ParseCoffHeader(bytes, coffOffset, image.coffHeader, diagnostic))
			{
				return Failure(FileFormat::Pe, ParseStatus::Malformed, std::move(diagnostic));
			}
			if (image.coffHeader.optionalHeaderSize == 0)
			{
				return Failure(FileFormat::Pe, ParseStatus::Malformed, "PE image has no optional header.");
			}
			const std::uint64_t optionalOffset = coffOffset + coffHeaderSize;
			if (!ParseOptionalHeader(bytes, optionalOffset, image.coffHeader, image, diagnostic))
			{
				const ParseStatus status = diagnostic == "Unsupported PE optional-header magic."
					? ParseStatus::Unsupported : ParseStatus::Malformed;
				return Failure(FileFormat::Pe, status, std::move(diagnostic));
			}
			const std::uint64_t sectionOffset = optionalOffset + image.coffHeader.optionalHeaderSize;
			if (!ParseSections(bytes, sectionOffset, image.coffHeader, image.sections, diagnostic))
			{
				return Failure(FileFormat::Pe, ParseStatus::Malformed, std::move(diagnostic));
			}
			const std::uint64_t headerEnd = sectionOffset +
				static_cast<std::uint64_t>(image.coffHeader.sectionCount) * sectionHeaderSize;
			if (image.sizeOfHeaders < headerEnd || image.sizeOfHeaders > bytes.size())
			{
				return Failure(FileFormat::Pe, ParseStatus::Malformed,
					"PE SizeOfHeaders does not cover its headers or exceeds the file.");
			}
			for (const CoffSectionHeader& section : image.sections)
			{
				if (section.rawDataSize != 0 && section.rawDataOffset < image.sizeOfHeaders)
				{
					return Failure(FileFormat::Pe, ParseStatus::Malformed,
						"PE section raw data overlaps the headers.");
				}
			}
			image.overlayOffset = image.sizeOfHeaders;
			for (const CoffSectionHeader& section : image.sections)
			{
				const std::uint64_t sectionEnd = static_cast<std::uint64_t>(section.rawDataOffset) + section.rawDataSize;
				if (sectionEnd > image.overlayOffset)
				{
					image.overlayOffset = sectionEnd;
				}
			}
			if (image.overlayOffset < bytes.size())
			{
				image.overlaySize = static_cast<std::uint64_t>(bytes.size()) - image.overlayOffset;
			}
			bool symbolsTruncated = false;
			if (!ParseSymbols(bytes, image.coffHeader, headerEnd, image.sections,
				image.symbols, symbolsTruncated, diagnostic))
			{
				return Failure(FileFormat::Pe, ParseStatus::Malformed, std::move(diagnostic));
			}

			output << "DOS Header\n"
				<< "  Magic: " << image.dosHeader.magic << '\n'
				<< "  Bytes in last page: " << image.dosHeader.bytesInLastPage << '\n'
				<< "  Pages in file: " << image.dosHeader.pagesInFile << '\n'
				<< "  Relocations: " << image.dosHeader.relocationCount << '\n'
				<< "  Header paragraphs: " << image.dosHeader.headerParagraphs << '\n'
				<< "  Initial SS:SP: " << image.dosHeader.initialSs << ':' << image.dosHeader.initialSp << '\n'
				<< "  Initial CS:IP: " << image.dosHeader.initialCs << ':' << image.dosHeader.initialIp << '\n'
				<< "  e_lfanew: " << image.dosHeader.peHeaderOffset << '\n'
				<< "PE Signature: valid\n"
				<< "COFF File Header\n"
				<< "  Machine: " << image.coffHeader.machine << '\n'
				<< "  Sections: " << image.coffHeader.sectionCount << '\n'
				<< "  Symbol table offset: " << image.coffHeader.symbolTableOffset << '\n'
				<< "  Symbol count: " << image.coffHeader.symbolCount << '\n'
				<< "  Optional header size: " << image.coffHeader.optionalHeaderSize << '\n'
				<< "  Characteristics: " << image.coffHeader.characteristics << '\n'
				<< "Optional Header: "
				<< (image.optionalHeaderKind == OptionalHeaderKind::Pe32 ? "PE32\n" : "PE32+\n")
				<< "  Image base: " << image.imageBase << '\n'
				<< "  Size of headers: " << image.sizeOfHeaders << '\n'
				<< "  Data directories: " << image.dataDirectories.size() << '\n';
			for (std::size_t index = 0; index < image.sections.size(); ++index)
			{
				const auto& section = image.sections[index];
				output << "Section[" << index << "]: " << section.name << '\n'
					<< "  Virtual address: " << section.virtualAddress << '\n'
					<< "  Virtual size: " << section.virtualSize << '\n'
					<< "  Raw data offset: " << section.rawDataOffset << '\n'
					<< "  Raw data size: " << section.rawDataSize << '\n'
					<< "  Characteristics: " << section.characteristics << '\n';
				if (section.rawDataSize != 0)
				{
					output << "Section data: " << section.name << '\n';
					HexDump(bytes.subspan(static_cast<std::size_t>(section.rawDataOffset),
						static_cast<std::size_t>(section.rawDataSize)), section.rawDataOffset, output);
				}
			}
			if (image.overlaySize != 0)
			{
				output << "Overlay: offset " << image.overlayOffset << " size " << image.overlaySize << '\n';
				HexDump(bytes.subspan(static_cast<std::size_t>(image.overlayOffset),
					static_cast<std::size_t>(image.overlaySize)),
					static_cast<std::size_t>(image.overlayOffset), output);
			}
			output << "Symbols: " << image.symbols.size() << " parsed\n";
			for (const CoffSymbol& symbol : image.symbols)
			{
				output << "  Symbol: " << symbol.name << " value " << symbol.value
					<< " section " << symbol.sectionNumber << " type " << symbol.type
					<< " storage class " << static_cast<unsigned int>(symbol.storageClass) << '\n';
			}
			if (symbolsTruncated)
			{
				output << "  Symbol listing limited to " << maxEntriesToReport << " entries.\n";
			}
			if (!ParseExports(bytes, image, output, diagnostic))
			{
				return Failure(FileFormat::Pe, ParseStatus::Malformed, std::move(diagnostic));
			}
			if (!ParseImports(bytes, image, output, diagnostic))
			{
				return Failure(FileFormat::Pe, ParseStatus::Malformed, std::move(diagnostic));
			}
			return { ParseStatus::Success, FileFormat::Pe, {} };
		}
	}

	ParseResult ParseCoffPe(std::span<const std::byte> bytes, std::ostream& output)
	{
		const FormatDetection detection = DetectFormat(bytes);
		if (detection.status == DetectionStatus::Malformed)
		{
			return Failure(detection.format, ParseStatus::Malformed, detection.diagnostic);
		}
		if (detection.status != DetectionStatus::Detected ||
			(detection.format != FileFormat::Pe && detection.format != FileFormat::CoffObject))
		{
			return Failure(detection.format, ParseStatus::Unsupported,
				"Input is not a supported PE image or COFF object.");
		}
		return detection.format == FileFormat::Pe ? ParsePe(bytes, output) : ParseCoff(bytes, output);
	}
}
