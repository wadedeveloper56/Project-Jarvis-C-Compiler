#pragma once

#include <cstdint>
#include <span>

namespace emulatorlib
{
	class CPU386;
	class MemoryBus;

	class DosProgramLoader
	{
	public:
		static void loadCom(std::span<const std::uint8_t> image, CPU386& cpu, MemoryBus& memory, std::uint16_t loadSegment = 0x1000);
		static void loadMzExe(std::span<const std::uint8_t> file, CPU386& cpu, MemoryBus& memory, std::uint16_t loadSegment);
	};
}
