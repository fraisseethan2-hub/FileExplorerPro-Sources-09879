#pragma once

#include "fileexplorerpro/types.h"
#include "fileexplorerpro/filesystem.h"

#include <string>
#include <vector>

namespace fep {

struct Settings {
    std::string theme = "system";
    ViewMode view_mode = ViewMode::Details;
    bool confirm_delete = true;
    bool indexing_enabled = false;
    bool restore_tabs = true;
    bool auto_classification = false;
    bool show_hidden_files = false;
    std::string last_workspace = "Personnel";
    std::vector<Path> indexed_locations;
    std::vector<Path> open_tabs;
};

class SettingsStore {
public:
    explicit SettingsStore(Path file);

    Settings load() const;
    Result save(const Settings& settings) const;
    Path file() const { return file_; }

private:
    Path file_;
};

std::string settings_to_json(const Settings& settings);
Settings settings_from_json(const std::string& json);

} // namespace fep
