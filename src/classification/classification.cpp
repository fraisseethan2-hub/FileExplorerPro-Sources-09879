#include "fileexplorerpro/classification.h"

#include <algorithm>
#include <cctype>
#include <set>
#include <sstream>

namespace fep {

namespace {

std::string to_lower(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return s;
}

std::string extension_of(const Path& p) {
    std::string ext = p.extension().string();
    if (!ext.empty() && ext[0] == '.') {
        ext.erase(ext.begin());
    }
    return to_lower(ext);
}

// Sort rules by priority (lower number = higher priority), then by id
const ClassificationRule* find_matching_rule(
    const std::string& ext,
    const std::vector<ClassificationRule>& rules) {

    const ClassificationRule* best = nullptr;
    for (const auto& rule : rules) {
        if (!rule.enabled) continue;
        std::string wanted = to_lower(rule.extension);
        if (!wanted.empty() && wanted.front() == '.') wanted.erase(wanted.begin());
        if (wanted != ext) continue;
        if (!best || rule.priority < best->priority ||
            (rule.priority == best->priority && rule.id < best->id)) {
            best = &rule;
        }
    }
    return best;
}

} // namespace

std::vector<ClassificationItem> ClassificationEngine::simulate(
    const Path& source_directory,
    const std::vector<ClassificationRule>& rules) const {

    std::vector<ClassificationItem> items;

    std::error_code ec;
    if (!std::filesystem::exists(source_directory, ec) || ec) return items;
    if (!std::filesystem::is_directory(source_directory, ec)) return items;

    for (const auto& entry : std::filesystem::directory_iterator(source_directory, ec)) {
        if (ec) break;
        if (!entry.is_regular_file(ec) || ec) continue;

        FileEntry fe = entry_from_path(entry.path());
        const std::string ext = extension_of(fe.path);

        const ClassificationRule* rule = find_matching_rule(ext, rules);
        if (!rule) continue; // no matching rule

        ClassificationItem item;
        item.entry = fe;
        item.destination = rule->destination_directory / fe.path.filename();
        items.push_back(std::move(item));
    }

    // Sort by destination path for deterministic output
    std::sort(items.begin(), items.end(),
              [](const ClassificationItem& a, const ClassificationItem& b) {
                  return a.destination < b.destination;
              });

    return items;
}

Result ClassificationEngine::apply(const Path& source_directory,
                                   const std::vector<ClassificationRule>& rules,
                                   bool simulation_only) const {
    // Always compute the simulation first
    auto items = simulate(source_directory, rules);

    if (simulation_only) {
        // Simulation mode: just verify destinations are valid, don't move anything
        for (const auto& item : items) {
            std::error_code ec;
            // A dry run must not create directories or modify the file system.
            if (item.destination.empty()) {
                return Result::fail("Invalid classification destination");
            }
            // Check if destination already exists
            if (std::filesystem::exists(item.destination, ec)) {
                return Result::fail("Destination already exists: " +
                                    wide_to_utf8(item.destination));
            }
        }
        return Result::ok();
    }

    // Actual move mode
    for (const auto& item : items) {
        std::error_code ec;

        // Ensure destination directory exists
        if (!std::filesystem::exists(item.destination.parent_path(), ec)) {
            auto create_result = fep::create_directory(item.destination.parent_path());
            if (!create_result) {
                return Result::fail("Cannot create destination directory '" +
                                    wide_to_utf8(item.destination.parent_path()) +
                                    "': " + create_result.error);
            }
        }

        // Check for conflicts
        if (std::filesystem::exists(item.destination, ec)) {
            return Result::fail("Destination already exists: " +
                                wide_to_utf8(item.destination));
        }

        // Move the file
        auto move_result = move_path(item.entry.path, item.destination);
        if (!move_result) {
            return Result::fail("Failed to move '" + wide_to_utf8(item.entry.path) +
                                "' to '" + wide_to_utf8(item.destination) +
                                "': " + move_result.error);
        }
    }

    return Result::ok();
}

} // namespace fep
