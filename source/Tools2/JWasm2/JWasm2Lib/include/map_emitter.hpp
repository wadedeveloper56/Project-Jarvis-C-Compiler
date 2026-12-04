#pragma once

#include "assembler.hpp"
#include "diagnostics.hpp"

#include <string>

namespace jwasm2lib
{
	bool emit_map(const AssemblyResult& module, const std::string& module_name,
		std::string& output, DiagnosticEngine& diagnostics);
}
