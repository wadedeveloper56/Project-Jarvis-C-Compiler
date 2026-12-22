#include "pch.h"

#include <dumplib/dumplib.hpp>

using namespace std;

namespace dumplib
{
	namespace
	{
		class StreamFormatGuard
		{
		public:
			explicit StreamFormatGuard(ostream& stream)
				: stream_(stream), flags_(stream.flags()), fill_(stream.fill())
			{
			}

			~StreamFormatGuard()
			{
				stream_.flags(flags_);
				stream_.fill(fill_);
			}

		private:
			ostream& stream_;
			ios::fmtflags flags_;
			char fill_;
		};
	}

	void HexDump(span<const byte> bytes, size_t baseOffset, ostream& output)
	{
		constexpr size_t bytesPerRow = 16;
		constexpr array<char, 16> hexDigits{
			'0', '1', '2', '3', '4', '5', '6', '7',
			'8', '9', 'A', 'B', 'C', 'D', 'E', 'F'
		};

		StreamFormatGuard formatGuard(output);
		for (size_t rowStart = 0; rowStart < bytes.size(); rowStart += bytesPerRow)
		{
			output << uppercase << hex << setfill('0') << setw(8)
				<< (baseOffset + rowStart) << "  ";

			const size_t rowLength = (bytes.size() - rowStart < bytesPerRow)
				? bytes.size() - rowStart
				: bytesPerRow;

			for (size_t column = 0; column < bytesPerRow; ++column)
			{
				if (column < rowLength)
				{
					const auto value = to_integer<unsigned int>(bytes[rowStart + column]);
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
			for (size_t column = 0; column < rowLength; ++column)
			{
				const auto value = to_integer<unsigned int>(bytes[rowStart + column]);
				output << ((value >= 0x20 && value <= 0x7E) ? static_cast<char>(value) : '.');
			}
			for (size_t column = rowLength; column < bytesPerRow; ++column)
			{
				output << ' ';
			}
			output << "|\n";
		}
	}
}
