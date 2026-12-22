#include "pch.h"
#include "CppUnitTest.h"
#include "CPU386.h"
#include "MemoryBus.h"
#include "RealModeServices.h"

#include <array>
#include <cstdint>

using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace EmulatorTest
{
	TEST_CLASS(ProtectedModeTests)
	{
		static void writeDescriptor(emulatorlib::MemoryBus& memory, std::uint32_t address, std::uint32_t base, std::uint32_t limit, std::uint8_t access, std::uint8_t flags)
		{
			const std::uint64_t raw = (limit & 0xFFFFu) |
				(static_cast<std::uint64_t>(base & 0xFFFFu) << 16) |
				(static_cast<std::uint64_t>((base >> 16) & 0xFFu) << 32) |
				(static_cast<std::uint64_t>(access) << 40) |
				(static_cast<std::uint64_t>((limit >> 16) & 0x0Fu) << 48) |
				(static_cast<std::uint64_t>(flags & 0x0Fu) << 52) |
				(static_cast<std::uint64_t>((base >> 24) & 0xFFu) << 56);
			memory.write32(address, static_cast<std::uint32_t>(raw));
			memory.write32(address + 4, static_cast<std::uint32_t>(raw >> 32));
		}

	public:
		TEST_METHOD(GdtCodeAndDataDescriptorsLoadIntoSegmentCaches)
		{
			emulatorlib::CPU386 cpu;
			emulatorlib::MemoryBus memory;
			writeDescriptor(memory, 0x1008, 0x00123000, 0xFFFFF, 0x9A, 0x0C);
			writeDescriptor(memory, 0x1010, 0x00234000, 0xFFFFF, 0x92, 0x0C);
			cpu.setGdtr({0x17, 0x1000});

			cpu.loadSegmentSelector(memory, emulatorlib::SegmentRegisterId::Cs, 0x08);
			cpu.loadSegmentSelector(memory, emulatorlib::SegmentRegisterId::Ds, 0x10);

			Assert::AreEqual(std::uint32_t{0x00123000}, cpu.segment(emulatorlib::SegmentRegisterId::Cs).base());
			Assert::AreEqual(std::uint32_t{0x00234000}, cpu.segment(emulatorlib::SegmentRegisterId::Ds).base());
			Assert::AreEqual(std::uint32_t{0xFFFFFFFF}, cpu.segment(emulatorlib::SegmentRegisterId::Cs).limit());
			Assert::IsTrue(cpu.segment(emulatorlib::SegmentRegisterId::Cs).is_32bit());
		}


		TEST_METHOD(LgdtMovCr0AndFarJumpEnterProtectedCode)
		{
			emulatorlib::CPU386 cpu;
			emulatorlib::MemoryBus memory;
			emulatorlib::RealModeServices services;
			writeDescriptor(memory, 0x1008, 0x00000000, 0xFFFFF, 0x9A, 0x0C);
			writeDescriptor(memory, 0x1010, 0x00000000, 0xFFFFF, 0x92, 0x0C);
			memory.write16(0x200, 0x17);
			memory.write32(0x202, 0x1000);
			const std::array<std::uint8_t, 9> code{0x0F, 0x01, 0x16, 0x00, 0x02, 0x0F, 0x22, 0xC0, 0xF4};
			for (std::size_t i = 0; i < code.size(); ++i) memory.write8(0x300 + static_cast<std::uint32_t>(i), code[i]);
			cpu.segment(emulatorlib::SegmentRegisterId::Cs).loadDescriptor(0, 0, 0xFFFF, false, 0x9B);
			cpu.setEip(0x300);
			cpu.write32(emulatorlib::Gpr32::Eax, 1);
			cpu.run(memory, services);

			Assert::AreEqual(std::uint16_t{0x17}, cpu.gdtr().limit);
			Assert::AreEqual(std::uint32_t{0x1000}, cpu.gdtr().base);
			Assert::AreEqual(std::uint32_t{1}, cpu.controlRegister(0) & 1u);
			Assert::IsTrue(cpu.halted());

			cpu.resetExecutionState();
			cpu.farJump(memory, 0x08, 0x1234);
			Assert::AreEqual(std::uint16_t{0x08}, cpu.segment(emulatorlib::SegmentRegisterId::Cs).selector());
			Assert::AreEqual(std::uint32_t{0x1234}, cpu.eip());
		}

		TEST_METHOD(FarCallAndReturnUseProtectedModeStackWidth)
		{
			emulatorlib::CPU386 cpu;
			emulatorlib::MemoryBus memory;
			emulatorlib::RealModeServices services;
			writeDescriptor(memory, 0x1008, 0, 0xFFFFF, 0x9A, 0x0C);
			writeDescriptor(memory, 0x1010, 0, 0xFFFFF, 0x92, 0x0C);
			cpu.setGdtr({0x17, 0x1000});
			cpu.loadSegmentSelector(memory, emulatorlib::SegmentRegisterId::Cs, 0x08);
			cpu.loadSegmentSelector(memory, emulatorlib::SegmentRegisterId::Ss, 0x10);
			cpu.write32(emulatorlib::Gpr32::Esp, 0x8000);
			cpu.setEip(0x100);
			cpu.setControlRegister(memory, 0, 1);
			memory.write8(0x100, 0x9A);
			memory.write32(0x101, 0x200);
			memory.write16(0x105, 0x08);
			memory.write8(0x107, 0xF4);
			memory.write8(0x200, 0xCB);

			cpu.run(memory, services, 3);

			Assert::AreEqual(std::uint32_t{0x108}, cpu.eip());
			Assert::AreEqual(std::uint32_t{0x8000}, cpu.read32(emulatorlib::Gpr32::Esp));
		}

		TEST_METHOD(DpmiDosAndLinearMemoryBlocksAllocateAndFree)
		{
			emulatorlib::CPU386 cpu;
			emulatorlib::MemoryBus memory;
			emulatorlib::RealModeServices services;

			cpu.write16(emulatorlib::Gpr32::Eax, 0x0100);
			cpu.write16(emulatorlib::Gpr32::Ebx, 0x0010);
			services.handleInterrupt(0x31, cpu, memory);
			const std::uint16_t dosSelector = cpu.read16(emulatorlib::Gpr32::Eax);
			const std::uint16_t dosSegment = cpu.read16(emulatorlib::Gpr32::Edx);
			Assert::IsFalse((cpu.eflags() & 1u) != 0);
			Assert::AreEqual(std::uint32_t{0x00020000}, cpu.ldtDescriptor(dosSelector).base);
			Assert::AreEqual(std::size_t{1}, services.activeDpmiAllocationCount());

			cpu.write16(emulatorlib::Gpr32::Eax, 0x0102);
			cpu.write16(emulatorlib::Gpr32::Edx, dosSegment);
			cpu.write16(emulatorlib::Gpr32::Ecx, 0x0020);
			services.handleInterrupt(0x31, cpu, memory);
			Assert::IsFalse((cpu.eflags() & 1u) != 0);
			Assert::AreEqual(std::uint32_t{0x1FF}, cpu.ldtDescriptor(dosSelector).limit);

			cpu.write16(emulatorlib::Gpr32::Eax, 0x0101);
			cpu.write16(emulatorlib::Gpr32::Edx, dosSelector);
			services.handleInterrupt(0x31, cpu, memory);
			Assert::IsFalse((cpu.eflags() & 1u) != 0);
			Assert::AreEqual(std::size_t{0}, services.activeDpmiAllocationCount());

			cpu.write16(emulatorlib::Gpr32::Eax, 0x0501);
			cpu.write16(emulatorlib::Gpr32::Ebx, 0);
			cpu.write16(emulatorlib::Gpr32::Ecx, 0x2000);
			services.handleInterrupt(0x31, cpu, memory);
			const std::uint16_t linearHandle = cpu.read16(emulatorlib::Gpr32::Edi);
			const std::uint32_t linearAddress = (static_cast<std::uint32_t>(cpu.read16(emulatorlib::Gpr32::Ebx)) << 16) | cpu.read16(emulatorlib::Gpr32::Ecx);
			Assert::AreEqual(std::uint32_t{0x00100000}, linearAddress);
			Assert::AreEqual(std::size_t{1}, services.activeDpmiAllocationCount());

			cpu.write16(emulatorlib::Gpr32::Eax, 0x0502);
			cpu.write16(emulatorlib::Gpr32::Edi, linearHandle);
			services.handleInterrupt(0x31, cpu, memory);
			Assert::IsFalse((cpu.eflags() & 1u) != 0);
			Assert::AreEqual(std::size_t{0}, services.activeDpmiAllocationCount());
			Assert::AreNotEqual(std::uint16_t{0}, dosSegment);
		}

		TEST_METHOD(DpmiSelectorServicesAllocateConfigureLoadAndFreeLdtDescriptor)
		{
			emulatorlib::CPU386 cpu;
			emulatorlib::MemoryBus memory;
			emulatorlib::RealModeServices services;

			cpu.write16(emulatorlib::Gpr32::Eax, 0x0000);
			services.handleInterrupt(0x31, cpu, memory);
			const std::uint16_t selector = cpu.read16(emulatorlib::Gpr32::Eax);
			Assert::AreEqual(std::uint16_t{0x000F}, selector);
			Assert::IsFalse((cpu.eflags() & 1u) != 0);

			cpu.write16(emulatorlib::Gpr32::Eax, 0x0007);
			cpu.write16(emulatorlib::Gpr32::Ebx, selector);
			cpu.write16(emulatorlib::Gpr32::Ecx, 0x1234);
			cpu.write16(emulatorlib::Gpr32::Edx, 0x5678);
			services.handleInterrupt(0x31, cpu, memory);
			cpu.write16(emulatorlib::Gpr32::Eax, 0x0008);
			cpu.write16(emulatorlib::Gpr32::Ebx, selector);
			cpu.write16(emulatorlib::Gpr32::Ecx, 0);
			cpu.write16(emulatorlib::Gpr32::Edx, 0xFFFF);
			services.handleInterrupt(0x31, cpu, memory);
			cpu.write16(emulatorlib::Gpr32::Eax, 0x0009);
			cpu.write16(emulatorlib::Gpr32::Ebx, selector);
			cpu.write16(emulatorlib::Gpr32::Ecx, 0x0492);
			services.handleInterrupt(0x31, cpu, memory);

			const emulatorlib::SegmentDescriptor descriptor = cpu.ldtDescriptor(selector);
			Assert::AreEqual(std::uint32_t{0x12345678}, descriptor.base);
			Assert::AreEqual(std::uint32_t{0xFFFF}, descriptor.limit);
			Assert::AreEqual(std::uint8_t{0x92}, descriptor.access);
			cpu.loadSegmentSelector(memory, emulatorlib::SegmentRegisterId::Ds, selector);
			Assert::AreEqual(std::uint32_t{0x12345678}, cpu.segment(emulatorlib::SegmentRegisterId::Ds).base());

			cpu.write16(emulatorlib::Gpr32::Eax, 0x0002);
			cpu.write16(emulatorlib::Gpr32::Ebx, selector);
			services.handleInterrupt(0x31, cpu, memory);
			Assert::IsTrue((cpu.eflags() & 1u) == 0);
			Assert::ExpectException<std::out_of_range>([&cpu, selector]() { static_cast<void>(cpu.ldtDescriptor(selector)); });
		}

		TEST_METHOD(ProtectedModeDataAccessUsesLoadedDescriptorBase)
		{
			emulatorlib::CPU386 cpu;
			emulatorlib::MemoryBus memory;
			emulatorlib::RealModeServices services;
			writeDescriptor(memory, 0x1008, 0, 0xFFFFF, 0x9A, 0x0C);
			writeDescriptor(memory, 0x1010, 0x00003000, 0xFFFFF, 0x92, 0x0C);
			cpu.setGdtr({0x17, 0x1000});
			cpu.farJump(memory, 0x08, 0x100);
			cpu.loadSegmentSelector(memory, emulatorlib::SegmentRegisterId::Ds, 0x10);
			cpu.setControlRegister(memory, 0, 1);
			const std::array<std::uint8_t, 6> code{0xA1, 0x00, 0x02, 0x00, 0x00, 0xF4};
			for (std::size_t index = 0; index < code.size(); ++index) memory.write8(0x100 + static_cast<std::uint32_t>(index), code[index]);
			memory.write16(0x00003200, 0xBEEF);

			cpu.run(memory, services);

			Assert::AreEqual(std::uint16_t{0xBEEF}, cpu.read16(emulatorlib::Gpr32::Eax));
		}
	};
}
