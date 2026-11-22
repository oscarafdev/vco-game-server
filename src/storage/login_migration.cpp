#include "sqlite_helpers.hpp"
#include "vco/protocol/packets.hpp"
#include "vco/storage/repository.hpp"
#include <map>
namespace vco::storage {
using namespace sql;
namespace {
std::map<sqlite3_int64, std::string> candidates(sqlite3 *database, const Json &aliases,
                                                const std::string &normalized) {
    // Modern canonical accounts need no DES work or document scan at each login.
    // The source insertion order still determines the two native character slots.
    std::map<sqlite3_int64, std::string> result;
    auto legacy = prepare(database, "SELECT rowid,id FROM accounts WHERE length(id)=32");
    int status;
    while ((status = sqlite3_step(legacy.get())) == SQLITE_ROW)
        result.emplace(sqlite3_column_int64(legacy.get(), 0), column(legacy.get(), 1));
    if (status != SQLITE_DONE)
        throw std::runtime_error(sqlite3_errmsg(database));
    for (auto alias = aliases.begin(); alias != aliases.end(); ++alias) {
        if (!alias.value().is_string() || protocol::normalize_identity(alias.value()) != normalized)
            continue;
        auto lookup = prepare(database, "SELECT rowid,id FROM accounts WHERE id=?");
        bind_text(lookup.get(), 1, alias.key());
        status = sqlite3_step(lookup.get());
        if (status == SQLITE_ROW)
            result.emplace(sqlite3_column_int64(lookup.get(), 0), column(lookup.get(), 1));
        else if (status != SQLITE_DONE)
            throw std::runtime_error(sqlite3_errmsg(database));
    }
    return result;
}
} // namespace
Json Repository::resolve_login(const Json &command) {
    auto normalized = protocol::normalize_identity(command.at("name"));
    auto account = command.at("account").get<std::string>(), owner = command.at("owner").get<std::string>();
    const auto &aliases = command.at("aliases");
    int limit = command.value("characterLimit", 2);
    if (normalized.empty() || account != "login:" + normalized || !aliases.is_object() || limit < 1 ||
        limit > 2)
        throw std::runtime_error("Invalid beta login migration request");
    execute("SAVEPOINT vco_login_migration");
    try {
        auto lease = prepare(database_, "SELECT owner,expires FROM leases WHERE account=?");
        bind_text(lease.get(), 1, account);
        if (sqlite3_step(lease.get()) != SQLITE_ROW || column(lease.get(), 0) != owner ||
            sqlite3_column_int64(lease.get(), 1) < now())
            throw std::runtime_error("Login migration requires the canonical account lease");
        auto canonical = apply({{"op", "load"}, {"account", account}});
        auto document = canonical.at("document");
        if (!document.at("Characters").is_array())
            throw std::runtime_error("Invalid canonical character list");
        struct Legacy {
            std::string key;
            Json document;
        };
        std::vector<Legacy> records;
        {
            for (const auto &[row, key] : candidates(database_, aliases, normalized)) {
                (void)row;
                if (key == account)
                    continue;
                std::string name;
                if (aliases.contains(key)) {
                    if (aliases.at(key).is_string())
                        name = protocol::normalize_identity(aliases.at(key));
                } else
                    name = protocol::decode_legacy_identity(key);
                if (name == normalized)
                    records.push_back({key, apply({{"op", "load"}, {"account", key}}).at("document")});
            }
        }
        if (records.empty()) {
            execute("RELEASE vco_login_migration");
            return canonical;
        }
        for (auto &record : records) {
            auto active = prepare(database_, "SELECT 1 FROM leases WHERE account=? AND expires>=?");
            bind_text(active.get(), 1, record.key);
            sqlite3_bind_int64(active.get(), 2, now());
            if (sqlite3_step(active.get()) == SQLITE_ROW)
                throw std::runtime_error("Legacy login account is busy");
            if (!record.document.at("Characters").is_array())
                throw std::runtime_error("Invalid legacy character list");
            for (auto &character : record.document.at("Characters"))
                document.at("Characters").push_back(character);
        }
        auto &characters = document.at("Characters");
        if (characters.size() > std::size_t(limit))
            throw std::runtime_error("Login migration exceeds character slots");
        for (std::size_t i = 0; i < characters.size(); ++i)
            for (std::size_t j = 0; j < i; ++j)
                if (protocol::equal_text(characters[i].at("Name"), characters[j].at("Name")))
                    throw std::runtime_error("Login migration has duplicate character names");
        // Preserve future account fields as well as every active character. Archival documents
        // are not active character lists and are never initialized or granted starter items.
        if (!document.contains("LegacyAccountData"))
            document["LegacyAccountData"] = Json::object();
        if (!document.at("LegacyAccountData").is_object())
            throw std::runtime_error("Legacy account archive is invalid");
        for (auto &record : records) {
            auto &archive = document.at("LegacyAccountData");
            if (archive.contains(record.key) && archive.at(record.key) != record.document)
                throw std::runtime_error("Legacy account archive key conflicts");
            archive[record.key] = record.document;
            auto names = prepare(database_, "DELETE FROM names WHERE account=?");
            bind_text(names.get(), 1, record.key);
            done(database_, names.get());
        }
        auto saved = commit({{"account", account},
                             {"owner", owner},
                             {"revision", canonical.at("revision")},
                             {"document", document},
                             {"commandId", command.at("commandId")},
                             {"kind", "legacy-login-migration"}});
        for (auto &record : records)
            for (auto table : {"accounts", "leases"}) {
                auto remove = prepare(database_, table == std::string_view("accounts")
                                                     ? "DELETE FROM accounts WHERE id=?"
                                                     : "DELETE FROM leases WHERE account=?");
                bind_text(remove.get(), 1, record.key);
                done(database_, remove.get());
            }
        execute("RELEASE vco_login_migration");
        return {{"ok", true},
                {"revision", saved.at("revision")},
                {"document", document},
                {"migrated", records.size()}};
    } catch (...) {
        execute("ROLLBACK TO vco_login_migration; RELEASE vco_login_migration");
        throw;
    }
}
} // namespace vco::storage
