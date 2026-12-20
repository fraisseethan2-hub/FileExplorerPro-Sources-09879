#pragma once

#include "fileexplorerpro/database.h"
#include "fileexplorerpro/types.h"

#include <string>
#include <vector>

namespace fep {

class FavoriteManager {
public:
    explicit FavoriteManager(Database& database);

    bool reload(std::string& error);
    bool add(const Path& path, const std::string& category = "Autres",
             const std::string& description = {});
    bool add(const Path& path, const std::string& category,
             const std::string& description, std::string& error);
    bool update(const FavoriteItem& item, std::string& error);
    bool remove(std::int64_t id, std::string& error);
    bool move(std::size_t from, std::size_t to, std::string& error);
    const std::vector<FavoriteItem>& items() const;
    static std::vector<std::string> categories();

private:
    Database& database_;
    std::vector<FavoriteItem> items_;
};

} // namespace fep
