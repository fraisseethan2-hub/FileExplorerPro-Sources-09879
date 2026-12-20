#include "fileexplorerpro/operations.h"

#include <algorithm>
#include <sstream>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <shellapi.h>
#pragma comment(lib, "shell32.lib")
#endif

namespace fep {

namespace {

void notify_progress(const OperationManager::Progress& progress,
                     const std::string& operation,
                     const Path& current,
                     std::size_t completed, std::size_t total,
                     bool finished = false, bool cancelled = false,
                     const std::string& error = {}) {
    if (!progress) return;
    OperationProgress p;
    p.operation = operation;
    p.current_path = wide_to_utf8(current);
    p.completed = completed;
    p.total = total;
    p.finished = finished;
    p.cancelled = cancelled;
    p.error = error;
    progress(p);
}

OperationRecord make_record(const std::string& operation,
                            const Path& source,
                            const Path& destination,
                            const std::string& status,
                            const std::string& error = {}) {
    OperationRecord rec;
    rec.operation = operation;
    rec.source = wide_to_utf8(source);
    rec.destination = wide_to_utf8(destination);
    rec.status = status;
    rec.error = error;
    rec.created = Clock::now();
    return rec;
}

// Resolve a conflict for a single source file.
// Returns the final destination path, or empty if the item should be skipped.
Path resolve_conflict(const Path& source, const Path& dest_dir,
                      ConflictPolicy policy, bool& skipped) {
    skipped = false;
    Path dest = dest_dir / source.filename();
    std::error_code ec;

    if (!std::filesystem::exists(dest, ec)) {
        return dest; // no conflict
    }

    switch (policy) {
        case ConflictPolicy::Ignore:
            skipped = true;
            return {};
        case ConflictPolicy::Replace:
            return dest; // caller will delete/overwrite
        case ConflictPolicy::Rename:
        case ConflictPolicy::Ask: // Ask defaults to Rename for safety in non-interactive context
            return Path(unique_destination(dest));
    }
    return dest;
}

Result copy_single(const Path& source, const Path& dest) {
    std::error_code ec;
    if (std::filesystem::exists(dest, ec)) {
        // Replace: remove existing first
        std::filesystem::remove_all(dest, ec);
        if (ec) {
            return Result::fail("Cannot replace existing: " + wide_to_utf8(dest) +
                                " (" + ec.message() + ")");
        }
    }
    return copy_path(source, dest);
}

Result move_single(const Path& source, const Path& dest) {
    std::error_code ec;
    if (std::filesystem::exists(dest, ec)) {
        std::filesystem::remove_all(dest, ec);
        if (ec) {
            return Result::fail("Cannot replace existing: " + wide_to_utf8(dest) +
                                " (" + ec.message() + ")");
        }
    }
    return move_path(source, dest);
}

} // namespace

Result OperationManager::copy(const std::vector<Path>& sources, const Path& destination,
                              ConflictPolicy conflict, Progress progress,
                              const std::atomic_bool* cancelled) {
    std::error_code ec;

    if (sources.empty()) {
        return Result::fail("No source paths provided");
    }

    // Ensure destination directory exists
    if (!std::filesystem::exists(destination, ec)) {
        auto create_result = fep::create_directory(destination);
        if (!create_result) {
            return Result::fail("Cannot create destination directory: " + create_result.error);
        }
    }
    if (!std::filesystem::is_directory(destination, ec)) {
        return Result::fail("Destination is not a directory: " + wide_to_utf8(destination));
    }

    const std::size_t total = sources.size();
    std::size_t completed = 0;
    std::string last_error;

    for (const auto& source : sources) {
        if (cancelled && cancelled->load()) {
            notify_progress(progress, "copy", source, completed, total, true, true, "Cancelled");
            history_.push_back(make_record("copy", source, destination, "cancelled", "Cancelled"));
            return Result::fail("Operation cancelled");
        }

        if (!std::filesystem::exists(source, ec)) {
            last_error = "Source does not exist: " + wide_to_utf8(source);
            notify_progress(progress, "copy", source, completed, total, false, false, last_error);
            history_.push_back(make_record("copy", source, destination, "failed", last_error));
            ++completed;
            continue;
        }

        notify_progress(progress, "copy", source, completed, total);

        bool skipped = false;
        Path dest = resolve_conflict(source, destination, conflict, skipped);
        if (skipped) {
            notify_progress(progress, "copy", source, completed, total, false, false, "Skipped (conflict)");
            history_.push_back(make_record("copy", source, dest, "skipped", "Conflict ignored"));
            ++completed;
            continue;
        }

        auto result = copy_single(source, dest);
        if (result) {
            history_.push_back(make_record("copy", source, dest, "completed"));
        } else {
            last_error = result.error;
            history_.push_back(make_record("copy", source, dest, "failed", result.error));
        }
        ++completed;
        notify_progress(progress, "copy", source, completed, total, false, false,
                        result ? std::string() : result.error);
    }

    notify_progress(progress, "copy", destination, completed, total, true, false, last_error);
    return last_error.empty() ? Result::ok() : Result::fail(last_error);
}

Result OperationManager::move(const std::vector<Path>& sources, const Path& destination,
                              ConflictPolicy conflict, Progress progress,
                              const std::atomic_bool* cancelled) {
    std::error_code ec;

    if (sources.empty()) {
        return Result::fail("No source paths provided");
    }

    // Ensure destination directory exists
    if (!std::filesystem::exists(destination, ec)) {
        auto create_result = fep::create_directory(destination);
        if (!create_result) {
            return Result::fail("Cannot create destination directory: " + create_result.error);
        }
    }
    if (!std::filesystem::is_directory(destination, ec)) {
        return Result::fail("Destination is not a directory: " + wide_to_utf8(destination));
    }

    const std::size_t total = sources.size();
    std::size_t completed = 0;
    std::string last_error;

    for (const auto& source : sources) {
        if (cancelled && cancelled->load()) {
            notify_progress(progress, "move", source, completed, total, true, true, "Cancelled");
            history_.push_back(make_record("move", source, destination, "cancelled", "Cancelled"));
            return Result::fail("Operation cancelled");
        }

        if (!std::filesystem::exists(source, ec)) {
            last_error = "Source does not exist: " + wide_to_utf8(source);
            notify_progress(progress, "move", source, completed, total, false, false, last_error);
            history_.push_back(make_record("move", source, destination, "failed", last_error));
            ++completed;
            continue;
        }

        notify_progress(progress, "move", source, completed, total);

        bool skipped = false;
        Path dest = resolve_conflict(source, destination, conflict, skipped);
        if (skipped) {
            notify_progress(progress, "move", source, completed, total, false, false, "Skipped (conflict)");
            history_.push_back(make_record("move", source, dest, "skipped", "Conflict ignored"));
            ++completed;
            continue;
        }

        auto result = move_single(source, dest);
        if (result) {
            history_.push_back(make_record("move", source, dest, "completed"));
        } else {
            last_error = result.error;
            history_.push_back(make_record("move", source, dest, "failed", result.error));
        }
        ++completed;
        notify_progress(progress, "move", source, completed, total, false, false,
                        result ? std::string() : result.error);
    }

    notify_progress(progress, "move", destination, completed, total, true, false, last_error);
    return last_error.empty() ? Result::ok() : Result::fail(last_error);
}

Result OperationManager::remove(const std::vector<Path>& targets, bool use_recycle_bin,
                                Progress progress, const std::atomic_bool* cancelled) {
    if (targets.empty()) {
        return Result::fail("No target paths provided");
    }

    const std::size_t total = targets.size();
    std::size_t completed = 0;
    std::string last_error;

    for (const auto& target : targets) {
        if (cancelled && cancelled->load()) {
            notify_progress(progress, "remove", target, completed, total, true, true, "Cancelled");
            history_.push_back(make_record("remove", target, {}, "cancelled", "Cancelled"));
            return Result::fail("Operation cancelled");
        }

        std::error_code ec;
        if (!std::filesystem::exists(target, ec)) {
            last_error = "Target does not exist: " + wide_to_utf8(target);
            notify_progress(progress, "remove", target, completed, total, false, false, last_error);
            history_.push_back(make_record("remove", target, {}, "failed", last_error));
            ++completed;
            continue;
        }

        notify_progress(progress, "remove", target, completed, total);

        Result result;
        if (use_recycle_bin) {
#ifdef _WIN32
            // Use SHFileOperation to send to recycle bin
            std::wstring wide_target = target.wstring();
            wide_target.push_back(L'\0'); // double-null terminate
            wide_target.push_back(L'\0');

            SHFILEOPSTRUCTW op = {};
            op.wFunc = FO_DELETE;
            op.pFrom = wide_target.c_str();
            op.fFlags = FOF_ALLOWUNDO | FOF_NOCONFIRMATION | FOF_NOERRORUI | FOF_SILENT;
            int ret = SHFileOperationW(&op);
            if (ret == 0 && !op.fAnyOperationsAborted) {
                result = Result::ok();
            } else {
                result = Result::fail("Recycle bin delete failed (code " +
                                      std::to_string(ret) + ")");
            }
#else
            // Portable fallback: permanent delete
            result = delete_path(target, false);
#endif
        } else {
            result = delete_path(target, false);
        }

        if (result) {
            history_.push_back(make_record("remove", target, {}, "completed"));
        } else {
            last_error = result.error;
            history_.push_back(make_record("remove", target, {}, "failed", result.error));
        }
        ++completed;
        notify_progress(progress, "remove", target, completed, total, false, false,
                        result ? std::string() : result.error);
    }

    notify_progress(progress, "remove", Path{}, completed, total, true, false, last_error);
    return last_error.empty() ? Result::ok() : Result::fail(last_error);
}

} // namespace fep
