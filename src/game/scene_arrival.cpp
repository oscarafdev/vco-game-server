#include "vco/game/scene_arrival.hpp"
#include "vco/game/navigation.hpp"
namespace vco::game {
SceneArrival resolve_scene_arrival(Data &data, int id, std::optional<Vec3> position, bool force_land) {
    const auto &info = data.scene(id);
    bool sea = (id == data.prologue["DeckScene"] || id == data.prologue["BattleScene"] ||
                id == data.prologue["HighSeasScene"])
                   ? id != data.prologue["DeckScene"]
                   : info.sea;
    sea = sea && !force_land;
    Vec3 at{data.config["World"]["StartX"], data.config["World"]["StartY"], data.config["World"]["StartZ"]};
    if (id != data.config["World"]["StartScene"])
        at = data.navigation(id) ? data.navigation(id)->spawn().value_or(Vec3{}) : Vec3{};
    if (position)
        at = *position;
    if (sea)
        at.y = 0;
    else if (auto navigation = data.navigation(id))
        at.y = navigation->height({at.x, at.z}).value_or(at.y);
    return {sea, at};
}
} // namespace vco::game
