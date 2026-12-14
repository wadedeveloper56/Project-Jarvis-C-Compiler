#include "pch.h"
#include "CppUnitTest.h"

#include <dumplib/dumplib.hpp>

#include <algorithm>
#include <array>
#include <cstdint>
#include <initializer_list>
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

    void WriteText(std::vector<std::byte>& bytes, std::size_t offset, std::string_view value)
    {
        for (std::size_t index = 0; index < value.size(); ++index)
        {
            bytes[offset + index] = static_cast<std::byte>(value[index]);
        }
    }

    std::vector<std::byte> MakeCoffObject(std::uint16_t machine, std::uint16_t sectionCount = 1)
    {
        std::vector<std::byte> bytes(20 + static_cast<std::size_t>(sectionCount) * 40);
        WriteU16(bytes, 0, machine);
        WriteU16(bytes, 2, sectionCount);
        return bytes;
    }

    std::vector<std::byte> MakePeImage(bool pe32Plus, bool withOverlay = false)
    {
        const std::size_t optionalSize = pe32Plus ? 112 : 96;
        const std::size_t sectionOffset = 88 + optionalSize;
        const std::size_t dataOffset = sectionOffset + 40;
        std::vector<std::byte> bytes(dataOffset + 2 + (withOverlay ? 1 : 0));
        WriteText(bytes, 0, "MZ");
        WriteU32(bytes, 60, 64);
        WriteU32(bytes, 64, 0x00004550);
        WriteU16(bytes, 68, pe32Plus ? 0x8664 : 0x014C);
        WriteU16(bytes, 70, 1);
        WriteU16(bytes, 84, static_cast<std::uint16_t>(optionalSize));
        WriteU16(bytes, 88, pe32Plus ? 0x020B : 0x010B);
        WriteU32(bytes, 88 + 60, static_cast<std::uint32_t>(dataOffset));
        WriteU32(bytes, 88 + (pe32Plus ? 108 : 92), 0);
        WriteText(bytes, sectionOffset, ".text");
        WriteU32(bytes, sectionOffset + 8, 2);
        WriteU32(bytes, sectionOffset + 12, 0x1000);
        WriteU32(bytes, sectionOffset + 16, 2);
        WriteU32(bytes, sectionOffset + 20, static_cast<std::uint32_t>(dataOffset));
        bytes[dataOffset] = std::byte{ 0x41 };
        bytes[dataOffset + 1] = std::byte{ 0x42 };
        if (withOverlay)
        {
            bytes[dataOffset + 2] = std::byte{ 0x5A };
        }
        return bytes;
    }

    std::vector<std::byte> MakeArchiveMember(std::string_view name, std::span<const std::byte> payload)
    {
        std::vector<std::byte> member(60 + payload.size() + (payload.size() & 1), std::byte{ ' ' });
        WriteText(member, 0, name);
        const std::string size = std::to_string(payload.size());
        WriteText(member, 48, size);
        WriteText(member, 58, "`\n");
        std::copy(payload.begin(), payload.end(), member.begin() + 60);
        if ((payload.size() & 1) != 0)
        {
            member.back() = std::byte{ '\n' };
        }
        return member;
    }

    std::vector<std::byte> MakeArchive(const std::vector<std::vector<std::byte>>& members)
    {
        std::vector<std::byte> archive;
        constexpr std::string_view signature = "!<arch>\n";
        for (const char character : signature)
        {
            archive.push_back(static_cast<std::byte>(character));
        }
        for (const auto& member : members)
        {
            archive.insert(archive.end(), member.begin(), member.end());
        }
        return archive;
    }

    void WriteBigEndianU32(std::vector<std::byte>& bytes, std::size_t offset, std::uint32_t value)
    {
        bytes[offset] = static_cast<std::byte>((value >> 24) & 0xFF);
        bytes[offset + 1] = static_cast<std::byte>((value >> 16) & 0xFF);
        bytes[offset + 2] = static_cast<std::byte>((value >> 8) & 0xFF);
        bytes[offset + 3] = static_cast<std::byte>(value & 0xFF);
    }

    std::vector<std::byte> MakeEmptyCoffObject()
    {
        std::vector<std::byte> bytes(20);
        WriteU16(bytes, 0, 0x014C);
        return bytes;
    }

    std::vector<std::byte> MakeOmfRecord(std::uint8_t type, std::span<const std::byte> payload)
    {
        const auto length = static_cast<std::uint16_t>(payload.size() + 1);
        std::vector<std::byte> record(payload.size() + 4);
        record[0] = static_cast<std::byte>(type);
        WriteU16(record, 1, length);
        std::copy(payload.begin(), payload.end(), record.begin() + 3);
        std::uint8_t sum = 0;
        for (std::size_t index = 0; index + 1 < record.size(); ++index)
        {
            sum = static_cast<std::uint8_t>(sum + std::to_integer<std::uint8_t>(record[index]));
        }
        record.back() = static_cast<std::byte>(static_cast<std::uint8_t>(0 - sum));
        return record;
    }

    std::vector<std::byte> MakeOmfRecords(std::initializer_list<std::vector<std::byte>> records)
    {
        std::vector<std::byte> bytes;
        for (const auto& record : records)
        {
            bytes.insert(bytes.end(), record.begin(), record.end());
        }
        return bytes;
    }
}

namespace DumpTest
{
    TEST_CLASS(DriverTests)
    {
    public:
        TEST_METHOD(NoArgumentsPrintsDetailedUsage)
        {
            char executable[] = "dump";
            char* arguments[]{ executable };
            std::ostringstream output;
            std::ostringstream error;

            const int exitCode = dumplib::Driver::run(1, arguments, output, error);

            Assert::AreEqual(2, exitCode);
            Assert::IsTrue(output.str().find("Dump -- a file info dump facility v1.00.00 (C) Copyright 2025-2026 Christopher D. Wade.") != std::string::npos);
            Assert::IsTrue(error.str().find("Usage: dump <file>") != std::string::npos);
            Assert::IsTrue(error.str().find("Parameters:") != std::string::npos);
            Assert::IsTrue(error.str().find("Supported formats:") != std::string::npos);
            Assert::IsTrue(error.str().find("Exit codes:") != std::string::npos);
        }

        TEST_METHOD(BannerPrintsBeforeFileLoadErrors)
        {
            char executable[] = "dump";
            char missingFile[] = "missing-dump-banner-fixture.bin";
            char* arguments[]{ executable, missingFile };
            std::ostringstream output;
            std::ostringstream error;

            const int exitCode = dumplib::Driver::run(2, arguments, output, error);

            Assert::AreEqual(1, exitCode);
            Assert::IsTrue(output.str().starts_with("Dump -- a file info dump facility v1.00.00"));
            Assert::IsTrue(error.str().starts_with("error:"));
        }
    };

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

    TEST_CLASS(CoffPeParserTests)
    {
    public:
        TEST_METHOD(ParsesCoffSectionAndDumpsRawDataAtFileOffset)
        {
            auto bytes = MakeCoffObject(0x014C);
            WriteText(bytes, 20, ".text");
            WriteU32(bytes, 20 + 16, 2);
            WriteU32(bytes, 20 + 20, static_cast<std::uint32_t>(bytes.size()));
            bytes.push_back(std::byte{ 0x43 });
            bytes.push_back(std::byte{ 0x44 });

            std::ostringstream output;
            const auto result = dumplib::ParseCoffPe(bytes, output);

            Assert::IsTrue(result.status == dumplib::ParseStatus::Success);
            Assert::IsTrue(output.str().find("Section data: .text") != std::string::npos);
            Assert::IsTrue(output.str().find("0000003C  43 44") != std::string::npos);
        }

        TEST_METHOD(ParsesPe32AndReportsOverlay)
        {
            const auto bytes = MakePeImage(false, true);
            std::ostringstream output;
            const auto result = dumplib::ParseCoffPe(bytes, output);

            Assert::IsTrue(result.status == dumplib::ParseStatus::Success);
            Assert::IsTrue(output.str().find("Optional Header: PE32") != std::string::npos);
            Assert::IsTrue(output.str().find("Overlay: offset 226 size 1") != std::string::npos);
            Assert::IsTrue(output.str().find("000000E2  5A") != std::string::npos);
        }

        TEST_METHOD(ParsesPe32Plus)
        {
            const auto bytes = MakePeImage(true);
            std::ostringstream output;
            const auto result = dumplib::ParseCoffPe(bytes, output);

            Assert::IsTrue(result.status == dumplib::ParseStatus::Success);
            Assert::IsTrue(output.str().find("Optional Header: PE32+") != std::string::npos);
        }

        TEST_METHOD(RejectsCoffSectionDataOutsideInput)
        {
            auto bytes = MakeCoffObject(0x014C);
            WriteU32(bytes, 20 + 16, 4);
            WriteU32(bytes, 20 + 20, static_cast<std::uint32_t>(bytes.size()));
            std::ostringstream output;

            const auto result = dumplib::ParseCoffPe(bytes, output);

            Assert::IsTrue(result.status == dumplib::ParseStatus::Malformed);
        }
    };

    TEST_CLASS(CoffArchiveParserTests)
    {
    public:
        TEST_METHOD(ParsesObjectMemberAndLongNameTableWithOddPadding)
        {
            const auto object = MakeEmptyCoffObject();
            const std::string longName = "very_long_object_name.obj/\n";
            const auto names = std::span(reinterpret_cast<const std::byte*>(longName.data()), longName.size());
            const auto archive = MakeArchive({
                MakeArchiveMember("//", names),
                MakeArchiveMember("/0", object)
            });
            std::ostringstream output;

            const auto result = dumplib::ParseCoffArchive(archive, output);

            Assert::IsTrue(result.status == dumplib::ParseStatus::Success);
            Assert::IsTrue(output.str().find("Member: very_long_object_name.obj") != std::string::npos);
            Assert::IsTrue(output.str().find("Object member: very_long_object_name.obj") != std::string::npos);
        }

        TEST_METHOD(ParsesFirstAndSecondLinkerMembers)
        {
            std::vector<std::byte> first(10);
            WriteBigEndianU32(first, 0, 1);
            WriteBigEndianU32(first, 4, static_cast<std::uint32_t>(8 + 60 + first.size() + (first.size() & 1)));
            first[8] = std::byte{ 's' };
            first[9] = std::byte{ 0 };

            const std::size_t secondMemberHeader = 8 + 60 + first.size();
            std::vector<std::byte> second(16);
            WriteU32(second, 0, 1);
            WriteU32(second, 4, static_cast<std::uint32_t>(secondMemberHeader));
            WriteU32(second, 8, 1);
            WriteU16(second, 12, 1);
            second[14] = std::byte{ 's' };
            second[15] = std::byte{ 0 };
            const auto object = MakeEmptyCoffObject();
            const auto secondMember = MakeArchiveMember("/", second);
            const std::size_t objectHeader = 8 + (60 + first.size()) + (first.size() & 1) + secondMember.size();
            WriteBigEndianU32(first, 4, static_cast<std::uint32_t>(objectHeader));
            const auto archive = MakeArchive({
                MakeArchiveMember("/", first), secondMember, MakeArchiveMember("obj/", object)
            });
            std::ostringstream output;

            const auto result = dumplib::ParseCoffArchive(archive, output);

            Assert::IsTrue(result.status == dumplib::ParseStatus::Success);
            Assert::IsTrue(output.str().find("First linker member: 1 symbols") != std::string::npos);
            Assert::IsTrue(output.str().find("Second linker member: 1 members, 1 symbols") != std::string::npos);
        }

        TEST_METHOD(RejectsInvalidMemberTrailerAndBounds)
        {
            const auto payload = MakeEmptyCoffObject();
            auto invalidTrailer = MakeArchive({ MakeArchiveMember("obj/", payload) });
            invalidTrailer[8 + 58] = std::byte{ '!' };
            std::ostringstream output;
            Assert::IsTrue(dumplib::ParseCoffArchive(invalidTrailer, output).status == dumplib::ParseStatus::Malformed);

            auto invalidSize = MakeArchive({ MakeArchiveMember("obj/", payload) });
            WriteText(invalidSize, 8 + 48, "9999999999");
            std::ostringstream secondOutput;
            Assert::IsTrue(dumplib::ParseCoffArchive(invalidSize, secondOutput).status == dumplib::ParseStatus::Malformed);
        }

        TEST_METHOD(RejectsInvalidLongNameReference)
        {
            const std::string nameTable = "short.obj/\n";
            const auto names = std::span(reinterpret_cast<const std::byte*>(nameTable.data()), nameTable.size());
            const auto object = MakeEmptyCoffObject();
            const auto archive = MakeArchive({ MakeArchiveMember("//", names), MakeArchiveMember("/99", object) });
            std::ostringstream output;

            const auto result = dumplib::ParseCoffArchive(archive, output);

            Assert::IsTrue(result.status == dumplib::ParseStatus::Malformed);
        }
    };

    TEST_CLASS(OmfParserTests)
    {
    public:
        TEST_METHOD(ParsesTheadrLnamesExtdefAndModend)
        {
            const std::array theadr{ std::byte{ 0x05 }, std::byte{ 'm' }, std::byte{ 'o' }, std::byte{ 'd' },
                std::byte{ 'u' }, std::byte{ 'l' } };
            const std::array names{ std::byte{ 0x03 }, std::byte{ 's' }, std::byte{ 'e' }, std::byte{ 'g' } };
            const std::array external{ std::byte{ 0x01 }, std::byte{ 'x' }, std::byte{ 0x01 } };
            const std::array modend{ std::byte{ 0x00 } };
            const auto bytes = MakeOmfRecords({ MakeOmfRecord(0x80, theadr), MakeOmfRecord(0x96, names),
                MakeOmfRecord(0x8C, external), MakeOmfRecord(0x8A, modend) });
            std::ostringstream output;

            const auto result = dumplib::ParseOmf(bytes, output);

            Assert::IsTrue(result.status == dumplib::ParseStatus::Success);
            Assert::IsTrue(output.str().find("Module name: modul") != std::string::npos);
            Assert::IsTrue(output.str().find("Record: LNAMES") != std::string::npos);
            Assert::IsTrue(output.str().find("Record: EXTDEF") != std::string::npos);
        }

        TEST_METHOD(ParsesThirtyTwoBitRecordsAndDumpsLedataAtFileOffset)
        {
            const std::array segdef{ std::byte{ 0x00 }, std::byte{ 0x00 }, std::byte{ 0x00 }, std::byte{ 0x01 } };
            const std::array pubdef{ std::byte{ 0x00 }, std::byte{ 0x00 }, std::byte{ 0x00 }, std::byte{ 0x00 },
                std::byte{ 0x01 }, std::byte{ 'p' }, std::byte{ 0x01 }, std::byte{ 0x00 }, std::byte{ 0x00 }, std::byte{ 0x00 } };
            const std::array ledata{ std::byte{ 0x01 }, std::byte{ 0x00 }, std::byte{ 0x00 }, std::byte{ 0x00 },
                std::byte{ 0x00 }, std::byte{ 0x41 }, std::byte{ 0x42 } };
            const std::array fixupp{ std::byte{ 0x00 } };
            const std::array modend{ std::byte{ 0x00 } };
            const auto bytes = MakeOmfRecords({ MakeOmfRecord(0x99, segdef), MakeOmfRecord(0x91, pubdef),
                MakeOmfRecord(0xA1, ledata), MakeOmfRecord(0x9D, fixupp), MakeOmfRecord(0x8B, modend) });
            std::ostringstream output;

            const auto result = dumplib::ParseOmf(bytes, output);

            Assert::IsTrue(result.status == dumplib::ParseStatus::Success);
            Assert::IsTrue(output.str().find("Record: SEGDEF32") != std::string::npos);
            Assert::IsTrue(output.str().find("Record: PUBDEF32") != std::string::npos);
            Assert::IsTrue(output.str().find("Record: LEDATA32") != std::string::npos);
            Assert::IsTrue(output.str().find("0000001E  41 42") != std::string::npos);
        }

        TEST_METHOD(ParsesSixteenBitLedataAndLidataPayloads)
        {
            const std::array ledata{ std::byte{ 0x01 }, std::byte{ 0x34 }, std::byte{ 0x12 }, std::byte{ 0x41 } };
            const std::array lidata{ std::byte{ 0x01 }, std::byte{ 0x00 }, std::byte{ 0x00 },
                std::byte{ 0x01 }, std::byte{ 0x01 }, std::byte{ 'Z' } };
            const auto bytes = MakeOmfRecords({ MakeOmfRecord(0xA0, ledata), MakeOmfRecord(0xA2, lidata) });
            std::ostringstream output;

            const auto result = dumplib::ParseOmf(bytes, output);

            Assert::IsTrue(result.status == dumplib::ParseStatus::Success);
            Assert::IsTrue(output.str().find("Record: LEDATA ") != std::string::npos);
            Assert::IsTrue(output.str().find("00000006  41") != std::string::npos);
            Assert::IsTrue(output.str().find("LIDATA encoded payload") != std::string::npos);
        }

        TEST_METHOD(RejectsBadChecksumAndTruncatedRecord)
        {
            const std::array payload{ std::byte{ 0x01 }, std::byte{ 'm' } };
            auto invalidChecksum = MakeOmfRecord(0x80, payload);
            invalidChecksum.back() ^= std::byte{ 0x01 };
            std::ostringstream output;
            Assert::IsTrue(dumplib::ParseOmf(invalidChecksum, output).status == dumplib::ParseStatus::Malformed);

            auto truncated = MakeOmfRecord(0x80, payload);
            truncated.pop_back();
            std::ostringstream truncatedOutput;
            Assert::IsTrue(dumplib::ParseOmf(truncated, truncatedOutput).status == dumplib::ParseStatus::Malformed);
        }

        TEST_METHOD(RejectsMalformedNameAndReportsUnknownRecordPayload)
        {
            const std::array invalidNames{ std::byte{ 0x05 }, std::byte{ 'x' } };
            std::ostringstream invalidOutput;
            Assert::IsTrue(dumplib::ParseOmf(MakeOmfRecord(0x96, invalidNames), invalidOutput).status == dumplib::ParseStatus::Malformed);

            const std::array unknown{ std::byte{ 0xAB }, std::byte{ 0xCD } };
            std::ostringstream unknownOutput;
            const auto result = dumplib::ParseOmf(MakeOmfRecord(0x70, unknown), unknownOutput);
            Assert::IsTrue(result.status == dumplib::ParseStatus::Success);
            Assert::IsTrue(unknownOutput.str().find("Unknown record payload at file offset 3") != std::string::npos);
            Assert::IsTrue(unknownOutput.str().find("Record: Unknown") != std::string::npos);
        }
    };
}
