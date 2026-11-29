#include "persistence_fixture.hpp"
#include "vco/game/actor_host.hpp"
#include <deque>
namespace {
void check(bool ok, const char *why) {
    if (!ok)
        throw std::runtime_error(why);
}
} // namespace
void actor_host_tests() {
    using namespace vco;
    using namespace vco::game;
    TemporaryDatabase fixture;
    storage::Repository repository(fixture.path);
    struct Request {
        Json command;
        ActorHost::Reply reply;
    };
    std::deque<Request> queue;
    auto host = std::make_shared<ActorHost>("social:guilds",
                                            Json{{"Characters", Json::array()}, {"Guilds", Json::array()}},
                                            [&](Json command, auto reply) {
                                                queue.push_back({std::move(command), std::move(reply)});
                                            });
    auto respond = [&](bool lose_ack = false) {
        check(!queue.empty(), "Expected an outstanding hosted actor storage request");
        auto item = std::move(queue.front());
        queue.pop_front();
        auto result = repository.apply_batch({item.command}).front();
        item.reply(lose_ack ? Json{{"ok", false}, {"error", "Reply lost after commit"}} : result);
    };
    auto pump = [&] {
        for (int i = 0; !queue.empty() && i < 32; ++i)
            respond();
        check(queue.empty(), "Hosted transitions must have a finite drain");
    };
    auto retry = [&] {
        host->tick(std::chrono::steady_clock::now() + std::chrono::seconds(2));
        pump();
    };
    int changed = 0;
    host->changed = [&](const Json &before, const Json &after) {
        check(before["Guilds"].empty() && after["Guilds"].size() == 1,
              "Published social change comes from the recovered durable document");
        ++changed;
    };
    bool started = false;
    host->start([&](Json result) { started = result["ok"]; });
    check(!host->ready(), "A social actor cannot be used before its exclusive storage owner is confirmed");
    respond(true); // The claim happened but its reply did not arrive.
    check(!started && !host->fault().empty(), "An ambiguous claim leaves the host unavailable");
    retry();
    check(started && host->ready() && host->document()["Guilds"].empty(),
          "A retried claim and fenced initial snapshot recover without discarding document defaults");
    Json reserved;
    host->reserve("zone/A", [&](Json result) { reserved = std::move(result); });
    respond(true); // Likewise, do not expose a reservation before its transfer is acknowledged.
    check(reserved.is_null() && !host->ready(), "An unconfirmed handoff is never delivered to a coordinator");
    retry();
    check(reserved["ok"] && !host->ready(), "The confirmed reservation excludes all other coordinators");
    bool blocked = false;
    host->reserve("zone/B", [&](Json result) { blocked = !result["ok"].get<bool>(); });
    check(blocked, "Concurrent reservations cannot mutate the same social actor");
    bool wrong = false;
    host->finish("zone/B", reserved["owner"], [&](Json result) { wrong = !result["ok"].get<bool>(); });
    check(wrong && queue.empty(), "Another peer cannot finish or fence an active reservation");
    auto document = reserved["document"];
    document["Guilds"].push_back(Json{{"Name", "SourceGuild"}});
    auto write = [&](const std::string &id, int revision) {
        return Json{{"op", "commit"},
                    {"account", "social:guilds"},
                    {"owner", reserved["owner"]},
                    {"revision", revision},
                    {"commandId", id},
                    {"document", document}};
    };
    auto committed = repository.apply_batch({write("host-commit", 0)}).front();
    check(committed["ok"] && changed == 0 && host->document()["Guilds"].empty(),
          "A coordinator's commit does not publish through an unconfirmed host snapshot");
    bool finished = false;
    host->finish("zone/A", reserved["owner"], [&](Json result) { finished = result["ok"]; });
    respond(true); // The recovery fence is durable, but its acknowledgement is lost.
    auto late = repository.apply_batch({write("late-host-commit", 1)}).front();
    check(!late["ok"] && changed == 0 && !finished,
          "The storage fence rejects late writes even while the host awaits its recovery acknowledgement");
    retry();
    check(finished && host->ready() && changed == 1 && host->document() == document,
          "Recovery publishes the committed change exactly once after its authoritative snapshot arrives");
    bool expired = false;
    auto old_token = reserved["owner"].get<std::string>();
    host->reserve("zone/A", [&](Json result) { reserved = std::move(result); });
    pump();
    host->finish("zone/A", old_token, [&](Json result) { expired = !result["ok"].get<bool>(); });
    check(expired && queue.empty(),
          "A delayed completion cannot cancel a newer reservation from the same peer");
    host->disconnect("zone/B");
    check(queue.empty(), "Another peer disconnect does not release this coordinator's actor");
    host->disconnect("zone/A");
    pump();
    check(host->ready() && changed == 1,
          "Disconnected coordinator is fenced and unchanged state is not republished");
    host->reserve("zone/C", [&](Json result) { reserved = std::move(result); });
    pump();
    host->tick(std::chrono::steady_clock::now() + std::chrono::seconds(31));
    pump();
    check(host->ready() && changed == 1,
          "Abandoned reservations expire and recover before their storage lease");
    host->reserve("zone/D", [&](Json result) { reserved = std::move(result); });
    host->disconnect("zone/D"); // Disconnect before the asynchronous transfer reply arrives.
    pump();
    check(!reserved["ok"].get<bool>() && host->ready(),
          "An abandoned in-flight reservation is never exposed");
    host->tick(std::chrono::steady_clock::now() + std::chrono::seconds(16));
    check(!queue.empty() && queue.front().command["op"] == "renew",
          "Ready hosts renew their own storage lease");
    pump();
    host->reserve("zone/E", [&](Json result) { reserved = std::move(result); });
    pump();
    bool closed = false;
    host->shutdown([&](Json result) { closed = result["ok"]; });
    check(!closed && !host->ready(), "Shutdown waits for outstanding coordinators to be fenced");
    pump();
    check(closed && host->stopped() &&
              repository.apply(
                  {{"op", "claim"}, {"account", "social:guilds"}, {"owner", "replacement-social"}})["ok"],
          "Shutdown releases only the recovered host's precise token");
    storage::Repository reopened(fixture.path);
    check(reopened.apply({{"op", "load"}, {"account", "social:guilds"}})["document"] == document,
          "Restart preserves exactly the confirmed social document");
    auto unavailable = std::make_shared<ActorHost>("social:unavailable", Json{{"Characters", Json::array()}},
                                                   [](Json, auto complete) {
                                                       complete(Json{{"ok", false}});
                                                   });
    std::weak_ptr<ActorHost> lifetime = unavailable;
    unavailable->start([](Json) {});
    unavailable.reset();
    check(lifetime.expired(),
          "An unconfirmed storage transition cannot retain its host through its own retry callback");
    auto player = std::make_shared<AccountActor>();
    player->account = "login:attached";
    player->session = "stable-wire-session";
    player->lease_token = "zone/initial";
    player->document = {{"Characters", Json::array({{{"Name", "Attached"}, {"Money", 10}}})}};
    check(repository.apply(
              {{"op", "claim"}, {"account", player->account}, {"owner", player->lease_owner()}})["ok"],
          "Live world fixture owns its existing token");
    auto seeded = repository.apply({{"op", "commit"},
                                    {"account", player->account},
                                    {"owner", player->lease_owner()},
                                    {"revision", 0},
                                    {"document", player->document},
                                    {"commandId", "attached-seed"}});
    player->revision = seeded["revision"];
    auto attached = std::make_shared<ActorHost>(player, [&](Json command, auto reply) {
        queue.push_back({std::move(command), std::move(reply)});
    });
    int refreshed = 0, resumed = 0;
    attached->changed = [&](const Json &before, const Json &after) {
        check(before["Characters"][0]["Money"] == 10 && after["Characters"][0]["Money"] == 19,
              "Attached host publishes only recovered durable balance");
        ++refreshed;
    };
    attached->recovered = [&] { ++resumed; };
    attached->reserve("other-zone", [&](Json result) { reserved = std::move(result); });
    respond(true);
    check(player->fault.empty() && !attached->fault().empty(),
          "Unconfirmed delegation pauses the host without poisoning its live actor");
    attached->tick(std::chrono::steady_clock::now() + std::chrono::seconds(2));
    pump();
    check(player->session == "stable-wire-session" && reserved["owner"] == player->lease_owner() &&
              !attached->ready(),
          "Adoption changes only durable writer ownership, preserving original transport identity");
    auto edited = reserved["document"];
    edited["Characters"][0]["Money"] = 19;
    check(repository.apply({{"op", "commit"},
                            {"account", player->account},
                            {"owner", reserved["owner"]},
                            {"revision", reserved["revision"]},
                            {"document", edited},
                            {"commandId", "attached-edit"}})["ok"],
          "Coordinator commits against delegated live account");
    auto obsolete = reserved["owner"];
    attached->finish("other-zone", obsolete, [](Json) {});
    respond(true);
    check(!repository.apply({{"op", "renew"}, {"account", player->account}, {"owner", obsolete}})["ok"]
                  .get<bool>() &&
              refreshed == 0 && resumed == 0,
          "Recovery fences coordinator before publishing or resuming live simulation even when "
          "acknowledgement is lost");
    attached->tick(std::chrono::steady_clock::now() + std::chrono::seconds(2));
    pump();
    check(attached->ready() && player->document == edited && player->session == "stable-wire-session" &&
              refreshed == 1 && resumed == 1 && player->fault.empty(),
          "Retry resumes the same actor once with authoritative document and a fresh writer token");
    attached->shutdown([](Json) {});
    pump();
    std::cout << "PASS hosted actor reservations, peer ownership, lost replies, write fencing, durable "
                 "publication, timeout and drain\n";
}
