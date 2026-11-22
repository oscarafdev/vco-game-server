#include "vco/game/items.hpp"
#include <limits>
#include <sstream>
namespace vco::game {
Json &Items::slots(int view) {
    if (view == 3)
        return character_["Items"];
    if (view == 26)
        return character_["Warehouse"];
    return character_["Bags"][std::to_string(view)];
}
int Items::capacity(int view) {
    return view == 4 ? 8 : view == 8 ? 6 : 18;
}
int Items::free_slot(int view) const {
    const auto &slots = view == 3    ? character_["Items"]
                        : view == 26 ? character_["Warehouse"]
                                     : character_["Bags"][std::to_string(view)];
    for (int index = 1; index <= capacity(view); ++index)
        if (!slots.contains(std::to_string(index)))
            return index;
    return 0;
}
int Items::type(const std::string &name) const {
    return data_.catalog.contains(name) ? data_.catalog[name].value("ItemType", 1) : 1;
}
bool Items::hold(const std::string &name) const {
    return name == "IDName00004590" || type(name) == 14;
}
int Items::owned(const std::string &name) const {
    std::int64_t total = std::int64_t(owned_in(3, name)) + owned_in(8, name);
    return std::min<std::int64_t>(2147483647, total);
}
int Items::owned_in(int view, const std::string &name) const {
    auto &bag = view == 3    ? character_["Items"]
                : view == 26 ? character_["Warehouse"]
                             : character_["Bags"][std::to_string(view)];
    std::int64_t total = 0;
    for (auto &item : bag)
        if (item.value("Name", std::string{}) == name)
            total += item.value("Amount", 1);
    return std::min<std::int64_t>(2147483647, total);
}
bool Items::give(Json item, int view, bool weighted_cost) {
    auto name = item.value("Name", std::string{});
    int amount = item.value("Amount", 1);
    if (name.empty() || amount <= 0)
        return false;
    if (view == 0)
        view = type(name) == 10 ? 1 : hold(name) ? 8 : 3;
    auto &bag = slots(view);
    if (bag.is_null())
        bag = Json::object();
    bool durable = data_.catalog.contains(name) && data_.catalog[name].value("DFGMax", 0) > 0;
    auto has_value = [](const Json &value, const char *field) {
        return value.contains(field) && !value[field].is_null();
    };
    if (durable && (!has_value(item, "InstanceId") || item["InstanceId"] == "")) {
        item["InstanceId"] = uuid();
        item["WearLoss"] = 0;
    }
    if (!durable && !has_value(item, "InstanceId") && !has_value(item, "WearLoss"))
        for (auto &existing : bag)
            if (existing.value("Name", std::string{}) == name &&
                (weighted_cost || existing.value("Cost", 0) == item.value("Cost", 0)) &&
                !has_value(existing, "InstanceId") && !has_value(existing, "WearLoss")) {
                if (std::int64_t(existing.value("Amount", 1)) + amount > 2147483647)
                    return false;
                auto total = existing.value("Amount", 1) + amount;
                if (weighted_cost)
                    existing["Cost"] =
                        (std::int64_t(existing.value("Cost", 0)) * existing.value("Amount", 1) +
                         std::int64_t(item.value("Cost", 0)) * amount) /
                        total;
                existing["Amount"] = total;
                return true;
            }
    int slot = free_slot(view);
    if (slot == 0)
        return false;
    bag[std::to_string(slot)] = std::move(item);
    return true;
}
bool Items::take(int view, int slot, int amount) {
    auto &bag = slots(view);
    auto key = std::to_string(slot);
    if (!bag.contains(key) || amount < 1 || amount > bag[key].value("Amount", 1))
        return false;
    int left = bag[key].value("Amount", 1) - amount;
    if (left)
        bag[key]["Amount"] = left;
    else
        bag.erase(key);
    return true;
}
bool Items::take_owned(const std::string &name, int amount) {
    if (amount < 0 || owned(name) < amount)
        return false;
    for (auto view : {3, 8}) {
        int count = std::min(amount, owned_in(view, name));
        if (!take_in(view, name, count))
            return false;
        amount -= count;
    }
    return amount == 0;
}
bool Items::take_in(int view, const std::string &name, int amount) {
    if (amount < 0 || owned_in(view, name) < amount)
        return false;
    auto &bag = slots(view);
    std::vector<int> keys;
    for (auto it = bag.begin(); it != bag.end(); ++it)
        if (it.value().value("Name", std::string{}) == name)
            keys.push_back(std::stoi(it.key()));
    std::sort(keys.begin(), keys.end());
    for (int slot : keys) {
        if (amount == 0)
            break;
        int count = std::min(amount, bag[std::to_string(slot)].value("Amount", 1));
        take(view, slot, count);
        amount -= count;
    }
    return amount == 0;
}
bool Items::can_wear(const std::string &name) const {
    if (!data_.catalog.contains(name))
        return true;
    auto &props = data_.catalog[name];
    auto required = props.value("NeedSkill", std::string{});
    if (!required.empty() &&
        data_.skill(character_, required) < std::max(1, props.value("NeedSkillLevel", 0)))
        return false;
    auto any = props.value("NeedAnySkill", std::string{});
    if (!any.empty()) {
        bool valid = false;
        std::istringstream list(any);
        for (std::string key; std::getline(list, key, ',');)
            valid = valid || data_.skill(character_, key) >= std::max(1, props.value("NeedAnySkillLevel", 0));
        if (!valid)
            return false;
    }
    return props.value("NeedRank", 0) <= character_.value("Rank", 0);
}
bool Items::equip(int view, int slot) {
    if (view != 1 && view != 4)
        return false;
    auto key = std::to_string(slot);
    auto &source = slots(view);
    if (!source.contains(key))
        return false;
    auto item = source[key];
    auto name = item.value("Name", std::string{});
    int target = view == 1 ? 4 : 1, free = 0;
    auto gear_class = [&](const std::string &name) {
        int kind = data_.catalog.contains(name) ? data_.catalog[name].value("Kind", 0) : 0;
        return kind >= 5 && kind <= 8 ? 1 : kind == 3 ? 2 : kind == 4 ? 3 : 0;
    };
    if (target == 4) {
        if (!can_wear(name))
            return false;
        int gear = gear_class(name);
        if (gear)
            for (auto it = slots(4).begin(); it != slots(4).end(); ++it)
                if (gear_class(it.value()["Name"]) == gear) {
                    free = std::stoi(it.key());
                    break;
                }
        if (!free && gear && !slots(4).contains(std::to_string(gear)))
            free = gear;
        if (!free)
            for (int index = 4; index <= 8; ++index)
                if (!slots(4).contains(std::to_string(index))) {
                    free = index;
                    break;
                }
    } else
        free = free_slot(1);
    if (!free)
        return false;
    source.erase(key);
    auto target_key = std::to_string(free);
    auto &destination = slots(target);
    if (destination.contains(target_key)) {
        source[key] = destination[target_key];
        destination.erase(target_key);
    }
    destination[target_key] = std::move(item);
    return true;
}
Json Items::clone(const Json &item, int amount) {
    auto result = item;
    result["Amount"] = amount;
    if (amount != item.value("Amount", 1) && item.contains("InstanceId") && !item["InstanceId"].is_null())
        result["InstanceId"] = uuid();
    return result;
}
bool Items::same_state(const Json &first, const Json &second) {
    for (auto key : {"Name", "Photo", "Cost", "InstanceId", "WearLoss"}) {
        Json a = first.contains(key) ? first[key] : Json();
        Json b = second.contains(key) ? second[key] : Json();
        if ((std::string_view(key) == "Photo" || std::string_view(key) == "Cost")) {
            if (a.is_null())
                a = 0;
            if (b.is_null())
                b = 0;
        }
        if (a != b)
            return false;
    }
    return true;
}
bool Items::can_stack(const Json &first, const Json &second) {
    auto tracked = [](const Json &item, const char *key) {
        return item.contains(key) && !item[key].is_null();
    };
    return first.value("Name", std::string{}) == second.value("Name", std::string{}) &&
           first.value("Cost", 0) == second.value("Cost", 0) && !tracked(first, "InstanceId") &&
           !tracked(second, "InstanceId") && !tracked(first, "WearLoss") && !tracked(second, "WearLoss");
}
void Items::stow_supplies() {
    auto &bag = slots(3);
    std::vector<std::string> keys;
    for (auto it = bag.begin(); it != bag.end(); ++it)
        if (hold(it.value().value("Name", std::string{})))
            keys.push_back(it.key());
    for (auto &key : keys) {
        if (give(bag[key], 8, true))
            bag.erase(key);
    }
}
} // namespace vco::game
