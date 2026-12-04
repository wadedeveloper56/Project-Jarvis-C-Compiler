#pragma once

#include "diagnostics.hpp"
#include "object_model.hpp"

#include <cstdint>
#include <vector>

namespace jwasm2lib
{
	bool emit_coff(const ObjectModule& module, std::vector<std::uint8_t>& output,
		DiagnosticEngine& diagnostics);
}
