#include "pch.h"

#include <dumplib/dumplib.hpp>

#include <fstream>
#include <limits>
#include <new>
#include <stdexcept>
#include <system_error>

namespace dumplib
{
	FileLoadResult LoadFile(const std::filesystem::path& path)
	{
		std::ifstream input(path, std::ios::binary);
		if (!input)
		{
			return { {}, "Unable to open the input file." };
		}

		std::error_code fileSizeError;
		const std::uintmax_t fileSize = std::filesystem::file_size(path, fileSizeError);
		if (fileSizeError)
		{
			return { {}, "Unable to determine the input file size." };
		}

		std::vector<std::byte> bytes;
		if (fileSize > static_cast<std::uintmax_t>(bytes.max_size()) ||
			fileSize > static_cast<std::uintmax_t>(std::numeric_limits<std::streamsize>::max()))
		{
			return { {}, "The input file is too large to load." };
		}

		try
		{
			bytes.resize(static_cast<std::size_t>(fileSize));
		}
		catch (const std::bad_alloc&)
		{
			return { {}, "Insufficient memory to load the input file." };
		}
		catch (const std::length_error&)
		{
			return { {}, "The input file is too large to load." };
		}

		if (!bytes.empty())
		{
			const auto byteCount = static_cast<std::streamsize>(bytes.size());
			input.read(reinterpret_cast<char*>(bytes.data()), byteCount);
			if (input.gcount() != byteCount)
			{
				return { {}, "Unable to read the complete input file." };
			}
		}

		return { std::move(bytes), {} };
	}
}
