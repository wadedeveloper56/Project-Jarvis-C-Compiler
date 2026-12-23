#include <CppUnitTest.h>
#include <jwlink2/io/ByteStream.h>
#include <jwlink2/io/Checksum.h>
#include <jwlink2/io/FormatHeaders.h>
#include <jwlink2/ir/LinkerContext.h>

#include <array>
#include <limits>

using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace jwlink2::tests
{
	TEST_CLASS(BinaryUtilityTests)
	{
	public:
		TEST_METHOD(ReaderAndWriterRoundTripMixedEndianness)
		{
			io::ByteWriter writer;
			writer.write_u8(0xAB);
			writer.write_u16_le(0x1234);
			writer.write_u16_be(0x5678);
			writer.write_u32_le(0x89ABCDEF);
			writer.write_u32_be(0x12345678);
			writer.write_u64_le(0x0123456789ABCDEFULL);
			writer.write_u64_be(0xFEDCBA9876543210ULL);

			io::ByteReader reader(writer.bytes());
			std::uint8_t u8 = 0;
			std::uint16_t u16 = 0;
			std::uint16_t u16_be = 0;
			std::uint32_t u32_le = 0;
			std::uint32_t u32 = 0;
			std::uint64_t u64 = 0;
			std::uint64_t u64_be = 0;
			Assert::IsTrue(reader.read_u8(u8));
			Assert::IsTrue(reader.read_u16_le(u16));
			Assert::IsTrue(reader.read_u16_be(u16_be));
			Assert::IsTrue(reader.read_u32_le(u32_le));
			Assert::IsTrue(reader.read_u32_be(u32));
			Assert::IsTrue(reader.read_u64_le(u64));
			Assert::IsTrue(reader.read_u64_be(u64_be));
			Assert::IsTrue(reader.at_end());
			Assert::AreEqual(std::uint8_t{0xAB}, u8);
			Assert::AreEqual(std::uint16_t{0x1234}, u16);
			Assert::AreEqual(std::uint16_t{0x5678}, u16_be);
			Assert::AreEqual(std::uint32_t{0x89ABCDEF}, u32_le);
			Assert::AreEqual(std::uint32_t{0x12345678}, u32);
			Assert::AreEqual(std::uint64_t{0x0123456789ABCDEFULL}, u64);
			Assert::AreEqual(std::uint64_t{0xFEDCBA9876543210ULL}, u64_be);
		}

		TEST_METHOD(ReaderRejectsOutOfBoundsWithoutAdvancing)
		{
			const std::array<std::byte, 1> bytes{std::byte{0x7F}};
			io::ByteReader reader(bytes);
			std::uint16_t value = 0;
			Assert::IsFalse(reader.read_u16_le(value));
			Assert::AreEqual(std::uint64_t{0}, reader.position());
			Assert::IsFalse(reader.seek(2));
			Assert::IsTrue(reader.skip(1));
			Assert::IsFalse(reader.skip(1));
		}

		TEST_METHOD(ReaderCanReturnBoundedByteSpans)
		{
			const std::array<std::byte, 3> bytes{std::byte{1}, std::byte{2}, std::byte{3}};
			io::ByteReader reader(bytes);
			std::span<const std::byte> part;
			Assert::IsTrue(reader.read_bytes(2, part));
			Assert::AreEqual(std::size_t{2}, part.size());
			Assert::AreEqual(std::uint8_t{2}, std::to_integer<std::uint8_t>(part[1]));
			Assert::IsFalse(reader.read_bytes(2, part));
			Assert::AreEqual(std::uint64_t{2}, reader.position());
		}

		TEST_METHOD(WriterPatchAndPaddingAreBoundsChecked)
		{
			io::ByteWriter writer;
			writer.write_u32_le(0);
			Assert::IsTrue(writer.patch_u32_le(0, 0xA1B2C3D4));
			Assert::IsFalse(writer.patch_u64_le(0, 1));
			Assert::IsTrue(writer.write_padding(2, std::byte{0xEE}));
			Assert::IsFalse(writer.write_padding((std::numeric_limits<std::uint64_t>::max)(), std::byte{0xEE}));
			const auto bytes = writer.bytes();
			Assert::AreEqual(std::uint8_t{0xD4}, std::to_integer<std::uint8_t>(bytes[0]));
			Assert::AreEqual(std::uint8_t{0xA1}, std::to_integer<std::uint8_t>(bytes[3]));
			Assert::AreEqual(std::uint8_t{0xEE}, std::to_integer<std::uint8_t>(bytes[5]));
		}

		TEST_METHOD(PeChecksumMatchesKnownVectorAndIgnoresChecksumField)
		{
			const std::array<std::byte, 6> image{
				std::byte{0x01}, std::byte{0x02}, std::byte{0xAA}, std::byte{0xBB}, std::byte{0xCC}, std::byte{0x00}};
			const auto checksum = io::compute_pe_checksum(image, 2);
			Assert::IsTrue(checksum.has_value());
			Assert::AreEqual(std::uint32_t{0x0207}, *checksum);
		}

		TEST_METHOD(PeChecksumRejectsInvalidChecksumField)
		{
			const std::array<std::byte, 6> image{};
			Assert::IsFalse(io::compute_pe_checksum(image, 3).has_value());
			Assert::IsFalse(io::compute_pe_checksum(image, 4).has_value());
		}

		TEST_METHOD(PackedHeaderSizesAndCoreIrAreStable)
		{
			static_assert(sizeof(io::DosMzHeader) == 64);
			static_assert(sizeof(io::CoffFileHeader) == 20);
			static_assert(sizeof(io::CoffSectionHeader) == 40);
			static_assert(sizeof(io::CoffRelocationHeader) == 10);
			static_assert(sizeof(io::CoffSymbolHeader) == 18);
			static_assert(sizeof(io::CoffArchiveMemberHeader) == 60);
			static_assert(sizeof(io::CoffImportObjectHeader) == 20);
			static_assert(sizeof(io::OmfRecordHeader) == 3);
			static_assert(sizeof(io::PeDosStub) == 0x80);
			static_assert(sizeof(io::PeSignature) == 4);
			static_assert(sizeof(io::Pe32OptionalHeader) == 224);
			static_assert(sizeof(io::Pe32PlusOptionalHeader) == 240);
			static_assert(sizeof(io::PeSectionHeader) == 40);

			LinkerContext context;
			context.options.machine = TargetMachine::X64;
			context.options.output_kind = OutputKind::Dll;
			context.options.subsystem = SubsystemMode::Gui;
			context.options.format = BinaryFormat::Pe32Plus;
			InputModule module;
			module.machine = TargetMachine::X64;
			Section section;
			section.name = ".text";
			section.alignment = 16;
			section.characteristics = 0x60000020;
			module.sections.push_back(section);
			module.symbols.push_back({"entry", SymbolBinding::Global, SectionId{0}, 0, 0});
			context.modules.push_back(module);

			Assert::AreEqual(std::size_t{1}, context.modules.size());
			Assert::AreEqual(std::string(".text"), context.modules[0].sections[0].name);
			Assert::AreEqual(std::string("entry"), context.modules[0].symbols[0].name);
		}
	};
}
