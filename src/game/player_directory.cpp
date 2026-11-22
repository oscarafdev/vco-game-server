#include "vco/game/player.hpp"
#include "vco/game/world.hpp"
namespace vco::game {
std::vector<std::shared_ptr<Player>> World::players() const {
    std::vector<std::shared_ptr<Player>> result;
    for (auto &[sid, weak] : players_) {
        (void)sid;
        if (auto p = weak.lock(); p && !p->leaving && p->fault.empty())
            result.push_back(p);
    }
    return result;
}
std::vector<std::shared_ptr<Player>> World::players(int scene) const {
    std::vector<std::shared_ptr<Player>> result;
    for (auto &sid : scene_members_.members(scene))
        if (auto p = player(sid); p && p->scene == scene && !p->leaving && p->fault.empty())
            result.push_back(p);
    return result;
}
std::shared_ptr<Player> World::by_object(int object) const {
    for (auto &[sid, weak] : players_) {
        (void)sid;
        if (auto p = weak.lock(); p && p->object == object && !p->leaving && p->fault.empty())
            return p;
    }
    return {};
}
std::shared_ptr<Player> World::by_name(const std::string &name) const {
    for (auto &[sid, weak] : players_) {
        (void)sid;
        if (auto p = weak.lock();
            p && !p->leaving && p->fault.empty() && protocol::equal_text(name, p->character()["Name"]))
            return p;
    }
    return {};
}
} // namespace vco::game
