#pragma once

#include "JWrc2Lib.h"

#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <vector>

namespace jwrc2
{
	struct ResourceBindOutput
	{
		std::vector<std::uint8_t> bytes;
		std::string error;

		[[nodiscard]] bool succeeded() const noexcept
		{
			return error.empty();
		}
	};

	[[nodiscard]] ResourceBindOutput bind_resources(
		Target target,
		std::span<const std::uint8_t> executable,
		std::span<const std::uint8_t> resource_file);
}