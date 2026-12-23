#pragma once

#include <span>
#include <string_view>

namespace linker
{
	class Driver
	{
	public:
		using DiagnosticSink = void(*)(std::string_view);
		[[nodiscard]] static int run(std::span<const std::string_view> arguments, DiagnosticSink sink = nullptr);
	};
}
