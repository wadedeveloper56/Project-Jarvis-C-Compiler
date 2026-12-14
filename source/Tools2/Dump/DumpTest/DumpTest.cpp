#include "pch.h"
#include "CppUnitTest.h"

#include <dumplib/dumplib.hpp>

#include <array>
#include <cstdint>
#include <sstream>
#include <string>
#include <vector>

using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace
{
    std::string RenderHexDump(std::span<const std::byte> bytes, std::size_t baseOffset = 0)
    {
        std::ostringstream output;
        dumplib::HexDump(bytes, baseOffset, output);
        return output.str();
    }

    void WriteU16(std::vector<std::byte>& bytes, std::size_t offset, std::uint16_t value)
    {
        bytes[offset] = static_cast<std::byte>(value & 0xFF);
        bytes[offset + 1] = static_cast<std::byte>((value >> 8) & 0xFF);
    }

    void WriteU32(std::vector<std::byte>& bytes, std::size_t offset, std::uint32_t value)
    {
        for (std::size_t index = 0; index < 4; ++index)
        {
            bytes[offset + index] = static_cast<std::byte>((value >> (index * 8)) & 0xFF);
        }
    }

    std::vector<std::byte> MakeCoffObject(std::uint16_t machine, std::uint16_t sectionCount = 1)
    {
        std::vector<std::byte> bytes(20 + static_cast<std::size_t>(sectionCount) * 40);
        WriteU16(bytes, 0, machine);
        WriteU16(bytes, 2, sectionCount);
        return bytes;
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

    TEST_CLASS(FormatRouterTests)
    {
    public:
        TEST_METHOD(DetectsMzAndArchiveSignatures)
        {
            const std::array mz{ std::byte{ 0x4D }, std::byte{ 0x5A } };
            const auto mzResult = dumplib::DetectFormat(mz);
            Assert::IsTrue(mzResult.status == dumplib::DetectionStatus::Detected);
            Assert::IsTrue(mzResult.format == dumplib::FileFormat::Pe);

            const std::array archive{
                std::byte{ 0x21 }, std::byte{ 0x3C }, std::byte{ 0x61 }, std::byte{ 0x72 },
                std::byte{ 0x63 }, std::byte{ 0x68 }, std::byte{ 0x3E }, std::byte{ 0x0A }
            };
            const auto archiveResult = dumplib::DetectFormat(archive);
            Assert::IsTrue(archiveResult.status == dumplib::DetectionStatus::Detected);
            Assert::IsTrue(archiveResult.format == dumplib::FileFormat::CoffArchive);
        }

        TEST_METHOD(DetectsOmfTheadrAndLibraryHeader)
        {
            const std::array theadr{
                std::byte{ 0x80 }, std::byte{ 0x03 }, std::byte{ 0x00 },
                std::byte{ 0x01 }, std::byte{ 0x41 }, std::byte{ 0x00 }
            };
            const auto theadrResult = dumplib::DetectFormat(theadr);
            Assert::IsTrue(theadrResult.status == dumplib::DetectionStatus::Detected);
            Assert::IsTrue(theadrResult.format == dumplib::FileFormat::Omf);

            const std::array libraryHeader{
                std::byte{ 0xF0 }, std::byte{ 0x01 }, std::byte{ 0x00 }, std::byte{ 0x00 }
            };
            const auto libraryResult = dumplib::DetectFormat(libraryHeader);
            Assert::IsTrue(libraryResult.status == dumplib::DetectionStatus::Detected);
            Assert::IsTrue(libraryResult.format == dumplib::FileFormat::Omf);
        }

        TEST_METHOD(DetectsSupportedCoffMachineValues)
        {
            constexpr std::array<std::uint16_t, 12> machines{
                0x014C, 0x01C0, 0x01C2, 0x01C4, 0x0200, 0x8664,
                0xAA64, 0xA641, 0xA64E, 0x5032, 0x5064, 0x5128
            };

            for (const std::uint16_t machine : machines)
            {
                const auto bytes = MakeCoffObject(machine);
                const auto result = dumplib::DetectFormat(bytes);
                Assert::IsTrue(result.status == dumplib::DetectionStatus::Detected);
                Assert::IsTrue(result.format == dumplib::FileFormat::CoffObject);
                Assert::IsTrue(result.machine.has_value());
                Assert::AreEqual(static_cast<unsigned int>(machine),
                    static_cast<unsigned int>(result.machine.value()));
            }
        }

        TEST_METHOD(UnknownMachineIsNotClassifiedAsCoff)
        {
            const std::array bytes{ std::byte{ 0xAD }, std::byte{ 0xDE } };
            const auto result = dumplib::DetectFormat(bytes);

            Assert::IsTrue(result.status == dumplib::DetectionStatus::Unknown);
            Assert::IsTrue(result.format == dumplib::FileFormat::Unknown);
        }

        TEST_METHOD(TruncatedRecognizedSignaturesAreMalformed)
        {
            const std::array mzPrefix{ std::byte{ 0x4D } };
            const std::array archivePrefix{ std::byte{ 0x21 }, std::byte{ 0x3C }, std::byte{ 0x61 } };
            const std::array omfPrefix{ std::byte{ 0x80 }, std::byte{ 0x03 } };
            const std::array coffPrefix{ std::byte{ 0x4C }, std::byte{ 0x01 } };

            Assert::IsTrue(dumplib::DetectFormat(mzPrefix).status == dumplib::DetectionStatus::Malformed);
            Assert::IsTrue(dumplib::DetectFormat(archivePrefix).status == dumplib::DetectionStatus::Malformed);
            Assert::IsTrue(dumplib::DetectFormat(omfPrefix).status == dumplib::DetectionStatus::Malformed);
            Assert::IsTrue(dumplib::DetectFormat(coffPrefix).status == dumplib::DetectionStatus::Malformed);
        }

        TEST_METHOD(RejectsCoffSectionAndSymbolTablesOutsideInput)
        {
            std::vector<std::byte> missingSection(20);
            WriteU16(missingSection, 0, 0x014C);
            WriteU16(missingSection, 2, 1);
            Assert::IsTrue(dumplib::DetectFormat(missingSection).status == dumplib::DetectionStatus::Malformed);

            auto invalidSymbols = MakeCoffObject(0x8664);
            WriteU32(invalidSymbols, 8, 0xFFFFFFF0);
            WriteU32(invalidSymbols, 12, 1);
            Assert::IsTrue(dumplib::DetectFormat(invalidSymbols).status == dumplib::DetectionStatus::Malformed);
        }

        TEST_METHOD(RejectsOmfRecordWithInvalidDeclaredLength)
        {
            const std::array invalidLength{
                std::byte{ 0x80 }, std::byte{ 0x08 }, std::byte{ 0x00 }, std::byte{ 0x01 }
            };
            const auto result = dumplib::DetectFormat(invalidLength);

            Assert::IsTrue(result.status == dumplib::DetectionStatus::Malformed);
            Assert::IsTrue(result.format == dumplib::FileFormat::Omf);
        }

        TEST_METHOD(ReportsStableFormatNames)
        {
            Assert::IsTrue(dumplib::FormatName(dumplib::FileFormat::CoffObject) == "COFF object");
            Assert::IsTrue(dumplib::FormatName(dumplib::FileFormat::Unknown) == "Unknown");
        }
    };
}
