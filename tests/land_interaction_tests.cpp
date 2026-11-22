#include "game_fixture.hpp"
#include "vco/game/player.hpp"
#include "vco/game/world.hpp"
#include <cmath>
namespace {
void check(bool value, const char *reason) {
    if (!value)
        throw std::runtime_error(reason);
}
} // namespace
void land_interaction_tests() {
    using namespace vco;
    using namespace vco::game;
    if (!std::getenv("VCO_RESOURCE_PATH")) {
        std::cout << "SKIP original land approach checks: client resources not mounted\n";
        return;
    }
    Data data(game_fixture_settings());
    data.rules["Combat"]["HitFloorPercent"] = 100;
    data.rules["Combat"]["DamageSpreadPercent"] = 0;
    auto record = data.character_defaults;
    record["Name"] = "RangeFixture";
    record["Scene"] = 1024002;
    record["Position"] = {18, .1f, 6};
    record["Prologue"] = {{"Step", "Completed"}};
    record["Bank"] = 500;
    Player p(data, "land-range");
    p.document = {{"Characters", Json::array({record})}};
    p.begin();
    const auto &definition = *data.world->definition(200);
    auto &state = data.world->monster(definition);
    state.hp = 100;
    // Use the original beach floor for both endpoints; no synthetic terrain is introduced.
    p.motion = {18, -15, 18, -15, 4};
    p.height = data.navigation(1024002)->height({18, -15}).value_or(p.height);
    int hp = p.properties["HP"];
    p.start_attack(200);
    check(state.hp == 100 && state.target.empty(),
          "Distant click cannot damage or provoke a monster before approaching");
    p.take_monster_hit(definition, state);
    check(p.properties["HP"] == hp, "A monster cannot hit beyond its original reach");
    auto target = p.route.empty() ? Point{p.motion.destination_x, p.motion.destination_z} : p.route.back();
    check(std::hypot(target.x - state.x, target.z - state.z) <=
              data.rules["Combat"]["MeleeReach"].get<float>(),
          "Far click requests an original surface route ending in melee reach");
    p.move_to({{18, -15}});
    p.stop();
    check(p.combat_target == 0, "Manual movement cancels selected attack");
    p.motion = {state.x, state.z, state.x, state.z, 4};
    p.tick_interaction();
    check(state.hp == 100, "Cancelled combat cannot restart merely because the target is in range");
    p.start_attack(200);
    int first = state.hp;
    check(first < 100, "Nearby target receives the first attack");
    p.start_attack(200);
    check(state.hp == first, "Repeated clicks do not bypass attack cooldown");
    p.next_attack = Clock::now() - std::chrono::seconds(1);
    p.tick_interaction();
    check(state.hp < first, "Selected target continues attacking on tick");
    p.properties["HP"] = 0;
    p.tick_interaction();
    check(p.combat_target == 0, "Defeated player stops attacking");
    p.properties["HP"] = p.properties["MaxHP"];
    auto npc = std::find_if(data.npcs.begin(), data.npcs.end(), [](const Json &n) { return n["Id"] == 120; });
    check(npc != data.npcs.end(), "Original Docker exists");
    p.motion = {npc->at("X").get<float>() + 40, npc->at("Z"), npc->at("X").get<float>() + 40, npc->at("Z"),
                4};
    p.interact(120);
    check(p.talking == 0, "Distant NPC click does not open dialogue");
    auto money = p.character()["Money"], bank = p.character()["Bank"];
    p.talking = 120;
    p.choose_option(120, 6);
    check(p.talking == 0 && p.character()["Money"] == money && p.character()["Bank"] == bank,
          "Stale remote NPC option cannot withdraw funds");
    float x = npc->at("X"), z = npc->at("Z");
    p.motion = {x, z, x, z, 4};
    p.talk(120);
    check(p.talking == 120, "Nearby NPC opens dialogue");
    p.output.clear();
    p.choose_option(120, 3);
    auto close = protocol::script("CloseMenu");
    check(p.talking == 0 && std::count(p.output.begin(), p.output.end(), close) == 1,
          "Goodbye closes native menu exactly once");
    check(std::none_of(p.output.begin(), p.output.end(),
                       [](const Bytes &packet) { return protocol::Reader(packet).u16() == 0x16; }),
          "Goodbye never reopens NPC dialogue");
    p.close_menu();
    check(std::count(p.output.begin(), p.output.end(), close) == 1,
          "An already closed interaction does not send duplicate CloseMenu scripts");
    p.talk(120);
    p.output.clear();
    p.move_to({{x, z}});
    check(p.talking == 0 && std::count(p.output.begin(), p.output.end(), close) == 1,
          "Movement revokes NPC services and closes the native menu once");
    p.stop();
    p.talk(120);
    p.output.clear();
    p.travel(1024002, {x, p.height, z});
    auto closed = std::find(p.output.begin(), p.output.end(), close),
         left = std::find(p.output.begin(), p.output.end(), protocol::Writer(4).data);
    check(p.talking == 0 && closed != p.output.end() && left != p.output.end() && closed < left &&
              std::count(p.output.begin(), p.output.end(), close) == 1,
          "Travel closes old dialogue once before native scene leave");
    std::cout << "PASS original land interaction reach, approach, automatic swings, cooldown, cancellation, "
                 "NPC service range and idempotent dialogue closure\n";
}
