#include "persistence_fixture.hpp"
#include "rpc_fixture.hpp"
#include "vco/services/services.hpp"
namespace {
void check(bool value, const char *reason) {
    if (!value)
        throw std::runtime_error(reason);
}
} // namespace
void social_handoff_tests() {
    using namespace vco;
    using namespace vco::protocol;
    RpcFixture f;
    TemporaryDatabase database;
    auto social_port = f.port(), storage_port = f.port();
    Json config = {{"DatabasePath", database.path.string()},
                   {"Endpoints",
                    {{"social", Json::array({"127.0.0.1", social_port})},
                     {"storage", Json::array({"127.0.0.1", storage_port})}}}};
    auto storage = services::storage(f.io, config), social = services::social(f.io, config);
    auto source = f.connect(social_port), other = f.connect(social_port),
         destination = f.connect(social_port);
    Json bob_properties = Json::object(), alice_properties = Json::object();
    std::vector<Bytes> bob_packets, destination_packets, source_packets;
    Json source_properties = Json::object();
    auto collect = [](Json event, Json &properties, std::vector<Bytes> &packets) {
        auto update = event.at("social");
        if (update.contains("properties"))
            properties.update(update["properties"]);
        for (auto &packet : update.value("packets", Json::array()))
            packets.push_back(bytes(packet));
    };
    other->notification = [&](Json event) { collect(std::move(event), bob_properties, bob_packets); };
    source->notification = [&](Json event) { collect(std::move(event), source_properties, source_packets); };
    destination->notification = [&](Json event) {
        collect(std::move(event), alice_properties, destination_packets);
    };
    auto profile = [](std::string name, int object) {
        return Json{{"Name", name},
                    {"Title", ""},
                    {"ChatTitle", "Lv4"},
                    {"Photo", 3101001},
                    {"Skills", 4},
                    {"Country", "-"},
                    {"Scene", 1024002},
                    {"Object", object},
                    {"Friends", Json::array()},
                    {"Blacklist", Json::array()},
                    {"EnableTeam", 1}};
    };
    auto alice = profile("Alice", 1001), bob = profile("Bob", 1002);
    bob["Friends"].push_back("Alice");
    check(f.request(source, {{"op", "join"}, {"session", "a"}, {"profile", alice}})["ok"],
          "Source zone owns Alice social session");
    check(f.request(other, {{"op", "join"}, {"session", "b"}, {"profile", bob}})["ok"],
          "Other zone owns Bob social session");
    auto command = [&](const auto &client, const std::string &session, Json words) {
        return f.request(client, {{"op", "command"}, {"session", session}, {"words", words}});
    };
    check(command(source, "a", Json::array({"TeamInvite", "Bob"}))["ok"] &&
              command(other, "b", Json::array({"Team", "1"}))["ok"],
          "Original mutual team is established before zone handoff");
    int team = bob_properties.value("TeamNum", 0);
    check(team > 0, "Team identity exists");
    check(!f.request(destination, {{"op", "join"}, {"session", "a"}, {"profile", alice}})["ok"].get<bool>(),
          "Another zone cannot steal an existing session by joining");
    Json prepared;
    for (int i = 0; i < 25; ++i) {
        prepared = f.request(source, {{"op", "prepare-handoff"}, {"session", "a"}});
        if (prepared.value("ok", false))
            break;
        f.settle(std::chrono::milliseconds(20));
    }
    check(prepared.value("ok", false) && !prepared["ticket"].get<std::string>().empty(),
          "Current owner prepares one opaque social transfer ticket");
    auto retry = f.request(source, {{"op", "prepare-handoff"}, {"session", "a"}});
    check(retry["ticket"] == prepared["ticket"], "Lost prepare reply retry returns the same ticket");
    check(!f.request(other, {{"op", "accept-handoff"}, {"session", "a"}, {"ticket", "forged"}})["ok"]
               .get<bool>(),
          "Forged handoff cannot move session ownership");
    auto during_handoff = channel_chat(5, "Bob", "Lv4", "while-changing-zone");
    check(f.request(other, {{"op", "chat"},
                            {"session", "b"},
                            {"channel", 5},
                            {"recipient", "Alice"},
                            {"text", "while-changing-zone"}})["ok"],
          "Whisper accepted while Alice changes owner");
    check(std::find(source_packets.begin(), source_packets.end(), during_handoff) == source_packets.end(),
          "Social events are held instead of being delivered to a frozen old world actor");
    check(f.request(destination,
                    {{"op", "accept-handoff"}, {"session", "a"}, {"ticket", prepared["ticket"]}})["ok"],
          "Destination accepts a valid current-owner ticket");
    check(std::count(destination_packets.begin(), destination_packets.end(), during_handoff) == 1,
          "Buffered whisper is delivered once to the replacement actor before normal social replay");
    check(!command(source, "a", Json::array({"FallOut"}))["ok"].get<bool>(),
          "Previous zone is fenced before it can mutate transferred team membership");
    check(
        !f.request(other, {{"op", "accept-handoff"}, {"session", "a"}, {"ticket", prepared["ticket"]}})["ok"]
             .get<bool>(),
        "Consumed handoff ticket cannot be replayed by another zone");
    alice["Scene"] = 1032002;
    alice["Object"] = 2001;
    check(f.request(destination, {{"op", "join"}, {"session", "a"}, {"profile", alice}})["ok"],
          "Destination refreshes migrated profile without leaving original team");
    check(alice_properties.value("TeamNum", 0) == team && bob_properties.value("TeamNum", 0) == team,
          "Migration retains exact temporary team identity and publishes it to destination");
    source.reset();
    f.settle(std::chrono::milliseconds(60));
    check(command(destination, "a", Json::array({"GetPlayerInfo", "Alice"}))["ok"],
          "Transferred actor remains owned after previous zone transport closes");
    Packets packets("data");
    auto offline = packets.table_rows("Friends", Json::array({{"Alice", 2}}));
    check(bob_properties.value("TeamNum", 0) == team &&
              std::find(bob_packets.begin(), bob_packets.end(), offline) == bob_packets.end(),
          "Old-zone disconnect cannot remove transferred presence or disband team");
    auto cancelled = f.request(destination, {{"op", "prepare-handoff"}, {"session", "a"}});
    check(cancelled["ok"], "New owner can begin another handoff");
    check(f.request(destination, {{"op", "cancel-handoff"}, {"session", "a"}})["ok"] &&
              !f.request(other,
                         {{"op", "accept-handoff"}, {"session", "a"}, {"ticket", cancelled["ticket"]}})["ok"]
                   .get<bool>(),
          "Source abort invalidates pending ticket without removing presence");
    check(command(destination, "a", Json::array({"FallOut"}))["ok"],
          "New owner retains normal team commands after abort");
    destination.reset();
    other.reset();
    f.settle(std::chrono::milliseconds(40));
    social.reset();
    storage.reset();
    std::cout << "PASS real social TCP session handoff: owner-bound ticket, retry, forgery/replay refusal, "
                 "old-owner fencing, preserved team/presence, transport cleanup and source abort\n";
}
