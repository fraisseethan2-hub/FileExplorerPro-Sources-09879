#pragma once

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace fep {

using Path = std::filesystem::path;
using Clock = std::chrono::system_clock;

enum class ViewMode {
    LargeIcons,
    MediumIcons,
    SmallIcons,
    List,
    Details,
    Compact,
    Gallery
};

struct FileEntry {
    Path path;
    std::string name;
    bool is_directory = false;
    std::uintmax_t size = 0;
    Clock::time_point created{};
    Clock::time_point modified{};
    Clock::time_point accessed{};
    std::string extension;
    std::string kind;
};

struct DirectoryListing {
    Path path;
    std::vector<FileEntry> entries;
};

struct FavoriteItem {
    std::int64_t id = 0;
    std::string path;
    std::string name;
    std::string category = "Autres";
    std::string description;
};

struct HistoryItem {
    std::int64_t id = 0;
    std::string kind;
    std::string path;
    std::string details;
    Clock::time_point created{};
};

struct OperationRecord {
    std::int64_t id = 0;
    std::string operation;
    std::string source;
    std::string destination;
    std::string status;
    std::string error;
    Clock::time_point created{};
};

struct ScanProgress {
    std::uintmax_t files = 0;
    std::uintmax_t directories = 0;
    std::uintmax_t bytes = 0;
    std::string current_path;
};

} // namespace fep
