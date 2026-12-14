#include "pch.h"
#include "CppUnitTest.h"

#include <dumplib/dumplib.hpp>

#include <array>
#include <sstream>
#include <string>

using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace
{
    std::string RenderHexDump(std::span<const std::byte> bytes, std::size_t baseOffset = 0)
    {
        std::ostringstream output;
        dumplib::HexDump(bytes, baseOffset, output);
        return output.str();
    }
}

namespace DumpTest
{
    TEST_CLASS(HexDumpTests)
    {
    public:
        TEST_METHOD(EmptyInputWritesNothing)
        {
            Assert::IsTrue(RenderHexDump({}).empty());
        }

        TEST_METHOD(OneByteIsPaddedToSixteenColumns)
        {
            const std::array bytes{ std::byte{ 0x41 } };
            std::string expected = "00000000  41";
            expected.append(47, ' ');
            expected += "|A               |\n";

            Assert::IsTrue(RenderHexDump(bytes) == expected);
        }

        TEST_METHOD(FullRowContainsSixteenBytesAndAscii)
        {
            const std::array bytes{
                std::byte{ 0x00 }, std::byte{ 0x01 }, std::byte{ 0x02 }, std::byte{ 0x03 },
                std::byte{ 0x04 }, std::byte{ 0x05 }, std::byte{ 0x06 }, std::byte{ 0x07 },
                std::byte{ 0x08 }, std::byte{ 0x09 }, std::byte{ 0x0A }, std::byte{ 0x0B },
                std::byte{ 0x0C }, std::byte{ 0x0D }, std::byte{ 0x0E }, std::byte{ 0x0F }
            };
            const std::string expected =
                "00000000  00 01 02 03 04 05 06 07 08 09 0A 0B 0C 0D 0E 0F  |................|\n";

            Assert::IsTrue(RenderHexDump(bytes) == expected);
        }

        TEST_METHOD(PartialFinalRowUsesItsFileOffset)
        {
            const std::array bytes{
                std::byte{ 0x00 }, std::byte{ 0x01 }, std::byte{ 0x02 }, std::byte{ 0x03 },
                std::byte{ 0x04 }, std::byte{ 0x05 }, std::byte{ 0x06 }, std::byte{ 0x07 },
                std::byte{ 0x08 }, std::byte{ 0x09 }, std::byte{ 0x0A }, std::byte{ 0x0B },
                std::byte{ 0x0C }, std::byte{ 0x0D }, std::byte{ 0x0E }, std::byte{ 0x0F },
                std::byte{ 0x41 }
            };
            std::string expected =
                "00000000  00 01 02 03 04 05 06 07 08 09 0A 0B 0C 0D 0E 0F  |................|\n"
                "00000010  41";
            expected.append(47, ' ');
            expected += "|A               |\n";

            Assert::IsTrue(RenderHexDump(bytes) == expected);
        }

        TEST_METHOD(BaseOffsetIsAppliedToFirstRow)
        {
            const std::array bytes{ std::byte{ 0x42 } };
            const std::string output = RenderHexDump(bytes, 0x1234);

            Assert::IsTrue(output.starts_with("00001234  "));
        }

        TEST_METHOD(NonprintableBytesUseDots)
        {
            const std::array bytes{
                std::byte{ 0x20 }, std::byte{ 0x7E }, std::byte{ 0x1F }, std::byte{ 0x41 }
            };
            const std::string output = RenderHexDump(bytes);

            Assert::IsTrue(output.find("| ~.A            |") != std::string::npos);
        }

        TEST_METHOD(StreamFormattingStateIsRestored)
        {
            const std::array bytes{ std::byte{ 0x41 } };
            std::ostringstream output;
            output << std::hex;
            dumplib::HexDump(bytes, 0, output);
            output << 16;

            Assert::IsTrue(output.str().ends_with("10"));
        }
    };
}
