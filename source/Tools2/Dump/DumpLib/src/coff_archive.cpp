#include "pch.h"

#include <dumplib/dumplib.hpp>

#include <algorithm>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <ostream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace dumplib
{
	namespace
	{
		constexpr std::string_view archiveSignature = "!<arch>\n";
		constexpr std::uint64_t headerSize = 60;
		constexpr std::uint64_t maxNames = 4096;

		bool HasRange(std::span<const std::byte> bytes, std::uint64_t offset, std::uint64_t size) noexcept
		{
			return offset <= bytes.size() && size <= static_cast<std::uint64_t>(bytes.size()) - offset;
		}

		std::uint8_t ReadU8(std::span<const std::byte> bytes, std::uint64_t offset) noexcept
		{
			return std::to_integer<std::uint8_t>(bytes[static_cast<std::size_t>(offset)]);
		}

		std::uint32_t ReadU32(std::span<const std::byte> bytes, std::uint64_t offset, bool bigEndian = false) noexcept
		{
			std::uint32_t value = 0;
			for (std::uint64_t index = 0; index < 4; ++index)
			{
				const std::uint64_t shift = bigEndian ? (3 - index) * 8 : index * 8;
				value |= static_cast<std::uint32_t>(ReadU8(bytes, offset + index)) << shift;
			}
			return value;
		}

		std::string Field(std::span<const std::byte> bytes, std::uint64_t offset, std::size_t size)
		{
			std::string result;
			result.reserve(size);
			for (std::size_t index = 0; index < size; ++index)
			{
				const char character = static_cast<char>(ReadU8(bytes, offset + index));
				result.push_back(character);
			}
			const std::size_t first = result.find_first_not_of(' ');
			if (first == std::string::npos)
			{
				return {};
			}
			const std::size_t last = result.find_last_not_of(' ');
			result = result.substr(first, last - first + 1);
			return result;
		}

		struct Member
		{
			std::string rawName;
			std::string name;
			std::uint64_t headerOffset{};
			std::uint64_t dataOffset{};
			std::uint64_t size{};
		};

		bool DecimalField(std::span<const std::byte> bytes, std::uint64_t offset, std::size_t size,
			std::uint64_t& value)
		{
			const std::string text = Field(bytes, offset, size);
			if (text.empty())
			{
				return false;
			}
			const auto result = std::from_chars(text.data(), text.data() + text.size(), value);
			return result.ec == std::errc{} && result.ptr == text.data() + text.size();
		}

		bool IsMemberHeaderOffset(const std::vector<Member>& members, std::uint32_t offset) noexcept
		{
			return std::any_of(members.begin(), members.end(), [offset](const Member& member)
				{ return member.headerOffset == offset; });
		}

		ParseResult Malformed(std::string message)
		{
			return { ParseStatus::Malformed, FileFormat::CoffArchive, std::move(message) };
		}

		bool ReadMembers(std::span<const std::byte> bytes, std::vector<Member>& members, std::string& diagnostic)
		{
			std::uint64_t offset = archiveSignature.size();
			while (offset < bytes.size())
			{
				if (!HasRange(bytes, offset, headerSize))
				{
					diagnostic = "Truncated COFF archive member header.";
					return false;
				}
				if (ReadU8(bytes, offset + 58) != '`' || ReadU8(bytes, offset + 59) != '\n')
				{
					diagnostic = "COFF archive member header has an invalid trailer.";
					return false;
				}
				Member member;
				member.headerOffset = offset;
				member.rawName = Field(bytes, offset, 16);
				if (!DecimalField(bytes, offset + 48, 10, member.size))
				{
					diagnostic = "COFF archive member has an invalid decimal size.";
					return false;
				}
				member.dataOffset = offset + headerSize;
				if (!HasRange(bytes, member.dataOffset, member.size))
				{
					diagnostic = "COFF archive member extends beyond the input.";
					return false;
				}
				members.push_back(std::move(member));
				const std::uint64_t end = offset + headerSize + members.back().size;
				if (end == bytes.size())
				{
					offset = end;
				}
				else if ((members.back().size & 1) != 0)
				{
					if (!HasRange(bytes, end, 1) || ReadU8(bytes, end) != '\n')
					{
						diagnostic = "COFF archive odd-sized member is missing its newline padding byte.";
						return false;
					}
					offset = end + 1;
				}
				else
				{
					offset = end;
				}
			}
			return true;
		}

		bool ResolveName(std::span<const std::byte> table, std::uint64_t offset, std::string& name,
			std::string& diagnostic)
		{
			if (offset >= table.size())
			{
				diagnostic = "COFF archive long-name offset is out of range.";
				return false;
			}
			for (std::uint64_t index = offset; index < table.size(); ++index)
			{
				const char character = static_cast<char>(ReadU8(table, index));
				if (character == '\n' || character == '\0')
				{
					if (!name.empty() && name.back() == '/')
					{
						name.pop_back();
					}
					return true;
				}
				name.push_back(character);
			}
			diagnostic = "COFF archive long name is not terminated.";
			return false;
		}

		bool ParseFirstLinker(std::span<const std::byte> payload, const std::vector<Member>& members,
			std::ostream& output, std::string& diagnostic)
		{
			if (payload.size() < 4)
			{
				diagnostic = "COFF archive first linker member is truncated.";
				return false;
			}
			const std::uint32_t count = ReadU32(payload, 0, true);
			if (count > (payload.size() - 4) / 4)
			{
				diagnostic = "COFF archive first linker-member offsets exceed the member size.";
				return false;
			}
			for (std::uint32_t index = 0; index < count; ++index)
			{
				if (!IsMemberHeaderOffset(members, ReadU32(payload, 4 + static_cast<std::uint64_t>(index) * 4, true)))
				{
					diagnostic = "COFF archive first linker member references an invalid member-header offset.";
					return false;
				}
			}
			const std::uint64_t namesOffset = 4 + static_cast<std::uint64_t>(count) * 4;
			std::uint32_t terminated = 0;
			for (std::uint64_t index = namesOffset; index < payload.size(); ++index)
			{
				if (ReadU8(payload, index) == 0)
				{
					++terminated;
				}
			}
			if (terminated != count)
			{
				diagnostic = "COFF archive first linker-member symbol names do not match the symbol count.";
				return false;
			}
			output << "First linker member: " << count << " symbols\n";
			std::uint64_t nameOffset = namesOffset;
			const std::uint32_t listed = static_cast<std::uint32_t>(std::min<std::uint64_t>(count, maxNames));
			for (std::uint32_t index = 0; index < listed; ++index)
			{
				std::string symbol;
				while (ReadU8(payload, nameOffset) != 0)
				{
					symbol.push_back(static_cast<char>(ReadU8(payload, nameOffset++)));
				}
				++nameOffset;
				output << "  Symbol: " << symbol << " member header offset "
					<< ReadU32(payload, 4 + static_cast<std::uint64_t>(index) * 4, true) << '\n';
			}
			return true;
		}

		bool ParseSecondLinker(std::span<const std::byte> payload, const std::vector<Member>& members,
			std::ostream& output, std::string& diagnostic)
		{
			if (!HasRange(payload, 0, 4))
			{
				diagnostic = "COFF archive second linker member is truncated.";
				return false;
			}
			const std::uint32_t memberCount = ReadU32(payload, 0);
			if (memberCount > (payload.size() - 4) / 4)
			{
				diagnostic = "COFF archive second linker-member offsets exceed the member size.";
				return false;
			}
			for (std::uint32_t index = 0; index < memberCount; ++index)
			{
				if (!IsMemberHeaderOffset(members, ReadU32(payload, 4 + static_cast<std::uint64_t>(index) * 4)))
				{
					diagnostic = "COFF archive second linker member references an invalid member-header offset.";
					return false;
				}
			}
			const std::uint64_t indicesOffset = 4 + static_cast<std::uint64_t>(memberCount) * 4;
			if (!HasRange(payload, indicesOffset, 4))
			{
				diagnostic = "COFF archive second linker-member symbol count is missing.";
				return false;
			}
			const std::uint32_t symbolCount = ReadU32(payload, indicesOffset);
			if (!HasRange(payload, indicesOffset + 4, static_cast<std::uint64_t>(symbolCount) * 2))
			{
				diagnostic = "COFF archive second linker-member indices exceed the member size.";
				return false;
			}
			for (std::uint32_t index = 0; index < symbolCount; ++index)
			{
				const std::uint64_t entry = indicesOffset + 4 + static_cast<std::uint64_t>(index) * 2;
				const std::uint16_t memberIndex = static_cast<std::uint16_t>(ReadU8(payload, entry) |
					(static_cast<std::uint16_t>(ReadU8(payload, entry + 1)) << 8));
				if (memberIndex == 0 || memberIndex > memberCount)
				{
					diagnostic = "COFF archive second linker-member symbol references an invalid member index.";
					return false;
				}
			}
			const std::uint64_t namesOffset = indicesOffset + 4 + static_cast<std::uint64_t>(symbolCount) * 2;
			std::uint32_t terminated = 0;
			for (std::uint64_t index = namesOffset; index < payload.size(); ++index)
			{
				if (ReadU8(payload, index) == 0)
				{
					++terminated;
				}
			}
			if (terminated != symbolCount)
			{
				diagnostic = "COFF archive second linker-member names do not match the symbol count.";
				return false;
			}
			output << "Second linker member: " << memberCount << " members, " << symbolCount << " symbols\n";
			std::uint64_t nameOffset = namesOffset;
			const std::uint32_t listed = static_cast<std::uint32_t>(std::min<std::uint64_t>(symbolCount, maxNames));
			for (std::uint32_t index = 0; index < listed; ++index)
			{
				std::string symbol;
				while (ReadU8(payload, nameOffset) != 0)
				{
					symbol.push_back(static_cast<char>(ReadU8(payload, nameOffset++)));
				}
				++nameOffset;
				const std::uint64_t indexOffset = indicesOffset + 4 + static_cast<std::uint64_t>(index) * 2;
				const std::uint16_t memberIndex = static_cast<std::uint16_t>(ReadU8(payload, indexOffset) |
					(static_cast<std::uint16_t>(ReadU8(payload, indexOffset + 1)) << 8));
				if (memberIndex == 0 || memberIndex > memberCount)
				{
					diagnostic = "COFF archive second linker-member symbol references an invalid member index.";
					return false;
				}
				output << "  Symbol: " << symbol << " member index " << memberIndex << '\n';
			}
			return true;
		}
	}

	ParseResult ParseCoffArchive(std::span<const std::byte> bytes, std::ostream& output)
	{
		if (bytes.size() < archiveSignature.size() ||
			!std::equal(archiveSignature.begin(), archiveSignature.end(), bytes.begin(),
				[](char expected, std::byte actual) { return static_cast<unsigned char>(expected) == std::to_integer<unsigned char>(actual); }))
		{
			return { ParseStatus::Unsupported, FileFormat::CoffArchive, "Input does not have a COFF archive signature." };
		}

		std::vector<Member> members;
		std::string diagnostic;
		if (!ReadMembers(bytes, members, diagnostic))
		{
			return Malformed(std::move(diagnostic));
		}

		std::span<const std::byte> longNames;
		for (const Member& member : members)
		{
			if (member.rawName == "//")
			{
				if (!longNames.empty())
				{
					return Malformed("COFF archive contains multiple long-name tables.");
				}
				longNames = bytes.subspan(static_cast<std::size_t>(member.dataOffset), static_cast<std::size_t>(member.size));
			}
		}

		for (Member& member : members)
		{
			if (member.rawName == "/" || member.rawName == "/SYM64/" || member.rawName == "//")
			{
				member.name = member.rawName;
			}
			else if (member.rawName.size() > 1 && member.rawName.front() == '/' &&
				std::all_of(member.rawName.begin() + 1, member.rawName.end(), [](char c) { return c >= '0' && c <= '9'; }))
			{
				std::uint64_t nameOffset = 0;
				const auto parsed = std::from_chars(member.rawName.data() + 1, member.rawName.data() + member.rawName.size(), nameOffset);
				if (parsed.ec != std::errc{} || parsed.ptr != member.rawName.data() + member.rawName.size() ||
					longNames.empty() || !ResolveName(longNames, nameOffset, member.name, diagnostic))
				{
					if (diagnostic.empty())
					{
						diagnostic = "COFF archive long-name reference has no valid name table.";
					}
					return Malformed(std::move(diagnostic));
				}
			}
			else
			{
				member.name = member.rawName;
				if (!member.name.empty() && member.name.back() == '/')
				{
					member.name.pop_back();
				}
			}
		}

		output << "COFF Archive\nMembers: " << members.size() << '\n';
		for (const Member& member : members)
		{
			output << "Member: " << member.name << " header offset " << member.headerOffset
				<< " data offset " << member.dataOffset << " size " << member.size << '\n';
		}

		bool firstLinkerSeen = false;
		bool secondLinkerSeen = false;
		for (const Member& member : members)
		{
			const auto payload = bytes.subspan(static_cast<std::size_t>(member.dataOffset), static_cast<std::size_t>(member.size));
			if (member.name == "/" && !firstLinkerSeen)
			{
				firstLinkerSeen = true;
				if (!ParseFirstLinker(payload, members, output, diagnostic))
				{
					return Malformed(std::move(diagnostic));
				}
			}
			else if (member.name == "/" && firstLinkerSeen && !secondLinkerSeen)
			{
				secondLinkerSeen = true;
				if (!ParseSecondLinker(payload, members, output, diagnostic))
				{
					return Malformed(std::move(diagnostic));
				}
			}
			else if (member.name == "//" || member.name == "/SYM64/")
			{
				output << (member.name == "//" ? "Long-name table: " : "64-bit linker member: ") << member.size << " bytes\n";
			}
			else
			{
				output << "Object member: " << member.name << '\n';
				const ParseResult objectResult = ParseCoffPe(payload, output);
				if (objectResult.status != ParseStatus::Success)
				{
					return Malformed("Archive member " + member.name + ": " + objectResult.diagnostic);
				}
			}
		}
		return { ParseStatus::Success, FileFormat::CoffArchive, {} };
	}
}
