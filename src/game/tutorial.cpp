#include "vco/game/items.hpp"
#include "vco/game/player.hpp"
namespace vco::game {
const Json &Player::training_departure() const {
    for (auto &link : data.links["Links"])
        if (link["Scene"] == data.tutorial_rules["PortScene"] && link["Sail"].get<bool>())
            return link;
    throw std::runtime_error("Original training departure is missing");
}
tutorial::Readiness Player::voyage_readiness() {
    ensure_ship();
    auto &c = character();
    return {c["ShipHull"].get<int>() > data.sea_data["Rules"]["SunkDurability"].get<int>(),
            c["ShipSail"].get<int>() > 0, c["Sailors"].get<int>() > 0, Items(data, c).owned("IDName00004590"),
            supply_cost() * std::max(1, data.sea_data["Rules"]["SupplyTicksPerDay"].get<int>())};
}
void Player::reconcile_tutorial() {
    auto &progress = character()["Tutorial"];
    if (progress.is_null())
        return;
    bool weapon = false, clothing = false;
    for (auto &item : character()["Bags"]["4"]) {
        auto metadata = data.catalog.value(item["Name"].get<std::string>(), Json::object());
        int kind = metadata.value("Kind", 0);
        weapon |= kind >= 5 && kind <= 8;
        clothing |= kind == 3;
    }
    tutorial::equipped(progress, weapon, clothing);
    auto has = [&](const char *key) {
        return std::any_of(character()[key].begin(), character()[key].end(),
                           [&](auto &q) { return q["Id"] == data.tutorial_rules["ReportQuestId"]; });
    };
    tutorial::task(progress, has("Quests"), has("CompletedQuests"));
    if (progress["Step"] != "Completed")
        return;
    auto &naval = progress["Naval"];
    if (naval.is_null())
        naval = data.tutorial_rules["NavalProgress"];
    auto ready = voyage_readiness();
    if (!sea)
        tutorial::reconcile(naval, ready);
    tutorial::departed(naval, sea && scene == training_departure()["TargetScene"], ready);
}
void Player::tutorial_scene_loaded() {
    refresh_exit(true);
    if (!character()["Prologue"].is_null()) {
        prologue_state();
        show_prologue();
        return;
    }
    if (tutorial_ready)
        return;
    tutorial_ready = true;
    auto &progress = character()["Tutorial"];
    bool returning =
        !progress.is_null() && !progress["Naval"].is_null() && progress["Naval"]["Step"] == "Return";
    auto at = motion.now();
    tutorial_origin = naval_tutorial_origin = Point{at.x, at.z};
    naval_saved_distance =
        progress.is_null() || progress["Naval"].is_null() ? 0.f : progress["Naval"].value("Distance", 0.f);
    if (progress.is_null())
        progress = data.tutorial_rules["Progress"];
    reconcile_tutorial();
    auto &naval = progress["Naval"];
    if (!naval.is_null() && scene == data.tutorial_rules["PortScene"] && !sea)
        tutorial::returned(naval, true, voyage_readiness().ready());
    checkpoint();
    if (progress["Step"] != "Completed" || naval.is_null() || naval["Step"] != "Completed" || returning)
        show_tutorial();
}
void Player::tutorial_changed() {
    reconcile_tutorial();
    checkpoint();
    show_tutorial();
}
void Player::tick_tutorial() {
    if (!character()["Prologue"].is_null()) {
        prologue_state();
        return;
    }
    auto &progress = character()["Tutorial"];
    if (!tutorial_ready || progress.is_null() || properties.value("HP", 0) <= 0)
        return;
    auto &naval = progress["Naval"];
    if (!naval.is_null()) {
        auto before = naval["Step"];
        reconcile_tutorial();
        if (naval["Step"] != before)
            tutorial_changed();
        else if (sea && scene == training_departure()["TargetScene"] && !sea_sunk &&
                 naval["Step"] == "Sailing") {
            auto at = motion.now();
            if (!naval_tutorial_origin)
                naval_tutorial_origin = Point{at.x, at.z};
            auto previous = *naval_tutorial_origin;
            naval_tutorial_origin = Point{at.x, at.z};
            if (tutorial::sailed(naval, std::hypot(at.x - previous.x, at.z - previous.z),
                                 data.tutorial_rules))
                tutorial_changed();
            else if (naval.value("Distance", 0.f) - naval_saved_distance >= 10) {
                naval_saved_distance = naval["Distance"];
                checkpoint();
            }
        }
    }
    if (progress["Step"] == "Movement" && !sea) {
        auto at = motion.now();
        if (!tutorial_origin)
            tutorial_origin = Point{at.x, at.z};
        auto origin = *tutorial_origin;
        if (tutorial::moved(progress, std::hypot(at.x - origin.x, at.z - origin.z), data.tutorial_rules))
            tutorial_changed();
    }
}
void Player::tutorial_equipment_changed() {
    auto &progress = character()["Tutorial"];
    if (progress.is_null() || progress["Step"] != "Equipment")
        return;
    auto before = progress["Step"];
    reconcile_tutorial();
    if (progress["Step"] != before)
        tutorial_changed();
}
void Player::tutorial_monster_killed(int id, const std::string &name) {
    auto &progress = character()["Tutorial"];
    if (id != 0 && !progress.is_null() && tutorial::killed(progress, scene, name, data.tutorial_rules))
        tutorial_changed();
}
void Player::tutorial_npc_talked(int npc) {
    auto &progress = character()["Tutorial"];
    if (progress.is_null())
        return;
    auto &naval = progress["Naval"];
    if (npc == data.tutorial_rules["ShipwrightId"] && !naval.is_null() &&
        !naval.value("ShipwrightVisited", false)) {
        naval["ShipwrightVisited"] = true;
        tutorial_changed();
    }
    if (tutorial::talked(progress, npc, data.tutorial_rules))
        tutorial_changed();
}
void Player::tutorial_quest_changed() {
    if (!character()["Prologue"].is_null()) {
        prologue_state();
        return;
    }
    auto &progress = character()["Tutorial"];
    if (progress.is_null())
        return;
    auto before = progress["Step"];
    reconcile_tutorial();
    if (progress["Step"] != before)
        tutorial_changed();
}
} // namespace vco::game
