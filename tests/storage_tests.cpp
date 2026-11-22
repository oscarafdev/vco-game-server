#include "persistence_fixture.hpp"
namespace {
void check(bool ok, const char *why) {
    if (!ok)
        throw std::runtime_error(why);
}
} // namespace
void storage_tests() {
    using namespace vco;
    TemporaryDatabase fixture;
    Json transfer;
    {
        storage::Repository repository(fixture.path);
        auto write = [&](std::string account, std::string owner, int revision, Json document,
                         std::string id) {
            return Json{{"op", "commit"},       {"account", account},   {"owner", owner},
                        {"revision", revision}, {"document", document}, {"commandId", id}};
        };
        auto document = [](std::string name, int money) {
            return Json{{"Characters", Json::array({Json{{"Name", name}, {"Money", money}}})}};
        };
        auto left = document("AtomicLeft", 100), right = document("AtomicRight", 50);
        auto load = [&](std::string account) {
            return repository.apply({{"op", "load"}, {"account", account}});
        };
        check(repository.apply({{"op", "claim"}, {"account", "left"}, {"owner", "L"}})["ok"],
              "Claim left account");
        check(repository.apply({{"op", "claim"}, {"account", "right"}, {"owner", "R"}})["ok"],
              "Claim right account");
        auto initial = repository.apply_batch(
            {write("left", "L", 0, left, "left0"), write("right", "R", 0, right, "right0")});
        check(initial.size() == 2 && initial[0]["ok"] && initial[1]["ok"],
              "Group commit confirms both independent writes after durability");
        auto found = repository.apply({{"op", "findCharacter"}, {"name", "atomicleft"}});
        check(found["found"] && found["account"] == "left",
              "Indexed character directory follows source ASCII case-insensitive names");
        left["Characters"][0]["Money"] = 70;
        right["Characters"][0]["Money"] = 80;
        transfer = {{"op", "commitMany"},
                    {"commandId", "trade1"},
                    {"kind", "trade"},
                    {"entries", Json::array({write("left", "L", 1, left, "ignored"),
                                             write("right", "R", 0, right, "ignored")})}};
        bool stale = false;
        try {
            repository.apply(transfer);
        } catch (const std::runtime_error &) {
            stale = true;
        }
        check(stale && load("left")["revision"] == 1 &&
                  load("left")["document"]["Characters"][0]["Money"] == 100 && load("right")["revision"] == 1,
              "Late recipient revision failure rolls back the sender debit and its audit record");
        transfer["entries"][1]["revision"] = 1;
        auto committed = repository.apply(transfer);
        check(committed["revisions"]["left"] == 2 && committed["revisions"]["right"] == 2,
              "Atomic account transfer advances both revisions together");
        auto duplicate = repository.apply(transfer);
        check(duplicate["duplicate"] && load("left")["revision"] == 2 && load("right")["revision"] == 2,
              "Repeating a transfer identifier cannot debit twice");
        auto changed = transfer;
        changed["entries"][1]["document"]["Characters"][0]["Money"] = 9999;
        bool rejected = false;
        try {
            repository.apply(changed);
        } catch (const std::runtime_error &) {
            rejected = true;
        }
        check(rejected && load("right")["document"]["Characters"][0]["Money"] == 80,
              "An existing transfer id cannot be reused with a different recipient payload");
        left["Characters"][0]["Money"] = 60;
        auto batch = repository.apply_batch({write("left", "L", 2, left, "left2"),
                                             write("right", "R", 0, right, "stale-right"),
                                             write("right", "R", 2, right, "right2")});
        check(batch[0]["ok"] && !batch[1]["ok"] && batch[2]["ok"] && load("left")["revision"] == 3 &&
                  load("right")["revision"] == 3,
              "A rejected independent request does not poison other saves in the durable batch");
        auto collision = write("right", "R", 3, document("ATOMICLEFT", 80), "name-conflict");
        rejected = false;
        try {
            repository.apply(collision);
        } catch (const std::runtime_error &) {
            rejected = true;
        }
        check(rejected && load("right")["revision"] == 3 &&
                  repository.apply({{"op", "findCharacter"}, {"name", "AtomicRight"}})["found"],
              "Case-insensitive name conflict rolls back both account and directory changes");
    }
    storage::Repository reopened(fixture.path);
    check(reopened.apply(transfer)["duplicate"] &&
              reopened.apply({{"op", "load"}, {"account", "left"}})["revision"] == 3,
          "Whole-transfer deduplication survives a real SQLite close and reopen");
    std::cout << "PASS atomic multi-account debit/credit, durable deduplication, directory uniqueness and "
                 "independent group-commit failures\n";
}
