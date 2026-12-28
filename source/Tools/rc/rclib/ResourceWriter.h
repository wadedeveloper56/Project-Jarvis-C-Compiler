#pragma once

#include "JWrc2Lib.h"
#include "ResourceModel.h"

#include <filesystem>
#include <vector>

namespace jwrc2
{
	struct ResourceWriteOutput
	{
		std::vector<std::uint8_t> bytes;
		std::vector<Diagnostic> diagnostics;

		[[nodiscard]] bool succeeded() const noexcept
		{
			return diagnostics.empty();
		}
	};

	[[nodiscard]] ResourceWriteOutput write_resource_file(
		const ResourceDocument& document,
		Target target,
		const std::filesystem::path& input_path);
}
