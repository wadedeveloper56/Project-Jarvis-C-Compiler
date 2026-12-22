#include "pch.h"

#include <dumplib/dumplib.hpp>

using namespace std;

namespace dumplib
{
	namespace
	{
		struct OmfRecord
		{
			uint8_t type{};
			uint64_t offset{};
			uint64_t length{};
			uint64_t payloadOffset{};
			uint64_t payloadSize{};
		};

		bool HasRange(span<const byte> bytes, uint64_t offset, uint64_t size) noexcept
		{
			return offset <= bytes.size() && size <= static_cast<uint64_t>(bytes.size()) - offset;
		}

		uint8_t ReadU8(span<const byte> bytes, uint64_t offset) noexcept
		{
			return to_integer<uint8_t>(bytes[static_cast<size_t>(offset)]);
		}

		uint16_t ReadU16(span<const byte> bytes, uint64_t offset) noexcept
		{
			return static_cast<uint16_t>(ReadU8(bytes, offset) |
				(static_cast<uint16_t>(ReadU8(bytes, offset + 1)) << 8));
		}

		bool ReadIndex(span<const byte> bytes, const OmfRecord& record,
			uint64_t& cursor, uint32_t& value) noexcept
		{
			if (cursor >= record.payloadSize)
			{
				return false;
			}
			const uint8_t first = ReadU8(bytes, record.payloadOffset + cursor++);
			if ((first & 0x80) == 0)
			{
				value = first;
				return true;
			}
			if ((first & 0xC0) == 0x80)
			{
				if (cursor >= record.payloadSize)
				{
					return false;
				}
				value = (static_cast<uint32_t>(first & 0x3F) << 8) |
					ReadU8(bytes, record.payloadOffset + cursor++);
				return true;
			}
			if (record.payloadSize - cursor < 2)
			{
				return false;
			}
			value = (static_cast<uint32_t>(first & 0x3F) << 16) |
				(static_cast<uint32_t>(ReadU8(bytes, record.payloadOffset + cursor)) << 8) |
				ReadU8(bytes, record.payloadOffset + cursor + 1);
			cursor += 2;
			return true;
		}

		bool GetDataStart(span<const byte> bytes, const OmfRecord& record,
			uint64_t& dataOffset, uint32_t& segmentIndex, uint32_t& dataRecordOffset,
			string& diagnostic)
		{
			uint64_t cursor = 0;
			if (!ReadIndex(bytes, record, cursor, segmentIndex))
			{
				diagnostic = "OMF data record has an invalid segment index.";
				return false;
			}
			const uint64_t offsetWidth = record.type == 0xA1 || record.type == 0xA3 ? 4 : 2;
			if (record.payloadSize - cursor < offsetWidth)
			{
				diagnostic = "OMF data record is missing its data offset.";
				return false;
			}
			dataRecordOffset = offsetWidth == 4
				? static_cast<uint32_t>(ReadU16(bytes, record.payloadOffset + cursor) |
					(static_cast<uint32_t>(ReadU16(bytes, record.payloadOffset + cursor + 2)) << 16))
				: ReadU16(bytes, record.payloadOffset + cursor);
			cursor += offsetWidth;
			dataOffset = record.payloadOffset + cursor;
			return true;
		}

		string_view Name(uint8_t type) noexcept
		{
			switch (type)
			{
			case 0x80: return "THEADR";
			case 0x8C: return "EXTDEF";
			case 0x90: return "PUBDEF";
			case 0x91: return "PUBDEF32";
			case 0x96: return "LNAMES";
			case 0x98: return "SEGDEF";
			case 0x99: return "SEGDEF32";
			case 0x9C: return "FIXUPP";
			case 0x9D: return "FIXUPP32";
			case 0xA0: return "LEDATA";
			case 0xA1: return "LEDATA32";
			case 0xA2: return "LIDATA";
			case 0xA3: return "LIDATA32";
			case 0x8A: return "MODEND";
			case 0x8B: return "MODEND32";
			default: return "Unknown";
			}
		}

		bool IsSupported(uint8_t type) noexcept
		{
			switch (type)
			{
			case 0x80: case 0x8C: case 0x90: case 0x91: case 0x96:
			case 0x98: case 0x99: case 0x9C: case 0x9D: case 0xA0: case 0xA1:
			case 0xA2: case 0xA3: case 0x8A: case 0x8B:
				return true;
			default:
				return false;
			}
		}

		ParseResult Failure(ParseStatus status, string message)
		{
			return { status, FileFormat::Omf, move(message) };
		}

		bool ReadRecords(span<const byte> bytes, vector<OmfRecord>& records, string& diagnostic)
		{
			uint64_t offset = 0;
			while (offset < bytes.size())
			{
				if (!HasRange(bytes, offset, 3))
				{
					diagnostic = "Truncated OMF record header.";
					return false;
				}
				const uint16_t length = ReadU16(bytes, offset + 1);
				if (length == 0)
				{
					diagnostic = "OMF record length must include a checksum byte.";
					return false;
				}
				if (!HasRange(bytes, offset + 3, length))
				{
					diagnostic = "OMF record extends beyond the input.";
					return false;
				}
				uint8_t checksum = 0;
				for (uint64_t index = 0; index < static_cast<uint64_t>(length) + 3; ++index)
				{
					checksum = static_cast<uint8_t>(checksum + ReadU8(bytes, offset + index));
				}
				const uint8_t storedChecksum = ReadU8(bytes, offset + 2 + length);
				if (storedChecksum != 0 && checksum != 0)
				{
					diagnostic = "OMF record checksum is invalid.";
					return false;
				}
				records.push_back({ ReadU8(bytes, offset), offset, length, offset + 3,
					static_cast<uint64_t>(length - 1) });
				offset += static_cast<uint64_t>(length) + 3;
			}
			if (records.empty())
			{
				diagnostic = "OMF input contains no records.";
				return false;
			}
			return true;
		}

		bool ValidateNames(span<const byte> bytes, const OmfRecord& record, string& diagnostic)
		{
			uint64_t cursor = 0;
			while (cursor < record.payloadSize)
			{
				const uint8_t length = ReadU8(bytes, record.payloadOffset + cursor++);
				if (length > record.payloadSize - cursor)
				{
					diagnostic = string("OMF ") + string(Name(record.type)) + " name extends beyond its record.";
					return false;
				}
				cursor += length;
				if (record.type == 0x8C)
				{
					if (cursor >= record.payloadSize)
					{
						diagnostic = "OMF EXTDEF record is missing a type index.";
						return false;
					}
					++cursor;
				}
			}
			return true;
		}

		bool ValidateRecord(span<const byte> bytes, const OmfRecord& record, string& diagnostic)
		{
			if (record.type == 0x80 &&
				(record.payloadSize == 0 || ReadU8(bytes, record.payloadOffset) > record.payloadSize - 1))
			{
				diagnostic = "OMF THEADR module-name length is invalid.";
				return false;
			}
			if (record.type == 0x96 || record.type == 0x8C)
			{
				return ValidateNames(bytes, record, diagnostic);
			}
			if ((record.type == 0xA0 || record.type == 0xA2) && record.payloadSize < 3)
			{
				diagnostic = string("OMF ") + string(Name(record.type)) + " record is truncated.";
				return false;
			}
			if ((record.type == 0xA1 || record.type == 0xA3) && record.payloadSize < 5)
			{
				diagnostic = string("OMF ") + string(Name(record.type)) + " record is truncated.";
				return false;
			}
			if (record.type == 0xA0 || record.type == 0xA1 || record.type == 0xA2 || record.type == 0xA3)
			{
				uint64_t dataOffset = 0;
				uint32_t segmentIndex = 0;
				uint32_t recordOffset = 0;
				if (!GetDataStart(bytes, record, dataOffset, segmentIndex, recordOffset, diagnostic))
				{
					return false;
				}
			}
			if ((record.type == 0x98 && record.payloadSize < 3) || (record.type == 0x99 && record.payloadSize < 4))
			{
				diagnostic = "OMF SEGDEF record is truncated.";
				return false;
			}
			if ((record.type == 0x90 && record.payloadSize < 6) || (record.type == 0x91 && record.payloadSize < 7))
			{
				diagnostic = "OMF PUBDEF record is truncated.";
				return false;
			}
			if ((record.type == 0x9C || record.type == 0x9D) && record.payloadSize == 0)
			{
				diagnostic = "OMF FIXUPP record is empty.";
				return false;
			}
			return true;
		}
	}

	ParseResult ParseOmf(span<const byte> bytes, ostream& output)
	{
		vector<OmfRecord> records;
		string diagnostic;
		if (!ReadRecords(bytes, records, diagnostic))
		{
			return Failure(ParseStatus::Malformed, move(diagnostic));
		}
		for (const OmfRecord& record : records)
		{
			if (!ValidateRecord(bytes, record, diagnostic))
			{
				return Failure(ParseStatus::Malformed, move(diagnostic));
			}
		}
		output << "OMF module\nRecords: " << records.size() << '\n';
		for (const OmfRecord& record : records)
		{
			output << "Record: " << Name(record.type) << " type 0x";
			constexpr char digits[] = "0123456789ABCDEF";
			const unsigned int type = record.type;
			output << digits[(type >> 4) & 0xF] << digits[type & 0xF]
				<< " offset " << record.offset << " length " << record.length << '\n';
			if (record.type == 0x80)
			{
				const uint8_t length = ReadU8(bytes, record.payloadOffset);
				output << "  Module name: ";
				for (uint64_t index = 0; index < length; ++index)
				{
					output << static_cast<char>(ReadU8(bytes, record.payloadOffset + 1 + index));
				}
				output << '\n';
			}
			if (record.type == 0xA0 || record.type == 0xA1)
			{
				uint64_t dataOffset = 0;
				uint32_t segmentIndex = 0;
				uint32_t recordOffset = 0;
				if (!GetDataStart(bytes, record, dataOffset, segmentIndex, recordOffset, diagnostic))
				{
					return Failure(ParseStatus::Malformed, move(diagnostic));
				}
				const uint64_t dataSize = record.payloadOffset + record.payloadSize - dataOffset;
				output << "  Segment index: " << segmentIndex << " data offset: " << recordOffset << '\n'
					<< "  LEDATA payload at file offset " << dataOffset << " size " << dataSize << '\n';
				HexDump(bytes.subspan(static_cast<size_t>(dataOffset), static_cast<size_t>(dataSize)),
					static_cast<size_t>(dataOffset), output);
			}
			else if (record.type == 0xA2 || record.type == 0xA3)
			{
				uint64_t dataOffset = 0;
				uint32_t segmentIndex = 0;
				uint32_t recordOffset = 0;
				if (!GetDataStart(bytes, record, dataOffset, segmentIndex, recordOffset, diagnostic))
				{
					return Failure(ParseStatus::Malformed, move(diagnostic));
				}
				const uint64_t dataSize = record.payloadOffset + record.payloadSize - dataOffset;
				output << "  Segment index: " << segmentIndex << " data offset: " << recordOffset << '\n'
					<< "  LIDATA encoded payload at file offset " << dataOffset << " size " << dataSize << '\n';
				HexDump(bytes.subspan(static_cast<size_t>(dataOffset), static_cast<size_t>(dataSize)),
					static_cast<size_t>(dataOffset), output);
			}
			else if (!IsSupported(record.type))
			{
				output << "  Unknown record payload at file offset " << record.payloadOffset
					<< " size " << record.payloadSize << '\n';
				HexDump(bytes.subspan(static_cast<size_t>(record.payloadOffset), static_cast<size_t>(record.payloadSize)),
					static_cast<size_t>(record.payloadOffset), output);
			}
		}
		return { ParseStatus::Success, FileFormat::Omf, {} };
	}
}
