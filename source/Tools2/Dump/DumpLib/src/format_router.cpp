#include "pch.h"

#include <dumplib/dumplib.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>

namespace dumplib
{
	namespace
	{
		constexpr std::size_t coffHeaderSize = 20;
		constexpr std::size_t coffSectionHeaderSize = 40;
		constexpr std::size_t coffSymbolSize = 18;

		FormatDetection MakeDetection(
			DetectionStatus status,
			FileFormat format,
			std::optional<std::uint16_t> machine = std::nullopt,
			std::string diagnostic = {})
		{
			return { status, format, machine, 0, std::move(diagnostic) };
		}

		std::uint16_t ReadU16(std::span<const std::byte> bytes, std::size_t offset) noexcept
		{
			const auto low = std::to_integer<std::uint16_t>(bytes[offset]);
			const auto high = std::to_integer<std::uint16_t>(bytes[offset + 1]);
			return static_cast<std::uint16_t>(low | static_cast<std::uint16_t>(high << 8));
		}

		std::uint32_t ReadU32(std::span<const std::byte> bytes, std::size_t offset) noexcept
		{
			const auto byte0 = std::to_integer<std::uint32_t>(bytes[offset]);
			const auto byte1 = std::to_integer<std::uint32_t>(bytes[offset + 1]);
			const auto byte2 = std::to_integer<std::uint32_t>(bytes[offset + 2]);
			const auto byte3 = std::to_integer<std::uint32_t>(bytes[offset + 3]);
			return byte0 | (byte1 << 8) | (byte2 << 16) | (byte3 << 24);
		}

		bool IsSupportedCoffMachine(std::uint16_t machine) noexcept
		{
			switch (machine)
			{
			case 0x014C: // I386
			case 0x01C0: // ARM
			case 0x01C2: // Thumb
			case 0x01C4: // ARMNT
			case 0x0200: // IA64
			case 0x8664: // AMD64
			case 0xAA64: // ARM64
			case 0xA641: // ARM64EC
			case 0xA64E: // ARM64X
			case 0x5032: // RISC-V 32-bit
			case 0x5064: // RISC-V 64-bit
			case 0x5128: // RISC-V 128-bit
				return true;
			default:
				return false;
			}
		}

		bool IsPrefix(std::span<const std::byte> bytes, std::span<const std::byte> signature) noexcept
		{
			if (bytes.size() > signature.size())
			{
				return false;
			}

			for (std::size_t index = 0; index < bytes.size(); ++index)
			{
				if (bytes[index] != signature[index])
				{
					return false;
				}
			}
			return true;
		}

		FormatDetection DetectCoff(std::span<const std::byte> bytes, std::uint16_t machine)
		{
			if (bytes.size() < coffHeaderSize)
			{
				return MakeDetection(DetectionStatus::Malformed, FileFormat::CoffObject, machine,
					"Truncated COFF file header.");
			}

			const std::uint16_t sectionCount = ReadU16(bytes, 2);
			const std::uint32_t symbolTableOffset = ReadU32(bytes, 8);
			const std::uint32_t symbolCount = ReadU32(bytes, 12);
			const std::uint16_t optionalHeaderSize = ReadU16(bytes, 16);
			const std::size_t optionalSize = static_cast<std::size_t>(optionalHeaderSize);
			if (optionalSize > bytes.size() - coffHeaderSize)
			{
				return MakeDetection(DetectionStatus::Malformed, FileFormat::CoffObject, machine,
					"COFF optional header extends beyond the input.");
			}

			const std::size_t sectionTableOffset = coffHeaderSize + optionalSize;
			const std::size_t sectionTableBytesAvailable = bytes.size() - sectionTableOffset;
			if (static_cast<std::size_t>(sectionCount) > sectionTableBytesAvailable / coffSectionHeaderSize)
			{
				return MakeDetection(DetectionStatus::Malformed, FileFormat::CoffObject, machine,
					"COFF section table extends beyond the input.");
			}

			const std::size_t sectionTableEnd = sectionTableOffset +
				static_cast<std::size_t>(sectionCount) * coffSectionHeaderSize;
			if (symbolCount != 0)
			{
				const std::size_t symbolOffset = static_cast<std::size_t>(symbolTableOffset);
				if (symbolOffset < sectionTableEnd || symbolOffset > bytes.size() ||
					static_cast<std::size_t>(symbolCount) > (bytes.size() - symbolOffset) / coffSymbolSize)
				{
					return MakeDetection(DetectionStatus::Malformed, FileFormat::CoffObject, machine,
						"COFF symbol table extends beyond the input or overlaps its headers.");
				}
			}

			return MakeDetection(DetectionStatus::Detected, FileFormat::CoffObject, machine);
		}
	}

	FormatDetection DetectFormat(std::span<const std::byte> bytes)
	{
		constexpr std::array<std::byte, 8> archiveSignature{
			std::byte{ 0x21 }, std::byte{ 0x3C }, std::byte{ 0x61 }, std::byte{ 0x72 },
			std::byte{ 0x63 }, std::byte{ 0x68 }, std::byte{ 0x3E }, std::byte{ 0x0A }
		};

		if (bytes.empty())
		{
			return MakeDetection(DetectionStatus::Unknown, FileFormat::Unknown,
				std::nullopt, "Input is empty.");
		}

		const auto firstByte = std::to_integer<std::uint8_t>(bytes[0]);
		if (firstByte == static_cast<std::uint8_t>('M'))
		{
			if (bytes.size() == 1)
			{
				return MakeDetection(DetectionStatus::Malformed, FileFormat::Unknown,
					std::nullopt, "Truncated MZ signature.");
			}
			if (std::to_integer<std::uint8_t>(bytes[1]) == static_cast<std::uint8_t>('Z'))
			{
				return MakeDetection(DetectionStatus::Detected, FileFormat::Pe);
			}
		}

		if (bytes.size() <= archiveSignature.size() && IsPrefix(bytes, archiveSignature))
		{
			if (bytes.size() < archiveSignature.size())
			{
				return MakeDetection(DetectionStatus::Malformed, FileFormat::Unknown,
					std::nullopt, "Truncated COFF archive signature.");
			}
			return MakeDetection(DetectionStatus::Detected, FileFormat::CoffArchive);
		}
		if (bytes.size() > archiveSignature.size() &&
			IsPrefix(bytes.first(archiveSignature.size()), archiveSignature))
		{
			return MakeDetection(DetectionStatus::Detected, FileFormat::CoffArchive);
		}

		if (firstByte == 0x80 || firstByte == 0xF0)
		{
			if (bytes.size() < 3)
			{
				return MakeDetection(DetectionStatus::Malformed, FileFormat::Omf,
					std::nullopt, "Truncated OMF record header.");
			}

			const std::uint16_t recordLength = ReadU16(bytes, 1);
			const std::uint16_t minimumLength = (firstByte == 0x80) ? 2 : 1;
			if (recordLength < minimumLength)
			{
				return MakeDetection(DetectionStatus::Malformed, FileFormat::Omf,
					std::nullopt, "Invalid OMF record length.");
			}
			if (static_cast<std::size_t>(recordLength) > bytes.size() - 3)
			{
				return MakeDetection(DetectionStatus::Malformed, FileFormat::Omf,
					std::nullopt, "OMF record extends beyond the input.");
			}
			return MakeDetection(DetectionStatus::Detected, FileFormat::Omf);
		}

		if (bytes.size() >= 2)
		{
			const std::uint16_t machine = ReadU16(bytes, 0);
			if (IsSupportedCoffMachine(machine))
			{
				return DetectCoff(bytes, machine);
			}
		}

		return MakeDetection(DetectionStatus::Unknown, FileFormat::Unknown,
			std::nullopt, "No supported file signature or COFF machine type was found.");
	}

	std::string_view FormatName(FileFormat format) noexcept
	{
		switch (format)
		{
		case FileFormat::Pe:
			return "PE/DOS image";
		case FileFormat::CoffObject:
			return "COFF object";
		case FileFormat::CoffArchive:
			return "COFF archive";
		case FileFormat::Omf:
			return "OMF";
		case FileFormat::Unknown:
		default:
			return "Unknown";
		}
	}
}
