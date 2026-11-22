#pragma once
#include <chrono>
#include <memory>
#include <sqlite3.h>
#include <stdexcept>
#include <string>
namespace vco::storage::sql {
using Statement = std::unique_ptr<sqlite3_stmt, decltype(&sqlite3_finalize)>;
inline Statement prepare(sqlite3 *db, const char *sql) {
    sqlite3_stmt *statement = nullptr;
    if (sqlite3_prepare_v2(db, sql, -1, &statement, nullptr) != SQLITE_OK)
        throw std::runtime_error(sqlite3_errmsg(db));
    return {statement, sqlite3_finalize};
}
inline void bind_text(sqlite3_stmt *statement, int index, const std::string &value) {
    if (sqlite3_bind_text(statement, index, value.data(), value.size(), SQLITE_TRANSIENT) != SQLITE_OK)
        throw std::runtime_error("Cannot bind SQLite text");
}
inline void done(sqlite3 *db, sqlite3_stmt *statement) {
    if (sqlite3_step(statement) != SQLITE_DONE)
        throw std::runtime_error(sqlite3_errmsg(db));
}
inline std::string column(sqlite3_stmt *statement, int index) {
    auto value = sqlite3_column_text(statement, index);
    return value ? reinterpret_cast<const char *>(value) : "";
}
inline std::int64_t now() {
    return std::chrono::duration_cast<std::chrono::seconds>(
               std::chrono::system_clock::now().time_since_epoch())
        .count();
}
} // namespace vco::storage::sql
