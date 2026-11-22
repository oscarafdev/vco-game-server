#include "vco/game/player.hpp"
#include <cmath>
#include <sstream>
namespace vco::game {
void Player::inventory() {
    auto &c = character();
    for (auto it = c["Bags"].begin(); it != c["Bags"].end(); ++it) {
        int view = std::stoi(it.key());
        send(protocol::Writer(0x1c).u8(view).u8(0).u16(view == 4 ? 8 : view == 8 ? 6 : 18).data);
        for (auto item = it.value().begin(); item != it.value().end(); ++item) {
            int index = std::stoi(item.key());
            send(data.packets.view_item(view, index, data.item_properties(item.value(), index)));
        }
    }
    send(protocol::Writer(0x1c).u8(3).u8(0).u16(18).data);
    for (auto it = c["Items"].begin(); it != c["Items"].end(); ++it) {
        int index = std::stoi(it.key());
        send(data.packets.view_item(3, index, data.item_properties(it.value(), index)));
    }
}
} // namespace vco::game
