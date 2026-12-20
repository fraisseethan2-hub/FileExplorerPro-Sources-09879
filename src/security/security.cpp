// File Explorer Pro - path validation and per-user data directories.

#include "fileexplorerpro/security.h"

#include "fileexplorerpro/filesystem.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <system_error>
#include <vector>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <shlobj.h>
#endif

namespace fep {

namespace fs = std::filesystem;

namespace {

std::string to_lower(std::string value) {
    std::transform(value.begin(), value.end(), value.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return value;
}

// Absolute, lexically normal path with separators unified to '/' for
// prefix comparisons. Lowercased on case-insensitive filesystems.
std::string normalized_for_compare(const fs::path& path) {
    std::error_code ec;
    fs::path absolute = fs::absolute(path, ec);
    if (ec)
        absolute = path;
    std::string text = absolute.lexically_normal().string();
    std::replace(text.begin(), text.end(), '\\', '/');
    while (text.size() > 1 && text.back() == '/')
        text.pop_back();
#ifdef _WIN32
    text = to_lower(std::move(text));
#endif
    return text;
}

bool is_prefix_of(const std::string& prefix, const std::string& path) {
    return path == prefix ||
           (path.size() > prefix.size() && path.compare(0, prefix.size(), prefix) == 0 &&
            path[prefix.size()] == '/');
}

#ifdef _WIN32
bool has_readonly_attribute(const fs::path& path) {
    const DWORD attrs = GetFileAttributesW(path.wstring().c_str());
    return attrs != INVALID_FILE_ATTRIBUTES && (attrs & FILE_ATTRIBUTE_READONLY) != 0;
}
#endif

} // namespace

bool is_valid_path(const Path& path, std::string& error) {
    error.clear();
    if (path.empty()) {
        error = "Path is empty.";
        return false;
    }
    const std::string text = path.string();
    for (const unsigned char c : text) {
        if (c < 32) {
            error = "Path contains control characters.";
            return false;
        }
    }
#ifdef _WIN32
    for (std::size_t i = 0; i < text.size(); ++i) {
        const char c = text[i];
        if (c == '<' || c == '>' || c == '"' || c == '|' || c == '?' || c == '*') {
            error = "Path contains invalid characters.";
            return false;
        }
        if (c == ':' && i != 1) { // only the drive-letter colon is allowed
            error = "Path contains an unexpected ':'.";
            return false;
        }
    }
    // Each component must not end with a space or a dot on Windows.
    std::size_t component_start = 0;
    for (std::size_t i = 0; i <= text.size(); ++i) {
        if (i == text.size() || text[i] == '\\' || text[i] == '/') {
            if (i > component_start) {
                const char last = text[i - 1];
                if (last == ' ' || last == '.') {
                    error = "Path components must not end with a space or a dot.";
                    return false;
                }
            }
            component_start = i + 1;
        }
    }
#endif
    return true;
}

bool is_protected_system_path(const Path& path) {
    if (path.empty())
        return false;
    std::vector<fs::path> protected_roots;
#ifdef _WIN32
    wchar_t windows_directory[MAX_PATH] = {};
    if (GetWindowsDirectoryW(windows_directory, MAX_PATH) > 0)
        protected_roots.emplace_back(windows_directory);
    for (const char* variable : {"ProgramFiles", "ProgramFiles(x86)", "ProgramW6432"}) {
        if (const char* value = std::getenv(variable); value != nullptr && *value != '\0')
            protected_roots.emplace_back(utf8_to_path(value));
    }
    protected_roots.emplace_back("C:\\System Volume Information");
    protected_roots.emplace_back("C:\\$Recycle.Bin");
#else
    for (const char* root : {"/bin", "/boot", "/etc", "/dev", "/proc", "/sys", "/sbin",
                             "/usr", "/lib", "/lib64", "/var", "/root", "/run"})
        protected_roots.emplace_back(root);
#endif

    const std::string target = normalized_for_compare(path);
    for (const fs::path& root : protected_roots) {
        if (is_prefix_of(normalized_for_compare(root), target))
            return true;
    }
    return false;
}

bool can_write(const Path& path, std::string& error) {
    error.clear();
    std::error_code ec;
    if (path.empty()) {
        error = "Path is empty.";
        return false;
    }

    // If the path does not exist yet, test the nearest existing ancestor.
    fs::path target = path;
    if (!fs::exists(target, ec) || ec) {
        fs::path parent = target.parent_path();
        while (!parent.empty() && !fs::exists(parent, ec)) {
            const fs::path next = parent.parent_path();
            if (next == parent)
                break;
            parent = next;
        }
        if (parent.empty() || !fs::exists(parent, ec)) {
            error = "No existing parent directory to test against.";
            return false;
        }
        target = parent;
    }

    bool writable = false;
    if (fs::is_directory(target, ec) && !ec) {
#ifdef _WIN32
        // std::filesystem permission bits do not reflect NTFS ACLs on
        // Windows; the read-only/system attributes are the usable signal.
        const DWORD attrs = GetFileAttributesW(target.wstring().c_str());
        writable = attrs != INVALID_FILE_ATTRIBUTES &&
                   (attrs & (FILE_ATTRIBUTE_READONLY | FILE_ATTRIBUTE_SYSTEM)) == 0;
#else
        const fs::perms permissions = fs::status(target, ec).permissions();
        writable = (permissions & fs::perms::owner_write) != fs::perms::none;
#endif
    } else {
#ifdef _WIN32
        writable = !has_readonly_attribute(target);
#else
        const fs::perms permissions = fs::status(target, ec).permissions();
        writable = (permissions & (fs::perms::owner_write | fs::perms::group_write |
                                   fs::perms::others_write)) != fs::perms::none;
#endif
    }
    if (!writable) {
        error = "Path is not writable: " + path.string();
        return false;
    }
    return true;
}

Path local_application_data() {
#ifdef _WIN32
    // SHGetFolderPathW/CSIDL_LOCAL_APPDATA avoids the FOLDERID_LocalAppData
    // GUID symbol, which some toolchains require an extra import lib for.
    wchar_t buffer[MAX_PATH] = {};
    if (SUCCEEDED(SHGetFolderPathW(nullptr, CSIDL_LOCAL_APPDATA, nullptr, 0, buffer)) &&
        buffer[0] != L'\0')
        return Path(buffer);
    if (const char* value = std::getenv("LOCALAPPDATA"); value != nullptr && *value != '\0')
        return utf8_to_path(value);
    return Path("C:\\");
#else
    if (const char* xdg = std::getenv("XDG_DATA_HOME"); xdg != nullptr && *xdg != '\0')
        return Path(xdg);
#ifdef __APPLE__
    if (const char* home = std::getenv("HOME"); home != nullptr && *home != '\0')
        return Path(home) / "Library" / "Application Support";
#else
    if (const char* home = std::getenv("HOME"); home != nullptr && *home != '\0')
        return Path(home) / ".local" / "share";
#endif
    return Path(".");
#endif
}

Path user_data_directory() {
    const Path directory = local_application_data() / "FileExplorerPro";
    std::error_code ec;
    fs::create_directories(directory, ec); // best effort; return path regardless
    return directory;
}

} // namespace fep
