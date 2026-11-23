#include "sqlite_helpers.hpp"
#include "vco/protocol/packets.hpp"
#include "vco/security/password_verifier.hpp"
#include "vco/storage/repository.hpp"
namespace vco::storage {
void Repository::register_credential(const std::string &account, const Json &verifier, bool replace) {
    if (!account.starts_with("login:") ||
        "login:" + protocol::normalize_identity(account.substr(6)) != account || account == "login:")
        throw std::invalid_argument("Invalid canonical credential account");
    if (!security::valid_password_verifier(verifier))
        throw std::invalid_argument("Invalid password verifier");
    auto query = sql::prepare(
        database_, replace ? "UPDATE credentials SET revision=revision+1,verifier=?,updated=? WHERE account=?"
                           : "INSERT INTO credentials(verifier,updated,account,revision) VALUES(?,?,?,1)");
    sql::bind_text(query.get(), 1, verifier.dump());
    sqlite3_bind_int64(query.get(), 2, sql::now());
    sql::bind_text(query.get(), 3, account);
    sql::done(database_, query.get());
    if (sqlite3_changes(database_) != 1)
        throw std::runtime_error("Credential account was not found");
}
} // namespace vco::storage
