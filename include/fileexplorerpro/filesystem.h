#pragma once

#include "fileexplorerpro/types.h"

#include <string>

namespace fep {

struct Result {
    bool success = false;
    std::string error;

    static Result ok();
    static Result fail(std::string message);
    explicit operator bool() const { return success; }
};

DirectoryListing list_directory(const Path& path, bool include_hidden = true);
FileEntry entry_from_path(const Path& path);
bool path_exists(const Path& path);
std::string wide_to_utf8(const Path& path);
Path utf8_to_path(const std::string& value);

Result create_directory(const Path& path);
Result create_file(const Path& path);
Result rename_path(const Path& source, const Path& destination);
Result copy_path(const Path& source, const Path& destination);
Result move_path(const Path& source, const Path& destination);
Result delete_path(const Path& path, bool use_recycle_bin = true);
Result open_path(const Path& path, const std::string& verb = "open");
Result copy_text_to_clipboard(const std::string& text);
std::string unique_destination(const Path& destination);

} // namespace fep
