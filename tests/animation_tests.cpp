#include "game_fixture.hpp"
#include "vco/game/data.hpp"
void animation_tests() {
    using namespace vco;
    game::Data data(game_fixture_settings());
    if (data.action("307", -1) < 0 || data.action("307", -1) == data.action("103", -1))
        throw std::runtime_error("Attack must resolve native strike rather than combat stance");
    for (auto &[name, expected] : std::vector<std::pair<std::string, int>>{
             {"IDName00000342", 4}, {"IDName00000394", 2}, {"IDName00000438", 1}, {"IDName00003542", 5}}) {
        Json character = {{"Bags", {{"4", {{"1", {{"Name", name}, {"Amount", 1}}}}}}}};
        if (data.appearance(character).at("ActionSet") != expected)
            throw std::runtime_error("Incorrect original weapon animation set for " + name);
    }
    if (data.appearance(Json::object()).at("ActionSet") != 0)
        throw std::runtime_error("Unarmed character must restore original unarmed animations");
    std::cout << "PASS original strike sequence and sword/falchion/axe/gun/unarmed native animation sets\n";
}
