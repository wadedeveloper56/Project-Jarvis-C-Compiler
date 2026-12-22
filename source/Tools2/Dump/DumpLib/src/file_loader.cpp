#include "pch.h"

#include <dumplib/dumplib.hpp>

using namespace std;

namespace dumplib
{
	FileLoadResult LoadFile(const filesystem::path& path)
	{
		ifstream input(path, ios::binary);
		if (!input)
		{
			return { {}, "Unable to open the input file." };
		}

		error_code fileSizeError;
		const uintmax_t fileSize = filesystem::file_size(path, fileSizeError);
		if (fileSizeError)
		{
			return { {}, "Unable to determine the input file size." };
		}

		vector<byte> bytes;
		if (fileSize > static_cast<uintmax_t>(bytes.max_size()) ||
			fileSize > static_cast<uintmax_t>(numeric_limits<streamsize>::max()))
		{
			return { {}, "The input file is too large to load." };
		}

		try
		{
			bytes.resize(static_cast<size_t>(fileSize));
		}
		catch (const bad_alloc&)
		{
			return { {}, "Insufficient memory to load the input file." };
		}
		catch (const length_error&)
		{
			return { {}, "The input file is too large to load." };
		}

		if (!bytes.empty())
		{
			const auto byteCount = static_cast<streamsize>(bytes.size());
			input.read(reinterpret_cast<char*>(bytes.data()), byteCount);
			if (input.gcount() != byteCount)
			{
				return { {}, "Unable to read the complete input file." };
			}
		}

		return { move(bytes), {} };
	}
}
