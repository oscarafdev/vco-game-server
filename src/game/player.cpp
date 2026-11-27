#include "vco/game/player.hpp"
#include "vco/game/bbo_character_level.hpp"
#include "vco/game/bbo_profession_quests.hpp"
#include "vco/game/player_transfer.hpp"
#include "vco/game/prologue_progress.hpp"
#include "vco/game/warehouse.hpp"
#include "vco/game/world.hpp"
#include <cmath>
#include <sstream>
namespace vco::game {
void Player::set(const std::string &key, Json value) {
    properties[key] = value;
    send(data.packets.properties(1, Json{{key, value}}));
    auto &visible = data.skill_profiles["PublicProperties"];
    if (std::find(visible.begin(), visible.end(), key) != visible.end())
        data.world->emit(scene, data.packets.properties(object, Json{{key, value}}), this);
}
void Player::checkpoint() {
    auto at = motion.now();
    if (!sea)
        if (auto navigation = data.navigation(scene))
            height = navigation->height({at.x, at.z}).value_or(height);
    character()["Scene"] = scene;
    character()["Position"] = {std::nearbyint(at.x * 100) / 100, std::nearbyint(height * 100) / 100,
                               std::nearbyint(at.z * 100) / 100};
    dirty = true;
}
void Player::begin(const Json &transfer) {
    auto &c = character();
    dirty = data.initialize(c);
    int overflow = Warehouse(data, c).compact_inventory();
    properties = {{"Name", c.value("Name", std::string("Player"))},
                  {"Model", c.value("Role", 3001001)},
                  {"LandModel", c.value("Role", 3001001)},
                  {"ActionSet", 0},
                  {"CollideRadius", 0.5},
                  {"IsRun", 1},
                  {"Face", c.value("Face", 3101001)},
                  {"Photo", c.value("Face", 3101001)},
                  {"BodyType", c.value("Body", 3401001)},
                  {"Hair", c.value("Hair", 0)},
                  {"HairColor", c.value("HairColor", 0)},
                  {"TexColor", 0},
                  {"Hat", 0},
                  {"CapColor", 0},
                  {"LeftHand", 0},
                  {"RightHand", 0},
                  {"ArmToxicLevel", 0},
                  {"WeaponEffect", 0},
                  {"Money", c["Money"]},
                  {"Load", 0.f},
                  {"LoadMax", 100.f},
                  {"VisualRange", 100.f},
                  {"HP", 100},
                  {"MaxHP", 100},
                  {"SP", 100},
                  {"MaxSP", 100},
                  {"Level", 1},
                  {"Dead", 0},
                  {"AT", 15},
                  {"DF", 8},
                  {"HitRatio", 80},
                  {"DodgeRatio", 10},
                  {"Rank", c.value("Rank", 0)},
                  {"CountryName", "Greece"},
                  {"TeamNum", 0},
                  {"EnableExchange", 1},
                  {"SelectState", 0},
                  {"ShortcutPage", c.value("ShortcutPage", 0)},
                  {"StallBuyMax", 4},
                  {"StallSellMax", 4},
                  {"RatioHP", 100},
                  {"RatioSP", 100},
                  {"NumSailor", c.value("Sailors", 10)},
                  {"NumSailorBad", c.value("SailorsWounded", 0)},
                  {"SupplySum", 100},
                  {"SupplyDay", 10},
                  {"SupplyCost", 1},
                  {"Credit", c.value("Reputation", 0)},
                  {"Rank", c.value("Rank", 0)},
                  {"Notoriety", 0},
                  {"PosX", data.config["World"]["StartX"]},
                  {"PosY", data.config["World"]["StartY"]},
                  {"PosZ", data.config["World"]["StartZ"]},
                  {"Orient", 0.f}};
    if (!c.value("Title", std::string{}).empty())
        properties["Title"] = c["Title"];
    properties.update(data.appearance(c));
    project_bbo_profession(*this);
    if (protocol::client_variant(data.config) == protocol::ClientVariant::BountyBay) {
        // The native PortBrowser action reads ConsName while constructing the
        // first HUD frame, before the asynchronous social projection arrives.
        // An absent string leaves its local pointer uninitialized in this client.
        properties.update({{"ConsName", ""}, {"ConsFlag", 0}, {"ConsDuty", 0}, {"ConsDept", ""}});
    }
    compute_stats();
    project_bbo_character_level(*this, BboLevelProjection::initial);
    properties["HP"] = properties["MaxHP"];
    properties["SP"] = properties["MaxSP"];
    properties["BankMoney"] = c.value("Bank", 0);
    if (!c["Prologue"].is_null())
        properties["NoviceTask"] = prologue_hint(c["Prologue"]);
    if (transfer.empty()) {
        send(data.packets.property_definitions());
        send(data.packets.properties(1, properties, true));
        for (auto &table : data.packets.tables())
            send(data.packets.table_create(table["Name"]));
    } else
        restore_player_transfer(*this, transfer);
    int start = c.value("Scene", 0);
    if (start == 0 || start / 1000 == 1001)
        start = data.config["World"]["StartScene"];
    std::optional<Vec3> position;
    if (c.contains("Position") && c["Position"].is_array() && c["Position"].size() == 3 &&
        start == c.value("Scene", 0))
        position = Vec3{c["Position"][0], c["Position"][1], c["Position"][2]};
    if (!c["ShipRecovery"].is_null()) {
        start = c["ShipRecovery"]["PortScene"];
        if (!data.scene(start).exists)
            start = data.config["World"]["StartScene"];
        position.reset();
    }
    enter_scene(start, position);
    complete_ship_recovery();
    if (overflow > 0)
        send(protocol::system_message("Your bag holds 18 articles per tab. " + std::to_string(overflow) +
                                      " stack(s) that did not fit were moved to your warehouse."));
}
} // namespace vco::game
