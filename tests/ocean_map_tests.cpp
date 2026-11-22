#include "game_fixture.hpp"
#include "persistence_fixture.hpp"
#include "vco/game/player.hpp"
#include <limits>
namespace {
void check(bool ok, const char *reason) {
    if (!ok)
        throw std::runtime_error(reason);
}
} // namespace
void ocean_map_tests() {
    using namespace vco;
    using namespace vco::game;
    using namespace vco::protocol;
    auto path = std::getenv("VCO_RESOURCE_PATH");
    if (!path) {
        std::cout << "SKIP native ocean frame checks: original client resources not mounted\n";
        return;
    }
    auto config = game_fixture_settings();
    config["ResourcePath"] = path;
    Data data(config);
    auto record = data.character_defaults;
    record["Name"] = "CppOceanMap";
    record["Scene"] = 1000001;
    record["Position"] = {-61.3f, 0, -202.1f};
    record["Money"] = 777;
    record["Sailors"] = 30;
    record["ShipHull"] = 400;
    record["ShipSail"] = 300;
    record["Prologue"] = {{"Step", "Completed"}};
    record["Ammunition"] = {{"IDName00000333", 100}};
    Player p(data, "ocean-fixture");
    p.document = {{"Characters", Json::array({record})}};
    p.begin();
    auto rows = [&]() -> Bytes {
        auto empty = data.packets.table_rows("VisitedOcean", Json::array());
        for (auto it = p.output.rbegin(); it != p.output.rend(); ++it)
            if (it->size() > 3 && (*it)[0] == empty[0] && (*it)[1] == empty[1] && (*it)[2] == empty[2])
                return *it;
        throw std::runtime_error("Missing native ocean exploration rows");
    };
    auto first = rows();
    check(first.size() == 5 + 128 * 8 && Reader(first).seek(3).u16() == 128 &&
              std::all_of(first.begin() + 5, first.end(), [](auto c) { return c == 0; }),
          "Initial map has exactly 128 native rows with no revealed cells");
    check(p.character()["VisitedOcean"].is_null(),
          "Projecting empty exploration must not invent saved visits");
    const auto &second = data.scene(1000003);
    check(second.frame && second.frame->index == 1 && second.frame->width > 2361 &&
              second.frame->width < 2362 && second.frame->x > -2705 && second.frame->x < -2704,
          "Second ocean reads original beta frame rather than BBO");
    p.output.clear();
    p.command({"SetVisitedSea"});
    check(p.character()["VisitedOcean"].size() == 256 && p.character()["VisitedOcean"][43] == 256u,
          "Native observed -61.3,-202.1 reveals exactly column40 row21");
    check(std::count_if(p.character()["VisitedOcean"].begin(), p.character()["VisitedOcean"].end(),
                        [](const Json &word) { return word != 0; }) == 1,
          "Only current authoritative cell is visited");
    check(p.character()["Money"] == 777 && p.character()["Ammunition"]["IDName00000333"] == 100 &&
              p.character()["ShipsSunk"] == 0 && p.character()["Scene"] == 1000001 &&
              std::abs(p.character()["Position"][0].get<float>() + 61.3f) < .001f,
          "Exploration checkpoints position without any reward or ammo consumption");
    auto sent = p.output.size();
    p.dirty = false;
    p.command({"SetVisitedSea"});
    check(p.output.size() == sent && !p.dirty, "Repeated saved cell performs no update or write");
    auto mask = p.character()["VisitedOcean"];
    p.command({"SetVisitedSea", "0", "0", "4294967295"});
    check(p.character()["VisitedOcean"] == mask, "Client supplied cells and masks are rejected");
    auto f = *data.scene(1000001).frame;
    float x = f.x + f.width * .5f / 64, z = f.z + f.height * 32.5f / 64;
    p.motion = {x, z, x, z, 4};
    p.command({"SetVisitedSea"});
    check(p.character()["VisitedOcean"][65] == 0x80000000u && p.character()["VisitedOcean"][43] == 256u,
          "Unsigned high bit retains other explored rows");
    auto saved = restart_database(p.document);
    Player reload(data, "ocean-reload");
    reload.document = saved;
    reload.begin();
    check(reload.character()["VisitedOcean"][65] == 0x80000000u,
          "Unsigned mask survives SQLite close and reconnect");
    reload.output.clear();
    reload.dirty = false;
    reload.command({"SetVisitedSea"});
    check(reload.output.empty() && !reload.dirty,
          "Revisiting the restored native cell after reconnect performs no update or write");
    auto expected = data.packets.table_rows("VisitedOcean", [&] {
        Json table = Json::array();
        for (int r = 0; r < 128; ++r)
            table.push_back(Json::array({saved["Characters"][0]["VisitedOcean"][r * 2],
                                         saved["Characters"][0]["VisitedOcean"][r * 2 + 1]}));
        return table;
    }());
    p.output.clear();
    p.enter_scene(1024002);
    mask = p.character()["VisitedOcean"];
    p.command({"SetVisitedSea"});
    check(p.character()["VisitedOcean"] == mask, "Land requests do not reveal ocean");
    p.enter_scene(1000001);
    check(rows() == expected,
          "Scene change reconstructs complete retained exploration after native tables reset");
    auto invalid = std::numeric_limits<float>::quiet_NaN();
    p.motion = {invalid, 0, invalid, 0, 4};
    p.command({"SetVisitedSea"});
    check(p.character()["VisitedOcean"] == mask, "Nonfinite position cannot reveal exploration");
    auto maximum = std::numeric_limits<float>::max();
    p.motion = {maximum, 0, maximum, 0, 4};
    p.command({"SetVisitedSea"});
    check(p.character()["VisitedOcean"] == mask,
          "Finite coordinates outside the native frame cannot reveal exploration");
    p.enter_scene(1024003, Vec3{130, 0, 420});
    p.command({"SetVisitedSea"});
    check(p.character()["VisitedOcean"] == mask,
          "Original coastal sea coordinates cannot be treated as ocean exploration");
    std::cout << "PASS ocean map source regression: native frames, authoritative visited cells, unsigned "
                 "bits, SQL reconnect and scene reconstruction\n";
}
