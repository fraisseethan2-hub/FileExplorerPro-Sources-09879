#pragma once

#include "fileexplorerpro/types.h"

#include <atomic>
#include <functional>
#include <map>
#include <string>
#include <vector>

namespace fep {

struct StorageStats {
    std::uintmax_t files = 0;
    std::uintmax_t directories = 0;
    std::uintmax_t total_bytes = 0;
    std::map<std::string, std::uintmax_t> bytes_by_extension;
    std::map<std::string, std::uintmax_t> bytes_by_kind;
    std::map<std::string, std::uintmax_t> bytes_by_directory;
    std::vector<FileEntry> largest_files;
    std::vector<FileEntry> recent_files;
    bool completed = false;
    std::string error;
};

class StatisticsAnalyzer {
public:
    using Progress = std::function<void(const ScanProgress&)>;

    StorageStats analyze(const Path& root, Progress progress = {},
                         const std::atomic_bool* cancelled = nullptr) const;
};

} // namespace fep
