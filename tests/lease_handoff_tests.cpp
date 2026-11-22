#include "persistence_fixture.hpp"
namespace {
void check(bool ok, const char *why) {
    if (!ok)
        throw std::runtime_error(why);
}
} // namespace
void lease_handoff_tests() {
    using namespace vco;
    TemporaryDatabase fixture;
    Json final;
    {
        storage::Repository repository(fixture.path);
        auto claim = [&](const std::string &account, const std::string &owner) {
            return repository.apply({{"op", "claim"}, {"account", account}, {"owner", owner}});
        };
        auto load = [&](const std::string &account) {
            return repository.apply({{"op", "load"}, {"account", account}});
        };
        auto handoff = [&](const std::string &previous, const std::string &owner) {
            return repository.apply({{"op", "handoff"},
                                     {"account", "social:guilds"},
                                     {"previousOwner", previous},
                                     {"owner", owner}});
        };
        auto write = [](const std::string &account, const std::string &owner, int revision, Json document,
                        const std::string &id) {
            return Json{{"op", "commit"},       {"account", account},   {"owner", owner},
                        {"revision", revision}, {"document", document}, {"commandId", id}};
        };
        Json wallet = {{"Characters", Json::array({Json{{"Name", "Founder"}, {"Money", 100000}}})}};
        Json guilds = {{"Characters", Json::array()}, {"Guilds", Json::array()}, {"Retain", "unknown"}};
        check(claim("login:founder", "zone/founder")["ok"] && claim("social:guilds", "social/1")["ok"],
              "Independent processes own the wallet and social actor");
        auto seeded =
            repository.apply_batch({write("login:founder", "zone/founder", 0, wallet, "seed-wallet"),
                                    write("social:guilds", "social/1", 0, guilds, "seed-guilds")});
        check(seeded[0]["ok"] && seeded[1]["ok"], "Seed independent durable actors");
        check(!handoff("wrong-owner", "reserved/1")["ok"], "A foreign token cannot hand off an actor");
        auto reservation = handoff("social/1", "reserved/1");
        check(reservation["ok"] && reservation["revision"] == 1 && reservation["document"] == guilds,
              "Reservation returns the exact document and revision after fencing its former writer");
        check(handoff("social/1", "reserved/1") == reservation,
              "Retrying the same transition after a lost acknowledgement returns the authoritative snapshot");
        check(!repository.apply({{"op", "renew"}, {"account", "unclaimed"}, {"owner", "late"}})["ok"],
              "A delayed renewal cannot create or steal a lease");
        check(!claim("social:guilds", "social/1")["ok"], "Old host cannot renew a delegated lease");
        wallet["Characters"][0]["Money"] = 0;
        guilds["Guilds"].push_back(Json{{"Name", "SourceGuild"}, {"Fund", 100000}});
        auto transaction =
            Json{{"op", "commitMany"},
                 {"commandId", "guild-create"},
                 {"kind", "guild-create"},
                 {"entries", Json::array({write("login:founder", "zone/founder", 1, wallet, "ignored"),
                                          write("social:guilds", "reserved/1", 1, guilds, "ignored")})}};
        // Recovery wins the race: even if the old request arrives afterwards, the wallet cannot debit.
        auto recovered = handoff("reserved/1", "social/2");
        auto refused = repository.apply_batch({transaction});
        check(recovered["document"]["Guilds"].empty() && !refused[0]["ok"] &&
                  load("login:founder")["document"]["Characters"][0]["Money"] == 100000,
              "A late coordinator commit after recovery rolls back every participant, including the wallet");
        check(handoff("social/2", "reserved/2")["ok"], "A fresh reservation can follow recovery");
        transaction["commandId"] = "guild-create-2";
        transaction["entries"][1]["owner"] = "reserved/2";
        auto committed = repository.apply_batch({transaction});
        check(committed[0]["ok"], "Wallet debit and social document commit atomically across role owners");
        // Commit wins, but its acknowledgement was lost: recovery loads the committed state.
        final = handoff("reserved/2", "social/3");
        check(final["revision"] == 2 && final["document"] == guilds &&
                  load("login:founder")["document"]["Characters"][0]["Money"] == 0,
              "Lost-ack recovery observes the committed document without repeating its debit");
        repository.apply({{"op", "release"}, {"account", "social:guilds"}, {"owner", "reserved/2"}});
        check(!claim("social:guilds", "foreign")["ok"],
              "Late release cannot release the recovered owner's lease");
        check(repository.apply(transaction)["duplicate"] && load("login:founder")["revision"] == 2,
              "Deduplication can acknowledge a committed request after fencing without writing again");
        bool invalid = false;
        try {
            handoff("social/3", "social/3");
        } catch (const std::runtime_error &) {
            invalid = true;
        }
        check(invalid, "A same-token handoff must not masquerade as a write fence");
    }
    storage::Repository reopened(fixture.path);
    check(reopened.apply({{"op", "load"}, {"account", "social:guilds"}})["document"] == final["document"],
          "Fenced social actor and unknown fields survive SQLite restart");
    std::cout << "PASS cross-role lease handoff, stale-writer fencing, atomic wallet/social commit and "
                 "lost-ack recovery\n";
}
