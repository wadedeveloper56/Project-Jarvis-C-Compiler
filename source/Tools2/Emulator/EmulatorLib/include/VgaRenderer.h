#pragma once

#include <cstdint>
#include <vector>

namespace emulatorlib
{
	class MemoryBus;

	enum class VgaVideoMode
	{
		Text80x25,
		Mode13h
	};

	struct VgaFrame
	{
		std::uint32_t width = 0;
		std::uint32_t height = 0;
		std::vector<std::uint8_t> rgba;
	};

	class VgaRenderer
	{
	public:
		static constexpr std::uint32_t TextWidth = 640;
		static constexpr std::uint32_t TextHeight = 400;
		static constexpr std::uint32_t GraphicsWidth = 320;
		static constexpr std::uint32_t GraphicsHeight = 200;

		static VgaFrame render(const MemoryBus& memory, VgaVideoMode mode);
		static VgaFrame renderText80x25(const MemoryBus& memory);
		static VgaFrame renderMode13h(const MemoryBus& memory);
		static std::uint32_t textVideoAddress(std::uint32_t column, std::uint32_t row);
		static std::uint32_t graphicsVideoAddress(std::uint32_t x, std::uint32_t y);
	};
}
