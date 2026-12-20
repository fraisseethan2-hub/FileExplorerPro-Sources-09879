#include "fileexplorerpro/settings.h"

#include "fileexplorerpro/filesystem.h"
#include "nlohmann/json.hpp"

#include <filesystem>
#include <fstream>
#include <system_error>

namespace fep {
namespace {

using Json = nlohmann::json;

std::string view_mode_name(ViewMode mode) {
    switch (mode) {
        case ViewMode::LargeIcons: return "large_icons";
        case ViewMode::MediumIcons: return "medium_icons";
        case ViewMode::SmallIcons: return "small_icons";
        case ViewMode::List: return "list";
        case ViewMode::Compact: return "compact";
        case ViewMode::Gallery: return "gallery";
        case ViewMode::Details: return "details";
    }
    return "details";
}

ViewMode view_mode_from_name(const std::string& value) {
    if (value == "large_icons") return ViewMode::LargeIcons;
    if (value == "medium_icons") return ViewMode::MediumIcons;
    if (value == "small_icons") return ViewMode::SmallIcons;
    if (value == "list") return ViewMode::List;
    if (value == "compact") return ViewMode::Compact;
    if (value == "gallery") return ViewMode::Gallery;
    return ViewMode::Details;
}

std::vector<Path> paths_from_json(const Json& value) {
    std::vector<Path> result;
    if (!value.is_array()) return result;
    for (const auto& item : value) {
        if (item.is_string()) result.push_back(utf8_to_path(item.get<std::string>()));
    }
    return result;
}

Json paths_to_json(const std::vector<Path>& paths) {
    Json result = Json::array();
    for (const auto& path : paths) result.push_back(wide_to_utf8(path));
    return result;
}

} // namespace

SettingsStore::SettingsStore(Path file) : file_(std::move(file)) {}

Settings SettingsStore::load() const {
    Settings settings;
    std::ifstream input(file_, std::ios::binary);
    if (!input) return settings;
    try {
        const std::string content((std::istreambuf_iterator<char>(input)),
                                  std::istreambuf_iterator<char>());
        settings = settings_from_json(content);
    } catch (...) {
        return Settings{};
    }
    return settings;
}

Result SettingsStore::save(const Settings& settings) const {
    std::error_code ec;
    if (file_.has_parent_path()) {
        std::filesystem::create_directories(file_.parent_path(), ec);
        if (ec) return Result::fail(ec.message());
    }
    Path temporary = file_;
    temporary.concat(".tmp");
    {
        std::ofstream output(temporary, std::ios::binary | std::ios::trunc);
        if (!output) return Result::fail("Impossible d'écrire les paramètres");
        output << settings_to_json(settings);
        output.flush();
        if (!output) return Result::fail("Échec de l'écriture des paramètres");
    }
    std::filesystem::rename(temporary, file_, ec);
    if (ec) {
        std::filesystem::remove(file_, ec);
        ec.clear();
        std::filesystem::rename(temporary, file_, ec);
    }
    if (ec) return Result::fail(ec.message());
    return Result::ok();
}

std::string settings_to_json(const Settings& settings) {
    Json json;
    json["theme"] = settings.theme;
    json["view_mode"] = view_mode_name(settings.view_mode);
    json["confirm_delete"] = settings.confirm_delete;
    json["indexing_enabled"] = settings.indexing_enabled;
    json["restore_tabs"] = settings.restore_tabs;
    json["auto_classification"] = settings.auto_classification;
    json["show_hidden_files"] = settings.show_hidden_files;
    json["last_workspace"] = settings.last_workspace;
    json["indexed_locations"] = paths_to_json(settings.indexed_locations);
    json["open_tabs"] = paths_to_json(settings.open_tabs);
    return json.dump(2);
}

Settings settings_from_json(const std::string& content) {
    const Json json = Json::parse(content);
    Settings settings;
    if (json.contains("theme") && json["theme"].is_string())
        settings.theme = json["theme"].get<std::string>();
    if (json.contains("view_mode") && json["view_mode"].is_string())
        settings.view_mode = view_mode_from_name(json["view_mode"].get<std::string>());
    if (json.contains("confirm_delete") && json["confirm_delete"].is_boolean())
        settings.confirm_delete = json["confirm_delete"].get<bool>();
    if (json.contains("indexing_enabled") && json["indexing_enabled"].is_boolean())
        settings.indexing_enabled = json["indexing_enabled"].get<bool>();
    if (json.contains("restore_tabs") && json["restore_tabs"].is_boolean())
        settings.restore_tabs = json["restore_tabs"].get<bool>();
    if (json.contains("auto_classification") && json["auto_classification"].is_boolean())
        settings.auto_classification = json["auto_classification"].get<bool>();
    if (json.contains("show_hidden_files") && json["show_hidden_files"].is_boolean())
        settings.show_hidden_files = json["show_hidden_files"].get<bool>();
    if (json.contains("last_workspace") && json["last_workspace"].is_string())
        settings.last_workspace = json["last_workspace"].get<std::string>();
    if (json.contains("indexed_locations"))
        settings.indexed_locations = paths_from_json(json["indexed_locations"]);
    if (json.contains("open_tabs"))
        settings.open_tabs = paths_from_json(json["open_tabs"]);
    return settings;
}

} // namespace fep
