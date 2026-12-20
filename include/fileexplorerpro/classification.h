#pragma once

#include "fileexplorerpro/filesystem.h"
#include "fileexplorerpro/types.h"

#include <string>
#include <vector>

namespace fep {

struct ClassificationRule {
    std::int64_t id = 0;
    std::string name;
    std::string extension;
    Path destination_directory;
    int priority = 100;
    bool enabled = true;
};

struct ClassificationItem {
    FileEntry entry;
    Path destination;
};

class ClassificationEngine {
public:
    std::vector<ClassificationItem> simulate(const Path& source_directory,
                                             const std::vector<ClassificationRule>& rules) const;
    Result apply(const Path& source_directory,
                 const std::vector<ClassificationRule>& rules,
                 bool simulation_only = true) const;
};

} // namespace fep
