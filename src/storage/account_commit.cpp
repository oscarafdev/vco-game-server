#include "sqlite_helpers.hpp"
#include "vco/storage/repository.hpp"
namespace vco::storage {
using namespace sql;
Json Repository::commit(const Json &command) {
    const auto account = command.at("account").get<std::string>();
    const auto command_id = command.at("commandId").get<std::string>();
    auto duplicate = prepare(database_, "SELECT account,revision,document FROM events WHERE command_id=?");
    bind_text(duplicate.get(), 1, command_id);
    if (sqlite3_step(duplicate.get()) == SQLITE_ROW) {
        if (column(duplicate.get(), 0) != account ||
            column(duplicate.get(), 2) != command.at("document").dump())
            throw std::runtime_error("Command id reused with different payload");
        return {{"ok", true}, {"duplicate", true}, {"revision", sqlite3_column_int64(duplicate.get(), 1)}};
    }
    auto revision = command.at("revision").get<std::int64_t>();
    const auto document = command.at("document").dump();
    execute("SAVEPOINT vco_account");
    try {
        auto lease = prepare(database_, "SELECT owner,expires FROM leases WHERE account=?");
        bind_text(lease.get(), 1, account);
        if (sqlite3_step(lease.get()) != SQLITE_ROW ||
            column(lease.get(), 0) != command.at("owner").get<std::string>() ||
            sqlite3_column_int64(lease.get(), 1) < now())
            throw std::runtime_error("Account lease expired");
        auto current = prepare(database_, "SELECT revision FROM accounts WHERE id=?");
        bind_text(current.get(), 1, account);
        bool exists = sqlite3_step(current.get()) == SQLITE_ROW;
        if ((exists && sqlite3_column_int64(current.get(), 0) != revision) || (!exists && revision != 0))
            throw std::runtime_error("Stale account revision");
        auto q = prepare(database_,
                         "INSERT INTO accounts VALUES(?,?,?) ON CONFLICT(id) DO UPDATE SET "
                         "revision=excluded.revision,document=excluded.document WHERE accounts.revision=?");
        bind_text(q.get(), 1, account);
        sqlite3_bind_int64(q.get(), 2, revision + 1);
        bind_text(q.get(), 3, document);
        sqlite3_bind_int64(q.get(), 4, revision);
        done(database_, q.get());
        if (sqlite3_changes(database_) != 1)
            throw std::runtime_error("Stale account revision");
        auto names = prepare(database_, "DELETE FROM names WHERE account=?");
        bind_text(names.get(), 1, account);
        done(database_, names.get());
        for (auto &character : command.at("document").at("Characters")) {
            auto name = prepare(database_, "INSERT INTO names VALUES(?,?)");
            bind_text(name.get(), 1, character.at("Name"));
            bind_text(name.get(), 2, account);
            done(database_, name.get());
        }
        auto event = prepare(database_, "INSERT INTO events VALUES(?,?,?,?,?,?)");
        bind_text(event.get(), 1, command_id);
        bind_text(event.get(), 2, account);
        sqlite3_bind_int64(event.get(), 3, revision + 1);
        bind_text(event.get(), 4, command.value("kind", std::string("checkpoint")));
        bind_text(event.get(), 5, document);
        sqlite3_bind_int64(event.get(), 6, now());
        done(database_, event.get());
        execute("RELEASE vco_account");
        return {{"ok", true}, {"revision", revision + 1}};
    } catch (...) {
        execute("ROLLBACK TO vco_account; RELEASE vco_account");
        throw;
    }
}
} // namespace vco::storage
