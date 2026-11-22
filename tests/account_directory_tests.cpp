#include "actor_storage_fixture.hpp"
#include "vco/game/account_directory.hpp"
#include "vco/game/world.hpp"
namespace {
void check(bool ok, const char *why) {
    if (!ok)
        throw std::runtime_error(why);
}
} // namespace
void account_directory_tests() {
    using namespace vco;
    using namespace vco::game;
    auto config = read_json("config/server.json");
    if (auto path = std::getenv("VCO_RESOURCE_PATH"))
        config["ResourcePath"] = path;
    Data data(config);
    auto online = std::make_shared<Player>(data, "directory-online");
    online->account = "directory-online";
    online->object = 1234;
    auto record = data.character_defaults;
    record["Name"] = "OnlineOne";
    record["Scene"] = 1024002;
    record["Money"] = 1000;
    auto alt = record;
    alt["Name"] = "OnlineAlt";
    alt["Position"] = {88, 4, 22};
    online->document = {{"Characters", Json::array({record, alt})}};
    online->begin();
    data.world->join(online);
    ActorStorageFixture fixture;
    fixture.attach(online);
    auto first = record;
    first["Name"] = "OfflineOne";
    first["Position"] = {123, 4, 56};
    first["Unrecognized"] = {{"preserve", true}};
    auto second = first;
    second["Name"] = "OfflineTwo";
    auto document = Json{{"Characters", Json::array({first, second})}};
    fixture.repository->apply({{"op", "claim"}, {"account", "offline-account"}, {"owner", "seed"}});
    fixture.repository->apply({{"op", "commit"},
                               {"account", "offline-account"},
                               {"owner", "seed"},
                               {"revision", 0},
                               {"document", document},
                               {"commandId", "seed-offline"}});
    fixture.repository->apply({{"op", "release"}, {"account", "offline-account"}, {"owner", "seed"}});
    struct Pending {
        Json command;
        AccountDirectory::Reply reply;
    };
    std::deque<Pending> pending;
    auto directory = std::make_shared<AccountDirectory>(data, [&](Json command, auto reply) {
        pending.push_back({std::move(command), std::move(reply)});
    });
    auto pump = [&] {
        int count = 0;
        while (!pending.empty()) {
            if (++count > 100)
                throw std::runtime_error("Directory request recursion");
            auto request = std::move(pending.front());
            pending.pop_front();
            request.reply(fixture.repository->apply(request.command));
        }
    };
    std::vector<CharacterAddress> targets;
    std::string error;
    auto complete = [&](auto found, auto problem) {
        targets = std::move(found);
        error = std::move(problem);
    };
    directory->resolve({"OnlineOne", "OnlineAlt"}, complete);
    check(error.empty() && targets.size() == 2 && targets[0].actor == online && targets[1].actor == online &&
              targets[1].slot == 1 && pending.empty(),
          "Other characters in a connected account reuse its owner without a conflicting claim");
    targets.clear();
    directory->resolve({"OfflineOne", "OfflineTwo"}, complete);
    pump();
    check(error.empty() && targets.size() == 2 && targets[0].actor == targets[1].actor &&
              targets[1].slot == 1,
          "Offline recipients share one owned account document");
    auto offline = targets[0].actor;
    check(!std::dynamic_pointer_cast<Player>(offline), "Offline account is not a fake world avatar");
    check(!fixture.repository
               ->apply({{"op", "claim"}, {"account", offline->account}, {"owner", "competing-login"}})["ok"]
               .get<bool>(),
          "Login cannot overwrite an offline account reserved for delivery");
    auto original_position = targets[0].character()["Position"];
    offline->checkpoint();
    check(targets[0].character()["Position"] == original_position &&
              targets[0].character()["Scene"] == 1024002,
          "Offline checkpoint does not relocate or instantiate an avatar");
    ActorOperation transfer{{online, offline},
                            "directory-test",
                            [&] {
                                online->character()["Money"] = 993;
                                targets[0].character()["Money"] = 1007;
                                return true;
                            },
                            {}};
    check(fixture.transactions.enqueue(std::move(transfer)),
          "World and offline accounts share one transaction coordinator");
    fixture.tick();
    fixture.acknowledge();
    check(fixture.load(offline->account)["document"]["Characters"][0]["Money"] == 1007 &&
              fixture.load(offline->account)["document"]["Characters"][0]["Position"] == original_position,
          "Atomic offline update preserves location and unknown data");
    auto expected_revision = offline->revision;
    std::vector<CharacterAddress> again;
    directory->resolve({"offlineone"}, [&](auto found, auto problem) {
        again = std::move(found);
        error = std::move(problem);
    });
    pump();
    check(error.empty() && again[0].actor == offline && again[0].actor->revision == expected_revision,
          "Concurrent directory lookup reuses current actor revision rather than reloading stale data");
    offline->lease_at -= std::chrono::seconds(16);
    directory->tick();
    check(!pending.empty() && pending.front().command["op"] == "renew",
          "Long delivery reservations renew their account lease");
    pump();
    directory->resolve({"MissingName"}, [&](auto found, auto problem) {
        check(found.empty(), "Missing recipient yields no addresses");
        error = std::move(problem);
    });
    pump();
    check(!error.empty(), "Missing recipient is reported without mutation");
    directory->shutdown();
    check(offline->leaving && !directory->idle(),
          "Shutdown cancels offline actors and waits for outstanding references");
    targets.clear();
    again.clear();
    offline.reset();
    pump();
    check(directory->idle(), "Dropping completed delivery releases leases before zone shutdown completes");
    check(fixture.repository
              ->apply({{"op", "claim"}, {"account", "offline-account"}, {"owner", "reconnect"}})["ok"]
              .get<bool>(),
          "Original account can reconnect after directory delivery releases ownership");
    auto saved = fixture.load("offline-account")["document"];
    check(saved["Characters"][0]["Unrecognized"]["preserve"] == true &&
              saved["Characters"][1]["Money"] == 1000,
          "Other characters and unrecognized account data remain intact");
    std::cout << "PASS online and offline account directory, alternate characters, exclusive leases, "
                 "renewal, atomic persistence and drain\n";
}
