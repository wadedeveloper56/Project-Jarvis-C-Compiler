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

		HexDump(loadedFile.bytes, 0, output);
		return 0;
	}
}
