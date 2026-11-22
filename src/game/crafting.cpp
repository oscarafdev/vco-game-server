#include "vco/game/items.hpp"
#include "vco/game/player.hpp"
namespace vco::game {
void Player::query_recipe(const std::string &name) {
    if (!recipe_view) {
        recipe_view = true;
        send(protocol::Writer(0x1c).u8(27).u8(0).u16(1).data);
    }
    if (recipe_shown) {
        recipe_shown = false;
        send(protocol::Writer(0x20).u8(27).u32(1).data);
    }
    if (name.empty())
        return;
    for (auto &recipe : data.recipes)
        if (recipe["Name"] == name) {
            recipe_shown = true;
            auto item = product(name, recipe["Amount"]);
            if (recipe.value("Photo", 0))
                item["Photo"] = recipe["Photo"];
            send(data.packets.view_item(27, 1, data.item_properties(item, 1)));
            recipe_needs(recipe);
            return;
        }
    send(protocol::system_message(data.text("craft.unknown", "Nobody here knows how to make that.")));
}
void Player::recipe_needs(const Json &recipe) {
    Items inventory(data, character());
    std::string message = "MIRes";
    for (auto &ingredient : recipe["Ingredients"]) {
        std::string name = ingredient["Name"];
        int amount = ingredient["Amount"];
        message += ' ';
        message += std::to_string(ingredient["Level"].get<int>());
        message += ' ';
        message += std::to_string(amount);
        message += ' ';
        message += name;
        message += ' ';
        message += std::to_string(std::max(0, amount - inventory.owned(name)));
    }
    send(protocol::script(message));
}
bool Player::craft_possible(const Json &recipe) {
    auto category = recipe["Category"].get<std::string>();
    if (!category.empty() && data.skill(character(), category) < recipe["SkillLevel"].get<int>()) {
        send(protocol::system_message(data.text("craft.skill", "Crafting requires {0} at level {1}.",
                                                {data.text("skill.name." + category, category),
                                                 std::to_string(recipe["SkillLevel"].get<int>())})));
        return false;
    }
    auto candidate = character();
    Items inventory(data, candidate);
    for (auto &ingredient : recipe["Ingredients"])
        if (!inventory.take_owned(ingredient["Name"], ingredient["Amount"])) {
            send(protocol::system_message(
                data.text("craft.materials", "You do not have all the materials for that.")));
            return false;
        }
    auto item = product(recipe["Name"], recipe["Amount"]);
    if (!can_receive(Json::array({item}), recipe["Ingredients"])) {
        send(protocol::system_message(
            data.text("item.noCapacity", "Your bag has no free space or carrying capacity.")));
        return false;
    }
    return true;
}
void Player::craft(const std::string &name) {
    if (sea || properties.value("HP", 0) <= 0 || trading() || stall.open)
        return;
    if (work) {
        send(protocol::system_message(data.text("craft.busy", "You are already making something.")));
        return;
    }
    for (auto &recipe : data.recipes)
        if (recipe["Name"] == name) {
            if (!craft_possible(recipe))
                return;
            pending_talk = pending_resource = 0;
            close_menu();
            stop();
            int milliseconds = std::max(1, recipe["Seconds"].get<int>()) * 1000;
            work = Work{"craft", name, scene, Clock::now() + std::chrono::milliseconds(milliseconds)};
            send(protocol::script("MakingItemTimer " + std::to_string(milliseconds)));
            return;
        }
    send(protocol::system_message(data.text("craft.unknown", "Nobody here knows how to make that.")));
}
void Player::cancel_work() {
    if (!work)
        return;
    bool crafting = work->kind == "craft";
    work.reset();
    if (crafting) {
        send(protocol::script("MakingItemTimer 0"));
        send(protocol::system_message(
            data.text("craft.cancelled", "Crafting cancelled; materials were not consumed.")));
    }
}
void Player::tick_work() {
    if (!work)
        return;
    if (sea || properties.value("HP", 0) <= 0 || work->scene != scene || trading() || stall.open) {
        cancel_work();
        return;
    }
    if (work->kind == "harvest") {
        for (auto &node : data.resources["Nodes"])
            if (node["Id"] == work->key) {
                auto at = motion.now();
                float dx = at.x - node["X"].get<float>(), dz = at.z - node["Z"].get<float>(),
                      reach = node["Reach"];
                if (dx * dx + dz * dz > reach * reach) {
                    cancel_work();
                    return;
                }
                break;
            }
    }
    if (Clock::now() < work->finish)
        return;
    auto finished = *work;
    work.reset();
    if (finished.kind == "craft") {
        send(protocol::script("MakingItemTimer 0"));
        for (auto &recipe : data.recipes)
            if (recipe["Name"] == finished.key) {
                if (!craft_possible(recipe)) {
                    send(protocol::script("MakingItemFailed " + finished.key));
                    return;
                }
                auto before = character();
                Items inventory(data, character());
                for (auto &ingredient : recipe["Ingredients"])
                    inventory.take_owned(ingredient["Name"], ingredient["Amount"]);
                auto item = product(finished.key, recipe["Amount"]);
                if (recipe.value("Photo", 0))
                    item["Photo"] = recipe["Photo"];
                receive_products(Json::array({item}));
                sync_inventory(before);
                send(protocol::script("MakingItemOK " + finished.key));
                auto &values = data.rules["Skills"]["WorkExperience"];
                int level = std::max(1, recipe["SkillLevel"].get<int>());
                std::int64_t experience = 0;
                if (!values.empty()) {
                    if (level <= int(values.size()))
                        experience = values[level - 1];
                    else {
                        int last = values.back(),
                            step = values.size() > 1 ? last - values[values.size() - 2].get<int>() : last;
                        experience = std::min<std::int64_t>(2147483647, last + std::int64_t(step) *
                                                                                   (level - values.size()));
                    }
                }
                gain_skill(recipe["Category"], experience);
                if (recipe_shown)
                    recipe_needs(recipe);
                send(protocol::system_message(
                    data.text("craft.done", "You made {0} x {1}.",
                              {std::to_string(recipe["Amount"].get<int>()),
                               data.text("item.name." + finished.key, finished.key)})));
                dirty = true;
                return;
            }
    } else {
        for (auto &node : data.resources["Nodes"])
            if (node["Id"] == finished.key) {
                if (!can_harvest(node) || !data.resource_stock.consume(node, Clock::now()))
                    return;
                receive_products(Json::array({product(node["Item"], node["Amount"])}));
                if (!node["Skill"].get<std::string>().empty())
                    gain_skill(node["Skill"], node["Experience"]);
                std::string item = node["Item"];
                send(protocol::system_message(data.text(
                    "resource.received", "You obtained {0} x {1}.",
                    {std::to_string(node["Amount"].get<int>()), data.text("item.name." + item, item)})));
                dirty = true;
                return;
            }
    }
}
} // namespace vco::game
