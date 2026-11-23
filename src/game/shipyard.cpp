#include "vco/game/player.hpp"
namespace vco::game {
void Player::open_yard() {
    if (!shipyard_service())
        return;
    for (auto it = shop.begin(); it != shop.end(); ++it)
        send(protocol::Writer(0x1d).u8(std::stoi(it.key())).data);
    shop = Json::object();
    for (auto [collection, view] :
         std::array<std::pair<const char *, int>, 2>{{{"Cannons", 18}, {"Ammunition", 20}}}) {
        auto key = std::to_string(view);
        shop[key] = Json::object();
        send(protocol::Writer(0x1c).u8(view).u8(0).u16(18).data);
        int index = 0;
        for (auto &definition : data.sea_data[collection]) {
            if (!definition.value("Sold", false) || index >= 18)
                continue;
            ++index;
            int lot = view == 20 ? std::max(1, definition.value("Lot", 10)) : 1;
            int price = definition.value("Price", 0) * lot;
            shop[key][std::to_string(index)] = {{"Name", definition["Name"]},
                                                {"Photo", definition["Photo"]},
                                                {"Cost", price},
                                                {"Lot", lot},
                                                {"YardView", view},
                                                {"Yard", true}};
            auto item = data.naval_item(definition, index, lot, view == 18, price);
            send(data.packets.view_item(view, index, item));
        }
    }
}
} // namespace vco::game
