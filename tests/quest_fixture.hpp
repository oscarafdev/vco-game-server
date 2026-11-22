#pragma once
#include "game_fixture.hpp"
#include "persistence_fixture.hpp"
#include "vco/game/items.hpp"
#include "vco/game/player.hpp"
#include <algorithm>
struct QuestFixture {
    vco::game::Data data{game_fixture_settings()};
    vco::game::Player player{data, "quest-fixture"};
    QuestFixture() {
        auto record = data.character_defaults;
        record["Name"] = "QuestFixture";
        record["Scene"] = 1024001;
        record["Position"] = {42, 0, -76};
        record["RulesVersion"] = 1;
        record["Items"] = vco::Json::object();
        record["Bags"] = vco::Json::object();
        player.document = {{"Characters", vco::Json::array({record})}};
        player.begin();
        approach(definition().at("Giver"));
    }
    vco::Json &definition(int id = 62405) {
        auto found = std::find_if(data.quests.begin(), data.quests.end(),
                                  [&](const vco::Json &quest) { return quest.at("Id") == id; });
        if (found == data.quests.end())
            throw std::runtime_error("Missing original quest fixture");
        return *found;
    }
    const vco::Json &npc(int id) {
        auto found = std::find_if(data.npcs.begin(), data.npcs.end(),
                                  [&](const vco::Json &npc) { return npc.at("Id") == id; });
        if (found == data.npcs.end())
            throw std::runtime_error("Missing original NPC fixture");
        return *found;
    }
    void approach(int id, float offset = 0) {
        auto &n = npc(id);
        float x = n.at("X").get<float>() + offset, z = n.at("Z");
        if (player.scene != n.at("Scene"))
            player.travel(n.at("Scene"), {x, n.at("Y"), z});
        player.motion = {x, z, x, z, 4};
        player.talking = id;
    }
    int owned(const std::string &name) {
        return vco::game::Items(data, player.character()).owned(name);
    }
    void put(int slot, const std::string &name, int amount, int view = 3) {
        vco::game::Items(data, player.character()).slots(view)[std::to_string(slot)] =
            player.product(name, amount);
    }
    vco::Json durable_character() {
        player.checkpoint();
        return restart_database(player.document).at("Characters")[0];
    }
};
