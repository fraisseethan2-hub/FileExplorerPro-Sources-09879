#pragma once

#include "fileexplorerpro/types.h"

#include <atomic>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace fep {

struct SearchOptions {
    Path root;
    std::string query;
    std::string extension;
    std::string kind;
    std::int64_t minimum_size = -1;
    std::int64_t maximum_size = -1;
    bool recursive = true;
    bool content_match = false;
    std::size_t maximum_results = 5000;
};

class SearchEngine {
public:
    using Progress = std::function<void(const ScanProgress&)>;

    std::vector<FileEntry> search(const SearchOptions& options,
                                  Progress progress = {},
                                  const std::atomic_bool* cancelled = nullptr,
                                  std::string* error = nullptr) const;
    static bool matches_kind(const FileEntry& entry, const std::string& kind);
};

} // namespace fep
