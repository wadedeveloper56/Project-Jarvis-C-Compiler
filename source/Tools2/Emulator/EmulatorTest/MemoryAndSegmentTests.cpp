#include "pch.h"
#include "CppUnitTest.h"
#include "MemoryBus.h"
#include "SegmentRegister.h"

#include <cstddef>
#include <cstdint>
#include <stdexcept>

using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace EmulatorTest
{
	TEST_CLASS(MemoryBusTests)
	{
	public:
		TEST_METHOD(DefaultMemorySizeIs16MiB)
		{
			const emulatorlib::MemoryBus memory;
			Assert::AreEqual(std::size_t{16u * 1024u * 1024u}, memory.size());
			Assert::IsFalse(memory.a20Enabled());
		}

		TEST_METHOD(ReadWriteValuesAreLittleEndian)
		{
			emulatorlib::MemoryBus memory;
			memory.write32(0x100, 0x12345678);

			Assert::AreEqual(std::uint8_t{0x78}, memory.read8(0x100));
			Assert::AreEqual(std::uint8_t{0x56}, memory.read8(0x101));
			Assert::AreEqual(std::uint16_t{0x5678}, memory.read16(0x100));
			Assert::AreEqual(std::uint32_t{0x12345678}, memory.read32(0x100));

			memory.write16(0x104, 0xABCD);
			Assert::AreEqual(std::uint8_t{0xCD}, memory.read8(0x104));
			Assert::AreEqual(std::uint8_t{0xAB}, memory.read8(0x105));
		}

		TEST_METHOD(A20GateMasksAddressBit20UntilEnabled)
		{
			emulatorlib::MemoryBus memory;
			memory.write8(0, 0x12);
			memory.write8(0x100000, 0x34);

			Assert::AreEqual(std::uint8_t{0x34}, memory.read8(0));
			Assert::AreEqual(std::uint8_t{0x34}, memory.read8(0x100000));

			memory.setA20Enabled(true);
			memory.write8(0x100000, 0x56);
			Assert::IsTrue(memory.a20Enabled());
			Assert::AreEqual(std::uint8_t{0x34}, memory.read8(0));
			Assert::AreEqual(std::uint8_t{0x56}, memory.read8(0x100000));
		}

		TEST_METHOD(MultiByteAccessAppliesA20GatePerByte)
		{
			emulatorlib::MemoryBus memory;
			memory.write16(0xFFFFF, 0xA1B2);

			Assert::AreEqual(std::uint8_t{0xB2}, memory.read8(0xFFFFF));
			Assert::AreEqual(std::uint8_t{0xA1}, memory.read8(0));
		}

		TEST_METHOD(AccessOutsideConfiguredMemoryThrows)
		{
			emulatorlib::MemoryBus memory(4);
			Assert::ExpectException<std::out_of_range>([&memory]() { static_cast<void>(memory.read32(1)); });
			Assert::ExpectException<std::out_of_range>([&memory]() { memory.write8(4, 0); });
		}
	};

	TEST_CLASS(SegmentRegisterTests)
	{
	public:
		TEST_METHOD(RealModeLoadPopulatesHiddenCache)
		{
			emulatorlib::SegmentRegister segment;
			segment.loadRealMode(0x1234);

			Assert::AreEqual(std::uint16_t{0x1234}, segment.selector());
			Assert::AreEqual(std::uint32_t{0x12340}, segment.base());
			Assert::AreEqual(std::uint32_t{0xFFFF}, segment.limit());
			Assert::IsFalse(segment.is_32bit());
			Assert::AreEqual(std::uint8_t{0x93}, segment.access());
			Assert::AreEqual(std::uint32_t{0x12360}, segment.translate(0x20, 2));
		}

		TEST_METHOD(ProtectedModeDescriptorUsesSameTranslationInterface)
		{
			emulatorlib::SegmentRegister realMode;
			emulatorlib::SegmentRegister protectedMode;
			realMode.loadRealMode(0x1000);
			protectedMode.loadDescriptor(0x1000, 0x10000, 0xFFFF, false, 0x93);

			Assert::AreEqual(realMode.translate(0x321, 4), protectedMode.translate(0x321, 4));

			protectedMode.loadDescriptor(0x08, 0x00400000, 0xFFFFFFFF, true, 0x93);
			Assert::IsTrue(protectedMode.is_32bit());
			Assert::AreEqual(std::uint32_t{0x00500000}, protectedMode.translate(0x00100000));
		}

		TEST_METHOD(SegmentLimitAndAccessAttributesAreEnforced)
		{
			emulatorlib::SegmentRegister segment;
			segment.loadDescriptor(0x08, 0x1000, 0xFFFF, false, 0x93);
			Assert::ExpectException<std::out_of_range>([&segment]() { static_cast<void>(segment.translate(0xFFFF, 2)); });

			segment.loadDescriptor(0x10, 0, 0xFFFF, true, 0x9B);
			Assert::ExpectException<std::runtime_error>([&segment]() { static_cast<void>(segment.translate(0, 1, emulatorlib::SegmentOperation::Write)); });
			Assert::AreEqual(std::uint32_t{0}, segment.translate(0, 1, emulatorlib::SegmentOperation::Execute));

			segment.loadDescriptor(0x18, 0, 0xFFFF, true, 0x13);
			Assert::ExpectException<std::runtime_error>([&segment]() { static_cast<void>(segment.translate(0)); });
		}

		TEST_METHOD(ZeroWidthSegmentAccessIsRejected)
		{
			emulatorlib::SegmentRegister segment;
			segment.loadRealMode(0);
			Assert::ExpectException<std::invalid_argument>([&segment]() { static_cast<void>(segment.translate(0, 0)); });
		}
	};
}
