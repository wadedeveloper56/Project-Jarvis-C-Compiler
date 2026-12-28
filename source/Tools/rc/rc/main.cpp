#include "JWrc2Lib.h"

#include <string_view>
#include <vector>

int main(int argc, char* argv[])
{
	std::vector<std::string_view> args;
	args.reserve(argc > 1 ? static_cast<std::size_t>(argc - 1) : 0);
	for (int index = 1; index < argc; ++index)
	{
		args.emplace_back(argv[index]);
	}

	return jwrc2::run(args);
}