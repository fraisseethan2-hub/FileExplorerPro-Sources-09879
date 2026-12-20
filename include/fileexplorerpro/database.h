#pragma once

#include "fileexplorerpro/types.h"

#include <memory>
#include <string>
#include <vector>

namespace fep {

class Database {
public:
    explicit Database(Path path);
    ~Database();
    Database(const Database&) = delete;
    Database& operator=(const Database&) = delete;

    bool open(std::string& error);
    void close();
    bool is_open() const;
    Path path() const { return path_; }

    bool execute(const std::string& sql, std::string& error);
    bool initialize(std::string& error);

    bool add_favorite(const FavoriteItem& item, std::string& error);
    bool update_favorite(const FavoriteItem& item, std::string& error);
    bool remove_favorite(std::int64_t id, std::string& error);
    bool reorder_favorites(const std::vector<std::int64_t>& ids, std::string& error);
    std::vector<FavoriteItem> favorites(std::string* error = nullptr);

    bool add_history(const std::string& kind, const Path& path,
                     const std::string& details, std::string& error);
    std::vector<HistoryItem> history(const std::string& kind = {},
                                     std::size_t limit = 100,
                                     std::string* error = nullptr);
    bool clear_history(const std::string& kind, std::string& error);

    bool add_search(const std::string& query, const Path& root, std::string& error);
    std::vector<HistoryItem> searches(std::size_t limit = 50, std::string* error = nullptr);

    bool add_operation(const OperationRecord& operation, std::string& error);
    std::vector<OperationRecord> operations(std::size_t limit = 100,
                                            std::string* error = nullptr);

    bool set_value(const std::string& key, const std::string& value, std::string& error);
    bool get_value(const std::string& key, std::string& value, std::string& error);

    bool add_indexed_location(const Path& path, std::string& error);
    bool remove_indexed_location(const Path& path, std::string& error);
    std::vector<Path> indexed_locations(std::string* error = nullptr);

    bool add_classification_rule(const std::string& name, const std::string& extension,
                                 const Path& destination, int priority, bool enabled,
                                 std::string& error);
    std::vector<std::string> classification_rules(std::string* error = nullptr);
    bool add_classification_history(const std::string& source, const Path& destination,
                                    const std::string& status, std::string& error);

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
    Path path_;
};

} // namespace fep
