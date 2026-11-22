#pragma once
#include "vco/game/data.hpp"
#include "vco/storage/repository.hpp"
struct TemporaryDatabase {
    std::filesystem::path path =
        std::filesystem::temp_directory_path() / ("vco-fixture-" + vco::game::uuid() + ".sqlite");
    ~TemporaryDatabase() {
        std::error_code ignored;
        for (auto suffix : {"", "-wal", "-shm"})
            std::filesystem::remove(path.string() + suffix, ignored);
    }
};
// Close SQLite and reopen it before returning; callers reconstruct a fresh gameplay actor.
inline vco::Json restart_database(const vco::Json &document) {
    using namespace vco;
    TemporaryDatabase fixture;
    {
        storage::Repository repository(fixture.path);
        repository.apply({{"op", "claim"}, {"account", "login:fixture"}, {"owner", "fixture"}});
        repository.apply({{"op", "commit"},
                          {"account", "login:fixture"},
                          {"owner", "fixture"},
                          {"revision", 0},
                          {"document", document},
                          {"commandId", "fixture1"}});
    }
    storage::Repository reopened(fixture.path);
    return reopened.apply({{"op", "load"}, {"account", "login:fixture"}})["document"];
}
