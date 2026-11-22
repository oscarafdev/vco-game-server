#include "sqlite_helpers.hpp"
#include "vco/storage/repository.hpp"
#include <set>
namespace vco::storage {
using namespace sql;
Json Repository::commit_many(const Json &command) {
    const auto id = command.at("commandId").get<std::string>();
    const auto request = command.dump();
    auto previous = prepare(database_, "SELECT request,result FROM transactions WHERE id=?");
    bind_text(previous.get(), 1, id);
    if (sqlite3_step(previous.get()) == SQLITE_ROW) {
        if (column(previous.get(), 0) != request)
            throw std::runtime_error("Transaction id reused with different payload");
        auto result = Json::parse(column(previous.get(), 1));
        result["duplicate"] = true;
        return result;
    }
    const auto &entries = command.at("entries");
    if (!entries.is_array() || entries.empty() || entries.size() > 32)
        throw std::runtime_error("Invalid atomic account group");
    std::set<std::string> accounts;
    for (auto &entry : entries)
        if (!accounts.insert(entry.at("account").get<std::string>()).second)
            throw std::runtime_error("An atomic group must contain each account once");
    execute("SAVEPOINT vco_accounts");
    try {
        Json result = {{"ok", true}, {"revisions", Json::object()}};
        std::size_t index = 0;
        for (auto &entry : entries) {
            auto write = entry;
            write["commandId"] = "tx/" + id + "/" + std::to_string(index++);
            write["kind"] = command.value("kind", std::string("account-transfer"));
            auto saved = commit(write);
            result["revisions"][entry.at("account").get<std::string>()] = saved["revision"];
        }
        auto record = prepare(database_, "INSERT INTO transactions VALUES(?,?,?,?)");
        bind_text(record.get(), 1, id);
        bind_text(record.get(), 2, request);
        bind_text(record.get(), 3, result.dump());
        sqlite3_bind_int64(record.get(), 4, now());
        done(database_, record.get());
        execute("RELEASE vco_accounts");
        return result;
    } catch (...) {
        execute("ROLLBACK TO vco_accounts; RELEASE vco_accounts");
        throw;
    }
}
std::vector<Json> Repository::apply_batch(const std::vector<Json> &commands) {
    if (commands.empty())
        return {};
    // Independent requests use account savepoints; only the outer durable commit is shared.
    execute("BEGIN IMMEDIATE");
    try {
        std::vector<Json> results;
        results.reserve(commands.size());
        for (auto &command : commands) {
            try {
                results.push_back(apply(command));
            } catch (const std::exception &error) {
                results.push_back({{"ok", false}, {"error", error.what()}});
            }
        }
        execute("COMMIT");
        return results;
    } catch (...) {
        execute("ROLLBACK");
        throw;
    }
}
} // namespace vco::storage
