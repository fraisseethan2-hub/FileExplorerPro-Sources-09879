// File Explorer Pro - storage statistics analyzer.

#include "fileexplorerpro/statistics.h"

#include "fileexplorerpro/filesystem.h"

#include <algorithm>
#include <cctype>
#include <system_error>

namespace fep {

namespace fs = std::filesystem;

namespace {

constexpr std::size_t kTopEntries = 10;

std::string to_lower(std::string value) {
    std::transform(value.begin(), value.end(), value.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return value;
}

// Inserts value into vec kept sorted with "better" entries first, capped at cap.
template <typename Better>
void insert_top(std::vector<FileEntry>& vec, const FileEntry& value, Better better,
                std::size_t cap) {
    const auto pos = std::lower_bound(
        vec.begin(), vec.end(), value,
        [&](const FileEntry& element, const FileEntry& v) { return better(element, v); });
    vec.insert(pos, value);
    if (vec.size() > cap)
        vec.pop_back();
}

} // namespace

StorageStats StatisticsAnalyzer::analyze(const Path& root, Progress progress,
                                         const std::atomic_bool* cancelled) const {
    StorageStats stats;

    std::error_code ec;
    if (root.empty() || !fs::is_directory(root, ec) || ec) {
        stats.error = "Root directory does not exist: " + root.string();
        return stats;
    }

    ScanProgress scan;
    std::size_t scanned = 0;

    auto process = [&](const fs::directory_entry& entry) -> bool {
        FileEntry file_entry = entry_from_path(entry.path());
        scan.current_path = file_entry.path.string();
        if (file_entry.is_directory) {
            ++scan.directories;
            ++stats.directories;
        } else {
            ++scan.files;
            scan.bytes += file_entry.size;
            stats.files += 1;
            stats.total_bytes += file_entry.size;

            const std::string extension =
                file_entry.extension.empty() ? std::string("(none)")
                                             : to_lower(file_entry.extension);
            stats.bytes_by_extension[extension] += file_entry.size;
            stats.bytes_by_kind[file_entry.kind.empty() ? std::string("other")
                                                        : file_entry.kind] += file_entry.size;

            // Group bytes by the top-level directory relative to the root
            // (files directly in the root are grouped under ".").
            std::error_code rel_ec;
            const fs::path relative = fs::relative(file_entry.path, root, rel_ec);
            std::string group = ".";
            if (!rel_ec && !relative.empty()) {
                const auto first = relative.begin();
                if (first != relative.end())
                    group = first->string();
            }
            stats.bytes_by_directory[group] += file_entry.size;

            insert_top(stats.largest_files, file_entry,
                       [](const FileEntry& a, const FileEntry& b) { return a.size > b.size; },
                       kTopEntries);
            insert_top(stats.recent_files, file_entry,
                       [](const FileEntry& a, const FileEntry& b) {
                           return a.modified > b.modified;
                       },
                       kTopEntries);
        }

        ++scanned;
        if (progress && scanned % 50 == 0)
            progress(scan);
        if (cancelled && cancelled->load(std::memory_order_relaxed))
            return false;
        return true;
    };

    const fs::directory_options iterator_options = fs::directory_options::skip_permission_denied;
    fs::recursive_directory_iterator it(root, iterator_options, ec), end;
    if (!ec) {
        for (; it != end; it.increment(ec)) {
            if (ec) {
                ec.clear();
                continue;
            }
            if (!process(*it))
                break;
        }
    } else {
        stats.error = "Cannot iterate root directory: " + ec.message();
        return stats;
    }

    if (progress)
        progress(scan);
    stats.completed = !(cancelled && cancelled->load(std::memory_order_relaxed));
    return stats;
}

} // namespace fep
