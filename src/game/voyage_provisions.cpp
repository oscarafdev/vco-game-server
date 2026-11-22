#include "vco/game/player.hpp"
namespace vco::game {
int Player::missing_voyage_provisions() {
    auto ready = voyage_readiness();
    return std::clamp(ready.required - ready.provisions, 0, 99);
}
std::string Player::voyage_provisions_offer() {
    int amount = missing_voyage_provisions();
    return data.text("voyage.buyProvisions", "Load {0} provisions ({1} silver)",
                     {std::to_string(amount), std::to_string(amount * shop_price("IDName00004590"))});
}
void Player::buy_voyage_provisions(int target) {
    if (target != data.tutorial_rules["DockerId"] || target != talking || !service_range())
        return;
    int amount = missing_voyage_provisions();
    if (amount == 0)
        return;
    for (auto &npc : data.npcs)
        if (npc["Id"] == target && !npc["Shop"].is_null()) {
            open_shop(npc["Shop"]);
            int view = 0, index = 0;
            for (auto shelf = shop.begin(); shelf != shop.end() && !index; ++shelf)
                for (auto item = shelf.value().begin(); item != shelf.value().end(); ++item)
                    if (item.value()["Name"] == "IDName00004590") {
                        view = std::stoi(shelf.key());
                        index = std::stoi(item.key());
                        break;
                    }
            if (index)
                buy(view, index, amount);
            for (auto shelf = shop.begin(); shelf != shop.end(); ++shelf)
                send(protocol::Writer(0x1d).u8(std::stoi(shelf.key())).data);
            shop.clear();
            refresh_supplies();
            tick_tutorial();
            talk(target);
            return;
        }
}
} // namespace vco::game
