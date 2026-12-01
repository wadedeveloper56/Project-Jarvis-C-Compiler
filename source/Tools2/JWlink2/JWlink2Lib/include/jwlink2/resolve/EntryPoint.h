#pragma once

#include <jwlink2/ir/LinkerContext.h>
#include <optional>
#include <string>

namespace jwlink2
{
	[[nodiscard]] std::optional<std::string> infer_entry_point(const LinkOptions& options, TargetMachine machine);
}
