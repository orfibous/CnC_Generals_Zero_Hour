// Linux native WWLib paths. SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <algorithm>
#include <filesystem>
#include <string>
#include <strings.h>

namespace WWLibLinuxFile {
inline std::string Normalized_Path(const char *name)
{
    std::string path = name ? name : "";
    std::replace(path.begin(), path.end(), '\\', '/');
    return path;
}
// Prefer exact names, then resolve each existing component case-insensitively.
// A missing final component is retained so writes can create new files.
inline std::string Resolved_Path(const char *name)
{
    namespace fs = std::filesystem;
    fs::path input(Normalized_Path(name)), result;
    std::error_code ec;
    if (fs::exists(input, ec)) return input.string();
    for (const auto &component : input) {
        if (component == input.root_directory() || component == "." || component == "..") {
            result /= component; continue;
        }
        fs::path next = result / component;
        if (!fs::exists(next, ec)) {
            fs::path best;
            const fs::path directory = result.empty() ? fs::path(".") : result;
            for (fs::directory_iterator it(directory, ec), end; !ec && it != end; it.increment(ec)) {
                const std::string candidate = it->path().filename().string();
                if (strcasecmp(candidate.c_str(), component.string().c_str()) == 0 &&
                    (best.empty() || candidate < best.filename().string())) best = it->path();
            }
            if (!best.empty()) next = best;
        }
        result = next;
    }
    return result.string();
}
} // namespace WWLibLinuxFile
