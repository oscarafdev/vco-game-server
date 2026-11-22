#include "persistence_fixture.hpp"
#include "vco/game/player.hpp"
namespace {
void check(bool ok, const char *why) {
    if (!ok)
        throw std::runtime_error(why);
}
} // namespace
void actor_transaction_tests() {
    using namespace vco;
    using namespace vco::game;
    auto config = read_json("config/server.json");
    if (auto path = std::getenv("VCO_RESOURCE_PATH"))
        config["ResourcePath"] = path;
    Data data(config);
    auto left = std::make_shared<Player>(data, "atomic-L"),
         right = std::make_shared<Player>(data, "atomic-R");
    for (auto &p : std::vector{left, right}) {
        auto record = data.character_defaults;
        record["Name"] = p->session;
        record["Money"] = 100;
        p->account = p->session;
        p->document = {{"Characters", Json::array({record})}};
        p->begin();
        p->output.clear();
    }
    TemporaryDatabase fixture;
    storage::Repository repository(fixture.path);
    for (auto &p : std::vector{left, right}) {
        repository.apply({{"op", "claim"}, {"account", p->account}, {"owner", p->session}});
        auto saved = repository.apply({{"op", "commit"},
                                       {"account", p->account},
                                       {"owner", p->session},
                                       {"revision", 0},
                                       {"document", p->document},
                                       {"commandId", p->session}});
        p->revision = saved["revision"];
        p->dirty = false;
    }
    ActorTransactions coordinator;
    int prepared = 0, published = 0, completed = 0;
    bool committed = false;
    std::function<void(Json)> acknowledgement;
    Json durable;
    ActorOperation operation{{left, right},
                             "trade",
                             [&] {
                                 ++prepared;
                                 left->character()["Money"] = 70;
                                 right->character()["Money"] = 130;
                                 return true;
                             },
                             [&](bool success) {
                                 ++completed;
                                 committed = success;
                             }};
    auto persist = [&](const auto &players, const std::string &kind, auto callback) {
        Json entries = Json::array();
        for (auto &p : players)
            entries.push_back({{"account", p->account},
                               {"owner", p->session},
                               {"revision", p->revision},
                               {"document", p->document}});
        durable = repository.apply(
            {{"op", "commitMany"}, {"commandId", "actor-trade"}, {"kind", kind}, {"entries", entries}});
        acknowledgement = std::move(callback);
    };
    auto publish = [&](const auto &) { ++published; };
    left->busy = true;
    check(coordinator.enqueue(operation), "Atomic coordinator reserves both account actors");
    check(!coordinator.enqueue(operation),
          "Overlapping account reservations are refused rather than deadlocked");
    coordinator.tick(persist, publish);
    check(prepared == 0 && left->transaction_pending && right->transaction_pending,
          "No preparation runs while one actor has an outstanding save");
    left->busy = false;
    coordinator.tick(persist, publish);
    check(prepared == 1 && left->busy && right->busy && !completed && published == 0,
          "Both actors remain blocked and silent before storage acknowledgement");
    check(repository.apply(
              {{"op", "load"}, {"account", left->account}})["document"]["Characters"][0]["Money"] == 70,
          "Sender debit is durable before acknowledgement");
    acknowledgement(durable);
    check(committed && completed == 1 && published == 2 && !left->busy && !right->busy &&
              !left->transaction_pending && left->revision == 2 && right->revision == 2,
          "Successful atomic acknowledgement updates both revisions before publishing either result");
    acknowledgement(durable);
    check(completed == 1 && published == 2 && left->revision == 2,
          "Duplicate completion cannot announce a transfer twice or quarantine already committed actors");
    check(coordinator.enqueue(operation), "Completed reservation can be reused");
    right->leaving = true;
    coordinator.tick(persist, publish);
    check(prepared == 1 && !left->transaction_pending && !right->transaction_pending && !committed,
          "A queued operation is cancelled if either participant leaves");
    right->leaving = false;
    check(coordinator.enqueue(operation), "Failure fixture can reserve participants");
    coordinator.tick(
        [&](const auto &, const auto &, auto callback) { acknowledgement = std::move(callback); }, publish);
    acknowledgement(Json{{"ok", false}, {"error", "response lost"}});
    check(!left->fault.empty() && !right->fault.empty() && published == 2,
          "An unknown atomic outcome quarantines both actors and never publishes or replays success");
    left->fault.clear();
    right->fault.clear();
    check(coordinator.enqueue(operation), "Synchronous dispatch failure fixture reserves participants");
    coordinator.tick([](const auto &, const auto &, auto) { throw std::runtime_error("dispatch failed"); },
                     publish);
    check(!left->busy && !right->busy && !left->transaction_pending && !right->transaction_pending &&
              !left->fault.empty() && !right->fault.empty() && published == 2,
          "Dispatch exception closes ambiguous accounts and releases reservations without crashing the zone");
    std::cout << "PASS multi-actor reservations, busy-save ordering, durable atomic acknowledgement and "
                 "unknown-outcome quarantine\n";
}
