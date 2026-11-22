#pragma once
#include "persistence_fixture.hpp"
#include "vco/protocol/packets.hpp"
#include <sqlite3.h>
namespace login_fixture {
using namespace vco;
inline const std::string first = "2be5bda3f4edca41e22a61bc7c62ce8a1c8f93ca5cb1850231b7313e0f3a37ec";
inline const std::string second = "ad32520fd677b87e2e112cd4a84f943b261dd67495b00b89a4fe0806c36270fa";
inline const std::string control = "e34972b5b13e220b0087b8cfca88622b76e54bf222c8f37de9fc7b8c39711edb";
inline void check(bool ok, const char *why) {
    if (!ok)
        throw std::runtime_error(why);
}
inline Bytes unhex(const std::string &hex) {
    Bytes result;
    for (std::size_t i = 0; i < hex.size(); i += 2)
        result.push_back(std::stoul(hex.substr(i, 2), nullptr, 16));
    return result;
}
inline Bytes packet(const std::string &hex) {
    return protocol::Writer(0).raw(unhex(hex)).zeros(52).data;
}
inline std::string hex(const Bytes &input) {
    std::string result;
    for (auto byte : input) {
        result.push_back("0123456789abcdef"[byte >> 4]);
        result.push_back("0123456789abcdef"[byte & 15]);
    }
    return result;
}
inline Json character(const std::string &name, int money) {
    return {{"Name", name}, {"Money", money}, {"FutureCharacter", {{"retained", true}}}};
}
inline Json document(Json characters) {
    return {{"Characters", characters}, {"FutureAccount", {{"retained", true}}}};
}
// Seed a private temporary SQLite file directly to represent old files whose name index
// could contain collisions. Normal application commits must reject these collisions.
inline void seed(const std::filesystem::path &path, const std::string &account, const Json &doc,
                 bool index = true) {
    sqlite3 *raw = nullptr;
    check(sqlite3_open(path.string().c_str(), &raw) == SQLITE_OK, "Open temporary legacy fixture");
    std::unique_ptr<sqlite3, decltype(&sqlite3_close)> db(raw, sqlite3_close);
    sqlite3_stmt *statement = nullptr;
    check(sqlite3_prepare_v2(raw, "INSERT INTO accounts VALUES(?,1,?)", -1, &statement, nullptr) == SQLITE_OK,
          "Prepare old account");
    std::unique_ptr<sqlite3_stmt, decltype(&sqlite3_finalize)> insert(statement, sqlite3_finalize);
    auto encoded = doc.dump();
    sqlite3_bind_text(statement, 1, account.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(statement, 2, encoded.c_str(), -1, SQLITE_TRANSIENT);
    check(sqlite3_step(statement) == SQLITE_DONE, "Seed old account");
    if (index)
        for (auto &entry : doc.at("Characters")) {
            check(sqlite3_prepare_v2(raw, "INSERT INTO names VALUES(?,?)", -1, &statement, nullptr) ==
                      SQLITE_OK,
                  "Prepare legacy name");
            std::unique_ptr<sqlite3_stmt, decltype(&sqlite3_finalize)> name(statement, sqlite3_finalize);
            auto value = entry.at("Name").get<std::string>();
            sqlite3_bind_text(statement, 1, value.c_str(), -1, SQLITE_TRANSIENT);
            sqlite3_bind_text(statement, 2, account.c_str(), -1, SQLITE_TRANSIENT);
            check(sqlite3_step(statement) == SQLITE_DONE, "Seed old name");
        }
}
inline Json request(Json aliases = Json::object()) {
    return {{"op", "resolveLogin"},       {"account", "login:vcotest"}, {"name", "VcoTest"},
            {"owner", "canonical-owner"}, {"aliases", aliases},         {"characterLimit", 2},
            {"commandId", "migration-1"}};
}
inline void claim(storage::Repository &repository, const std::string &account = "login:vcotest",
                  const std::string &owner = "canonical-owner") {
    check(repository.apply({{"op", "claim"}, {"account", account}, {"owner", owner}}).at("ok"),
          "Claim login fixture");
}
} // namespace login_fixture
