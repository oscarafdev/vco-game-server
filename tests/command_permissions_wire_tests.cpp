#include "login_fixture.hpp"
#include "wire_fixture.hpp"
#include "zone_cluster_fixture.hpp"
void command_permissions_wire_tests() {
    using namespace vco;
    using namespace vco::protocol;
    using login_fixture::check;
    if (!std::getenv("VCO_RESOURCE_PATH"))
        return;
    ZoneClusterFixture f({{"DevelopmentMode", false}, {"Administrators", Json::array({"operator"})}});
    for (const auto *name : {"ordinary", "operator"}) {
        const auto account = "login:" + std::string(name);
        auto record = read_json("data/contracts/character-defaults.json");
        record["Name"] = name;
        record["Money"] = 321;
        record["Scene"] = 1024002;
        record["Position"] = {45.4f, 5.09f, -16.2f};
        record["Prologue"] = {{"Step", "Completed"}};
        check(f.request(f.db, {{"op", "claim"}, {"account", account}, {"owner", "seed"}})["ok"],
              "Permission fixture account claimed");
        check(f.request(f.db, {{"op", "commit"},
                               {"account", account},
                               {"owner", "seed"},
                               {"revision", 0},
                               {"document", {{"Characters", Json::array({record})}}},
                               {"commandId", account + "-seed"}})["ok"],
              "Permission fixture seed saved");
        f.request(f.db, {{"op", "release"}, {"account", account}, {"owner", "seed"}});
    }
    auto config = f.config;
    const auto auth_port = f.port(), list_port = f.port(), game_port = f.port();
    config["Endpoints"]["auth"] = Json::array({"127.0.0.1", auth_port});
    config["GatewayListen"] = {{"List", list_port}, {"Game", game_port}};
    auto auth = services::auth(f.io, config), gateway = services::gateway(f.io, config);
    const auto command = [](const std::string &text) { return Writer(0x0b).cstring(text).data; };
    const auto login = [&](WireFixture &wire, const std::string &name) {
        wire.send(Writer(0).raw(encode_identity(name)).zeros(52).data);
        f.wait_until([&] {
            return std::any_of(wire.state->packets.begin(), wire.state->packets.end(),
                               [](const auto &body) { return Reader(body).u16() == 1; });
        });
        // The character-entry username is untrusted: it must not grant the ordinary login another account.
        wire.send(
            Writer(2).zeros(16).raw(Bytes{'o', 'p', 'e', 'r', 'a', 't', 'o', 'r'}).zeros(24).u8(0).data);
        f.wait_until([&] { return wire.entered(1024002); });
    };
    {
        WireFixture ordinary(f, game_port), administrator(f, game_port);
        login(ordinary, "ordinary");
        login(administrator, "operator");
        const auto actor = [&](const std::string &account) {
            const auto &actors = f.zone(false)->actors;
            const auto found = std::find_if(actors.begin(), actors.end(), [&](const auto &entry) {
                return entry.second.player->account == account;
            });
            check(found != actors.end(), "World actor retains the account resolved by authentication");
            return found->second.player;
        };
        const auto ordinary_actor = actor("login:ordinary"), admin_actor = actor("login:operator");
        const auto sid = admin_actor->session;
        ordinary.send(
            std::vector<Bytes>{command("/money 99999"), command("/cmd /cmd /heal"), command("/go 1032002")});
        f.wait_until([&] {
            return std::count_if(
                       ordinary.state->packets.begin(), ordinary.state->packets.end(), [](const auto &body) {
                           return std::string(body.begin(), body.end()).find("permisos de administrador") !=
                                  std::string::npos;
                       }) == 3;
        });
        check(ordinary_actor->character()["Money"] == 321 && ordinary_actor->scene == 1024002,
              "Actual beta packets and a forged entry name cannot elevate the ordinary account");
        administrator.send(
            std::vector<Bytes>{command("/money 400"), command("/go 1032002"), command("/money 500")});
        f.wait_until([&] {
            return f.zone(true)->actors.contains(sid) &&
                   f.zone(true)->actors.at(sid).player->character()["Money"] == 500;
        });
        check(!administrator.state->closed && !ordinary.state->closed,
              "Permission denial preserves connections and destination zone reevaluates the trusted account");
    }
    f.wait_until([&] { return f.zone(false)->actors.empty() && f.zone(true)->actors.empty(); });
    for (const auto &[account, money] : std::array<std::pair<const char *, int>, 2>{
             {std::pair{"login:ordinary", 321}, std::pair{"login:operator", 500}}}) {
        auto saved = f.request(f.db, {{"op", "load"}, {"account", account}});
        check(saved["document"]["Characters"][0]["Money"] == money,
              "Only authorized changes survive disconnect and durable reload");
    }
    std::cout << "PASS beta TCP command permissions: forged selection name denied, wrapped commands refused, "
                 "administrator follows both world zones and only authorized changes persist\n";
}
