#pragma once

#include <linker/ir/LinkerContext.h>
#include <optional>
#include <string>
#include <vector>

namespace linker
{
	[[nodiscard]] std::optional<std::string> infer_entry_point(const LinkOptions& options, TargetMachine machine);
	[[nodiscard]] std::vector<std::string> infer_entry_point_candidates(const LinkOptions& options, TargetMachine machine);
}
