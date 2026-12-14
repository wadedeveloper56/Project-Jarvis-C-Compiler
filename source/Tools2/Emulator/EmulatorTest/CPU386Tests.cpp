#include "pch.h"
#include "CppUnitTest.h"
#include "CPU386.h"

#include <array>
#include <cstdint>
#include <stdexcept>

using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace EmulatorTest
{
	TEST_CLASS(CPU386RegisterTests)
	{
	public:
		TEST_METHOD(RegisterViewsShareThirtyTwoBitStorage)
		{
			emulatorlib::CPU386 cpu;
			cpu.write32(emulatorlib::Gpr32::Eax, 0x12345678);

			Assert::AreEqual(std::uint32_t{0x12345678}, cpu.read32(emulatorlib::Gpr32::Eax));
			Assert::AreEqual(std::uint16_t{0x5678}, cpu.read16(emulatorlib::Gpr32::Eax));
			Assert::AreEqual(std::uint8_t{0x78}, cpu.read8(emulatorlib::Gpr8::Al));
			Assert::AreEqual(std::uint8_t{0x56}, cpu.read8(emulatorlib::Gpr8::Ah));

			cpu.write16(emulatorlib::Gpr32::Eax, 0xABCD);
			Assert::AreEqual(std::uint32_t{0x1234ABCD}, cpu.read32(emulatorlib::Gpr32::Eax));
			cpu.write8(emulatorlib::Gpr8::Ah, 0xEF);
			Assert::AreEqual(std::uint32_t{0x1234EFCD}, cpu.read32(emulatorlib::Gpr32::Eax));
		}

		TEST_METHOD(ControlAndDescriptorRegistersAreStored)
		{
			emulatorlib::CPU386 cpu;
			cpu.setEip(0x12345678);
			cpu.setEflags(0x202);
			cpu.setControlRegister(0, 0x80000001);
			cpu.setControlRegister(3, 0x00123000);
			cpu.setGdtr({0x003F, 0x00001000});
			cpu.setIdtr({0x07FF, 0x00002000});

			Assert::AreEqual(std::uint32_t{0x12345678}, cpu.eip());
			Assert::AreEqual(std::uint32_t{0x202}, cpu.eflags());
			Assert::AreEqual(std::uint32_t{0x80000001}, cpu.controlRegister(0));
			Assert::AreEqual(std::uint32_t{0x00123000}, cpu.controlRegister(3));
			Assert::AreEqual(std::uint16_t{0x003F}, cpu.gdtr().limit);
			Assert::AreEqual(std::uint32_t{0x00001000}, cpu.gdtr().base);
			Assert::AreEqual(std::uint16_t{0x07FF}, cpu.idtr().limit);
			Assert::AreEqual(std::uint32_t{0x00002000}, cpu.idtr().base);
		}

		TEST_METHOD(InvalidControlRegisterIndexThrows)
		{
			emulatorlib::CPU386 cpu;
			Assert::ExpectException<std::out_of_range>([&cpu]() { static_cast<void>(cpu.controlRegister(4)); });
		}
	};

	TEST_CLASS(CPU386PrefixTests)
	{
	public:
		TEST_METHOD(SizeOverridesToggleSixteenBitDefaults)
		{
			emulatorlib::CPU386 cpu;
			const std::array<std::uint8_t, 3> instruction{0x66, 0x67, 0x90};
			const auto sizes = cpu.decodePrefixes(instruction, false, false);

			Assert::IsTrue(sizes.operand32);
			Assert::IsTrue(sizes.address32);
			Assert::AreEqual(std::size_t{2}, sizes.opcodeOffset);
		}

		TEST_METHOD(SizeOverridesToggleThirtyTwoBitDefaults)
		{
			emulatorlib::CPU386 cpu;
			const std::array<std::uint8_t, 4> instruction{0xF3, 0x66, 0x67, 0x90};
			const auto sizes = cpu.decodePrefixes(instruction, true, true);

			Assert::IsFalse(sizes.operand32);
			Assert::IsFalse(sizes.address32);
			Assert::AreEqual(std::size_t{3}, sizes.opcodeOffset);
		}

		TEST_METHOD(PrefixOnlyInstructionIsRejected)
		{
			emulatorlib::CPU386 cpu;
			const std::array<std::uint8_t, 2> instruction{0x66, 0x67};
			Assert::ExpectException<std::out_of_range>([&cpu, &instruction]() { static_cast<void>(cpu.decodePrefixes(instruction, false, false)); });
		}
	};

	TEST_CLASS(ModRM16DecodeTests)
	{
	public:
		TEST_METHOD(RegisterIndirectAndDirectAddressingDecode)
		{
			emulatorlib::CPU386 cpu;
			cpu.write16(emulatorlib::Gpr32::Ebx, 0x1000);
			cpu.write16(emulatorlib::Gpr32::Esi, 0x0010);
			cpu.write16(emulatorlib::Gpr32::Ebp, 0x2000);
			cpu.write16(emulatorlib::Gpr32::Edi, 0x0030);

			const std::array<std::uint8_t, 1> bxSi{0x00};
			const auto bxSiResult = cpu.decodeModRM(bxSi, false);
			Assert::AreEqual(std::uint32_t{0x1010}, bxSiResult.effectiveOffset);
			Assert::AreEqual(static_cast<std::uint8_t>(emulatorlib::SegmentRegisterId::Ds), static_cast<std::uint8_t>(bxSiResult.defaultSegment));
			Assert::AreEqual(std::size_t{1}, bxSiResult.bytesConsumed);

			const std::array<std::uint8_t, 1> bpDi{0x03};
			const auto bpDiResult = cpu.decodeModRM(bpDi, false);
			Assert::AreEqual(std::uint32_t{0x2030}, bpDiResult.effectiveOffset);
			Assert::AreEqual(static_cast<std::uint8_t>(emulatorlib::SegmentRegisterId::Ss), static_cast<std::uint8_t>(bpDiResult.defaultSegment));

			const std::array<std::uint8_t, 3> direct{0x06, 0x34, 0x12};
			const auto directResult = cpu.decodeModRM(direct, false);
			Assert::AreEqual(std::uint32_t{0x1234}, directResult.effectiveOffset);
			Assert::AreEqual(static_cast<std::uint8_t>(emulatorlib::SegmentRegisterId::Ds), static_cast<std::uint8_t>(directResult.defaultSegment));
			Assert::AreEqual(std::size_t{3}, directResult.bytesConsumed);
		}

		TEST_METHOD(SignedDisplacementsWrapToSixteenBits)
		{
			emulatorlib::CPU386 cpu;
			cpu.write16(emulatorlib::Gpr32::Ebp, 0x0008);
			const std::array<std::uint8_t, 2> bpMinus16{0x46, 0xF0};
			const auto result = cpu.decodeModRM(bpMinus16, false);

			Assert::AreEqual(std::uint32_t{0xFFF8}, result.effectiveOffset);
			Assert::AreEqual(static_cast<std::uint8_t>(emulatorlib::SegmentRegisterId::Ss), static_cast<std::uint8_t>(result.defaultSegment));
			Assert::AreEqual(std::size_t{2}, result.bytesConsumed);

			cpu.write16(emulatorlib::Gpr32::Ebx, 0x1000);
			const std::array<std::uint8_t, 3> bxMinus1{0x87, 0xFF, 0xFF};
			const auto wordDisplacement = cpu.decodeModRM(bxMinus1, false);
			Assert::AreEqual(std::uint32_t{0x0FFF}, wordDisplacement.effectiveOffset);
			Assert::AreEqual(std::size_t{3}, wordDisplacement.bytesConsumed);
		}

		TEST_METHOD(AllSixteenBitBaseIndexFormsDecode)
		{
			emulatorlib::CPU386 cpu;
			cpu.write16(emulatorlib::Gpr32::Ebx, 0x0100);
			cpu.write16(emulatorlib::Gpr32::Ebp, 0x0200);
			cpu.write16(emulatorlib::Gpr32::Esi, 0x0010);
			cpu.write16(emulatorlib::Gpr32::Edi, 0x0020);

			struct ExpectedAddress
			{
				std::uint8_t rm;
				std::uint32_t offset;
				emulatorlib::SegmentRegisterId segment;
			};
			const std::array<ExpectedAddress, 8> expected{{
				{0, 0x0110, emulatorlib::SegmentRegisterId::Ds},
				{1, 0x0120, emulatorlib::SegmentRegisterId::Ds},
				{2, 0x0210, emulatorlib::SegmentRegisterId::Ss},
				{3, 0x0220, emulatorlib::SegmentRegisterId::Ss},
				{4, 0x0010, emulatorlib::SegmentRegisterId::Ds},
				{5, 0x0020, emulatorlib::SegmentRegisterId::Ds},
				{6, 0x0200, emulatorlib::SegmentRegisterId::Ss},
				{7, 0x0100, emulatorlib::SegmentRegisterId::Ds}
			}};

			for (const ExpectedAddress& item : expected)
			{
				const std::array<std::uint8_t, 2> encoded{static_cast<std::uint8_t>(0x40u | item.rm), 0};
				const auto result = cpu.decodeModRM(encoded, false);
				Assert::AreEqual(item.offset, result.effectiveOffset);
				Assert::AreEqual(static_cast<std::uint8_t>(item.segment), static_cast<std::uint8_t>(result.defaultSegment));
			}
		}
	};

	TEST_CLASS(ModRM32DecodeTests)
	{
	public:
		TEST_METHOD(BaseIndexScaleAndDefaultSegmentsDecode)
		{
			emulatorlib::CPU386 cpu;
			cpu.write32(emulatorlib::Gpr32::Eax, 0x1000);
			cpu.write32(emulatorlib::Gpr32::Ecx, 3);
			cpu.write32(emulatorlib::Gpr32::Esp, 0x8000);

			const std::array<std::uint8_t, 1> eax{0x00};
			const auto eaxResult = cpu.decodeModRM(eax, true);
			Assert::AreEqual(std::uint32_t{0x1000}, eaxResult.effectiveOffset);
			Assert::AreEqual(static_cast<std::uint8_t>(emulatorlib::SegmentRegisterId::Ds), static_cast<std::uint8_t>(eaxResult.defaultSegment));

			const std::array<std::uint8_t, 2> scaled{0x04, 0x48};
			const auto scaledResult = cpu.decodeModRM(scaled, true);
			Assert::AreEqual(std::uint32_t{0x1006}, scaledResult.effectiveOffset);
			Assert::AreEqual(std::size_t{2}, scaledResult.bytesConsumed);

			const std::array<std::uint8_t, 2> stackBase{0x04, 0x24};
			const auto stackResult = cpu.decodeModRM(stackBase, true);
			Assert::AreEqual(std::uint32_t{0x8000}, stackResult.effectiveOffset);
			Assert::AreEqual(static_cast<std::uint8_t>(emulatorlib::SegmentRegisterId::Ss), static_cast<std::uint8_t>(stackResult.defaultSegment));
		}

		TEST_METHOD(DisplacementOnlyAndSignedBaseDisplacementsDecode)
		{
			emulatorlib::CPU386 cpu;
			cpu.write32(emulatorlib::Gpr32::Ebp, 0x1000);
			const std::array<std::uint8_t, 6> displacementOnly{0x04, 0x25, 0x78, 0x56, 0x34, 0x12};
			const auto direct = cpu.decodeModRM(displacementOnly, true);
			Assert::AreEqual(std::uint32_t{0x12345678}, direct.effectiveOffset);
			Assert::AreEqual(static_cast<std::uint8_t>(emulatorlib::SegmentRegisterId::Ds), static_cast<std::uint8_t>(direct.defaultSegment));
			Assert::AreEqual(std::size_t{6}, direct.bytesConsumed);

			const std::array<std::uint8_t, 2> ebpMinus4{0x45, 0xFC};
			const auto based = cpu.decodeModRM(ebpMinus4, true);
			Assert::AreEqual(std::uint32_t{0x0FFC}, based.effectiveOffset);
			Assert::AreEqual(static_cast<std::uint8_t>(emulatorlib::SegmentRegisterId::Ss), static_cast<std::uint8_t>(based.defaultSegment));

			cpu.write32(emulatorlib::Gpr32::Eax, 0x1000);
			const std::array<std::uint8_t, 5> eaxMinus4{0x80, 0xFC, 0xFF, 0xFF, 0xFF};
			const auto dwordDisplacement = cpu.decodeModRM(eaxMinus4, true);
			Assert::AreEqual(std::uint32_t{0x0FFC}, dwordDisplacement.effectiveOffset);
			Assert::AreEqual(std::size_t{5}, dwordDisplacement.bytesConsumed);
		}

		TEST_METHOD(RegisterModeAndTruncatedEncodingAreReported)
		{
			emulatorlib::CPU386 cpu;
			const std::array<std::uint8_t, 1> registerMode{0xCA};
			const auto reg = cpu.decodeModRM(registerMode, true);
			Assert::IsTrue(reg.registerOperand);
			Assert::AreEqual(std::uint8_t{1}, reg.reg);
			Assert::AreEqual(std::uint8_t{2}, reg.rm);

			const std::array<std::uint8_t, 1> truncatedSib{0x04};
			Assert::ExpectException<std::out_of_range>([&cpu, &truncatedSib]() { static_cast<void>(cpu.decodeModRM(truncatedSib, true)); });
		}

		TEST_METHOD(AllSibScaleValuesDecode)
		{
			emulatorlib::CPU386 cpu;
			cpu.write32(emulatorlib::Gpr32::Eax, 0x1000);
			cpu.write32(emulatorlib::Gpr32::Ecx, 3);
			const std::array<std::uint8_t, 4> sibBytes{0x08, 0x48, 0x88, 0xC8};
			const std::array<std::uint32_t, 4> expected{0x1003, 0x1006, 0x100C, 0x1018};

			for (std::size_t index = 0; index < sibBytes.size(); ++index)
			{
				const std::array<std::uint8_t, 2> encoded{0x04, sibBytes[index]};
				Assert::AreEqual(expected[index], cpu.decodeModRM(encoded, true).effectiveOffset);
			}
		}
	};
}
