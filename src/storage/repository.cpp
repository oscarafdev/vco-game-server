#include "vco/storage/repository.hpp"
#include "sqlite_helpers.hpp"
namespace vco::storage {
using namespace sql;
void Repository::execute(const char *sql) {
    if (sqlite3_exec(database_, sql, nullptr, nullptr, nullptr) != SQLITE_OK)
        throw std::runtime_error(sqlite3_errmsg(database_));
}
Repository::Repository(const std::filesystem::path &path) {
    if (path.has_parent_path())
        std::filesystem::create_directories(path.parent_path());
    if (sqlite3_open(path.string().c_str(), &database_) != SQLITE_OK)
        throw std::runtime_error("Cannot open database");
    sqlite3_busy_timeout(database_, 5000);
    execute("PRAGMA journal_mode=WAL; PRAGMA synchronous=FULL; PRAGMA foreign_keys=ON;"
            "CREATE TABLE IF NOT EXISTS accounts(id TEXT PRIMARY KEY,revision INTEGER NOT NULL,document TEXT "
            "NOT NULL);"
            "CREATE INDEX IF NOT EXISTS accounts_key_length ON accounts(length(id));"
            "CREATE TABLE IF NOT EXISTS events(command_id TEXT PRIMARY KEY,account TEXT NOT NULL,revision "
            "INTEGER NOT NULL,kind TEXT NOT NULL,document TEXT NOT NULL,created INTEGER NOT NULL);"
            "CREATE TABLE IF NOT EXISTS leases(account TEXT PRIMARY KEY,owner TEXT NOT NULL,expires INTEGER "
            "NOT NULL);"
            "CREATE TABLE IF NOT EXISTS names(name TEXT PRIMARY KEY,account TEXT NOT NULL);"
            "CREATE UNIQUE INDEX IF NOT EXISTS names_casefold ON names(name COLLATE NOCASE);"
            "CREATE TABLE IF NOT EXISTS transactions(id TEXT PRIMARY KEY,request TEXT NOT NULL,result TEXT "
            "NOT NULL,created INTEGER NOT NULL);"
            "CREATE TABLE IF NOT EXISTS credentials(account TEXT PRIMARY KEY,revision INTEGER NOT NULL,"
            "verifier TEXT NOT NULL,updated INTEGER NOT NULL);");
}
Repository::~Repository() {
    if (database_)
        sqlite3_close(database_);
}
Json Repository::apply(const Json &command) {
    const std::string op = command.at("op");
    const auto account = command.value("account", std::string{});
    if (op == "credential") {
        auto query = prepare(database_, "SELECT revision,verifier FROM credentials WHERE account=?");
        bind_text(query.get(), 1, account);
        const auto status = sqlite3_step(query.get());
        if (status == SQLITE_DONE)
            return {{"ok", true}, {"found", false}, {"revision", 0}};
        if (status != SQLITE_ROW || sqlite3_column_int64(query.get(), 0) < 1)
            throw std::runtime_error("Credential lookup failed");
        return {{"ok", true},
                {"found", true},
                {"revision", sqlite3_column_int64(query.get(), 0)},
                {"verifier", Json::parse(column(query.get(), 1))}};
    }
    if (op == "claimLogin") {
        // The batch's SQLite transaction prevents a password reset between this check and the lease.
        const auto credential = apply({{"op", "credential"}, {"account", account}});
        if (credential.at("revision") != command.at("credentialRevision"))
            return {{"ok", false}, {"reauthenticate", true}};
        auto claim = command;
        claim["op"] = "claim";
        return apply(claim);
    }
    if (op == "load") {
        auto q = prepare(database_, "SELECT revision,document FROM accounts WHERE id=?");
        bind_text(q.get(), 1, account);
        if (sqlite3_step(q.get()) != SQLITE_ROW)
            return {{"ok", true}, {"revision", 0}, {"document", Json{{"Characters", Json::array()}}}};
        return {{"ok", true},
                {"revision", sqlite3_column_int64(q.get(), 0)},
                {"document", Json::parse(column(q.get(), 1))}};
    }
    if (op == "export") {
        Json accounts = Json::object();
        auto q = prepare(database_, "SELECT id,document FROM accounts ORDER BY id");
        while (sqlite3_step(q.get()) == SQLITE_ROW)
            accounts[column(q.get(), 0)] = Json::parse(column(q.get(), 1));
        return {{"ok", true}, {"accounts", accounts}};
    }
    if (op == "findCharacter") {
        auto query =
            prepare(database_, "SELECT accounts.id,accounts.revision,accounts.document FROM names JOIN "
                               "accounts ON accounts.id=names.account WHERE names.name=? COLLATE NOCASE");
        bind_text(query.get(), 1, command.at("name"));
        if (sqlite3_step(query.get()) != SQLITE_ROW)
            return {{"ok", true}, {"found", false}};
        return {{"ok", true},
                {"found", true},
                {"account", column(query.get(), 0)},
                {"revision", sqlite3_column_int64(query.get(), 1)},
                {"document", Json::parse(column(query.get(), 2))}};
    }
    if (op == "renew") {
        auto q = prepare(database_, "UPDATE leases SET expires=? WHERE account=? AND owner=?");
        sqlite3_bind_int64(q.get(), 1, now() + 60);
        bind_text(q.get(), 2, account);
        bind_text(q.get(), 3, command.at("owner"));
        done(database_, q.get());
        return {{"ok", sqlite3_changes(database_) == 1}};
    }
    if (op == "claim") {
        auto q = prepare(database_, "INSERT INTO leases VALUES(?,?,?) ON CONFLICT(account) DO UPDATE SET "
                                    "owner=excluded.owner,expires=excluded.expires WHERE "
                                    "leases.owner=excluded.owner OR leases.expires < ?");
        bind_text(q.get(), 1, account);
        bind_text(q.get(), 2, command.at("owner"));
        sqlite3_bind_int64(q.get(), 3, now() + 60);
        sqlite3_bind_int64(q.get(), 4, now());
        done(database_, q.get());
        return {{"ok", sqlite3_changes(database_) == 1}};
    }
    if (op == "release") {
        auto q = prepare(database_, "DELETE FROM leases WHERE account=? AND owner=?");
        bind_text(q.get(), 1, account);
        bind_text(q.get(), 2, command.at("owner"));
        done(database_, q.get());
        return {{"ok", true}};
    }
    if (op == "commitMany")
        return commit_many(command);
    if (op == "handoff")
        return handoff(command);
    if (op == "resolveLogin")
        return resolve_login(command);
    if (op != "commit")
        return {{"ok", false}, {"error", "Unknown storage command"}};
    return commit(command);
}
} // namespace vco::storage
