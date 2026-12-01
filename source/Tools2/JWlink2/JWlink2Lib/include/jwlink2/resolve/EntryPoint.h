#pragma once

#include <jwlink2/ir/LinkerContext.h>
#include <optional>
#include <string>
#include <vector>

namespace jwlink2
{
	[[nodiscard]] std::optional<std::string> infer_entry_point(const LinkOptions& options, TargetMachine machine);
	[[nodiscard]] std::vector<std::string> infer_entry_point_candidates(const LinkOptions& options, TargetMachine machine);
}
