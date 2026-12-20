#include "fileexplorerpro/classification.h"
#include "fileexplorerpro/database.h"
#include "fileexplorerpro/duplicates.h"
#include "fileexplorerpro/favorites.h"
#include "fileexplorerpro/filesystem.h"
#include "fileexplorerpro/navigation.h"
#include "fileexplorerpro/operations.h"
#include "fileexplorerpro/preview.h"
#include "fileexplorerpro/search.h"
#include "fileexplorerpro/settings.h"
#include "fileexplorerpro/statistics.h"

#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>

namespace {

int failures = 0;

void check(bool condition, const std::string& message) {
    if (!condition) {
        ++failures;
        std::cerr << "FAIL: " << message << '\n';
    }
}

void write_file(const fep::Path& path, const std::string& content) {
    std::ofstream output(path, std::ios::binary | std::ios::trunc);
    output << content;
}

} // namespace

int main() {
    const auto root = std::filesystem::temp_directory_path() / "fileexplorerpro-core-tests";
    std::error_code ec;
    std::filesystem::remove_all(root, ec);
    std::filesystem::create_directories(root / "docs");
    std::filesystem::create_directories(root / "images");
    write_file(root / "alpha.txt", "alpha content");
    write_file(root / "docs" / "beta.txt", "alpha content");
    write_file(root / "images" / "gamma.bin", "gamma");

    const auto listing = fep::list_directory(root);
    check(listing.entries.size() >= 3, "directory listing contains entries");
    check(fep::entry_from_path(root / "alpha.txt").size == 13, "file size metadata");

    check(fep::create_directory(root / "new-folder").success, "create directory");
    check(fep::create_file(root / "new-file.txt").success, "create file");
    check(fep::rename_path(root / "new-file.txt", root / "renamed.txt").success, "rename file");
    check(fep::copy_path(root / "renamed.txt", root / "copied.txt").success, "copy file");
    check(fep::move_path(root / "copied.txt", root / "docs" / "moved.txt").success, "move file");
    check(fep::delete_path(root / "renamed.txt", false).success, "delete file");

    fep::NavigationManager navigation;
    check(navigation.count() == 1, "initial tab");
    const auto first_tab = navigation.add_tab(root);
    check(first_tab == 1 && navigation.count() == 2, "add tab");
    check(navigation.navigate(root / "docs"), "navigate tab");
    check(navigation.can_go_back() && navigation.back(), "navigation history back");
    check(navigation.can_go_forward() && navigation.forward(), "navigation history forward");
    check(navigation.duplicate_tab(0) == 1 && navigation.count() == 3, "duplicate tab");
    check(navigation.close_tab(1) && navigation.count() == 2, "close tab");
    check(navigation.close_tab(1) && navigation.count() == 1, "close last extra tab");

    fep::Settings settings;
    settings.theme = "dark";
    settings.indexed_locations = {root};
    settings.open_tabs = {root, root / "docs"};
    const auto restored = fep::settings_from_json(fep::settings_to_json(settings));
    check(restored.theme == "dark" && restored.indexed_locations.size() == 1,
          "JSON settings round trip");
    fep::SettingsStore settings_store(root / "settings.json");
    check(settings_store.save(settings).success, "save settings");
    check(settings_store.load().open_tabs.size() == 2, "load settings");

    fep::Database database(root / "test.sqlite");
    std::string error;
    check(database.open(error), "open SQLite database: " + error);
    fep::FavoriteManager favorites(database);
    check(favorites.add(root / "docs", "Projets", "test", error), "add favorite: " + error);
    check(favorites.items().size() == 1, "favorite persisted");
    check(database.add_history("folder", root, "test", error), "add navigation history");
    check(database.history().size() == 1, "read navigation history");
    check(database.add_search("alpha", root, error), "add search history");
    check(database.searches().size() == 1, "read search history");

    fep::SearchOptions search_options;
    search_options.root = root;
    search_options.query = "alpha";
    search_options.content_match = true;
    const auto search_results = fep::SearchEngine{}.search(search_options, {}, nullptr, &error);
    check(search_results.size() >= 2, "recursive text/name search");

    const auto stats = fep::StatisticsAnalyzer{}.analyze(root);
    check(stats.completed && stats.files >= 4 && stats.total_bytes > 0, "storage statistics");

    const auto duplicates = fep::DuplicateFinder{}.find(root, {}, nullptr, &error);
    check(!duplicates.empty(), "SHA-256 duplicate detection");

    const auto preview = fep::PreviewService{}.inspect(root / "alpha.txt");
    check(preview.is_text && preview.text.find("alpha") != std::string::npos, "text preview");

    fep::ClassificationRule rule;
    rule.name = "Text documents";
    rule.extension = ".txt";
    rule.destination_directory = root / "sorted";
    const fep::ClassificationEngine classifier;
    const auto plan = classifier.simulate(root, {rule});
    check(!plan.empty(), "classification simulation");
    check(classifier.apply(root, {rule}, true).success, "classification dry run");
    check(!std::filesystem::exists(root / "sorted" / "alpha.txt"), "dry run does not move files");

    fep::OperationManager operations;
    check(operations.copy({root / "alpha.txt"}, root / "docs", fep::ConflictPolicy::Rename).success,
          "operation manager copy");

    database.close();
    std::filesystem::remove_all(root, ec);
    if (failures == 0) std::cout << "All core tests passed\n";
    return failures == 0 ? 0 : 1;
}
