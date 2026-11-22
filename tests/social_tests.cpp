#include "persistence_fixture.hpp"
#include "vco/game/player.hpp"
#include "vco/game/world.hpp"
#include "vco/social/state.hpp"
namespace {
void check(bool ok, const char *why) {
    if (!ok)
        throw std::runtime_error(why);
}
} // namespace
void social_tests() {
    using namespace vco;
    using namespace vco::protocol;
    Packets protocol("data");
    auto rules = read_json("data/contracts/social.json");
    social::State state(protocol, rules);
    std::map<std::string, std::vector<Bytes>> messages;
    std::map<std::string, Json> properties;
    state.emit = [&](const std::string &sid, Json event) {
        if (event.contains("packets"))
            for (auto &packet : event["packets"])
                messages[sid].push_back(bytes(packet));
        if (event.contains("properties"))
            properties[sid].update(event["properties"]);
    };
    auto has = [&](const std::string &sid, const Bytes &packet) {
        auto &all = messages[sid];
        return std::find(all.begin(), all.end(), packet) != all.end();
    };
    auto profile = [](std::string name, int object, int scene = 1024002) {
        return Json{{"Name", name},
                    {"Title", ""},
                    {"ChatTitle", "Lv4"},
                    {"Photo", 3101001},
                    {"Skills", 4},
                    {"Country", "-"},
                    {"Scene", scene},
                    {"Object", object},
                    {"Friends", Json::array()},
                    {"Blacklist", Json::array()},
                    {"EnableTeam", 1}};
    };
    auto a = profile("Alice", 1001);
    a["Friends"].push_back("Bob");
    state.join("a", a);
    check(has("a", protocol.table_rows("Friends", Json::array({{"Bob", 2}}))),
          "Friend rows show listed offline original state bit2");
    state.join("b", profile("Bob", 1002));
    check(has("a", protocol.table_rows("Friends", Json::array({{"Bob", 3}}))),
          "Friend login updates original online bit1");
    state.join("c", profile("Carol", 1003, 1032002));
    for (auto [sid, name, id] : std::vector<std::tuple<std::string, std::string, int>>{
             {"d", "David", 1004}, {"e", "Eva", 1005}, {"f", "Frank", 1006}})
        state.join(sid, profile(name, id));
    messages.clear();
    state.chat("a", 0, "Hello");
    check(has("a", Writer(0x13).u32(1).cstring("Hello").data) &&
              has("b", Writer(0x13).u32(1001).cstring("Hello").data) && messages["c"].empty(),
          "Normal chat preserves own/remote object identity and original scene boundary");
    messages.clear();
    state.chat("a", 0, "Again");
    check(messages["b"].empty() && !messages["a"].empty(), "Normal chat source interval prevents flood");
    state.member("a")->chat_at["say"] -= std::chrono::seconds(2);
    messages.clear();
    state.chat("a", 0, std::string(80, 'x'));
    check(has("b", Writer(0x13).u32(1001).cstring(std::string(64, 'x')).data),
          "Original 64-character limit clips chat before broadcast");
    messages.clear();
    state.chat("a", 2, "City");
    check(has("c", channel_chat(2, "Alice", "Lv4", "City")),
          "Source city channel broadcasts to all connected scenes");
    messages.clear();
    state.chat("a", 4, "World");
    check(has("c", channel_chat(4, "Alice", "Lv4", "World")),
          "Public channel uses original native chat script");
    state.member("b")->profile["Blacklist"].push_back("Alice");
    messages.clear();
    state.chat("a", 5, "Hidden", "Bob");
    check(messages["b"].empty() && has("a", whisper_echo("Bob", "Hidden")),
          "Blocked whispers preserve source echo without delivering to recipient");
    state.member("b")->profile["Blacklist"] = Json::array();
    state.member("a")->chat_at["whisper"] -= std::chrono::seconds(1);
    messages.clear();
    state.chat("a", 5, "Private", "Bob");
    check(has("b", channel_chat(5, "Alice", "Lv4", "Private")) && has("a", whisper_echo("Bob", "Private")),
          "Whisper uses native recipient packet and sender echo");
    messages.clear();
    state.command("a", {"GetPlayerInfo", "Bob"});
    check(has("a", player_info("Bob", 3101001, "-", "4", "-")),
          "Player information shares exact original portrait/skill summary");
    messages.clear();
    state.invite("a", "Bob");
    check(has("b", question_box("Alice invites you to join a team.", "Team 1", "Team 0")),
          "Source default invitation uses native question box rather than invented UI");
    state.invite("c", "Bob");
    check(state.member("b")->inviter == "a", "Another pending inviter cannot steal the request");
    state.answer("b", false);
    check(state.member("b")->inviter.empty() && !state.member("b")->team,
          "Decline clears request without creating a team");
    state.invite("a", "Bob");
    state.answer("b", true);
    int team = state.member("a")->team;
    check(team > 0 && state.member("b")->team == team && properties["a"]["TeamNum"] == team,
          "Accept forms original ephemeral team and public indicator");
    state.answer("b", true);
    check(state.member("b")->team == team, "Replay acceptance cannot join twice");
    state.invite("b", "Carol");
    check(state.member("c")->inviter.empty(), "Only leader can invite");
    for (auto name : {"Carol", "David", "Eva"}) {
        state.invite("a", name);
        state.answer(state.by_name(name), true);
    }
    state.invite("a", "Frank");
    check(state.member("f")->inviter.empty(), "Original five-member cap applies to invitations");
    messages.clear();
    state.chat("b", 1, "Team only");
    check(has("c", channel_chat(1, "Bob", "Lv4", "Team only")) && messages["f"].empty(),
          "Team chat crosses scenes only for members");
    state.ocean_mode("a", 1);
    check(properties["a"]["TeamOceanMode"] == 1 && properties["e"]["TeamOceanMode"] == 1,
          "Leader can set original sailing mode for every member");
    state.ocean_mode("b", 0);
    check(properties["b"]["TeamOceanMode"] == 1, "Nonleader cannot change team sailing mode");
    state.kick("b", "Alice");
    check(state.member("a")->team == team, "Nonleader cannot expel leader");
    state.leave_team("a");
    check(!state.member("a")->team && state.member("b")->team == team,
          "Leader departure preserves team when at least two remain");
    state.invite("b", "Frank");
    state.answer("f", true);
    check(state.member("f")->team == team, "First retained member is promoted to leader");
    state.kick("b", "Carol");
    check(!state.member("c")->team, "Promoted leader can remove members");
    state.leave("d");
    check(!state.member("d"), "Disconnect removes team member and presence");
    state.leave_team("e");
    state.leave_team("f");
    check(!state.member("b")->team, "Team disbands when only one member remains");
    state.invite("a", "Frank");
    state.member("f")->invited -= std::chrono::seconds(61);
    state.answer("f", true);
    check(!state.member("f")->team, "Expired original invitation cannot be accepted");
    messages.clear();
    state.leave("b");
    check(has("a", protocol.table_rows("Friends", Json::array({{"Bob", 2}}))),
          "Friend logout removes online bit without removing durable list membership");
    auto config = read_json("config/server.json");
    if (auto path = std::getenv("VCO_RESOURCE_PATH"))
        config["ResourcePath"] = path;
    game::Data data(config);
    auto p = std::make_shared<game::Player>(data, "friend-fixture");
    auto record = data.character_defaults;
    record["Name"] = "FriendOwner";
    record["Scene"] = 1024002;
    p->account = p->session;
    p->document = {{"Characters", Json::array({record})}};
    p->begin();
    data.world->join(p);
    p->change_friend("friendowner", true, false);
    check(p->character()["Friends"].empty(), "Source friend list refuses self");
    p->change_friend("Bob", true, false);
    p->change_friend("bOb", true, false);
    check(p->character()["Friends"].size() == 1,
          "Case-insensitive duplicate does not consume another friend slot");
    for (int i = 0; i < 55; ++i)
        p->change_friend("Name" + std::to_string(i), true, false);
    check(p->character()["Friends"].size() == 50, "Original friend limit50 is enforced");
    p->change_friend("BOB", false, false);
    check(p->character()["Friends"].size() == 49, "Remove finds canonical stored friend ignoring case");
    p->change_friend("Bob", true, true);
    auto saved = restart_database(p->document);
    game::Player reconnect(data, "friend-reconnect");
    reconnect.document = saved;
    reconnect.begin();
    check(reconnect.character()["Friends"].size() == 49 &&
              reconnect.character()["Blacklist"] == Json::array({"Bob"}),
          "Friend and blacklist persist across SQLite reconnect");
    std::cout << "PASS native social presence/portraits/chat, source flood intervals/blacklist, original "
                 "team invitations/cap/leadership/sailing and durable friend lists\n";
}
