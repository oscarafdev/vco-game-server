#include "login_fixture.hpp"
#include "wire_fixture.hpp"
#include "zone_cluster_fixture.hpp"
void gateway_routing_tests() {
    using namespace vco;
    using namespace vco::protocol;
    using login_fixture::check;
    if (!std::getenv("VCO_RESOURCE_PATH"))
        return;
    ZoneClusterFixture f;
    const std::string account = "login:vcotest";
    auto config = f.config;
    auto auth_port = f.port(), list_port = f.port(), game_port = f.port();
    config["Endpoints"]["auth"] = Json::array({"127.0.0.1", auth_port});
    config["GatewayListen"] = {{"List", list_port}, {"Game", game_port}};
    auto record = read_json("data/contracts/character-defaults.json");
    record["Name"] = "GatewayFixture";
    record["Money"] = 654;
    record["Scene"] = 1024002;
    record["Position"] = {45.4f, 5.09f, -16.2f};
    record["Prologue"] = {{"Step", "Completed"}};
    check(f.request(f.db, {{"op", "claim"}, {"account", account}, {"owner", "seed"}})["ok"],
          "Gateway fixture claim");
    check(f.request(f.db, {{"op", "commit"},
                           {"account", account},
                           {"owner", "seed"},
                           {"revision", 0},
                           {"document", {{"Characters", Json::array({record})}}},
                           {"commandId", "seed"}})["ok"],
          "Gateway fixture checkpoint");
    f.request(f.db, {{"op", "release"}, {"account", account}, {"owner", "seed"}});
    auto auth = services::auth(f.io, config), gateway = services::gateway(f.io, config);
    auto command = [](const std::string &text) { return Writer(0x0b).cstring(text).data; };
    auto login = [&](WireFixture &wire, int scene) {
        auto begin = wire.state->packets.size();
        wire.send(login_fixture::packet(login_fixture::first));
        f.wait_until([&] {
            return std::any_of(wire.state->packets.begin() + begin, wire.state->packets.end(),
                               [](auto &body) { return Reader(body).u16() == 1; });
        });
        wire.send(Writer(2).zeros(48).u8(0).data);
        f.wait_until([&] { return wire.entered(scene); });
    };
    {
        WireFixture wire(f, game_port);
        login(wire, 1024002);
        f.wait_until([&] { return f.zone(false)->actors.size() == 1; });
        auto original = f.zone(false)->actors.begin()->second.player;
        auto sid = original->session;
        original->set("HP", 22);
        original->set("SP", 31);
        original->heal_pool = 23;
        original->last_second = game::Clock::now() + std::chrono::seconds(30);
        auto items = original->character()["Items"], bags = original->character()["Bags"];
        auto begin = wire.state->packets.size();
        wire.send(std::vector<Bytes>{command("/go 1032002"), command("/money 701"), command("/rep 1"),
                                     command("/rep 2"), command("/money 702")});
        f.wait_until([&] {
            return f.zone(true)->actors.contains(sid) &&
                   f.zone(true)->actors.at(sid).player->character()["Money"] == 702 &&
                   !f.zone(true)->actors.at(sid).player->busy;
        });
        f.wait_until([&] { return wire.entered(1032002, begin) && !f.zone(false)->actors.contains(sid); });
        auto migrated = f.zone(true)->actors.at(sid).player;
        check(!wire.state->closed && migrated->character()["Reputation"] == 3,
              "Gateway executes every queued additive input exactly once across source/destination barrier");
        check(migrated->properties["HP"] == 22 && migrated->properties["SP"] == 31 &&
                  migrated->heal_pool == 23 && migrated->character()["Items"] == items &&
                  migrated->character()["Bags"] == bags,
              "Actual client transport remains open without healing or duplicating inventory");
        bool left = false, entered = false;
        for (auto i = begin; i < wire.state->packets.size(); ++i) {
            auto &body = wire.state->packets[i];
            auto op = Reader(body).u16();
            if (op == 4)
                left = true;
            if (op == 3) {
                check(left, "Source LeaveScene precedes destination EnterScene");
                entered = true;
            }
            check(op != 9 && op != 0x0b && op != 0x22,
                  "Live gateway migration never redefines global interface tables/properties");
        }
        check(entered, "Client observed original destination scene packets");
        wire.close();
        f.wait_until([&] {
            return f.request(f.db, {{"op", "claim"}, {"account", account}, {"owner", "between-logins"}})
                .value("ok", false);
        });
        f.request(f.db, {{"op", "release"}, {"account", account}, {"owner", "between-logins"}});
    }
    {
        WireFixture wire(f, game_port);
        login(wire, 1032002);
        check(f.zone(false)->actors.empty() && f.zone(true)->actors.size() == 1,
              "Auth scene ownership routes reconnect directly to saved destination");
        auto sid = f.zone(true)->actors.begin()->first;
        auto begin = wire.state->packets.size();
        wire.send(std::vector<Bytes>{command("/go 1024002"), command("/rep 4"), command("/money 703")});
        f.wait_until([&] {
            return f.zone(false)->actors.contains(sid) &&
                   f.zone(false)->actors.at(sid).player->character()["Money"] == 703 &&
                   !f.zone(false)->actors.at(sid).player->busy;
        });
        f.wait_until([&] { return wire.entered(1024002, begin) && f.zone(true)->actors.empty(); });
        check(!wire.state->closed && f.zone(false)->actors.at(sid).player->character()["Reputation"] == 7,
              "Return transfer preserves additive effects, commands and same TCP session");
        wire.close();
    }
    bool gateway_done = false;
    gateway->shutdown([&] { gateway_done = true; });
    check(gateway_done, "Gateway shutdown accepted");
    f.stop_zones();
    bool auth_done = false;
    auth->shutdown([&] { auth_done = true; });
    f.wait_until([&] { return auth_done; });
    auto loaded = f.request(f.db, {{"op", "load"}, {"account", account}});
    check(loaded["document"]["Characters"][0]["Scene"] == 1024002 &&
              loaded["document"]["Characters"][0]["Money"] == 703 &&
              loaded["document"]["Characters"][0]["Reputation"] == 7,
          "Roundtrip final scene and every command remain durable after every role drains");
    gateway.reset();
    auth.reset();
    std::cout << "PASS six real service instances over TCP: Auth login, gateway, two live zones, ordered "
                 "exactly-once pending inputs, unchanged client session, native scene order, reconnect and "
                 "durable return trip\n";
}
