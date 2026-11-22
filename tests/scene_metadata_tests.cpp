#include "game_fixture.hpp"
#include "property_packet_fixture.hpp"
#include "vco/game/player.hpp"
namespace {
void check(bool condition, const char *reason) {
    if (!condition)
        throw std::runtime_error(reason);
}
} // namespace
void scene_metadata_tests() {
    using namespace vco;
    auto path = std::getenv("VCO_RESOURCE_PATH");
    game::Data data(game_fixture_settings());
    if (path) {
        check(data.scene(1024001).name == "IDName00003353" && data.scene(1024002).name == "IDName00005872",
              "City and port captions use distinct original beta keys");
    }
    check(data.scene(std::numeric_limits<int>::max()).name.empty(),
          "Unknown map cannot reuse another scene caption");
    game::Player p(data, "scene-metadata");
    auto definitions = read_json("data/game/properties.json");
    auto state = [&](int scene) {
        p.scene = scene;
        p.output.clear();
        p.scene_state();
        check(p.output.size() == 1, "Scene state emits one packet");
        protocol::Reader reader(p.output.front());
        check(reader.u16() == 12, "Expected original SceneState opcode");
        return property_values(reader, definitions);
    };
    auto city = state(1024001), port = state(1024002), unknown = state(std::numeric_limits<int>::max());
    check(city.at("Name") == data.scene(1024001).name && city.at("CityName") == "IDName00000306",
          "Native map caption and city identity are independent");
    check(port.at("Name") == data.scene(1024002).name,
          "Entering port replaces city caption over native wire");
    check(unknown.at("Name") == "", "Unknown map explicitly clears previous native caption");
    std::cout << "PASS native scene captions, separate city identity, port replacement and explicit "
                 "unknown-map caption clearing\n";
}
