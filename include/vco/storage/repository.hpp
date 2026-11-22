#pragma once
#include "vco/common.hpp"
#include <sqlite3.h>
namespace vco::storage {
// Only the storage worker owns this connection. Revisions reject stale actors.
class Repository {
    sqlite3 *database_ = nullptr;
    void execute(const char *sql);
    Json commit(const Json &command);
    Json commit_many(const Json &command);
    Json handoff(const Json &command);
    Json resolve_login(const Json &command);

  public:
    explicit Repository(const std::filesystem::path &path);
    ~Repository();
    Repository(const Repository &) = delete;
    Repository &operator=(const Repository &) = delete;
    Json apply(const Json &command);
    std::vector<Json> apply_batch(const std::vector<Json> &commands);
};
} // namespace vco::storage
