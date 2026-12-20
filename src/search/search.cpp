// File Explorer Pro - recursive filtered search with optional content matching.

#include "fileexplorerpro/search.h"

#include "fileexplorerpro/filesystem.h"

#include <algorithm>
#include <cctype>
#include <fstream>
#include <limits>
#include <system_error>

namespace fep {

namespace fs = std::filesystem;

namespace {

std::string to_lower(std::string value) {
    std::transform(value.begin(), value.end(), value.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return value;
}

bool contains_case_insensitive(const std::string& haystack, const std::string& needle_lowercase) {
    return to_lower(haystack).find(needle_lowercase) != std::string::npos;
}

// Cheap binary heuristic: NUL bytes in the first chunk mean "not text".
bool looks_binary(const std::string& sample) {
    const std::size_t check = sample.size() < 512 ? sample.size() : 512;
    for (std::size_t i = 0; i < check; ++i) {
        if (sample[i] == '\0')
            return true;
    }
    return false;
}

// Reads at most a few MB of a file and checks for the query as text.
bool content_contains(const Path& path, const std::string& needle_lowercase) {
    std::ifstream stream(path, std::ios::binary);
    if (!stream)
        return false;
    constexpr std::size_t kMaxBytes = 4 * 1024 * 1024; // 4 MB cap per file
    std::string content;
    content.reserve(64 * 1024);
    char buffer[64 * 1024];
    while (stream && content.size() < kMaxBytes) {
        stream.read(buffer, sizeof(buffer));
        const std::streamsize got = stream.gcount();
        if (got <= 0)
            break;
        content.append(buffer, static_cast<std::size_t>(got));
        if (looks_binary(content))
            return false;
    }
    if (content.empty())
        return false;
    return contains_case_insensitive(content, needle_lowercase);
}

} // namespace

bool SearchEngine::matches_kind(const FileEntry& entry, const std::string& kind) {
    if (kind.empty())
        return true;
    std::string wanted = to_lower(kind);
    const std::string actual = to_lower(entry.kind);
    if (wanted == actual)
        return true;
    // Accept "directory" as a synonym for "folder".
    auto normalize = [](std::string k) {
        if (k == "directory")
            return std::string("folder");
        return k;
    };
    return normalize(wanted) == normalize(actual);
}

std::vector<FileEntry> SearchEngine::search(const SearchOptions& options, Progress progress,
                                            const std::atomic_bool* cancelled,
                                            std::string* error) const {
    std::vector<FileEntry> results;
    if (error)
        error->clear();

    std::error_code ec;
    if (options.root.empty() || !fs::is_directory(options.root, ec) || ec) {
        if (error)
            *error = "Root directory does not exist: " + options.root.string();
        return results;
    }

    const std::string query_lower = to_lower(options.query);
    std::string extension_filter = to_lower(options.extension);
    if (!extension_filter.empty() && extension_filter.front() == '.')
        extension_filter.erase(extension_filter.begin());
    const std::string kind_filter = to_lower(options.kind);
    const std::size_t max_results = options.maximum_results == 0
                                        ? std::numeric_limits<std::size_t>::max()
                                        : options.maximum_results;

    ScanProgress scan;
    std::size_t scanned = 0;

    // Returns false when the scan should stop (cancelled or enough results).
    auto consider = [&](const fs::directory_entry& entry) -> bool {
        if (cancelled && cancelled->load(std::memory_order_relaxed))
            return false;
        FileEntry file_entry = entry_from_path(entry.path());
        scan.current_path = file_entry.path.string();
        if (file_entry.is_directory) {
            ++scan.directories;
        } else {
            ++scan.files;
            scan.bytes += file_entry.size;
        }

        bool match = true;
        bool query_match = query_lower.empty() ||
                           contains_case_insensitive(file_entry.name, query_lower);
        if (match && options.content_match && !query_lower.empty() &&
            !file_entry.is_directory && !query_match)
            query_match = content_contains(file_entry.path, query_lower);
        if (match && !query_match)
            match = false;
        if (match && !extension_filter.empty() &&
            to_lower(file_entry.extension) != extension_filter)
            match = false;
        if (match && !kind_filter.empty() && !matches_kind(file_entry, kind_filter))
            match = false;
        if (match && options.minimum_size >= 0 &&
            file_entry.size < static_cast<std::uintmax_t>(options.minimum_size))
            match = false;
        if (match && options.maximum_size >= 0 &&
            file_entry.size > static_cast<std::uintmax_t>(options.maximum_size))
            match = false;

        if (match)
            results.push_back(std::move(file_entry));

        ++scanned;
        if (progress && scanned % 50 == 0)
            progress(scan);
        if (cancelled && cancelled->load(std::memory_order_relaxed))
            return false;
        return results.size() < max_results;
    };

    const fs::directory_options iterator_options = fs::directory_options::skip_permission_denied;
    if (options.recursive) {
        fs::recursive_directory_iterator it(options.root, iterator_options, ec), end;
        if (ec) {
            if (error)
                *error = "Cannot iterate root directory: " + ec.message();
            return results;
        }
        for (; it != end; it.increment(ec)) {
            if (ec) {
                ec.clear();
                continue;
            }
            if (!consider(*it))
                break;
        }
    } else {
        fs::directory_iterator it(options.root, iterator_options, ec), end;
        if (ec) {
            if (error)
                *error = "Cannot iterate root directory: " + ec.message();
            return results;
        }
        for (; it != end; it.increment(ec)) {
            if (ec) {
                ec.clear();
                continue;
            }
            if (!consider(*it))
                break;
        }
    }

    if (progress)
        progress(scan);
    std::sort(results.begin(), results.end(),
              [](const FileEntry& a, const FileEntry& b) {
                  return to_lower(a.name) < to_lower(b.name);
              });
    return results;
}

} // namespace fep
