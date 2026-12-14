#include "pch.h"

#include <dumplib/dumplib.hpp>

#include <ostream>

namespace dumplib
{
	int Driver::run(int argc, char* argv[], std::ostream& output, std::ostream& error)
	{
		if (argc != 2 || argv == nullptr || argv[1] == nullptr)
		{
			error << "Usage: dump <file>\n";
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
