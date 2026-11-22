#include "persistence_fixture.hpp"
#include "rpc_fixture.hpp"
namespace {
void check(bool ok, const char *why) {
    if (!ok)
        throw std::runtime_error(why);
}
} // namespace
void storage_rejection_tests() {
    using namespace vco;
    RpcFixture f;
    TemporaryDatabase database;
    storage::Repository repository(database.path);
    repository.apply({{"op", "claim"}, {"account", "rejected"}, {"owner", "writer"}});
    runtime::RpcServer server(f.io, 0);
    Json config = {{"Endpoints", {{"storage", Json::array({"127.0.0.1", server.port()})}}}};
    auto client = runtime::connect_service(f.io, config, "storage");
    int rejected = 0, committed = 0, ambiguous = 0, permanent = 0, cancelled = 0;
    Json expected = {
        {"op", "commit"},
        {"account", "rejected"},
        {"owner", "writer"},
        {"revision", 0},
        {"commandId", "same-command"},
        {"document", {{"Characters", Json::array({{{"Name", "QueueFixture"}, {"Money", 123}}})}}}};
    server.handler = [&](Json command, runtime::Reply reply, std::shared_ptr<runtime::Peer>) {
        command.erase("request");
        if (command["op"] == "ambiguous") {
            ++ambiguous;
            reply({{"ok", false}, {"error", "Acknowledgement lost"}, {"retryable", true}});
            return;
        }
        if (command["op"] == "permanent") {
            ++permanent;
            reply({{"ok", false},
                   {"error", "Stale account revision"},
                   {"retryable", false},
                   {"applied", false}});
            return;
        }
        if (command["op"] == "cancel") {
            ++cancelled;
            reply({{"ok", false}, {"retryable", true}, {"applied", false}});
            return;
        }
        check(command == expected, "Backpressure retries retain the exact writer, revision, command identity "
                                   "and immutable document");
        if (rejected++ < 3) {
            reply({{"ok", false},
                   {"error", "Storage queue unavailable"},
                   {"retryable", true},
                   {"applied", false}});
            return;
        }
        ++committed;
        reply(repository.apply(command));
    };
    auto result = f.request(client, expected);
    check(result.value("ok", false) && result["revision"] == 1 && rejected == 4 && committed == 1 &&
              repository.apply({{"op", "load"}, {"account", "rejected"}})["document"] == expected["document"],
          "A saturated storage queue delays acknowledgement until the unchanged checkpoint is applied "
          "durably once");
    check(!f.request(client, {{"op", "ambiguous"}})["ok"].get<bool>() &&
              !f.request(client, {{"op", "permanent"}})["ok"].get<bool>(),
          "Ambiguous and permanent failures remain visible to authoritative actor recovery");
    f.settle(std::chrono::milliseconds(100));
    check(ambiguous == 1 && permanent == 1, "Unknown outcomes and stale writers are never replayed");
    bool callback = false;
    client->request({{"op", "cancel"}}, [&](Json) { callback = true; });
    f.wait_until([&] { return cancelled == 1; });
    client.reset();
    f.settle(std::chrono::milliseconds(100));
    check(cancelled == 1 && !callback,
          "Backoff does not retain its transport or invoke a destroyed service through a stale callback");
    std::cout
        << "PASS storage queue backpressure: immutable rejected checkpoints retried before application, "
           "durable single acknowledgement, no ambiguous/stale replay and safe cancellation\n";
}
