#pragma once

#include "ResourceLexer.h"

#include <span>

namespace jwrc2
{
	[[nodiscard]] ResourceParseOutput parse_resource_script(std::span<const Token> tokens);
}
