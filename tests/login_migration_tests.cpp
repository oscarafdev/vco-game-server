#include "login_fixture.hpp"
namespace {
using namespace login_fixture;
void rejected(storage::Repository &repository, const Json &command) {
    auto before = repository.apply({{"op", "export"}});
    bool refused = false;
    try {
        repository.apply(command);
    } catch (const std::exception &) {
        refused = true;
    }
    check(refused && repository.apply({{"op", "export"}}) == before,
          "Rejected migration preserves every original account document");
}
void merge_and_restart() {
    TemporaryDatabase fixture;
    auto qa = character("qatest", 1000), vco = character("Vco", 1024);
    auto old_first = first.substr(0, 32), old_second = second.substr(0, 32),
         old_control = control.substr(0, 32);
    Json merged;
    {
        storage::Repository repository(fixture.path);
        seed(fixture.path, old_first, document(Json::array()));
        seed(fixture.path, old_second, document(Json::array({qa})));
        seed(fixture.path, old_control, document(Json::array({vco})));
        seed(fixture.path, "_unclaimed", document(Json::array({character("Untouched", 90)})));
        claim(repository);
        merged = repository.apply(request({{old_control, "VCOTEST"}}));
        check(merged.at("revision") == 1 && merged.at("migrated") == 3 &&
                  merged.at("document").at("Characters") == Json::array({qa, vco}),
              "Original insertion order, alias, balances and characters are retained");
        auto &archive = merged.at("document").at("LegacyAccountData");
        check(archive.size() == 3 && archive.at(old_second) == document(Json::array({qa})),
              "Unknown old account fields remain archived verbatim");
        auto exported = repository.apply({{"op", "export"}}).at("accounts");
        check(exported.size() == 2 && exported.contains("_unclaimed") && exported.contains("login:vcotest"),
              "Only matching old accounts are replaced");
        check(repository.apply({{"op", "findCharacter"}, {"name", "QATEST"}}).at("account") ==
                  "login:vcotest",
              "Character directory moves to canonical owner");
        auto repeated = repository.apply(request());
        check(repeated.at("document") == merged.at("document") && repeated.at("revision") == 1,
              "Reconnect migration is idempotent");
    }
    storage::Repository reopened(fixture.path);
    check(reopened.apply(request()).at("document") == merged.at("document"),
          "Legacy migration survives a real SQLite close and reopen");
}
void preserve_canonical() {
    TemporaryDatabase fixture;
    storage::Repository repository(fixture.path);
    auto current = document(Json::array({character("Existing", 300)}));
    current["CanonicalOnly"] = "retained";
    seed(fixture.path, "login:vcotest", current);
    seed(fixture.path, first.substr(0, 32), document(Json::array({character("Legacy", 900)})));
    claim(repository);
    auto result = repository.apply(request());
    check(result.at("revision") == 2 && result.at("document").at("CanonicalOnly") == "retained" &&
              result.at("document").at("Characters")[0] == current.at("Characters")[0],
          "Existing canonical character stays first and unknown fields survive");
}
void bbo_slots() {
    TemporaryDatabase fixture;
    storage::Repository repository(fixture.path);
    seed(fixture.path, "login:vcotest",
         document(Json::array({character("First", 100), character("Second", 200)})));
    seed(fixture.path, first.substr(0, 32),
         document(Json::array({character("Third", 300), character("Fourth", 400)})));
    claim(repository);
    rejected(repository, request());
    auto bbo = request();
    bbo["characterLimit"] = 4;
    const auto merged = repository.apply(bbo);
    const auto &characters = merged.at("document").at("Characters");
    check(characters.size() == 4 && characters[0]["Name"] == "First" && characters[3]["Name"] == "Fourth",
          "Explicit BBO slot capacity preserves all four characters while beta merge stays refused");
    check(repository.apply(bbo).at("document") == merged.at("document"),
          "Four-slot migration is idempotent across reconnect");
}
void refusals() {
    for (int mode = 0; mode < 5; ++mode) {
        TemporaryDatabase fixture;
        storage::Repository repository(fixture.path);
        seed(fixture.path, first.substr(0, 32), document(Json::array({character("same", 100)})));
        if (mode == 0)
            seed(fixture.path, second.substr(0, 32), document(Json::array({character("SAME", 200)})), false);
        if (mode == 1)
            seed(fixture.path, second.substr(0, 32),
                 document(Json::array({character("Two", 200), character("Three", 300)})));
        if (mode == 2)
            claim(repository, first.substr(0, 32), "active-old-session");
        if (mode != 3)
            claim(repository);
        if (mode == 4) {
            sqlite3 *db = nullptr;
            check(sqlite3_open(fixture.path.string().c_str(), &db) == SQLITE_OK, "Open failure injector");
            int status = sqlite3_exec(
                db,
                "CREATE TRIGGER refuse_migration BEFORE INSERT ON accounts WHEN NEW.id='login:vcotest' BEGIN "
                "SELECT RAISE(ABORT,'simulated disk write failure'); END",
                nullptr, nullptr, nullptr);
            sqlite3_close(db);
            check(status == SQLITE_OK, "Install scoped temporary SQLite failure trigger");
        }
        rejected(repository, request());
        check(repository.apply({{"op", "findCharacter"}, {"name", "same"}}).at("account") ==
                  first.substr(0, 32),
              "Late write failure rolls back deleted legacy name index");
        if (mode == 4) {
            // A failed migration must not reserve its command identifier in the audit log.
            sqlite3 *db = nullptr;
            sqlite3_open(fixture.path.string().c_str(), &db);
            check(sqlite3_exec(db, "DROP TRIGGER refuse_migration", nullptr, nullptr, nullptr) == SQLITE_OK,
                  "Remove only test trigger");
            sqlite3_close(db);
            check(repository.apply(request()).at("revision") == 1,
                  "Same migration identifier succeeds after failed durable write is rolled back");
        }
    }
}
void alias_precedence() {
    TemporaryDatabase fixture;
    storage::Repository repository(fixture.path);
    auto key = first.substr(0, 32);
    seed(fixture.path, key, document(Json::array({character("Reserved", 50)})));
    claim(repository);
    for (const Json &alias : Json::array({"other", "invalid identity", 17})) {
        auto result = repository.apply(request({{key, alias}}));
        check(result.at("revision") == 0 && result.at("document").at("Characters").empty(),
              "Explicit alias overrides inferred identity even when invalid");
    }
    check(repository.apply({{"op", "findCharacter"}, {"name", "Reserved"}}).at("account") == key,
          "Invalid aliases cannot consume old accounts");
}
} // namespace
void login_migration_tests() {
    merge_and_restart();
    preserve_canonical();
    bbo_slots();
    refusals();
    alias_precedence();
    std::cout << "PASS original login account merge, aliases, slot/collision guards, leases, failure "
                 "rollback, unknown-field archive and SQLite reconnect\n";
}
