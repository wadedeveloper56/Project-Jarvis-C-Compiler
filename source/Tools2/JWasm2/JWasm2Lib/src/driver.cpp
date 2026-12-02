#include "pch.h"
#include "driver.hpp"

#include "diagnostics.hpp"
#include "options.hpp"

#include <iostream>
#include <string_view>
#include <vector>

namespace jwasm2lib
{
	int Driver::run(int argc, char* argv[])
	{
		if (argc < 0 || (argc > 0 && argv == nullptr))
		{
			return 1;
		}

		std::vector<std::string_view> arguments;
		arguments.reserve(argc > 1 ? static_cast<std::size_t>(argc - 1) : 0);
		for (int i = 1; i < argc; ++i)
		{
			arguments.emplace_back(argv[i] == nullptr ? "" : argv[i]);
		}

		Options options;
		DiagnosticEngine diagnostics;
		const bool valid = parse_options(arguments, options, diagnostics);
		apply_diagnostic_options(options, diagnostics);

		if (options.help_requested && !diagnostics.has_errors())
		{
			std::cout << usage_text();
			return 0;
		}

		for (const auto& diagnostic : diagnostics.diagnostics())
		{
			std::cerr << format_diagnostic(diagnostic) << '\n';
		}
		return valid && !diagnostics.has_errors() ? 0 : 1;
	}
}
