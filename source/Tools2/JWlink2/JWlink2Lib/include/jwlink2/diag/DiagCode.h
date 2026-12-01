#pragma once

#include <cstdint>
#include <string_view>

namespace jwlink2
{
	enum class DiagCode : std::uint16_t
	{
		JWL1001 = 1001,
		JWL1002 = 1002,
		JWL1003 = 1003,
		JWL1004 = 1004,
		JWL1005 = 1005,
		JWL1006 = 1006,
		JWL1007 = 1007,
		JWL2001 = 2001,
		JWL2002 = 2002,
		JWL2003 = 2003,
		JWL2004 = 2004,
		JWL2005 = 2005,
		JWL2006 = 2006,
		JWL3001 = 3001,
		JWL3002 = 3002,
		JWL3003 = 3003,
		JWL3004 = 3004,
		JWL3005 = 3005,
		JWL3006 = 3006,
		JWL3007 = 3007,
		JWL4001 = 4001,
		JWL4002 = 4002,
		JWL4003 = 4003,
		JWL4004 = 4004,
		JWL4005 = 4005,
		JWL5001 = 5001,
		JWL5002 = 5002,
		JWL5003 = 5003,
		JWL5004 = 5004,
		JWL5005 = 5005,
	};

	[[nodiscard]] std::string_view diag_code_name(DiagCode code) noexcept;
	[[nodiscard]] std::string_view diag_code_description(DiagCode code) noexcept;
}
