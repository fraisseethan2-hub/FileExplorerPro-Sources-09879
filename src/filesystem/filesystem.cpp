// File Explorer Pro - portable filesystem core.
// Win32 Shell32/Ole32 usage is confined to _WIN32; everything else uses
// only std::filesystem with std::error_code.

#include "fileexplorerpro/filesystem.h"

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <system_error>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <shellapi.h>
#endif

namespace fep {

namespace fs = std::filesystem;

// ---------------------------------------------------------------------------
// Result
// ---------------------------------------------------------------------------

Result Result::ok() {
    Result r;
    r.success = true;
    return r;
}

Result Result::fail(std::string message) {
    Result r;
    r.success = false;
    r.error = std::move(message);
    return r;
}

// ---------------------------------------------------------------------------
// Internal helpers
// ---------------------------------------------------------------------------

namespace {

std::string to_lower(std::string value) {
    std::transform(value.begin(), value.end(), value.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return value;
}

std::string error_message(const std::error_code& ec, const std::string& context) {
    return context + ": " + ec.message();
}

bool is_hidden_entry(const fs::directory_entry& entry) {
#ifdef _WIN32
    DWORD attrs = GetFileAttributesW(entry.path().wstring().c_str());
    if (attrs != INVALID_FILE_ATTRIBUTES && (attrs & FILE_ATTRIBUTE_HIDDEN) != 0)
        return true;
#endif
    const std::string name = entry.path().filename().string();
    return !name.empty() && name.front() == '.';
}

// Maps a lowercase extension (no dot) to a high-level kind string.
std::string kind_from_extension(const std::string& ext_lowercase, bool is_directory) {
    if (is_directory)
        return "folder";
    static const std::pair<const char*, const char*> kKinds[] = {
        {"pdf", "document"}, {"doc", "document"}, {"docx", "document"}, {"odt", "document"},
        {"txt", "document"}, {"rtf", "document"}, {"md", "document"}, {"xls", "document"},
        {"xlsx", "document"}, {"ods", "document"}, {"csv", "document"}, {"ppt", "document"},
        {"pptx", "document"}, {"odp", "document"}, {"epub", "document"},
        {"jpg", "image"}, {"jpeg", "image"}, {"png", "image"}, {"gif", "image"},
        {"bmp", "image"}, {"svg", "image"}, {"webp", "image"}, {"tif", "image"},
        {"tiff", "image"}, {"ico", "image"}, {"heic", "image"},
        {"mp3", "audio"}, {"wav", "audio"}, {"flac", "audio"}, {"ogg", "audio"},
        {"m4a", "audio"}, {"wma", "audio"}, {"aac", "audio"}, {"opus", "audio"},
        {"mp4", "video"}, {"mkv", "video"}, {"avi", "video"}, {"mov", "video"},
        {"wmv", "video"}, {"webm", "video"}, {"m4v", "video"}, {"flv", "video"},
        {"mpg", "video"}, {"mpeg", "video"},
        {"zip", "archive"}, {"rar", "archive"}, {"7z", "archive"}, {"tar", "archive"},
        {"gz", "archive"}, {"bz2", "archive"}, {"xz", "archive"}, {"iso", "archive"},
        {"cab", "archive"},
        {"exe", "executable"}, {"msi", "executable"}, {"bat", "executable"},
        {"cmd", "executable"}, {"com", "executable"}, {"scr", "executable"},
        {"apk", "executable"}, {"dll", "executable"}, {"sh", "executable"},
        {"jar", "executable"}, {"bin", "executable"},
    };
    for (const auto& [ext, kind] : kKinds) {
        if (ext_lowercase == ext)
            return kind;
    }
    return "other";
}

Clock::time_point file_time_to_system(fs::file_time_type tp) {
    return std::chrono::time_point_cast<Clock::duration>(
        tp - fs::file_time_type::clock::now() + Clock::now());
}

#ifdef _WIN32
Clock::time_point filetime_to_system(const FILETIME& ft) {
    ULARGE_INTEGER ui{};
    ui.LowPart = ft.dwLowDateTime;
    ui.HighPart = ft.dwHighDateTime;
    // FILETIME: 100-ns intervals since 1601-01-01; Unix epoch diff = 11644473600 s.
    constexpr std::uint64_t kEpochDiff100ns = 11644473600ULL * 10000000ULL;
    if (ui.QuadPart < kEpochDiff100ns)
        return Clock::time_point{};
    std::chrono::duration<std::uint64_t, std::ratio<1, 10000000>> d(ui.QuadPart - kEpochDiff100ns);
    return Clock::time_point(std::chrono::duration_cast<Clock::duration>(d));
}

bool win32_file_times(const Path& path, Clock::time_point& created,
                      Clock::time_point& modified, Clock::time_point& accessed) {
    WIN32_FILE_ATTRIBUTE_DATA data{};
    if (!GetFileAttributesExW(path.wstring().c_str(), GetFileExInfoStandard, &data))
        return false;
    created = filetime_to_system(data.ftCreationTime);
    modified = filetime_to_system(data.ftLastWriteTime);
    accessed = filetime_to_system(data.ftLastAccessTime);
    return true;
}
#endif // _WIN32

} // namespace

// ---------------------------------------------------------------------------
// Unicode / path conversion
// ---------------------------------------------------------------------------

std::string wide_to_utf8(const Path& path) {
#ifdef _WIN32
    const std::wstring wide = path.wstring();
    if (wide.empty())
        return {};
    const int size = WideCharToMultiByte(CP_UTF8, 0, wide.data(), static_cast<int>(wide.size()),
                                         nullptr, 0, nullptr, nullptr);
    if (size <= 0)
        return {};
    std::string out(static_cast<std::size_t>(size), '\0');
    WideCharToMultiByte(CP_UTF8, 0, wide.data(), static_cast<int>(wide.size()),
                        out.data(), size, nullptr, nullptr);
    return out;
#else
    // POSIX paths are byte strings; reinterpret the C++20 u8string.
    const std::u8string u8 = path.u8string();
    return std::string(reinterpret_cast<const char*>(u8.data()), u8.size());
#endif
}

Path utf8_to_path(const std::string& value) {
#ifdef _WIN32
    if (value.empty())
        return {};
    const int size = MultiByteToWideChar(CP_UTF8, 0, value.data(), static_cast<int>(value.size()),
                                         nullptr, 0);
    if (size <= 0)
        return Path(value); // fall back to raw bytes
    std::wstring wide(static_cast<std::size_t>(size), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, value.data(), static_cast<int>(value.size()),
                        wide.data(), size);
    return Path(wide);
#else
    return Path(value);
#endif
}

// ---------------------------------------------------------------------------
// Listing / metadata
// ---------------------------------------------------------------------------

FileEntry entry_from_path(const Path& path) {
    FileEntry entry;
    entry.path = path;
    entry.name = path.filename().string();
    if (entry.name.empty())
        entry.name = path.string();

    std::error_code ec;
    entry.is_directory = fs::is_directory(path, ec);
    if (ec) {
        entry.is_directory = false;
        ec.clear();
    }

    if (!entry.is_directory) {
        entry.size = fs::file_size(path, ec);
        if (ec)
            entry.size = 0;
    }

    entry.extension = path.extension().string();
    if (!entry.extension.empty() && entry.extension.front() == '.')
        entry.extension.erase(entry.extension.begin());
    entry.extension = to_lower(entry.extension);
    entry.kind = kind_from_extension(entry.extension, entry.is_directory);

    const fs::file_time_type write_time = fs::last_write_time(path, ec);
    const Clock::time_point modified =
        ec ? Clock::time_point{} : file_time_to_system(write_time);
    entry.modified = modified;
    entry.accessed = modified;
    entry.created = modified;
#ifdef _WIN32
    Clock::time_point created, modified_win, accessed_win;
    if (win32_file_times(path, created, modified_win, accessed_win)) {
        entry.created = created;
        entry.modified = modified_win;
        entry.accessed = accessed_win;
    }
#endif
    return entry;
}

bool path_exists(const Path& path) {
    std::error_code ec;
    const bool exists = fs::exists(path, ec);
    return !ec && exists;
}

DirectoryListing list_directory(const Path& path, bool include_hidden) {
    DirectoryListing listing;
    listing.path = path;

    std::error_code ec;
    if (!fs::is_directory(path, ec) || ec)
        return listing;

    fs::directory_iterator it(path, fs::directory_options::skip_permission_denied, ec);
    const fs::directory_iterator end;
    if (ec)
        return listing;

    for (; it != end; it.increment(ec)) {
        if (ec) {
            ec.clear();
            continue;
        }
        if (!include_hidden && is_hidden_entry(*it))
            continue;
        listing.entries.push_back(entry_from_path(it->path()));
    }

    std::sort(listing.entries.begin(), listing.entries.end(),
              [](const FileEntry& a, const FileEntry& b) {
                  if (a.is_directory != b.is_directory)
                      return a.is_directory > b.is_directory; // directories first
                  return to_lower(a.name) < to_lower(b.name);
              });
    return listing;
}

// ---------------------------------------------------------------------------
// Create / rename / copy / move / delete
// ---------------------------------------------------------------------------

Result create_directory(const Path& path) {
    if (path.empty())
        return Result::fail("Path is empty.");
    std::error_code ec;
    if (fs::exists(path, ec)) {
        if (!ec && fs::is_directory(path, ec))
            return Result::ok();
        return Result::fail("A non-directory entry already exists at this path.");
    }
    if (!fs::create_directories(path, ec) && ec)
        return Result::fail(error_message(ec, "Cannot create directory"));
    return Result::ok();
}

Result create_file(const Path& path) {
    if (path.empty())
        return Result::fail("Path is empty.");
    std::error_code ec;
    if (fs::exists(path, ec))
        return Result::fail("A file already exists at this path.");
    std::ofstream stream(path, std::ios::binary);
    if (!stream)
        return Result::fail("Cannot create file: " + path.string());
    return Result::ok();
}

Result rename_path(const Path& source, const Path& destination) {
    if (source.empty() || destination.empty())
        return Result::fail("Source or destination path is empty.");
    std::error_code ec;
    if (!fs::exists(source, ec) || ec)
        return Result::fail("Source does not exist: " + source.string());
    fs::rename(source, destination, ec);
    if (ec)
        return Result::fail(error_message(ec, "Rename failed"));
    return Result::ok();
}

Result copy_path(const Path& source, const Path& destination) {
    if (source.empty() || destination.empty())
        return Result::fail("Source or destination path is empty.");
    std::error_code ec;
    const fs::file_status status = fs::symlink_status(source, ec);
    if (ec || !fs::exists(status))
        return Result::fail("Source does not exist: " + source.string());

    if (fs::is_directory(status)) {
        fs::copy(source, destination,
                 fs::copy_options::recursive | fs::copy_options::copy_symlinks, ec);
    } else {
        // Fail rather than overwrite; callers can use unique_destination().
        fs::copy_file(source, destination, fs::copy_options::none, ec);
    }
    if (ec)
        return Result::fail(error_message(ec, "Copy failed"));
    return Result::ok();
}

Result delete_path(const Path& path, bool use_recycle_bin) {
    if (path.empty())
        return Result::fail("Path is empty.");
    std::error_code ec;
    if (!fs::exists(path, ec) || ec)
        return Result::fail("Path does not exist: " + path.string());

#ifdef _WIN32
    if (use_recycle_bin) {
        // SHFileOperationW requires a double-null-terminated path list.
        std::wstring from = path.wstring();
        from.push_back(L'\0');
        SHFILEOPSTRUCTW op{};
        op.wFunc = FO_DELETE;
        op.pFrom = from.c_str();
        op.fFlags = FOF_ALLOWUNDO | FOF_NOCONFIRMATION | FOF_NOERRORUI | FOF_SILENT;
        const int ret = SHFileOperationW(&op);
        if (ret == 0 && !op.fAnyOperationsAborted)
            return Result::ok();
        return Result::fail("Recycle bin delete failed (SHFileOperation code " +
                            std::to_string(ret) + ").");
    }
#endif
    (void)use_recycle_bin;
    fs::remove_all(path, ec);
    if (ec)
        return Result::fail(error_message(ec, "Delete failed"));
    return Result::ok();
}

Result move_path(const Path& source, const Path& destination) {
    if (source.empty() || destination.empty())
        return Result::fail("Source or destination path is empty.");
    std::error_code ec;
    if (!fs::exists(source, ec) || ec)
        return Result::fail("Source does not exist: " + source.string());

    fs::rename(source, destination, ec);
    if (!ec)
        return Result::ok();

    // Cross-volume or other rename failure: fall back to copy + delete.
    const Result copied = copy_path(source, destination);
    if (!copied)
        return Result::fail("Move failed: " + ec.message());
    const Result removed = delete_path(source, false);
    if (!removed)
        return Result::fail("Copy succeeded but source could not be removed: " + removed.error);
    return Result::ok();
}

// ---------------------------------------------------------------------------
// Open / clipboard
// ---------------------------------------------------------------------------

Result open_path(const Path& path, const std::string& verb) {
    std::error_code ec;
    if (!fs::exists(path, ec) || ec)
        return Result::fail("Path does not exist: " + path.string());

#ifdef _WIN32
    const std::wstring wide_verb = utf8_to_path(verb).wstring();
    const HINSTANCE ret = ShellExecuteW(nullptr, wide_verb.c_str(), path.wstring().c_str(),
                                        nullptr, nullptr, SW_SHOWNORMAL);
    const std::intptr_t code = reinterpret_cast<std::intptr_t>(ret);
    if (code <= 32)
        return Result::fail("ShellExecute failed (code " + std::to_string(code) + ").");
    return Result::ok();
#elif defined(__APPLE__)
    (void)verb;
    const std::string command = "open \"" + wide_to_utf8(path) + "\"";
    if (std::system(command.c_str()) != 0)
        return Result::fail("Failed to open path with 'open'.");
    return Result::ok();
#elif defined(__linux__)
    (void)verb;
    const std::string command = "xdg-open \"" + wide_to_utf8(path) + "\"";
    if (std::system(command.c_str()) != 0)
        return Result::fail("Failed to open path with 'xdg-open'.");
    return Result::ok();
#else
    (void)verb;
    return Result::fail("Opening paths is not supported on this platform.");
#endif
}

Result copy_text_to_clipboard(const std::string& text) {
#ifdef _WIN32
    if (text.empty())
        return Result::ok();
    const std::wstring wide = utf8_to_path(text).wstring();
    if (!OpenClipboard(nullptr))
        return Result::fail("OpenClipboard failed.");
    EmptyClipboard();
    HGLOBAL memory = GlobalAlloc(GMEM_MOVEABLE, (wide.size() + 1) * sizeof(wchar_t));
    if (memory == nullptr) {
        CloseClipboard();
        return Result::fail("GlobalAlloc failed.");
    }
    wchar_t* destination = static_cast<wchar_t*>(GlobalLock(memory));
    if (destination == nullptr) {
        GlobalFree(memory);
        CloseClipboard();
        return Result::fail("GlobalLock failed.");
    }
    std::memcpy(destination, wide.c_str(), (wide.size() + 1) * sizeof(wchar_t));
    GlobalUnlock(memory);
    if (SetClipboardData(CF_UNICODETEXT, memory) == nullptr) {
        GlobalFree(memory);
        CloseClipboard();
        return Result::fail("SetClipboardData failed.");
    }
    CloseClipboard();
    return Result::ok();
#else
    (void)text;
    return Result::fail("Clipboard access is not supported on this platform.");
#endif
}

std::string unique_destination(const Path& destination) {
    std::error_code ec;
    if (!fs::exists(destination, ec))
        return destination.string();

    const Path parent = destination.parent_path();
    const std::string stem = destination.stem().string();
    const std::string extension = destination.extension().string();
    for (int i = 1; i < 100000; ++i) {
        const Path candidate =
            parent / (stem + " (" + std::to_string(i) + ")" + extension);
        if (!fs::exists(candidate, ec))
            return candidate.string();
    }
    return destination.string();
}

} // namespace fep
