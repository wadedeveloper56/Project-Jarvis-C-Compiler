#include "pch.h"

#include <dumplib/dumplib.hpp>

#include <array>
#include <iomanip>
#include <ostream>

namespace dumplib
{
	namespace
	{
		class StreamFormatGuard
		{
		public:
			explicit StreamFormatGuard(std::ostream& stream)
				: stream_(stream), flags_(stream.flags()), fill_(stream.fill())
			{
			}

			~StreamFormatGuard()
			{
				stream_.flags(flags_);
				stream_.fill(fill_);
			}

		private:
			std::ostream& stream_;
			std::ios::fmtflags flags_;
			char fill_;
		};
	}

	void HexDump(std::span<const std::byte> bytes, std::size_t baseOffset, std::ostream& output)
	{
		constexpr std::size_t bytesPerRow = 16;
		constexpr std::array<char, 16> hexDigits{
			'0', '1', '2', '3', '4', '5', '6', '7',
			'8', '9', 'A', 'B', 'C', 'D', 'E', 'F'
		};

		StreamFormatGuard formatGuard(output);
		for (std::size_t rowStart = 0; rowStart < bytes.size(); rowStart += bytesPerRow)
		{
			output << std::uppercase << std::hex << std::setfill('0') << std::setw(8)
				<< (baseOffset + rowStart) << "  ";

			const std::size_t rowLength = (bytes.size() - rowStart < bytesPerRow)
				? bytes.size() - rowStart
				: bytesPerRow;

			for (std::size_t column = 0; column < bytesPerRow; ++column)
			{
				if (column < rowLength)
				{
					const auto value = std::to_integer<unsigned int>(bytes[rowStart + column]);
					output << hexDigits[value >> 4] << hexDigits[value & 0x0F];
				}
				else
				{
					output << "  ";
				}

				if (column + 1 < bytesPerRow)
				{
					output << ' ';
				}
			}

			output << "  |";
			for (std::size_t column = 0; column < rowLength; ++column)
			{
				const auto value = std::to_integer<unsigned int>(bytes[rowStart + column]);
				output << ((value >= 0x20 && value <= 0x7E) ? static_cast<char>(value) : '.');
			}
			for (std::size_t column = rowLength; column < bytesPerRow; ++column)
			{
				output << ' ';
			}
			output << "|\n";
		}
	}
}
