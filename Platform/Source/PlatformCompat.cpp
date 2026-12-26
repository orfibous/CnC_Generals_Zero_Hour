// Command & Conquer Linux native port — shared platform compatibility.
// SPDX-License-Identifier: GPL-3.0-only
#include "Platform/PlatformCompat.h"

#if defined(CNC_PLATFORM_LINUX) || !defined(_WIN32)

#include <chrono>

namespace {
std::chrono::steady_clock::duration ElapsedTime()
{
    static const auto epoch = std::chrono::steady_clock::now();
    return std::chrono::steady_clock::now() - epoch;
}
} // namespace

uint32_t PlatformGetTimeMs(void)
{
    return static_cast<uint32_t>(
        std::chrono::duration_cast<std::chrono::milliseconds>(ElapsedTime()).count());
}

uint64_t PlatformGetTimeUs(void)
{
    return static_cast<uint64_t>(
        std::chrono::duration_cast<std::chrono::microseconds>(ElapsedTime()).count());
}

int64_t PlatformGetPerfCounter(void)
{
    return std::chrono::duration_cast<std::chrono::nanoseconds>(ElapsedTime()).count();
}

int64_t PlatformGetPerfFrequency(void)
{
    return 1000000000LL;
}

#endif // Linux / non-Windows
