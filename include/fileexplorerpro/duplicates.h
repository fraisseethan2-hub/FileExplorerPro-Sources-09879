#pragma once

#include "fileexplorerpro/types.h"

#include <atomic>
#include <functional>
#include <string>
#include <vector>

namespace fep {

struct DuplicateGroup {
    std::string hash;
    std::uintmax_t size = 0;
    std::vector<FileEntry> files;
};

class DuplicateFinder {
public:
    using Progress = std::function<void(const ScanProgress&)>;

    std::vector<DuplicateGroup> find(const Path& root, Progress progress = {},
                                     const std::atomic_bool* cancelled = nullptr,
                                     std::string* error = nullptr) const;
    static std::string sha256_file(const Path& path, std::string& error);
};

} // namespace fep
