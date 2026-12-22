#include "pch.h"

#include <dumplib/dumplib.hpp>

using namespace std;

namespace dumplib
{
	namespace
	{
		constexpr size_t coffHeaderSize = 20;
		constexpr size_t coffSectionHeaderSize = 40;
		constexpr size_t coffSymbolSize = 18;

		FormatDetection MakeDetection(
			DetectionStatus status,
			FileFormat format,
			optional<uint16_t> machine = nullopt,
			string diagnostic = {})
		{
			return { status, format, machine, 0, move(diagnostic) };
		}

		uint16_t ReadU16(span<const byte> bytes, size_t offset) noexcept
		{
			const auto low = to_integer<uint16_t>(bytes[offset]);
			const auto high = to_integer<uint16_t>(bytes[offset + 1]);
			return static_cast<uint16_t>(low | static_cast<uint16_t>(high << 8));
		}

		uint32_t ReadU32(span<const byte> bytes, size_t offset) noexcept
		{
			const auto byte0 = to_integer<uint32_t>(bytes[offset]);
			const auto byte1 = to_integer<uint32_t>(bytes[offset + 1]);
			const auto byte2 = to_integer<uint32_t>(bytes[offset + 2]);
			const auto byte3 = to_integer<uint32_t>(bytes[offset + 3]);
			return byte0 | (byte1 << 8) | (byte2 << 16) | (byte3 << 24);
		}

		bool IsSupportedCoffMachine(uint16_t machine) noexcept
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

		bool IsPrefix(span<const byte> bytes, span<const byte> signature) noexcept
		{
			if (bytes.size() > signature.size())
			{
				return false;
			}

			for (size_t index = 0; index < bytes.size(); ++index)
			{
				if (bytes[index] != signature[index])
				{
					return false;
				}
			}
			return true;
		}

		FormatDetection DetectCoff(span<const byte> bytes, uint16_t machine)
		{
			if (bytes.size() < coffHeaderSize)
			{
				return MakeDetection(DetectionStatus::Malformed, FileFormat::CoffObject, machine,
					"Truncated COFF file header.");
			}

			const uint16_t sectionCount = ReadU16(bytes, 2);
			const uint32_t symbolTableOffset = ReadU32(bytes, 8);
			const uint32_t symbolCount = ReadU32(bytes, 12);
			const uint16_t optionalHeaderSize = ReadU16(bytes, 16);
			const size_t optionalSize = static_cast<size_t>(optionalHeaderSize);
			if (optionalSize > bytes.size() - coffHeaderSize)
			{
				return MakeDetection(DetectionStatus::Malformed, FileFormat::CoffObject, machine,
					"COFF optional header extends beyond the input.");
			}

			const size_t sectionTableOffset = coffHeaderSize + optionalSize;
			const size_t sectionTableBytesAvailable = bytes.size() - sectionTableOffset;
			if (static_cast<size_t>(sectionCount) > sectionTableBytesAvailable / coffSectionHeaderSize)
			{
				return MakeDetection(DetectionStatus::Malformed, FileFormat::CoffObject, machine,
					"COFF section table extends beyond the input.");
			}

			const size_t sectionTableEnd = sectionTableOffset +
				static_cast<size_t>(sectionCount) * coffSectionHeaderSize;
			if (symbolCount != 0)
			{
				const size_t symbolOffset = static_cast<size_t>(symbolTableOffset);
				if (symbolOffset < sectionTableEnd || symbolOffset > bytes.size() ||
					static_cast<size_t>(symbolCount) > (bytes.size() - symbolOffset) / coffSymbolSize)
				{
					return MakeDetection(DetectionStatus::Malformed, FileFormat::CoffObject, machine,
						"COFF symbol table extends beyond the input or overlaps its headers.");
				}
			}

			return MakeDetection(DetectionStatus::Detected, FileFormat::CoffObject, machine);
		}
	}

	FormatDetection DetectFormat(span<const byte> bytes)
	{
		constexpr array<byte, 8> archiveSignature{
			byte{ 0x21 }, byte{ 0x3C }, byte{ 0x61 }, byte{ 0x72 },
			byte{ 0x63 }, byte{ 0x68 }, byte{ 0x3E }, byte{ 0x0A }
		};

		if (bytes.empty())
		{
			return MakeDetection(DetectionStatus::Unknown, FileFormat::Unknown, nullopt, "Input is empty.");
		}

		const auto firstByte = to_integer<uint8_t>(bytes[0]);
		if (firstByte == static_cast<uint8_t>('M'))
		{
			if (bytes.size() == 1)
			{
				return MakeDetection(DetectionStatus::Malformed, FileFormat::Unknown, nullopt, "Truncated MZ signature.");
			}
			if (to_integer<uint8_t>(bytes[1]) == static_cast<uint8_t>('Z'))
			{
				return MakeDetection(DetectionStatus::Detected, FileFormat::Pe);
			}
		}

		if (bytes.size() <= archiveSignature.size() && IsPrefix(bytes, archiveSignature))
		{
			if (bytes.size() < archiveSignature.size())
			{
				return MakeDetection(DetectionStatus::Malformed, FileFormat::Unknown, nullopt, "Truncated COFF archive signature.");
			}
			return MakeDetection(DetectionStatus::Detected, FileFormat::CoffArchive);
		}
		if (bytes.size() > archiveSignature.size() && IsPrefix(bytes.first(archiveSignature.size()), archiveSignature))
		{
			return MakeDetection(DetectionStatus::Detected, FileFormat::CoffArchive);
		}

		if (firstByte == 0x80 || firstByte == 0xF0)
		{
			if (bytes.size() < 3)
			{
				return MakeDetection(DetectionStatus::Malformed, FileFormat::Omf, nullopt, "Truncated OMF record header.");
			}

			const uint16_t recordLength = ReadU16(bytes, 1);
			const uint16_t minimumLength = (firstByte == 0x80) ? 2 : 1;
			if (recordLength < minimumLength)
			{
				return MakeDetection(DetectionStatus::Malformed, FileFormat::Omf, nullopt, "Invalid OMF record length.");
			}
			if (static_cast<size_t>(recordLength) > bytes.size() - 3)
			{
				return MakeDetection(DetectionStatus::Malformed, FileFormat::Omf, nullopt, "OMF record extends beyond the input.");
			}
			return MakeDetection(DetectionStatus::Detected, FileFormat::Omf);
		}

		if (bytes.size() >= 2)
		{
			const uint16_t machine = ReadU16(bytes, 0);
			if (IsSupportedCoffMachine(machine))
			{
				return DetectCoff(bytes, machine);
			}
		}

		return MakeDetection(DetectionStatus::Unknown, FileFormat::Unknown,
			nullopt, "No supported file signature or COFF machine type was found.");
	}

	string_view FormatName(FileFormat format) noexcept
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
