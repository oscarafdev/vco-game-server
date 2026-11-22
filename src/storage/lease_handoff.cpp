#include "sqlite_helpers.hpp"
#include "vco/storage/repository.hpp"
namespace vco::storage {
using namespace sql;
Json Repository::handoff(const Json &command) {
    const auto account = command.at("account").get<std::string>();
    const auto previous = command.at("previousOwner").get<std::string>();
    const auto owner = command.at("owner").get<std::string>();
    if (account.empty() || previous.empty() || owner.empty() || previous == owner)
        throw std::runtime_error("A lease handoff requires distinct nonempty owner tokens");
    // Fence writes from the previous owner before reading the document. The same storage
    // transaction decides whether a concurrent multi-actor commit precedes or follows the fence.
    execute("SAVEPOINT vco_handoff");
    try {
        // Retrying the same handoff after a lost acknowledgement is safe: the destination
        // token is unique to this transition and must never be handed to a later coordinator.
        auto update = prepare(database_,
                              "UPDATE leases SET owner=?,expires=? WHERE account=? AND (owner=? OR owner=?)");
        bind_text(update.get(), 1, owner);
        sqlite3_bind_int64(update.get(), 2, now() + 60);
        bind_text(update.get(), 3, account);
        bind_text(update.get(), 4, previous);
        bind_text(update.get(), 5, owner);
        done(database_, update.get());
        if (sqlite3_changes(database_) != 1) {
            execute("RELEASE vco_handoff");
            return {{"ok", false}, {"error", "Actor owner changed before handoff"}};
        }
        auto result = apply({{"op", "load"}, {"account", account}});
        result["owner"] = owner;
        execute("RELEASE vco_handoff");
        return result;
    } catch (...) {
        execute("ROLLBACK TO vco_handoff; RELEASE vco_handoff");
        throw;
    }
}
} // namespace vco::storage
