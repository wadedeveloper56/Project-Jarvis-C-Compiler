#include "pch.h"
#include "DosProgramLoader.h"

#include "CPU386.h"
#include "MemoryBus.h"

#include <limits>
#include <stdexcept>

namespace emulatorlib
{
	namespace
	{
		std::uint16_t readWord(std::span<const std::uint8_t> bytes, std::size_t offset)
		{
			if (offset > bytes.size() || bytes.size() - offset < 2)
			{
				throw std::invalid_argument("DOS executable is truncated.");
			}
			return static_cast<std::uint16_t>(bytes[offset] | (static_cast<std::uint16_t>(bytes[offset + 1]) << 8));
		}

		std::uint32_t realAddress(std::uint16_t segment, std::uint32_t offset)
		{
			const std::uint64_t address = (static_cast<std::uint64_t>(segment) << 4) + offset;
			if (address > std::numeric_limits<std::uint32_t>::max())
			{
				throw std::out_of_range("DOS image address exceeds the 32-bit physical address range.");
			}
			return static_cast<std::uint32_t>(address);
		}

		void initializePsp(std::uint16_t pspSegment, MemoryBus& memory)
		{
			SegmentRegister psp;
			psp.loadRealMode(pspSegment);
			for (std::uint32_t offset = 0; offset < 256; ++offset)
			{
				memory.write8(psp.translate(offset, 1, SegmentOperation::Write), 0);
			}
			memory.write8(psp.translate(0, 1, SegmentOperation::Write), 0xCD);
			memory.write8(psp.translate(1, 1, SegmentOperation::Write), 0x20);
			memory.write8(psp.translate(0x80, 1, SegmentOperation::Write), 0);
			memory.write8(psp.translate(0x81, 1, SegmentOperation::Write), 0x0D);
		}

		void loadCodeSegment(CPU386& cpu, std::uint16_t selector)
		{
			cpu.segment(SegmentRegisterId::Cs).loadDescriptor(selector, static_cast<std::uint32_t>(selector) << 4, 0xFFFF, false, 0x9B);
		}

		void initializeStack(CPU386& cpu, MemoryBus& memory, std::uint16_t selector, std::uint16_t stackPointer)
		{
			cpu.segment(SegmentRegisterId::Ss).loadRealMode(selector);
			cpu.write16(Gpr32::Esp, stackPointer);
			const std::uint32_t address = cpu.segment(SegmentRegisterId::Ss).translate(stackPointer, 2, SegmentOperation::Write);
			memory.write16(address, 0);
		}
	}

	void DosProgramLoader::loadCom(std::span<const std::uint8_t> image, CPU386& cpu, MemoryBus& memory, std::uint16_t loadSegment)
	{
		if (image.size() > 0xFF00)
		{
			throw std::invalid_argument("COM image exceeds the 0xFF00-byte DOS load limit.");
		}

		cpu.reset();
		initializePsp(loadSegment, memory);
		cpu.segment(SegmentRegisterId::Ds).loadRealMode(loadSegment);
		cpu.segment(SegmentRegisterId::Es).loadRealMode(loadSegment);
		loadCodeSegment(cpu, loadSegment);
		initializeStack(cpu, memory, loadSegment, 0xFFFE);
		cpu.setEip(0x100);
		cpu.setEflags(0x202);

		const SegmentRegister& dataSegment = cpu.segment(SegmentRegisterId::Ds);
		for (std::size_t index = 0; index < image.size(); ++index)
		{
			const std::uint32_t offset = 0x100u + static_cast<std::uint32_t>(index);
			memory.write8(dataSegment.translate(offset, 1, SegmentOperation::Write), image[index]);
		}
	}

	void DosProgramLoader::loadMzExe(std::span<const std::uint8_t> file, CPU386& cpu, MemoryBus& memory, std::uint16_t loadSegment)
	{
		if (file.size() < 28 || readWord(file, 0) != 0x5A4D)
		{
			throw std::invalid_argument("File does not contain a valid MZ executable header.");
		}
		if (loadSegment < 0x10)
		{
			throw std::invalid_argument("MZ load segment must leave room for the DOS PSP.");
		}

		const std::uint16_t bytesInLastPage = readWord(file, 2);
		const std::uint16_t pages = readWord(file, 4);
		const std::uint16_t relocationCount = readWord(file, 6);
		const std::uint16_t headerParagraphs = readWord(file, 8);
		const std::uint16_t initialSs = readWord(file, 14);
		const std::uint16_t initialSp = readWord(file, 16);
		const std::uint16_t initialIp = readWord(file, 20);
		const std::uint16_t initialCs = readWord(file, 22);
		const std::uint16_t relocationTableOffset = readWord(file, 24);

		if (pages == 0 || bytesInLastPage > 512)
		{
			throw std::invalid_argument("MZ executable has invalid page counts.");
		}

		const std::uint64_t declaredFileSize = bytesInLastPage == 0
			? static_cast<std::uint64_t>(pages) * 512
			: static_cast<std::uint64_t>(pages - 1) * 512 + bytesInLastPage;
		const std::uint64_t headerSize = static_cast<std::uint64_t>(headerParagraphs) * 16;
		const std::uint64_t relocationTableEnd = static_cast<std::uint64_t>(relocationTableOffset) + static_cast<std::uint64_t>(relocationCount) * 4;

		if (declaredFileSize > file.size() || headerSize < 28 || headerSize > declaredFileSize || relocationTableEnd > headerSize)
		{
			throw std::invalid_argument("MZ header sizes or relocation table are out of range.");
		}

		const std::size_t imageOffset = static_cast<std::size_t>(headerSize);
		const std::size_t imageSize = static_cast<std::size_t>(declaredFileSize - headerSize);
		const std::uint32_t imageBase = realAddress(loadSegment, 0);
		for (std::size_t index = 0; index < imageSize; ++index)
		{
			const std::uint64_t destination = static_cast<std::uint64_t>(imageBase) + index;
			if (destination > std::numeric_limits<std::uint32_t>::max())
			{
				throw std::out_of_range("MZ image exceeds the physical address range.");
			}
			memory.write8(static_cast<std::uint32_t>(destination), file[imageOffset + index]);
		}

		for (std::uint16_t index = 0; index < relocationCount; ++index)
		{
			const std::size_t entry = static_cast<std::size_t>(relocationTableOffset) + static_cast<std::size_t>(index) * 4;
			const std::uint16_t offset = readWord(file, entry);
			const std::uint16_t relativeSegment = readWord(file, entry + 2);
			const std::uint16_t targetSegment = static_cast<std::uint16_t>(loadSegment + relativeSegment);
			const std::uint32_t target = realAddress(targetSegment, offset);
			memory.write16(target, static_cast<std::uint16_t>(memory.read16(target) + loadSegment));
		}

		const std::uint16_t pspSegment = static_cast<std::uint16_t>(loadSegment - 0x10);
		cpu.reset();
		initializePsp(pspSegment, memory);
		cpu.segment(SegmentRegisterId::Ds).loadRealMode(pspSegment);
		cpu.segment(SegmentRegisterId::Es).loadRealMode(pspSegment);
		loadCodeSegment(cpu, static_cast<std::uint16_t>(loadSegment + initialCs));
		initializeStack(cpu, memory, static_cast<std::uint16_t>(loadSegment + initialSs), initialSp);
		cpu.setEip(initialIp);
		cpu.setEflags(0x202);
	}
}
