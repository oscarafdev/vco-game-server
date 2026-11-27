#include "game_fixture.hpp"
#include "persistence_fixture.hpp"
#include "table_client_fixture.hpp"
#include "vco/game/quest_tracking.hpp"

namespace {
void check(bool condition, const char *reason) {
    if (!condition)
        throw std::runtime_error(reason);
}
vco::Json gameplay(vco::Json character) {
    character.erase("TrackedQuests");
    return character;
}
} // namespace

void quest_tracking_tests() {
    using namespace vco;
    using namespace vco::game;
    protocol::Packets beta("data");
    check(std::none_of(beta.tables().begin(), beta.tables().end(),
                       [](const Json &table) { return table.at("Name") == "Task_Attached"; }),
          "BBO tracking tables do not alter beta definitions or wire fixtures");
    auto config = game_fixture_settings();
    config["ClientProtocol"] = "bbo";
    Data data(config);
    const auto declaration =
        protocol::Writer(0x22).fixed("Task_Attached", 16).u8(60).u8(1).fixed("Id", 16).u8(2).data;
    check(data.packets.table_create("Task_Attached") == declaration,
          "Native BBO tracking table uses the original reference name and U32 task column");
    auto record = data.character_defaults;
    record["Name"] = "TrackingFixture";
    record["Quests"] = Json::array();
    std::vector<int> ids;
    for (std::size_t i = 0; i < 6; ++i) {
        const int id = data.quests.at(i).at("Id");
        ids.push_back(id);
        record["Quests"].push_back({{"Id", id}, {"Count", 0}, {"Date", "2026-11-23"}});
    }
    record["TrackedQuests"] = Json::array({ids[0], ids[0], 0, -1, "bad", 0xffffffffu, 999999});
    Player player(data, "tracking-fixture");
    player.document = {{"Characters", Json::array({record})}};
    player.begin();
    TableClientFixture client(data.packets.tables());
    client.consume(player);
    client.ids("Task_Attached", {ids[0]});
    const auto before = gameplay(player.character());
    for (const int id : ids) {
        const auto text = "csAttachTask " + std::to_string(id);
        player.handle(protocol::Writer(0x10).zeros(28).cstring(text).data);
        client.consume(player);
    }
    auto expected = ids;
    client.ids("Task_Attached", expected);
    check(gameplay(player.character()) == before,
          "Tracking only accepted tasks cannot mutate objectives, rewards, inventory or character stats");
    player.dirty = false;
    for (const auto &text :
         {"csAttachTask " + std::to_string(ids[0]), std::string("csAttachTask 2147483647"),
          std::string("csAttachTask -1"), std::string("csAttachTask 1junk"), std::string("csAttachTask 1 2"),
          std::string("csUnAttachTask 99999999999"), std::string("csAutoAttachTask")}) {
        player.handle(protocol::Writer(0x0b).cstring(text).data);
        client.consume(player);
        client.ids("Task_Attached", expected);
    }
    check(!player.dirty && gameplay(player.character()) == before,
          "Replayed, inactive, overflowing and malformed tracking requests are idempotent");
    player.command({"csUnAttachTask", std::to_string(ids[2])});
    client.consume(player);
    expected.erase(expected.begin() + 2);
    player.command({"csAttachTask", std::to_string(ids[2])});
    client.consume(player);
    expected.push_back(ids[2]);
    client.ids("Task_Attached", expected);
    Player restored(data, "tracking-reconnected");
    restored.document = restart_database(player.document);
    restored.begin();
    TableClientFixture reconnected(data.packets.tables());
    reconnected.consume(restored);
    reconnected.ids("Task_Attached", expected);
    check(restored.character() == player.character(), "Tracking preference survives SQLite close/reopen");
    restored.enter_scene(restored.scene, Vec3{restored.motion.x, restored.height, restored.motion.z});
    reconnected.consume(restored);
    reconnected.ids("Task_Attached", expected);
    auto &quests = restored.character()["Quests"];
    quests.erase(std::remove_if(quests.begin(), quests.end(),
                                [&](const Json &quest) { return quest.at("Id") == expected[0]; }),
                 quests.end());
    restored.quest_state();
    expected.erase(expected.begin());
    reconnected.consume(restored);
    reconnected.ids("Task_Attached", expected);
    auto beta_config = game_fixture_settings();
    Data beta_data(beta_config);
    Player beta_player(beta_data, "beta-tracking");
    beta_player.document = {{"Characters", Json::array({beta_data.character_defaults})}};
    beta_player.begin();
    check(!handle_quest_tracking_command(beta_player, {"csAttachTask", "13"}) &&
              !beta_player.character().contains("TrackedQuests"),
          "BBO metadata and commands cannot enroll beta characters in tracking");
    std::cout << "PASS BBO task tracking, native table projection, replay guards and SQLite reconnect\n";
}
