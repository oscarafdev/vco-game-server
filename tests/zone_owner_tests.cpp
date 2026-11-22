#include "game_fixture.hpp"
#include "persistence_fixture.hpp"
#include "rpc_fixture.hpp"
#include "vco/services/services.hpp"
namespace {
void check(bool value, const char *reason) {
    if (!value)
        throw std::runtime_error(reason);
}
} // namespace
void zone_owner_tests() {
    using namespace vco;
    using namespace vco::protocol;
    if (!std::getenv("VCO_RESOURCE_PATH")) {
        std::cout << "SKIP real zone ownership test: original client scenes not mounted\n";
        return;
    }
    RpcFixture f;
    TemporaryDatabase database;
    auto config = game_fixture_settings();
    config.erase("ZoneRouting");
    config["DatabasePath"] = database.path.string();
    auto storage_port = f.port(), social_port = f.port(), zone_port = f.port();
    config["Endpoints"] = {{"storage", Json::array({"127.0.0.1", storage_port})},
                           {"social", Json::array({"127.0.0.1", social_port})},
                           {"zone", Json::array({"127.0.0.1", zone_port})}};
    auto storage = services::storage(f.io, config), social = services::social(f.io, config),
         zone = services::zone(f.io, config);
    auto database_client = f.connect(storage_port), gateway = f.connect(zone_port);
    auto record = read_json("data/contracts/character-defaults.json");
    record["Name"] = "ZoneOwnerFixture";
    record["Money"] = 321;
    record["Scene"] = 1024002;
    record["Position"] = {45.4f, 5.09f, -16.2f};
    record["RulesVersion"] = 1;
    record["Prologue"] = {{"Step", "Completed"}};
    auto send = [&](Json command) { return f.request(database_client, std::move(command)); };
    check(send({{"op", "claim"}, {"account", "login:zone-owner"}, {"owner", "gateway-session"}})["ok"],
          "Auth owns isolated fixture account before world entry");
    check(send({{"op", "commit"},
                {"account", "login:zone-owner"},
                {"owner", "gateway-session"},
                {"revision", 0},
                {"document", {{"Characters", Json::array({record})}}},
                {"commandId", "seed"}})["ok"],
          "Auth character snapshot is durable before handoff");
    std::vector<Json> events;
    gateway->notification = [&](Json event) { events.push_back(std::move(event)); };
    auto joined = f.request(gateway, {{"op", "join"},
                                      {"session", "gateway-session"},
                                      {"enter", {{"account", "login:zone-owner"}, {"slot", 0}}}});
    check(joined.value("ok", false) && !joined["packets"].empty(),
          "Real zone accepts auth handoff and emits original world entry packets");
    auto foreign = f.connect(zone_port);
    check(!f.request(foreign, {{"op", "packet"},
                               {"session", "gateway-session"},
                               {"body", Json::binary(Writer(0x0b).cstring("/money 999").data)}})["ok"]
                  .get<bool>() &&
              !f.request(foreign, {{"op", "leave"}, {"session", "gateway-session"}})["ok"].get<bool>(),
          "Another internal transport cannot mutate or disconnect an existing world session");
    foreign.reset();
    check(!send({{"op", "renew"}, {"account", "login:zone-owner"}, {"owner", "gateway-session"}})["ok"]
               .get<bool>(),
          "World entry fences transport/login token before allowing authoritative world writes");
    check(f.request(gateway, {{"op", "packet"},
                              {"session", "gateway-session"},
                              {"body", Json::binary(Writer(0x0b).cstring("/money 654").data)}})["ok"],
          "Client commands retain their original transport session identity");
    Json saved;
    f.wait_until([&] {
        saved = send({{"op", "load"}, {"account", "login:zone-owner"}});
        return saved["document"]["Characters"][0]["Money"] == 654;
    });
    auto forged = saved["document"];
    forged["Characters"][0]["Money"] = 999;
    check(!send({{"op", "commit"},
                 {"account", "login:zone-owner"},
                 {"owner", "gateway-session"},
                 {"revision", saved["revision"]},
                 {"document", forged},
                 {"commandId", "stale-owner"}})["ok"]
               .get<bool>(),
          "Stale auth/old-zone token cannot overwrite a current world actor even at the correct revision");
    f.wait_until([&] {
        return std::any_of(events.begin(), events.end(), [](const Json &event) {
            return event.value("session", std::string{}) == "gateway-session" && event.contains("packets");
        });
    });
    check(f.request(gateway, {{"op", "leave"}, {"session", "gateway-session"}})["ok"],
          "Original transport session can request clean world departure");
    f.wait_until([&] {
        return send({{"op", "claim"}, {"account", "login:zone-owner"}, {"owner", "after-world"}})
            .value("ok", false);
    });
    saved = send({{"op", "load"}, {"account", "login:zone-owner"}});
    check(saved["document"]["Characters"][0]["Money"] == 654,
          "Zone checkpoints and releases its distinct writer token on departure");
    send({{"op", "release"}, {"account", "login:zone-owner"}, {"owner", "after-world"}});
    check(send({{"op", "claim"}, {"account", "login:zone-owner"}, {"owner", "orphan-session"}})["ok"],
          "Next isolated login owns the same durable character");
    auto orphan = f.connect(zone_port);
    check(f.request(orphan, {{"op", "join"},
                             {"session", "orphan-session"},
                             {"enter", {{"account", "login:zone-owner"}, {"slot", 0}}}})["ok"],
          "Gateway-loss fixture enters the real world");
    orphan.reset();
    f.wait_until([&] {
        return send({{"op", "claim"}, {"account", "login:zone-owner"}, {"owner", "after-gateway-loss"}})
            .value("ok", false);
    });
    check(send({{"op", "load"}, {"account", "login:zone-owner"}})["document"]["Characters"][0]["Money"] ==
              654,
          "Lost gateway transport checkpoints actor and releases its lease without an explicit leave RPC");
    send({{"op", "release"}, {"account", "login:zone-owner"}, {"owner", "after-gateway-loss"}});
    bool stopped = false;
    zone->shutdown([&] { stopped = true; });
    f.wait_until([&] { return stopped; });
    gateway.reset();
    database_client.reset();
    zone.reset();
    social.reset();
    storage.reset();
    std::cout << "PASS real Storage/Social/Zone TCP ownership handoff: distinct writer token, unchanged "
                 "transport identity, stale-write refusal, durable commands and clean lease release\n";
}
