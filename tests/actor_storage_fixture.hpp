#pragma once
#include "persistence_fixture.hpp"
#include "vco/game/player.hpp"
// Actual SQLite commits with a controllable reply boundary for multi-player gameplay tests.
struct ActorStorageFixture {
    TemporaryDatabase database;
    std::unique_ptr<vco::storage::Repository> repository =
        std::make_unique<vco::storage::Repository>(database.path);
    vco::game::ActorTransactions transactions;
    struct Ack {
        std::function<void(vco::Json)> callback;
        vco::Json result;
    };
    std::vector<Ack> acknowledgements;
    int published = 0;
    void attach(const std::shared_ptr<vco::game::Player> &player) {
        using namespace vco;
        repository->apply({{"op", "claim"}, {"account", player->account}, {"owner", player->lease_owner()}});
        player->checkpoint();
        auto saved = repository->apply({{"op", "commit"},
                                        {"account", player->account},
                                        {"owner", player->lease_owner()},
                                        {"revision", player->revision},
                                        {"document", player->document},
                                        {"commandId", game::uuid()}});
        player->revision = saved["revision"];
        player->dirty = false;
        player->transact = [this](game::ActorOperation operation) {
            return transactions.enqueue(std::move(operation));
        };
    }
    void tick() {
        using namespace vco;
        transactions.tick(
            [this](const auto &players, const std::string &kind, auto callback) {
                Json entries = Json::array();
                for (auto &p : players)
                    entries.push_back({{"account", p->account},
                                       {"owner", p->lease_owner()},
                                       {"revision", p->revision},
                                       {"document", p->document}});
                auto saved = repository->apply({{"op", "commitMany"},
                                                {"kind", kind},
                                                {"commandId", game::uuid()},
                                                {"entries", entries}});
                acknowledgements.push_back({std::move(callback), std::move(saved)});
            },
            [this](const auto &) { ++published; });
    }
    void acknowledge() {
        auto ready = std::move(acknowledgements);
        acknowledgements.clear();
        for (auto &ack : ready)
            ack.callback(std::move(ack.result));
    }
    vco::Json load(const std::string &account) {
        return repository->apply({{"op", "load"}, {"account", account}});
    }
    void reopen() {
        repository.reset();
        repository = std::make_unique<vco::storage::Repository>(database.path);
    }
};
