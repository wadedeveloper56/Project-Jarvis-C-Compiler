#include "pch.h"
#include "compiler/TargetInfo.h"

namespace compiler
{
	TargetInfo::TargetInfo(TargetArch architecture) noexcept
		: architecture_(architecture)
	{
	}

	TargetArch TargetInfo::architecture() const noexcept
	{
		return architecture_;
	}

	std::optional<TypeLayout> TargetInfo::layoutOf(ScalarType type) const noexcept
	{
		const auto pointerSize = architecture_ == TargetArch::Masm16 ? 2U :
			architecture_ == TargetArch::Masm32 ? 4U : 8U;
		const auto intSize = architecture_ == TargetArch::Masm16 ? 2U : 4U;
		const auto longSize = architecture_ == TargetArch::Masm16 ? 4U : 4U;
		const auto longLongSize = 8U;
		switch (type)
		{
		case ScalarType::Bool:
		case ScalarType::Char:
			return TypeLayout{ 1, 1 };
		case ScalarType::Short:
			return TypeLayout{ 2, 2 };
		case ScalarType::Int:
			return TypeLayout{ intSize, intSize };
		case ScalarType::Long:
			return TypeLayout{ longSize, architecture_ == TargetArch::Masm16 ? 2U : 4U };
		case ScalarType::LongLong:
			return TypeLayout{ longLongSize, architecture_ == TargetArch::Masm16 ? 2U : 8U };
		case ScalarType::Float:
			return TypeLayout{ 4, 4 };
		case ScalarType::Double:
			return TypeLayout{ 8, architecture_ == TargetArch::Masm16 ? 2U : 8U };
		case ScalarType::LongDouble:
			return TypeLayout{ architecture_ == TargetArch::Masm16 ? 10U : 8U,
				architecture_ == TargetArch::Masm16 ? 2U : 8U };
		case ScalarType::Pointer:
			return TypeLayout{ pointerSize, pointerSize };
		}
		return std::nullopt;
	}

	std::size_t TargetInfo::stackAlignment() const noexcept
	{
		switch (architecture_)
		{
		case TargetArch::Masm16: return 2;
		case TargetArch::Masm32: return 4;
		case TargetArch::Masm64: return 16;
		}
		return 1;
	}
}
