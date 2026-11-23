#include "game_fixture.hpp"
#include "persistence_fixture.hpp"
#include "vco/game/player.hpp"
#include <array>
namespace {
void check(bool condition, const char *message) {
    if (!condition)
        throw std::runtime_error(message);
}
} // namespace
void command_permissions_tests() {
    using namespace vco;
    using namespace vco::game;
    const CommandPermissions closed(Json::object());
    check(!closed.allows("login:operator") && !closed.allows(""), "Missing policy denies development access");
    const CommandPermissions granted(
        Json{{"CommandPermissions", {{"Administrators", Json::array({"OpErAtOr"})}}}});
    check(granted.allows("login:operator") && !granted.allows("operator") &&
              !granted.allows("login:operator2"),
          "Administrative account names normalize, but matching uses the complete server account identity");
    const CommandPermissions development(Json{{"CommandPermissions", {{"DevelopmentMode", true}}}});
    check(development.allows("login:ordinary"), "Unrestricted tools require explicit development mode");
    for (const auto &policy :
         Json::array({Json::array(), Json{{"Administrators", "operator"}},
                      Json{{"Administrators", Json::array({"*"})}}, Json{{"DevelopmentMode", "true"}}})) {
        bool refused = false;
        try {
            const CommandPermissions invalid(Json{{"CommandPermissions", policy}});
        } catch (const std::exception &) {
            refused = true;
        }
        check(refused, "Malformed permission configuration cannot enable access");
    }
    auto settings = game_fixture_settings();
    settings["CommandPermissions"] = {{"DevelopmentMode", false},
                                      {"Administrators", Json::array({"operator"})}};
    Data data(settings);
    Player ordinary(data, "ordinary-wire-session");
    ordinary.account = "login:ordinary";
    auto character = data.character_defaults;
    character["Name"] = "operator";
    character["Role"] = 3001001;
    character["Administrator"] = true;
    character["Money"] = 321;
    character["Scene"] = 1024002;
    character["Position"] = {45.4f, 5.09f, -16.2f};
    character["Prologue"] = {{"Step", "Completed"}};
    ordinary.document = {{"Characters", Json::array({character})}, {"Administrator", true}};
    ordinary.begin();
    ordinary.set("HP", 1);
    ordinary.output.clear();
    ordinary.dirty = false;
    const auto document = ordinary.document, properties = ordinary.properties;
    const auto position = ordinary.motion.now();
    constexpr std::array<const char *, 9> commands{"/go",  "/ship", "/tp",   "/money", "/points",
                                                   "/rep", "/exp",  "/heal", "/script"};
    for (const auto *command : commands) {
        check(CommandPermissions::privileged(command), "Every mutating development command is classified");
        ordinary.command({command, "malformed", "payload"});
    }
    ordinary.handle(protocol::Writer(0x0b).cstring("/cmd /cmd /money 99999").data);
    ordinary.handle(protocol::Writer(0x10).zeros(28).cstring("/heal").data);
    check(
        ordinary.document == document && ordinary.properties == properties && !ordinary.dirty &&
            ordinary.motion.now().x == position.x && ordinary.motion.now().z == position.z,
        "Direct, wrapped and targeted commands cannot mutate unauthorized state or parse invalid arguments");
    check(ordinary.output.size() == commands.size() + 2 &&
              std::all_of(ordinary.output.begin(), ordinary.output.end(),
                          [](const auto &packet) { return protocol::Reader(packet).u16() == 0x15; }),
          "Refused commands return only native readable notices, never client scripts or state changes");
    ordinary.output.clear();
    ordinary.command({"/where"});
    check(!CommandPermissions::privileged("/where") && ordinary.output.size() == 1,
          "Read-only position inspection remains available");

    Player administrator(data, "unrelated-session-name");
    administrator.account = "login:operator";
    administrator.document = document;
    administrator.begin();
    administrator.command({"/money", "654"});
    check(administrator.character()["Money"] == 654,
          "Allowlisted server identity can use administrative tools");
    settings["CommandPermissions"]["Administrators"] = Json::array();
    Data revoked(settings);
    Player reconnected(revoked, "reconnect-session");
    reconnected.account = "login:operator";
    reconnected.document = restart_database(administrator.document);
    reconnected.begin();
    reconnected.command({"/money", "99999"});
    check(reconnected.character()["Money"] == 654,
          "Reconnection retains saved progress but cannot restore revoked privileges from character fields");
    std::cout << "PASS development command permissions: closed defaults, explicit mode, canonical account "
                 "allowlist, malformed config, wrapped/targeted denial and revoked privilege after SQLite "
                 "restart\n";
}
