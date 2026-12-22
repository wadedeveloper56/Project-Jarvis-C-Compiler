#include "pch.h"
#include "VgaRenderer.h"

#include "MemoryBus.h"

#include <array>
#include <cstddef>
#include <stdexcept>

namespace emulatorlib
{
	namespace
	{
		constexpr std::uint32_t TextMemoryAddress = 0xB8000;
		constexpr std::uint32_t GraphicsMemoryAddress = 0xA0000;
		constexpr std::uint32_t CharacterWidth = 8;
		constexpr std::uint32_t CharacterHeight = 16;

		constexpr std::array<std::array<std::uint8_t, 3>, 16> Palette{{
			{{0, 0, 0}}, {{0, 0, 170}}, {{0, 170, 0}}, {{0, 170, 170}},
			{{170, 0, 0}}, {{170, 0, 170}}, {{170, 85, 0}}, {{170, 170, 170}},
			{{85, 85, 85}}, {{85, 85, 255}}, {{85, 255, 85}}, {{85, 255, 255}},
			{{255, 85, 85}}, {{255, 85, 255}}, {{255, 255, 85}}, {{255, 255, 255}}
		}};

		constexpr auto makeGraphicsPalette()
		{
			std::array<std::array<std::uint8_t, 3>, 256> palette{};
			for (std::size_t index = 0; index < Palette.size(); ++index) palette[index] = Palette[index];
			constexpr std::array<std::uint8_t, 6> levels{0, 51, 102, 153, 204, 255};
			std::size_t index = 16;
			for (std::uint8_t red : levels)
			{
				for (std::uint8_t green : levels)
				{
					for (std::uint8_t blue : levels)
					{
						palette[index++] = {red, green, blue};
					}
				}
			}
			for (std::size_t gray = 0; gray < 24; ++gray)
			{
				const std::uint8_t value = static_cast<std::uint8_t>(8 + gray * 10);
				palette[index++] = {value, value, value};
			}
			return palette;
		}

		constexpr auto GraphicsPalette = makeGraphicsPalette();

		using Glyph = std::array<std::uint8_t, 7>;
		Glyph glyphFor(std::uint8_t character)
		{
			if (character >= 'a' && character <= 'z') character = static_cast<std::uint8_t>(character - 'a' + 'A');
			switch (character)
			{
			case 'A': return {14,17,17,31,17,17,17}; case 'B': return {30,17,17,30,17,17,30};
			case 'C': return {14,17,16,16,16,17,14}; case 'D': return {30,17,17,17,17,17,30};
			case 'E': return {31,16,16,30,16,16,31}; case 'F': return {31,16,16,30,16,16,16};
			case 'G': return {14,17,16,23,17,17,15}; case 'H': return {17,17,17,31,17,17,17};
			case 'I': return {14,4,4,4,4,4,14}; case 'J': return {7,2,2,2,18,18,12};
			case 'K': return {17,18,20,24,20,18,17}; case 'L': return {16,16,16,16,16,16,31};
			case 'M': return {17,27,21,21,17,17,17}; case 'N': return {17,25,21,19,17,17,17};
			case 'O': return {14,17,17,17,17,17,14}; case 'P': return {30,17,17,30,16,16,16};
			case 'Q': return {14,17,17,17,21,18,13}; case 'R': return {30,17,17,30,20,18,17};
			case 'S': return {15,16,16,14,1,1,30}; case 'T': return {31,4,4,4,4,4,4};
			case 'U': return {17,17,17,17,17,17,14}; case 'V': return {17,17,17,17,17,10,4};
			case 'W': return {17,17,17,21,21,21,10}; case 'X': return {17,17,10,4,10,17,17};
			case 'Y': return {17,17,10,4,4,4,4}; case 'Z': return {31,1,2,4,8,16,31};
			case '0': return {14,17,19,21,25,17,14}; case '1': return {4,12,4,4,4,4,14};
			case '2': return {14,17,1,2,4,8,31}; case '3': return {30,1,1,14,1,1,30};
			case '4': return {2,6,10,18,31,2,2}; case '5': return {31,16,16,30,1,1,30};
			case '6': return {14,16,16,30,17,17,14}; case '7': return {31,1,2,4,8,8,8};
			case '8': return {14,17,17,14,17,17,14}; case '9': return {14,17,17,15,1,1,14};
			case '!': return {4,4,4,4,4,0,4}; case '.': return {0,0,0,0,0,0,4};
			case '?': return {14,17,1,2,4,0,4}; case '-': return {0,0,0,31,0,0,0};
			case ' ': return {}; default: return {31,17,2,4,4,0,4};
			}
		}

		void setPixel(VgaFrame& frame, std::uint32_t x, std::uint32_t y, std::uint8_t red, std::uint8_t green, std::uint8_t blue)
		{
			const std::size_t index = (static_cast<std::size_t>(y) * frame.width + x) * 4;
			frame.rgba[index] = red;
			frame.rgba[index + 1] = green;
			frame.rgba[index + 2] = blue;
			frame.rgba[index + 3] = 255;
		}
	}

	VgaFrame VgaRenderer::render(const MemoryBus& memory, VgaVideoMode mode)
	{
		return mode == VgaVideoMode::Text80x25 ? renderText80x25(memory) : renderMode13h(memory);
	}

	VgaFrame VgaRenderer::renderText80x25(const MemoryBus& memory)
	{
		VgaFrame frame{TextWidth, TextHeight, std::vector<std::uint8_t>(static_cast<std::size_t>(TextWidth) * TextHeight * 4, 0)};
		for (std::uint32_t row = 0; row < 25; ++row)
		{
			for (std::uint32_t column = 0; column < 80; ++column)
			{
				const std::uint16_t cell = memory.read16(textVideoAddress(column, row));
				const std::uint8_t character = static_cast<std::uint8_t>(cell & 0xFFu);
				const std::uint8_t attribute = static_cast<std::uint8_t>(cell >> 8);
				const auto& foreground = Palette[attribute & 0x0Fu];
				const auto& background = Palette[(attribute >> 4) & 0x07u];
				const Glyph glyph = glyphFor(character);
				for (std::uint32_t y = 0; y < CharacterHeight; ++y)
				{
					for (std::uint32_t x = 0; x < CharacterWidth; ++x)
					{
						const bool set = y > 0 && y < 15 && x > 0 && x < 7 && (glyph[(y - 1) / 2] & (1u << (6 - x))) != 0;
						const auto& color = set ? foreground : background;
						setPixel(frame, column * CharacterWidth + x, row * CharacterHeight + y, color[0], color[1], color[2]);
					}
				}
			}
		}
		return frame;
	}

	VgaFrame VgaRenderer::renderMode13h(const MemoryBus& memory)
	{
		VgaFrame frame{GraphicsWidth, GraphicsHeight, std::vector<std::uint8_t>(static_cast<std::size_t>(GraphicsWidth) * GraphicsHeight * 4, 0)};
		for (std::uint32_t y = 0; y < GraphicsHeight; ++y)
		{
			for (std::uint32_t x = 0; x < GraphicsWidth; ++x)
			{
				const std::uint8_t index = memory.read8(graphicsVideoAddress(x, y));
				const auto& color = GraphicsPalette[index];
				setPixel(frame, x, y, color[0], color[1], color[2]);
			}
		}
		return frame;
	}

	std::uint32_t VgaRenderer::textVideoAddress(std::uint32_t column, std::uint32_t row)
	{
		if (column >= 80 || row >= 25) throw std::out_of_range("Text cell coordinates are outside the 80x25 display.");
		return TextMemoryAddress + (row * 80 + column) * 2;
	}

	std::uint32_t VgaRenderer::graphicsVideoAddress(std::uint32_t x, std::uint32_t y)
	{
		if (x >= GraphicsWidth || y >= GraphicsHeight) throw std::out_of_range("Mode 13h coordinates are outside the framebuffer.");
		return GraphicsMemoryAddress + y * GraphicsWidth + x;
	}
}
