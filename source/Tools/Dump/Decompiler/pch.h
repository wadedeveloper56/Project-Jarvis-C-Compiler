// pch.h: This is a precompiled header file.
// Files listed below are compiled only once, improving build performance for future builds.
// This also affects IntelliSense performance, including code completion and many code browsing features.
// However, files listed here are ALL re-compiled if any one of them is updated between builds.
// Do not add files here that you will be updating frequently as this negates the performance advantage.

#ifndef PCH_H
#define PCH_H

// add headers that you want to pre-compile here
#include "framework.h"
#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>
#include <algorithm>
#include <charconv>
#include <cctype>
#include <limits>
#include <optional>
#include <string_view>
#include <utility>
#include <iomanip>
#include <sstream>
#include <iostream>
#include <array>
#include <cstddef>
#include <system_error>
#include <fstream>
#include <cstdlib>
#include <chrono>
#include <filesystem>
#include <iterator>

#define DO_AND_EQ(t,a,b,c) a=(t)(a & (c))
#define DO_OR_EQ(t,a,b,c) a=(t)(a | (c))

#pragma warning(disable:4267)
#pragma warning(disable:4244)
#pragma warning(disable:4018)
#pragma warning(disable:4311)
#pragma warning(disable:4146)
#pragma warning(disable:4113)
#pragma warning(disable:5286)
#pragma warning(disable:4312)
#pragma warning(disable:4477)
#pragma warning(disable:5287)

#endif //PCH_H
