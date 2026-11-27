#pragma once
#include "dialogue_packet_fixture.hpp"
#include "persistence_fixture.hpp"
#include "vco/game/items.hpp"
#include "vco/game/player.hpp"
#include <memory>
inline vco::Json new_prologue_character(const vco::game::Data &data, const std::string &name) {
    auto record = data.character_defaults;
    record.update({{"Name", name},
                   {"Money", 0},
                   {"Sailors", 0},
                   {"CannonsLeft", 0},
                   {"CannonsRight", 0},
                   {"Ammunition", vco::Json::object()},
                   {"Scene", data.prologue["DeckScene"]},
                   {"Position", data.prologue["DeckSpawn"]},
                   {"Prologue",
                    {{"Step", "Captain"},
                     {"ShipReceived", false},
                     {"CannonsReceived", false},
                     {"AmmunitionPurchased", false}}}});
    return record;
}
struct PrologueFixture {
    vco::game::Data &data;
    std::unique_ptr<vco::game::Player> player;
    vco::Json entries = vco::Json::array();
    int target = 0;
    explicit PrologueFixture(vco::game::Data &data, vco::Json document) : data(data) {
        player = std::make_unique<vco::game::Player>(data, "prologue-fixture");
        player->document = std::move(document);
        player->begin();
    }
    void step(const std::string &expected) const {
        if (player->character()["Prologue"]["Step"] != expected)
            throw std::runtime_error("Expected prologue " + expected + ", actual " +
                                     player->character()["Prologue"]["Step"].get<std::string>());
    }
    void read(int npc, const std::string &key) {
        bool found = false;
        for (auto it = player->output.rbegin(); it != player->output.rend(); ++it) {
            vco::protocol::Reader reader(*it);
            if (reader.u16() != 0x16 || reader.u32() != std::uint32_t(npc))
                continue;
            entries = dialogue_entries(*it);
            target = npc;
            found = true;
            break;
        }
        if (!found || std::none_of(entries.begin(), entries.end(),
                                   [&](const vco::Json &e) { return e[0] == 5 && e[2] == key; }))
            throw std::runtime_error("Missing original prologue text " + key + " from NPC " +
                                     std::to_string(npc));
    }
    void open(int npc, const std::string &text) {
        auto definition = std::find_if(data.npcs.begin(), data.npcs.end(),
                                       [&](const vco::Json &n) { return n["Id"] == npc; });
        if (definition == data.npcs.end())
            throw std::runtime_error("Missing original prologue actor");
        float x = definition->at("X"), z = definition->at("Z");
        player->motion = {x, z, x, z, 4};
        player->output.clear();
        player->talk(npc);
        read(npc, text);
    }
    int option(const std::string &key) const {
        for (auto &e : entries)
            if (e[0] == 6 && e[2] == key)
                return e[1];
        throw std::runtime_error("Missing original prologue option " + key);
    }
    int choose(const std::string &key, const std::string &next = "") {
        int command = option(key);
        player->output.clear();
        player->choose_option(target, command);
        if (!next.empty())
            read(target, next);
        return command;
    }
    vco::Json resources() const {
        auto &c = player->character();
        std::map<std::string, int> goods;
        for (auto &item : c["Items"])
            goods[item["Name"]] += item.value("Amount", 1);
        for (auto &item : c["Bags"]["8"])
            goods[item["Name"]] += item.value("Amount", 1);
        return {{"Money", c["Money"]},
                {"Sailors", c["Sailors"]},
                {"Left", c["CannonsLeft"]},
                {"Right", c["CannonsRight"]},
                {"Ammo", c["Ammunition"]},
                {"Fleet", c["Fleet"].size()},
                {"Goods", goods}};
    }
    int letters() const {
        int count = 0;
        for (auto &q : player->character()["Quests"])
            if (q["Id"] == data.prologue["LetterQuest"])
                ++count;
        return count;
    }
    void reload(const std::string &expected) {
        step(expected);
        auto before = resources();
        int scene = player->scene;
        bool sea = player->sea;
        if (expected == "Battle" || expected == "HighSeas" || expected == "Letter" || expected == "Skipped")
            if (player->character()["Scene"] != scene)
                throw std::runtime_error("Prologue scene transition was not checkpointed before disconnect");
        player->checkpoint();
        auto document = restart_database(player->document);
        player = std::make_unique<vco::game::Player>(data, "prologue-reconnect");
        player->document = std::move(document);
        player->begin();
        step(expected);
        entries = vco::Json::array();
        target = 0;
        if (resources() != before || player->scene != scene || player->sea != sea)
            throw std::runtime_error(
                "Original prologue resources or scene changed across SQLite reconnect at " + expected +
                " before=" + before.dump() + " after=" + resources().dump() +
                " scene=" + std::to_string(scene) + "/" + std::to_string(player->scene) +
                " sea=" + std::to_string(sea) + "/" + std::to_string(player->sea));
    }
    void ship_kind(int kind) const {
        for (auto it = player->output.rbegin(); it != player->output.rend(); ++it) {
            vco::protocol::Reader reader(*it);
            if (it->size() < 15 || reader.u16() != 7 || reader.u32() != 1)
                continue;
            if ((*it)[10] != kind)
                throw std::runtime_error("Wrong original prologue self actor kind");
            return;
        }
        throw std::runtime_error("Missing prologue self create packet");
    }
};
