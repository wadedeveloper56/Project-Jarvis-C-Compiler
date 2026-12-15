#include "pch.h"
#include "CppUnitTest.h"
#include "MemoryBus.h"
#include "VgaRenderer.h"

#include <cstdint>
#include <stdexcept>
#include <array>

using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace EmulatorTest
{
	TEST_CLASS(VgaRendererTests)
	{
	public:
		TEST_METHOD(TextModeRenders80By25CellsWithForegroundAndBackground)
		{
			emulatorlib::MemoryBus memory;
			memory.write16(emulatorlib::VgaRenderer::textVideoAddress(0, 0), 0x1F41);
			const emulatorlib::VgaFrame frame = emulatorlib::VgaRenderer::renderText80x25(memory);

			Assert::AreEqual(std::uint32_t{640}, frame.width);
			Assert::AreEqual(std::uint32_t{400}, frame.height);
			Assert::AreEqual(static_cast<std::size_t>(640u * 400u * 4u), frame.rgba.size());
			const std::size_t background = 0;
			Assert::AreEqual(std::uint8_t{0}, frame.rgba[background]);
			Assert::AreEqual(std::uint8_t{0}, frame.rgba[background + 1]);
			Assert::AreEqual(std::uint8_t{170}, frame.rgba[background + 2]);
			Assert::AreEqual(std::uint8_t{255}, frame.rgba[background + 3]);
			Assert::IsTrue(frame.rgba[(static_cast<std::size_t>(7) * frame.width + 3) * 4] > 0);
		}

		TEST_METHOD(Mode13hMapsPaletteIndicesToRgb)
		{
			emulatorlib::MemoryBus memory;
			memory.write8(emulatorlib::VgaRenderer::graphicsVideoAddress(0, 0), 4);
			memory.write8(emulatorlib::VgaRenderer::graphicsVideoAddress(1, 0), 15);
			memory.write8(emulatorlib::VgaRenderer::graphicsVideoAddress(2, 0), 255);
			const emulatorlib::VgaFrame frame = emulatorlib::VgaRenderer::renderMode13h(memory);

			Assert::AreEqual(std::uint32_t{320}, frame.width);
			Assert::AreEqual(std::uint32_t{200}, frame.height);
			Assert::AreEqual(static_cast<std::size_t>(320u * 200u * 4u), frame.rgba.size());
			Assert::AreEqual(std::uint8_t{170}, frame.rgba[0]);
			Assert::AreEqual(std::uint8_t{0}, frame.rgba[1]);
			Assert::AreEqual(std::uint8_t{0}, frame.rgba[2]);
			Assert::AreEqual(std::uint8_t{255}, frame.rgba[4]);
			Assert::AreEqual(std::uint8_t{255}, frame.rgba[5]);
			Assert::AreEqual(std::uint8_t{255}, frame.rgba[6]);
			Assert::AreEqual(std::uint8_t{238}, frame.rgba[8]);
		}

		TEST_METHOD(VideoMemoryAddressHelpersValidateCoordinates)
		{
			Assert::AreEqual(std::uint32_t{0xB8000}, emulatorlib::VgaRenderer::textVideoAddress(0, 0));
			Assert::AreEqual(std::uint32_t{0xB8F9E}, emulatorlib::VgaRenderer::textVideoAddress(79, 24));
			Assert::AreEqual(std::uint32_t{0xA0000}, emulatorlib::VgaRenderer::graphicsVideoAddress(0, 0));
			Assert::AreEqual(std::uint32_t{0xAF9FF}, emulatorlib::VgaRenderer::graphicsVideoAddress(319, 199));
			Assert::ExpectException<std::out_of_range>([]() { static_cast<void>(emulatorlib::VgaRenderer::textVideoAddress(80, 0)); });
			Assert::ExpectException<std::out_of_range>([]() { static_cast<void>(emulatorlib::VgaRenderer::graphicsVideoAddress(320, 0)); });
		}
	};
}
