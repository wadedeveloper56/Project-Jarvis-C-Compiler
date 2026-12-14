#include "pch.h"

#include <dumplib/dumplib.hpp>

#include <ostream>

namespace dumplib
{
    namespace
    {
        constexpr char banner[] = "Dump -- a file info dump facility v1.00.00 (C) Copyright 2025-2026 Christopher D. Wade.\n";

        void PrintUsage(std::ostream& error)
        {
            error << "Dump 1.00.00 - binary file inspection utility\n"
                << "Usage: dump <file>\n\n"
                << "Parameters:\n"
                << "  <file>  Path to the binary file to inspect.\n\n"
                << "Supported formats:\n"
                << "  PE/DOS images       Headers, sections, symbols, imports, exports, and overlay\n"
                << "  COFF objects        File/section headers, symbols, and raw section data\n"
                << "  COFF archives (.lib) Members, linker tables, long names, and embedded objects\n"
                << "  OMF modules         Records, checksums, and LEDATA/LIDATA payloads\n"
                << "  Other files         16-byte hexadecimal and ASCII dump\n\n"
                << "Examples:\n"
                << "  dump program.exe\n"
                << "  dump library.lib\n\n"
                << "Exit codes:\n"
                << "  0  File inspected successfully\n"
                << "  1  File could not be loaded or is malformed/unsupported\n"
                << "  2  Invalid command-line arguments\n";
        }
    }

	int Driver::run(int argc, char* argv[], std::ostream& output, std::ostream& error)
	{
        output << banner;
		if (argc != 2 || argv == nullptr || argv[1] == nullptr)
		{
            PrintUsage(error);
			return 2;
		}

		const FileLoadResult loadedFile = LoadFile(std::filesystem::path(argv[1]));
		if (!loadedFile)
		{
			error << "error: " << loadedFile.diagnostic << '\n';
			return 1;
		}

        const FormatDetection detection = DetectFormat(loadedFile.bytes);
        if (detection.status == DetectionStatus::Malformed)
        {
            error << "error: " << detection.diagnostic << '\n';
            return 1;
        }

        output << "Format: " << FormatName(detection.format) << '\n';

        if (detection.format == FileFormat::Pe || detection.format == FileFormat::CoffObject ||
            detection.format == FileFormat::CoffArchive || detection.format == FileFormat::Omf)
        {
            const ParseResult result = detection.format == FileFormat::CoffArchive
                ? ParseCoffArchive(loadedFile.bytes, output)
                : detection.format == FileFormat::Omf
                    ? ParseOmf(loadedFile.bytes, output)
                    : ParseCoffPe(loadedFile.bytes, output);
            if (result.status != ParseStatus::Success)
            {
                error << "error: " << result.diagnostic << '\n';
                return 1;
            }
            return 0;
        }

		HexDump(loadedFile.bytes, 0, output);
		return 0;
	}
}
