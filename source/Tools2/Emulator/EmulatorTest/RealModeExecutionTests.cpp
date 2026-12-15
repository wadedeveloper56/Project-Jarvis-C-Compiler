#include "pch.h"
#include "CppUnitTest.h"
#include "CPU386.h"
#include "DosProgramLoader.h"
#include "MemoryBus.h"
#include "RealModeServices.h"

#include <array>
#include <cstdint>

using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace EmulatorTest
{
	TEST_CLASS(RealModeExecutionTests)
	{
	public:
		TEST_METHOD(ComProgramRunsDosOutputAndExitServices)
		{
			emulatorlib::CPU386 cpu;
			emulatorlib::MemoryBus memory;
			emulatorlib::RealModeServices services;
			const std::array<std::uint8_t, 20> image{
				0xBA, 0x0E, 0x01,
				0xB4, 0x09,
				0xCD, 0x21,
				0xB8, 0x2A, 0x4C,
				0xCD, 0x21,
				0x90, 0x90,
				'H', 'i', '$', 0, 0, 0
			};

			emulatorlib::DosProgramLoader::loadCom(image, cpu, memory);
			const std::size_t executed = cpu.run(memory, services);

			Assert::IsTrue(executed > 0);
			Assert::AreEqual(std::string("Hi"), services.consoleOutput());
			Assert::IsTrue(services.terminated());
			Assert::AreEqual(std::uint8_t{0x2A}, services.exitCode());
			Assert::AreEqual(std::uint32_t{0x10C}, cpu.eip());
		}

		TEST_METHOD(RealModeArithmeticAndConditionalBranchUpdateState)
		{
			emulatorlib::CPU386 cpu;
			emulatorlib::MemoryBus memory;
			emulatorlib::RealModeServices services;
			const std::array<std::uint8_t, 12> image{
				0xB8, 0xFF, 0xFF,
				0x05, 0x01, 0x00,
				0x74, 0x03,
				0xB3, 0x01,
				0xF4,
				0xF4
			};

			emulatorlib::DosProgramLoader::loadCom(image, cpu, memory);
			cpu.run(memory, services);

			Assert::AreEqual(std::uint16_t{0}, cpu.read16(emulatorlib::Gpr32::Eax));
			Assert::AreEqual(std::uint8_t{0}, cpu.read8(emulatorlib::Gpr8::Bl));
			Assert::IsTrue(cpu.halted());
			Assert::IsTrue((cpu.eflags() & (1u << 6)) != 0);
		}

		TEST_METHOD(QueuedBiosKeyboardReadReturnsAsciiAndScanCode)
		{
			emulatorlib::CPU386 cpu;
			emulatorlib::MemoryBus memory;
			emulatorlib::RealModeServices services;
			services.queueKey('A', 0x1E);
			cpu.write8(emulatorlib::Gpr8::Ah, 0);
			services.handleInterrupt(0x16, cpu, memory);

			Assert::AreEqual(std::uint16_t{0x1E41}, cpu.read16(emulatorlib::Gpr32::Eax));
			Assert::IsFalse((cpu.eflags() & (1u << 6)) != 0);
		}

		TEST_METHOD(MzLoaderAppliesRelocationsAndInitializesEntryPoint)
		{
			emulatorlib::CPU386 cpu;
			emulatorlib::MemoryBus memory;
			std::array<std::uint8_t, 36> image{};
			auto setWord = [&image](std::size_t offset, std::uint16_t value)
			{
				image[offset] = static_cast<std::uint8_t>(value & 0xFFu);
				image[offset + 1] = static_cast<std::uint8_t>(value >> 8);
			};
			setWord(0, 0x5A4D);
			setWord(2, 36);
			setWord(4, 1);
			setWord(6, 1);
			setWord(8, 2);
			setWord(14, 0);
			setWord(16, 0x0100);
			setWord(20, 2);
			setWord(22, 0);
			setWord(24, 28);
			setWord(28, 0);
			setWord(30, 0);
			setWord(32, 0x0002);
			image[34] = 0xF4;
			image[35] = 0x90;

			emulatorlib::DosProgramLoader::loadMzExe(image, cpu, memory, 0x2000);

			Assert::AreEqual(std::uint16_t{0x2000}, cpu.segment(emulatorlib::SegmentRegisterId::Cs).selector());
			Assert::AreEqual(std::uint32_t{2}, cpu.eip());
			Assert::AreEqual(std::uint16_t{0x1FF0}, cpu.segment(emulatorlib::SegmentRegisterId::Ds).selector());
			Assert::AreEqual(std::uint16_t{0x2002}, memory.read16(0x20000));
		}
	};
}
