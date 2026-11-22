#include "game_fixture.hpp"
#include "persistence_fixture.hpp"
#include "vco/game/items.hpp"
#include "vco/game/player.hpp"
#include "vco/game/resource_events.hpp"
#include "vco/game/world.hpp"
#include <cmath>
namespace {
void check(bool condition, const char *reason) {
    if (!condition)
        throw std::runtime_error(reason);
}
} // namespace
void resource_object_tests() {
    using namespace vco;
    using namespace vco::game;
    auto path = std::getenv("VCO_RESOURCE_PATH");
    if (!path) {
        std::cout << "SKIP original resource approach checks: client PATH not mounted\n";
        return;
    }
    Data data(game_fixture_settings());
    auto &node = data.resources["Nodes"][0];
    check(node["Id"] == "athens-sage" && node["ObjectId"] == 0x6e000000 && node["Model"].get<int>() > 0,
          "Original resource has a distinct native object id and model");
    node["RespawnSeconds"] = 1;
    std::vector<std::shared_ptr<Player>> observers;
    auto make = [&](const std::string &name, int object) {
        auto p = std::make_shared<Player>(data, name);
        auto record = data.character_defaults;
        record["Name"] = name;
        record["Scene"] = 1024002;
        record["Position"] = {17, .19f, -15};
        record["RulesVersion"] = 1;
        record["Items"] = Json::object();
        record["Bags"] = Json::object();
        record["LearnedSkills"] = {{"SKILL_PLANTING", 3}};
        p->document = {{"Characters", Json::array({record})}};
        p->object = object;
        p->begin();
        data.world->join(p);
        observers.push_back(p);
        return p;
    };
    auto count = [&](const Player &p, int opcode) {
        return std::count_if(p.output.begin(), p.output.end(), [&](const Bytes &packet) {
            return packet.size() >= 6 && protocol::Reader(packet).u16() == opcode &&
                   protocol::Reader(packet).seek(2).u32() == node["ObjectId"].get<std::uint32_t>();
        });
    };
    auto project = [&](Clock::time_point time) {
        project_resource_events(
            data,
            [&](const Json &changed, bool visible) {
                for (auto &p : observers)
                    p->resource_visible(changed, visible);
            },
            time);
    };
    auto p = make("ResourceClickFixture", 1001);
    check(count(*p, 7) == 1, "Native scene creates original resource exactly once");
    auto create = std::find_if(p->output.begin(), p->output.end(), [&](const Bytes &packet) {
        return packet.size() >= 15 && protocol::Reader(packet).u16() == 7 &&
               protocol::Reader(packet).seek(2).u32() == node["ObjectId"].get<std::uint32_t>();
    });
    check(create != p->output.end() && create->at(10) == 8 &&
              protocol::Reader(*create).seek(11).u32() == node["Model"].get<std::uint32_t>(),
          "Beta receives original Goods kind and actual configured model");
    Items items(data, p->character());
    check(items.give(p->product(node["Tool"], 1), 3), "Original harvesting tool fits");
    auto click = [&](int object) { p->handle(protocol::Writer(8).zeros(20).u32(object).zeros(5).data); };
    auto finish = [&] {
        check(bool(p->work), "Original harvest timer started");
        p->work->finish = Clock::now() - std::chrono::seconds(1);
        p->tick_work();
        project(Clock::now());
    };
    float x = node["X"], z = node["Z"], reach = node["Reach"];
    p->motion = {x + 15, z, x + 15, z, 4};
    click(node["ObjectId"]);
    auto destination =
        p->route.empty() ? Point{p->motion.destination_x, p->motion.destination_z} : p->route.back();
    check(items.owned(node["Item"]) == 0 && std::hypot(destination.x - x, destination.z - z) <= reach,
          "Remote native click approaches original reach without remotely granting materials");
    p->move_to({{x + 15, z}});
    p->tick_interaction();
    p->tick_work();
    check(!p->pending_resource && !p->work && items.owned(node["Item"]) == 0,
          "Walking cancels a pending native resource approach");
    click(node["ObjectId"]);
    for (int step = 0; step < 256 && p->pending_resource; ++step) {
        p->motion.started -= std::chrono::seconds(30);
        p->tick_movement();
        p->tick_interaction();
    }
    check(bool(p->work), "One native click starts harvesting upon arrival through the original PATH");
    auto deadline = p->work->finish;
    click(node["ObjectId"]);
    check(p->work && p->work->finish == deadline,
          "Repeated native clicks never restart or shorten active harvest");
    auto peer = make("ResourceObserver", 1002);
    check(count(*peer, 7) == 1, "A second observer receives original resource");
    finish();
    p->tick_work();
    check(items.owned(node["Item"]) == node["Amount"], "Arrival harvest grants original amount exactly once");
    int charges = node["Charges"], amount = node["Amount"];
    for (int charge = 1; charge < charges; ++charge) {
        click(node["ObjectId"]);
        finish();
    }
    check(count(*p, 8) == 1 && count(*peer, 8) == 1,
          "Depletion removes resource for both original observers exactly once");
    click(node["ObjectId"]);
    p->tick_work();
    check(!p->work && items.owned(node["Item"]) == amount * charges,
          "Stale native click cannot harvest an empty node");
    check(std::find(p->output.begin(), p->output.end(),
                    protocol::system_message(
                        data.text("resource.empty", "This resource is depleted. Wait for it to regrow."))) !=
              p->output.end(),
          "Empty resource click displays original source depletion notice");
    auto late = make("ResourceLateJoiner", 1003);
    check(count(*late, 7) == 0, "Joining while resource is depleted cannot recreate it");
    project(Clock::now() + std::chrono::seconds(2));
    project(Clock::now() + std::chrono::seconds(2));
    check(count(*p, 7) == 2 && count(*peer, 7) == 2 && count(*late, 7) == 1,
          "Refreshing twice restores one resource per observer without duplicate respawns");
    p->checkpoint();
    auto saved = restart_database(p->document).at("Characters")[0];
    Items restored(data, saved);
    check(restored.owned(node["Item"]) == amount * charges,
          "Materials obtained by native click survive real SQLite restart");
    p->travel(1024001, {42, 23.16f, -76});
    click(node["ObjectId"]);
    click(std::numeric_limits<int>::max());
    check(!p->pending_resource && !p->work, "Forged resource clicks cannot cross scene boundaries");
    std::cout
        << "PASS original resource objects: native Goods packets, PATH approach, cancellation, repeated "
           "clicks, shared depletion, joining empty, one respawn, notice and SQLite persistence\n";
}
