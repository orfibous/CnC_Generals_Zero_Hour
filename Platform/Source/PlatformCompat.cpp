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

#ifndef _WIN32
#include <filesystem>
extern "C" BOOL CopyFile(const char *src,const char *dst,BOOL failIfExists) {
    std::error_code ec;
    return std::filesystem::copy_file(src,dst,failIfExists?std::filesystem::copy_options::none:std::filesystem::copy_options::overwrite_existing,ec);
}
extern "C" BOOL DeleteFile(const char *path) { return unlink(path)==0; }
extern "C" BOOL CreateDirectory(const char *path,void*) { return mkdir(path,0700)==0; }
#endif
