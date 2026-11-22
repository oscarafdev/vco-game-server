#include "game_fixture.hpp"
#include "vco/game/player.hpp"
#include "vco/game/player_transfer.hpp"
#include <cmath>
#include <limits>
namespace {
void check(bool value, const char *reason) {
    if (!value)
        throw std::runtime_error(reason);
}
} // namespace
void player_transfer_tests() {
    using namespace vco;
    using namespace vco::game;
    Data data(game_fixture_settings());
    auto record = data.character_defaults;
    record["Name"] = "TransferStateFixture";
    record["Money"] = 654;
    record["Scene"] = 1024002;
    record["Position"] = {45.4f, 5.09f, -16.2f};
    record["Prologue"] = {{"Step", "Completed"}};
    Player source(data, "stable-wire-session");
    source.document = {{"Characters", Json::array({record})}};
    source.begin();
    source.properties["HP"] = 22;
    source.properties["SP"] = 31;
    source.start_state("IsUSSword3", 30);
    auto now = Clock::now();
    source.next_attack = now + std::chrono::milliseconds(700);
    source.skill_ready["US_SWORD3"] = now + std::chrono::seconds(2);
    source.cooling[1] = now + std::chrono::seconds(4);
    source.heal_pool = 23;
    source.sp_pool = 17;
    source.regeneration_tick = 3;
    source.supply_clock = 37;
    source.voyage_clock = 4;
    source.walking = true;
    source.sitting = true;
    source.trade.enabled = false;
    source.recipe_view = true;
    source.recipe_shown = true;
    source.pick_to_hand(1, 1);
    auto image = Json::from_cbor(Json::to_cbor(capture_player_transfer(source)));
    auto document = source.document;
    document["Characters"][0]["Scene"] = 1032002;
    document["Characters"][0]["Position"] = {86.85f, 4.15f, 95.28f};
    Player destination(data, "stable-wire-session");
    destination.document = document;
    destination.begin(image);
    check(destination.properties["HP"] == 22 && destination.properties["SP"] == 31 &&
              destination.character()["Money"] == 654,
          "Live scene transfer cannot heal health/spirit or change durable silver");
    check(destination.state_active("IsUSSword3") && destination.heal_pool == 23 &&
              destination.sp_pool == 17 && destination.regeneration_tick == 3 &&
              destination.supply_clock == 37 && destination.voyage_clock == 4,
          "Active effects, healing pools and original regeneration/supply/voyage phases survive actor "
          "reconstruction");
    auto same_deadline = [](auto a, auto b) {
        return std::abs(std::chrono::duration<double>(a - b).count()) < .01;
    };
    check(same_deadline(destination.next_attack, source.next_attack) &&
              same_deadline(destination.skill_ready.at("US_SWORD3"), source.skill_ready.at("US_SWORD3")) &&
              same_deadline(destination.cooling.at(1), source.cooling.at(1)) &&
              destination.logout_at == Clock::time_point::max(),
          "UTC transfer deadlines preserve attack, stunt and consumable cooldowns with no-clock sentinel");
    check(destination.walking && destination.sitting && !destination.trade.enabled &&
              destination.recipe_view && destination.recipe_shown &&
              destination.cursor.item == source.cursor.item && destination.cursor.slot == source.cursor.slot,
          "Walking/rest mode, exchange consent, recipe panel and original cursor reference stay intact");
    check(destination.character()["Bags"] == source.character()["Bags"] &&
              destination.character()["Items"] == source.character()["Items"],
          "Transfer never recreates or duplicates owned physical equipment and consumables");
    for (auto &packet : destination.output) {
        protocol::Reader reader(packet);
        int op = reader.u16();
        check(op != 9 && op != 0x0b && op != 0x22,
              "Live destination cannot redefine global client properties/private sheet/tables");
        if (op == 0x1c) {
            int view = reader.u8();
            check(view != 1 && view != 2 && view != 3 && view != 4 && view != 8 && view != 9 && view != 10 &&
                      view != 11,
                  "Existing inventory and naval view bindings are reused instead of recreated");
        }
    }
    if (std::getenv("VCO_RESOURCE_PATH"))
        check(destination.scene == 1032002 && std::abs(destination.height - 11.927696f) < .001f,
              "Transferred destination still applies original native walk-surface height");
    source.logout_at = Clock::now() + std::chrono::seconds(50);
    auto finite = capture_player_transfer(source);
    Player countdown(data, "countdown");
    countdown.document = source.document;
    countdown.begin(finite);
    check(same_deadline(countdown.logout_at, source.logout_at),
          "Changing zone does not reset or skip an active logout countdown");
    auto stable = destination.properties;
    auto reject = [&](Json bad) {
        bool failed = false;
        try {
            restore_player_transfer(destination, bad);
        } catch (const std::exception &) {
            failed = true;
        }
        check(failed && destination.properties == stable,
              "Malformed transfer image is rejected before partially changing live properties");
    };
    auto bad = image;
    bad["Version"] = 2;
    reject(bad);
    bad = image;
    bad["Version"] = 1.0;
    reject(bad);
    bad = image;
    bad["Properties"]["Money"] = 999;
    reject(bad);
    bad = image;
    bad["Properties"]["HP"] = -1;
    reject(bad);
    bad = image;
    bad["NextAttack"] = std::numeric_limits<std::int64_t>::max();
    reject(bad);
    bad = image;
    bad["Skills"].push_back(bad["Skills"][0]);
    reject(bad);
    bad = image;
    bad["ShipView"]["Opened"] = false;
    reject(bad);
    bad = image;
    bad["Healing"] = -1;
    reject(bad);
    // A remote owner can defer travel until it has checkpointed and fenced the source actor.
    int requested = 0;
    Vec3 requested_at{};
    source.transfer_scene = [&](int scene, Vec3 at) {
        requested = scene;
        requested_at = at;
        return true;
    };
    auto before = source.document;
    source.output.clear();
    source.travel(1032002, {86.85f, 4.15f, 95.28f});
    check(requested == 1032002 && requested_at.x == 86.85f && source.scene == 1024002 &&
              source.document == before && source.output.empty(),
          "Deferred remote travel does not simulate or publish the destination before ownership changes");
    source.talking = 120;
    source.combat_target = 200;
    source.pending_resource = 123;
    source.pending_talk = 120;
    source.sea_target = 901;
    source.sea_stance = 3;
    source.attacked_at = Clock::now();
    source.sea_ready[0] = Clock::now() + std::chrono::seconds(10);
    source.prepare_scene_departure();
    auto close = std::find(source.output.begin(), source.output.end(), protocol::script("CloseMenu"));
    auto leave = std::find(source.output.begin(), source.output.end(), protocol::Writer(4).data);
    check(close != source.output.end() && leave != source.output.end() && close < leave &&
              source.combat_target == 0 && source.pending_resource == 0 && source.pending_talk == 0 &&
              source.sea_target == 0 && source.sea_stance == 0 && source.attacked_at == Clock::time_point{} &&
              source.sea_ready[0] == Clock::time_point{},
          "Remote departure shares original NPC-close/scene-leave order and original combat/naval "
          "cancellation rules");
    check(source.heal_pool == 23 && source.properties["HP"] == 22 && source.cooling.contains(1),
          "Preparing a scene departure does not reset consumable healing, health or existing cooldowns");
    std::cout << "PASS live player transfer: no healing/duplication, original timed effects and cooldowns, "
                 "rest/walk/consent/cursor, native view bindings, logout countdown and atomic "
                 "malformed-image refusal\n";
}
