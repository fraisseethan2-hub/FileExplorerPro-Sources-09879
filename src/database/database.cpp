#include "fileexplorerpro/database.h"

#include "fileexplorerpro/filesystem.h"
#include "sqlite3.h"

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <sstream>
#include <utility>

namespace fep {
namespace {

constexpr const char* kSchema = R"sql(
PRAGMA foreign_keys = ON;
CREATE TABLE IF NOT EXISTS FavoriteGroups (
    id INTEGER PRIMARY KEY AUTOINCREMENT,
    name TEXT NOT NULL UNIQUE,
    description TEXT NOT NULL DEFAULT ''
);
CREATE TABLE IF NOT EXISTS Favorites (
    id INTEGER PRIMARY KEY AUTOINCREMENT,
    path TEXT NOT NULL UNIQUE,
    name TEXT NOT NULL,
    category TEXT NOT NULL DEFAULT 'Autres',
    description TEXT NOT NULL DEFAULT '',
    position INTEGER NOT NULL DEFAULT 0,
    created_at TEXT NOT NULL DEFAULT CURRENT_TIMESTAMP
);
CREATE TABLE IF NOT EXISTS SearchHistory (
    id INTEGER PRIMARY KEY AUTOINCREMENT,
    query TEXT NOT NULL,
    root TEXT NOT NULL,
    created_at TEXT NOT NULL DEFAULT CURRENT_TIMESTAMP
);
CREATE INDEX IF NOT EXISTS idx_search_history_created ON SearchHistory(created_at DESC);
CREATE TABLE IF NOT EXISTS NavigationHistory (
    id INTEGER PRIMARY KEY AUTOINCREMENT,
    kind TEXT NOT NULL,
    path TEXT NOT NULL,
    details TEXT NOT NULL DEFAULT '',
    created_at TEXT NOT NULL DEFAULT CURRENT_TIMESTAMP
);
CREATE INDEX IF NOT EXISTS idx_navigation_history_created ON NavigationHistory(created_at DESC);
CREATE TABLE IF NOT EXISTS Workspace (
    id INTEGER PRIMARY KEY AUTOINCREMENT,
    name TEXT NOT NULL UNIQUE,
    settings_json TEXT NOT NULL DEFAULT '{}'
);
CREATE TABLE IF NOT EXISTS WorkspaceTabs (
    id INTEGER PRIMARY KEY AUTOINCREMENT,
    workspace_id INTEGER NOT NULL REFERENCES Workspace(id) ON DELETE CASCADE,
    position INTEGER NOT NULL,
    path TEXT NOT NULL,
    title TEXT NOT NULL DEFAULT ''
);
CREATE TABLE IF NOT EXISTS ClassificationRules (
    id INTEGER PRIMARY KEY AUTOINCREMENT,
    name TEXT NOT NULL,
    extension TEXT NOT NULL,
    destination TEXT NOT NULL,
    priority INTEGER NOT NULL DEFAULT 100,
    enabled INTEGER NOT NULL DEFAULT 1
);
CREATE TABLE IF NOT EXISTS ClassificationHistory (
    id INTEGER PRIMARY KEY AUTOINCREMENT,
    source TEXT NOT NULL,
    destination TEXT NOT NULL,
    status TEXT NOT NULL,
    created_at TEXT NOT NULL DEFAULT CURRENT_TIMESTAMP
);
CREATE TABLE IF NOT EXISTS IndexedLocations (
    id INTEGER PRIMARY KEY AUTOINCREMENT,
    path TEXT NOT NULL UNIQUE,
    created_at TEXT NOT NULL DEFAULT CURRENT_TIMESTAMP
);
CREATE TABLE IF NOT EXISTS FileMetadataCache (
    path TEXT PRIMARY KEY,
    size INTEGER NOT NULL,
    modified_at TEXT NOT NULL,
    metadata_json TEXT NOT NULL DEFAULT '{}'
);
CREATE TABLE IF NOT EXISTS UserSettings (
    key TEXT PRIMARY KEY,
    value TEXT NOT NULL
);
CREATE TABLE IF NOT EXISTS OperationHistory (
    id INTEGER PRIMARY KEY AUTOINCREMENT,
    operation TEXT NOT NULL,
    source TEXT NOT NULL,
    destination TEXT NOT NULL DEFAULT '',
    status TEXT NOT NULL,
    error TEXT NOT NULL DEFAULT '',
    created_at TEXT NOT NULL DEFAULT CURRENT_TIMESTAMP
);
CREATE INDEX IF NOT EXISTS idx_operation_history_created ON OperationHistory(created_at DESC);
)sql";

std::string path_text(const Path& path) {
    return wide_to_utf8(path);
}

Path text_path(const std::string& value) {
    return utf8_to_path(value);
}

void bind_text(sqlite3_stmt* statement, int index, const std::string& value) {
    sqlite3_bind_text(statement, index, value.c_str(), static_cast<int>(value.size()), SQLITE_TRANSIENT);
}

std::string column_text(sqlite3_stmt* statement, int column) {
    const auto* value = sqlite3_column_text(statement, column);
    return value ? reinterpret_cast<const char*>(value) : std::string();
}

class Statement {
public:
    Statement(sqlite3* database, const char* sql) : database_(database) {
        const int result = sqlite3_prepare_v2(database, sql, -1, &statement_, nullptr);
        if (result != SQLITE_OK) {
            throw std::runtime_error(sqlite3_errmsg(database));
        }
    }
    ~Statement() { sqlite3_finalize(statement_); }
    sqlite3_stmt* get() const { return statement_; }
    void step() {
        if (sqlite3_step(statement_) != SQLITE_DONE) {
            throw std::runtime_error(sqlite3_errmsg(database_));
        }
    }
    bool row() { return sqlite3_step(statement_) == SQLITE_ROW; }
private:
    sqlite3* database_;
    sqlite3_stmt* statement_ = nullptr;
};

} // namespace

struct Database::Impl {
    sqlite3* handle = nullptr;
};

Database::Database(Path path) : impl_(std::make_unique<Impl>()), path_(std::move(path)) {}
Database::~Database() { close(); }

bool Database::open(std::string& error) {
    close();
    std::error_code ec;
    if (path_.has_parent_path()) {
        std::filesystem::create_directories(path_.parent_path(), ec);
    }
    const auto utf8 = path_text(path_);
    const int result = sqlite3_open_v2(utf8.c_str(), &impl_->handle,
                                       SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE | SQLITE_OPEN_FULLMUTEX,
                                       nullptr);
    if (result != SQLITE_OK) {
        error = impl_->handle ? sqlite3_errmsg(impl_->handle) : "SQLite open failed";
        close();
        return false;
    }
    sqlite3_busy_timeout(impl_->handle, 5000);
    return initialize(error);
}

void Database::close() {
    if (impl_ && impl_->handle) {
        sqlite3_close_v2(impl_->handle);
        impl_->handle = nullptr;
    }
}

bool Database::is_open() const { return impl_ && impl_->handle; }

bool Database::execute(const std::string& sql, std::string& error) {
    if (!is_open()) {
        error = "Database is not open";
        return false;
    }
    char* message = nullptr;
    const int result = sqlite3_exec(impl_->handle, sql.c_str(), nullptr, nullptr, &message);
    if (result != SQLITE_OK) {
        error = message ? message : sqlite3_errmsg(impl_->handle);
        sqlite3_free(message);
        return false;
    }
    return true;
}

bool Database::initialize(std::string& error) {
    return execute(kSchema, error);
}

bool Database::add_favorite(const FavoriteItem& item, std::string& error) {
    try {
        Statement statement(impl_->handle,
            "INSERT INTO Favorites(path,name,category,description,position) "
            "VALUES(?,?,?,?,(SELECT COALESCE(MAX(position),-1)+1 FROM Favorites))");
        bind_text(statement.get(), 1, path_text(text_path(item.path)));
        bind_text(statement.get(), 2, item.name.empty() ? path_text(text_path(item.path).filename()) : item.name);
        bind_text(statement.get(), 3, item.category);
        bind_text(statement.get(), 4, item.description);
        statement.step();
        return true;
    } catch (const std::exception& exception) {
        error = exception.what();
        return false;
    }
}

bool Database::reorder_favorites(const std::vector<std::int64_t>& ids, std::string& error) {
    if (!execute("BEGIN TRANSACTION", error)) return false;
    try {
        Statement statement(impl_->handle, "UPDATE Favorites SET position=? WHERE id=?");
        for (std::size_t index = 0; index < ids.size(); ++index) {
            sqlite3_bind_int(statement.get(), 1, static_cast<int>(index));
            sqlite3_bind_int64(statement.get(), 2, ids[index]);
            statement.step();
            sqlite3_reset(statement.get());
            sqlite3_clear_bindings(statement.get());
        }
        return execute("COMMIT", error);
    } catch (const std::exception& exception) {
        execute("ROLLBACK", error);
        error = exception.what();
        return false;
    }
}

bool Database::update_favorite(const FavoriteItem& item, std::string& error) {
    try {
        Statement statement(impl_->handle,
            "UPDATE Favorites SET name=?,category=?,description=? WHERE id=?");
        bind_text(statement.get(), 1, item.name);
        bind_text(statement.get(), 2, item.category);
        bind_text(statement.get(), 3, item.description);
        sqlite3_bind_int64(statement.get(), 4, item.id);
        statement.step();
        return true;
    } catch (const std::exception& exception) {
        error = exception.what();
        return false;
    }
}

bool Database::remove_favorite(std::int64_t id, std::string& error) {
    try {
        Statement statement(impl_->handle, "DELETE FROM Favorites WHERE id=?");
        sqlite3_bind_int64(statement.get(), 1, id);
        statement.step();
        return true;
    } catch (const std::exception& exception) {
        error = exception.what();
        return false;
    }
}

std::vector<FavoriteItem> Database::favorites(std::string* error) {
    std::vector<FavoriteItem> result;
    if (!is_open()) {
        if (error) *error = "Database is not open";
        return result;
    }
    try {
        Statement statement(impl_->handle,
            "SELECT id,path,name,category,description FROM Favorites ORDER BY position,id");
        while (statement.row()) {
            FavoriteItem item;
            item.id = sqlite3_column_int64(statement.get(), 0);
            item.path = column_text(statement.get(), 1);
            item.name = column_text(statement.get(), 2);
            item.category = column_text(statement.get(), 3);
            item.description = column_text(statement.get(), 4);
            result.push_back(std::move(item));
        }
        return result;
    } catch (const std::exception& exception) {
        if (error) *error = exception.what();
        return result;
    }
}

bool Database::add_history(const std::string& kind, const Path& path,
                           const std::string& details, std::string& error) {
    try {
        Statement statement(impl_->handle,
            "INSERT INTO NavigationHistory(kind,path,details) VALUES(?,?,?)");
        bind_text(statement.get(), 1, kind);
        bind_text(statement.get(), 2, path_text(path));
        bind_text(statement.get(), 3, details);
        statement.step();
        return true;
    } catch (const std::exception& exception) {
        error = exception.what();
        return false;
    }
}

std::vector<HistoryItem> Database::history(const std::string& kind, std::size_t limit,
                                           std::string* error) {
    std::vector<HistoryItem> result;
    if (!is_open()) {
        if (error) *error = "Database is not open";
        return result;
    }
    try {
        const bool filtered = !kind.empty();
        Statement statement(impl_->handle, filtered
            ? "SELECT id,kind,path,details,created_at FROM NavigationHistory WHERE kind=? ORDER BY id DESC LIMIT ?"
            : "SELECT id,kind,path,details,created_at FROM NavigationHistory ORDER BY id DESC LIMIT ?");
        if (filtered) bind_text(statement.get(), 1, kind);
        sqlite3_bind_int(statement.get(), filtered ? 2 : 1, static_cast<int>(limit));
        while (statement.row()) {
            HistoryItem item;
            item.id = sqlite3_column_int64(statement.get(), 0);
            item.kind = column_text(statement.get(), 1);
            item.path = column_text(statement.get(), 2);
            item.details = column_text(statement.get(), 3);
            item.created = Clock::now();
            result.push_back(std::move(item));
        }
        return result;
    } catch (const std::exception& exception) {
        if (error) *error = exception.what();
        return result;
    }
}

bool Database::clear_history(const std::string& kind, std::string& error) {
    try {
        if (kind.empty()) {
            Statement statement(impl_->handle, "DELETE FROM NavigationHistory");
            statement.step();
        } else {
            Statement statement(impl_->handle, "DELETE FROM NavigationHistory WHERE kind=?");
            bind_text(statement.get(), 1, kind);
            statement.step();
        }
        return true;
    } catch (const std::exception& exception) {
        error = exception.what();
        return false;
    }
}

bool Database::add_search(const std::string& query, const Path& root, std::string& error) {
    try {
        Statement statement(impl_->handle, "INSERT INTO SearchHistory(query,root) VALUES(?,?)");
        bind_text(statement.get(), 1, query);
        bind_text(statement.get(), 2, path_text(root));
        statement.step();
        return true;
    } catch (const std::exception& exception) {
        error = exception.what();
        return false;
    }
}

std::vector<HistoryItem> Database::searches(std::size_t limit, std::string* error) {
    std::vector<HistoryItem> result;
    if (!is_open()) return result;
    try {
        Statement statement(impl_->handle,
            "SELECT id,query,root,created_at FROM SearchHistory ORDER BY id DESC LIMIT ?");
        sqlite3_bind_int(statement.get(), 1, static_cast<int>(limit));
        while (statement.row()) {
            HistoryItem item;
            item.id = sqlite3_column_int64(statement.get(), 0);
            item.kind = "search";
            item.path = column_text(statement.get(), 2);
            item.details = column_text(statement.get(), 1);
            item.created = Clock::now();
            result.push_back(std::move(item));
        }
    } catch (const std::exception& exception) {
        if (error) *error = exception.what();
    }
    return result;
}

bool Database::add_operation(const OperationRecord& operation, std::string& error) {
    try {
        Statement statement(impl_->handle,
            "INSERT INTO OperationHistory(operation,source,destination,status,error) VALUES(?,?,?,?,?)");
        bind_text(statement.get(), 1, operation.operation);
        bind_text(statement.get(), 2, operation.source);
        bind_text(statement.get(), 3, operation.destination);
        bind_text(statement.get(), 4, operation.status);
        bind_text(statement.get(), 5, operation.error);
        statement.step();
        return true;
    } catch (const std::exception& exception) {
        error = exception.what();
        return false;
    }
}

std::vector<OperationRecord> Database::operations(std::size_t limit, std::string* error) {
    std::vector<OperationRecord> result;
    if (!is_open()) return result;
    try {
        Statement statement(impl_->handle,
            "SELECT id,operation,source,destination,status,error FROM OperationHistory ORDER BY id DESC LIMIT ?");
        sqlite3_bind_int(statement.get(), 1, static_cast<int>(limit));
        while (statement.row()) {
            OperationRecord item;
            item.id = sqlite3_column_int64(statement.get(), 0);
            item.operation = column_text(statement.get(), 1);
            item.source = column_text(statement.get(), 2);
            item.destination = column_text(statement.get(), 3);
            item.status = column_text(statement.get(), 4);
            item.error = column_text(statement.get(), 5);
            item.created = Clock::now();
            result.push_back(std::move(item));
        }
    } catch (const std::exception& exception) {
        if (error) *error = exception.what();
    }
    return result;
}

bool Database::set_value(const std::string& key, const std::string& value, std::string& error) {
    try {
        Statement statement(impl_->handle,
            "INSERT INTO UserSettings(key,value) VALUES(?,?) "
            "ON CONFLICT(key) DO UPDATE SET value=excluded.value");
        bind_text(statement.get(), 1, key);
        bind_text(statement.get(), 2, value);
        statement.step();
        return true;
    } catch (const std::exception& exception) {
        error = exception.what();
        return false;
    }
}

bool Database::get_value(const std::string& key, std::string& value, std::string& error) {
    if (!is_open()) {
        error = "Database is not open";
        return false;
    }
    try {
        Statement statement(impl_->handle, "SELECT value FROM UserSettings WHERE key=?");
        bind_text(statement.get(), 1, key);
        if (!statement.row()) {
            value.clear();
            return true;
        }
        value = column_text(statement.get(), 0);
        return true;
    } catch (const std::exception& exception) {
        error = exception.what();
        return false;
    }
}

bool Database::add_indexed_location(const Path& path, std::string& error) {
    try {
        Statement statement(impl_->handle,
            "INSERT INTO IndexedLocations(path) VALUES(?) ON CONFLICT(path) DO NOTHING");
        bind_text(statement.get(), 1, path_text(path));
        statement.step();
        return true;
    } catch (const std::exception& exception) {
        error = exception.what();
        return false;
    }
}

bool Database::remove_indexed_location(const Path& path, std::string& error) {
    try {
        Statement statement(impl_->handle, "DELETE FROM IndexedLocations WHERE path=?");
        bind_text(statement.get(), 1, path_text(path));
        statement.step();
        return true;
    } catch (const std::exception& exception) {
        error = exception.what();
        return false;
    }
}

std::vector<Path> Database::indexed_locations(std::string* error) {
    std::vector<Path> result;
    if (!is_open()) return result;
    try {
        Statement statement(impl_->handle, "SELECT path FROM IndexedLocations ORDER BY path");
        while (statement.row()) result.push_back(text_path(column_text(statement.get(), 0)));
    } catch (const std::exception& exception) {
        if (error) *error = exception.what();
    }
    return result;
}

bool Database::add_classification_rule(const std::string& name, const std::string& extension,
                                       const Path& destination, int priority, bool enabled,
                                       std::string& error) {
    try {
        Statement statement(impl_->handle,
            "INSERT INTO ClassificationRules(name,extension,destination,priority,enabled) VALUES(?,?,?,?,?)");
        bind_text(statement.get(), 1, name);
        bind_text(statement.get(), 2, extension);
        bind_text(statement.get(), 3, path_text(destination));
        sqlite3_bind_int(statement.get(), 4, priority);
        sqlite3_bind_int(statement.get(), 5, enabled ? 1 : 0);
        statement.step();
        return true;
    } catch (const std::exception& exception) {
        error = exception.what();
        return false;
    }
}

std::vector<std::string> Database::classification_rules(std::string* error) {
    std::vector<std::string> result;
    if (!is_open()) return result;
    try {
        Statement statement(impl_->handle,
            "SELECT name || ' | ' || extension || ' -> ' || destination FROM ClassificationRules ORDER BY priority,name");
        while (statement.row()) result.push_back(column_text(statement.get(), 0));
    } catch (const std::exception& exception) {
        if (error) *error = exception.what();
    }
    return result;
}

bool Database::add_classification_history(const std::string& source, const Path& destination,
                                          const std::string& status, std::string& error) {
    try {
        Statement statement(impl_->handle,
            "INSERT INTO ClassificationHistory(source,destination,status) VALUES(?,?,?)");
        bind_text(statement.get(), 1, source);
        bind_text(statement.get(), 2, path_text(destination));
        bind_text(statement.get(), 3, status);
        statement.step();
        return true;
    } catch (const std::exception& exception) {
        error = exception.what();
        return false;
    }
}

} // namespace fep
