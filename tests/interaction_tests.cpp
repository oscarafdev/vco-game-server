#include "vco/game/player.hpp"
#include "vco/game/world.hpp"
namespace {
void check(bool ok, const char *reason) {
    if (!ok)
        throw std::runtime_error(reason);
}
} // namespace
void interaction_tests() {
    using namespace vco;
    using namespace vco::game;
    auto config = read_json("config/server.json");
    if (auto path = std::getenv("VCO_RESOURCE_PATH"))
        config["ResourcePath"] = path;
    Data data(config);
    data.rules["Combat"]["DamageSpreadPercent"] = 0;
    auto make = [&](const std::string &name, int object) {
        auto p = std::make_shared<Player>(data, name);
        auto record = data.character_defaults;
        record["Name"] = name;
        record["Scene"] = 1024002;
        record["Position"] = {18, .1f, 6};
        p->document = {{"Characters", Json::array({record})}};
        p->object = object;
        p->begin();
        p->output.clear();
        data.world->join(p);
        return p;
    };
    auto first = make("CppVisibilityA", 1001);
    auto second = make("CppVisibilityB", 1002);
    auto introduced = [](const Player &p, int id) {
        for (auto &packet : p.output)
            if (protocol::Reader(packet).u16() == 7 &&
                protocol::Reader(packet).seek(2).u32() == std::uint32_t(id))
                return true;
        return false;
    };
    check(introduced(*first, 1002) && introduced(*second, 1001),
          "Scene arrival introduces both actors with distinct public object IDs");
    first->output.clear();
    second->output.clear();
    first->set("Money", 42);
    check(second->output.empty(), "Private money changes must not be broadcast to another player");
    first->set("HP", 80);
    check(!second->output.empty() && second->output.back() == data.packets.properties(1001, Json{{"HP", 80}}),
          "Visible state uses observer object ID instead of reserved self ID");
    second->output.clear();
    data.world->leave(first->session);
    check(second->output.size() == 1 && second->output[0] == protocol::Writer(8).u32(1001).u32(0).data,
          "Leaving removes the observed actor exactly once");
    first->inventory_command({"Select", "1", "2", "1"});
    first->skill_level("SKILL_SWORD", 30);
    first->character()["UniqueSkills"] = Json::array({{{"Key", "US_SWORD3"}, {"Level", 10}},
                                                      {{"Key", "US_SWORD1"}, {"Level", 2}},
                                                      {{"Key", "US_FOUNDRY3"}, {"Level", 1}}});
    first->refresh_stats();
    int attack = first->properties["AT"];
    first->properties["SP"] = 100;
    first->use_unique_skill(0);
    check(first->state_active("IsUSSword3") && first->properties["AT"] == attack * 120 / 100 &&
              first->properties["SP"] == 70,
          "Active sword state applies source level multiplier and charges SP once");
    first->use_unique_skill(0);
    check(first->properties["SP"] == 70,
          "Active stunt cooldown prevents repeated SP spending and reapplication");
    first->end_state("IsUSSword3");
    check(first->properties["AT"] == attack, "Ending active state restores unmodified equipment statistics");
    auto &crab = *data.world->definition(200);
    auto &monster = data.world->monster(crab);
    first->motion = {1000, 1000, 1000, 1000, 4};
    first->use_unique_skill(1);
    check(first->properties["SP"] == 70 && !first->skill_ready.contains("US_SWORD1"),
          "No target consumes neither SP nor cooldown");
    first->motion = {18, 6, 18, 6, 4};
    first->skill_level("SKILL_SWORD", 1);
    first->refresh_stats();
    first->use_unique_skill(1);
    check(monster.hp == 16 && monster.weakened_by("Hit") == 4 && first->properties["SP"] == 40,
          "Sword stunt strikes once and applies original level-scaled hit debuff");
    first->character()["Bags"]["4"]["1"]["WearLoss"] = 5;
    first->properties["SP"] = 250;
    first->use_unique_skill(2, 4, 2);
    check(first->properties["SP"] == 250, "Directed repair refuses another slot without charging SP");
    first->use_unique_skill(2, 4, 1);
    check(first->character()["Bags"]["4"]["1"]["WearLoss"] == 0,
          "Rapid repair restores the selected worn item without changing its identity");
    protocol::ViewSnapshot view(9, 8);
    Json slots = {{"0", {{"Name", "IDName00004658"}, {"Amount", 10}}}};
    check(view.replace(data.packets, slots).size() == 2, "Native view is opened once and populated");
    check(view.replace(data.packets, slots).empty(),
          "Unchanged native view emits no recreation or item packets");
    slots["0"]["Amount"] = 9;
    auto delta = view.replace(data.packets, slots);
    check(delta.size() == 1 && protocol::Reader(delta[0]).u16() == 0x21,
          "Existing slot uses an update packet");
    delta = view.replace(data.packets, Json::object());
    check(delta.size() == 1 && protocol::Reader(delta[0]).u16() == 0x20,
          "Removed slot uses native item removal without closing the view");
}
