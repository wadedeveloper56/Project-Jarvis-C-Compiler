#pragma once

#include "CompilerOptions.h"

#include <cstddef>
#include <optional>

namespace compiler
{
	enum class ScalarType
	{
		Bool,
		Char,
		Short,
		Int,
		Long,
		LongLong,
		Float,
		Double,
		LongDouble,
		Pointer
	};

	struct TypeLayout
	{
		std::size_t size{};
		std::size_t alignment{};
		bool operator==(const TypeLayout&) const = default;
	};

	class TargetInfo
	{
	public:
		explicit TargetInfo(TargetArch architecture) noexcept;

		[[nodiscard]] TargetArch architecture() const noexcept;
		[[nodiscard]] std::optional<TypeLayout> layoutOf(ScalarType type) const noexcept;
		[[nodiscard]] std::size_t stackAlignment() const noexcept;

	private:
		TargetArch architecture_;
	};
}
