#include "fileexplorerpro/favorites.h"

#include "fileexplorerpro/filesystem.h"

#include <algorithm>

namespace fep {

FavoriteManager::FavoriteManager(Database& database) : database_(database) {}

bool FavoriteManager::reload(std::string& error) {
    error.clear();
    items_ = database_.favorites(&error);
    return error.empty();
}

bool FavoriteManager::add(const Path& path, const std::string& category,
                          const std::string& description) {
    std::string error;
    return add(path, category, description, error);
}

bool FavoriteManager::add(const Path& path, const std::string& category,
                          const std::string& description, std::string& error) {
    FavoriteItem item;
    item.path = wide_to_utf8(path);
    item.name = path.filename().empty() ? wide_to_utf8(path) : wide_to_utf8(path.filename());
    item.category = category.empty() ? "Autres" : category;
    item.description = description;
    if (!database_.add_favorite(item, error)) return false;
    return reload(error);
}

bool FavoriteManager::update(const FavoriteItem& item, std::string& error) {
    if (!database_.update_favorite(item, error)) return false;
    return reload(error);
}

bool FavoriteManager::remove(std::int64_t id, std::string& error) {
    if (!database_.remove_favorite(id, error)) return false;
    return reload(error);
}

bool FavoriteManager::move(std::size_t from, std::size_t to, std::string& error) {
    if (from >= items_.size() || to >= items_.size() || from == to) return false;
    std::vector<std::int64_t> order;
    order.reserve(items_.size());
    auto item = items_[from];
    items_.erase(items_.begin() + static_cast<std::ptrdiff_t>(from));
    items_.insert(items_.begin() + static_cast<std::ptrdiff_t>(to), std::move(item));
    for (const auto& entry : items_) order.push_back(entry.id);
    if (!database_.reorder_favorites(order, error)) return reload(error);
    return true;
}

const std::vector<FavoriteItem>& FavoriteManager::items() const { return items_; }

std::vector<std::string> FavoriteManager::categories() {
    return {"Travail", "Personnel", "Documents", "Images", "Téléchargements", "Projets", "Autres"};
}

} // namespace fep
