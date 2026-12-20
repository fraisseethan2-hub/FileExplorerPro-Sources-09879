#pragma once

#include "fileexplorerpro/filesystem.h"
#include "fileexplorerpro/types.h"

#include <atomic>
#include <functional>
#include <string>
#include <vector>

namespace fep {

enum class ConflictPolicy {
    Ask,
    Replace,
    Ignore,
    Rename
};

struct OperationProgress {
    std::string operation;
    std::string current_path;
    std::size_t completed = 0;
    std::size_t total = 0;
    bool finished = false;
    bool cancelled = false;
    std::string error;
};

class OperationManager {
public:
    using Progress = std::function<void(const OperationProgress&)>;

    Result copy(const std::vector<Path>& sources, const Path& destination,
                ConflictPolicy conflict = ConflictPolicy::Ask,
                Progress progress = {}, const std::atomic_bool* cancelled = nullptr);
    Result move(const std::vector<Path>& sources, const Path& destination,
                ConflictPolicy conflict = ConflictPolicy::Ask,
                Progress progress = {}, const std::atomic_bool* cancelled = nullptr);
    Result remove(const std::vector<Path>& targets, bool use_recycle_bin = true,
                  Progress progress = {}, const std::atomic_bool* cancelled = nullptr);
    const std::vector<OperationRecord>& history() const { return history_; }

private:
    std::vector<OperationRecord> history_;
};

} // namespace fep
