#pragma once

#include "SourceManager.h"

#include <string>
#include <vector>

namespace compiler
{
	struct MacroDefinition
	{
		std::vector<std::string> parameters;
		std::string replacement;
		SourceLocation location;
		bool functionLike{};
		bool variadic{};
	};
}
