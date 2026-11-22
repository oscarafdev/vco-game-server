#include "vco/game/items.hpp"
#include "vco/game/player.hpp"
#include <cmath>
#include <sstream>
namespace vco::game {
namespace {
int integer(const std::vector<std::string> &words, std::size_t index) {
    if (index >= words.size())
        throw std::invalid_argument("Missing command argument");
    std::size_t end = 0;
    int value = std::stoi(words[index], &end);
    if (end != words[index].size())
        throw std::invalid_argument("Invalid integer");
    return value;
}
} // namespace
void Player::sync_inventory(const Json &before) {
    auto &c = character();
    for (int view : {1, 2, 3, 4, 8}) {
        const auto &old = view == 3 ? before["Items"] : before["Bags"][std::to_string(view)];
        auto &current = view == 3 ? c["Items"] : c["Bags"][std::to_string(view)];
        for (auto it = old.begin(); it != old.end(); ++it)
            if (!current.contains(it.key()))
                send(protocol::Writer(0x20).u8(view).u32(std::stoi(it.key())).data);
        for (auto it = current.begin(); it != current.end(); ++it) {
            int slot = std::stoi(it.key());
            bool exists = old.contains(it.key());
            if (!exists || old[it.key()] != it.value())
                send(data.packets.view_item(view, slot, data.item_properties(it.value(), slot), exists));
        }
    }
    refresh_stats();
    tutorial_equipment_changed();
}
void Player::refresh_stats() {
    auto before = properties;
    compute_stats();
    auto look = data.appearance(character());
    properties.update(look);
    for (auto key : {"MaxHP", "MaxSP", "AT", "DF", "HitRatio", "DodgeRatio", "Level", "FightSkill",
                     "BodyType", "TexColor", "Hat", "CapColor", "LeftHand", "RightHand", "ActionSet"})
        if (properties.contains(key) && (!before.contains(key) || before[key] != properties[key]))
            set(key, properties[key]);
    for (auto [current, maximum, ratio] : std::array<std::tuple<const char *, const char *, const char *>, 2>{
             {{"HP", "MaxHP", "RatioHP"}, {"SP", "MaxSP", "RatioSP"}}}) {
        int value = std::clamp(properties.value(current, 0), 0, properties.value(maximum, 100));
        if (value != properties.value(current, 0))
            set(current, value);
        int percentage = 100 * value / std::max(1, properties.value(maximum, 100));
        if (properties.value(ratio, -1) != percentage)
            set(ratio, percentage);
    }
    Items items(data, character());
    int carried = 0, hold = 0, extra = 0;
    for (auto key : {"US_HAND1", "US_LUMBER1", "US_MINING1", "US_PLANTING1"})
        extra += unique(key);
    for (auto view : {1, 2, 3, 4, 8})
        for (auto &item : items.slots(view)) {
            auto name = item["Name"].get<std::string>();
            int weight = (data.catalog.contains(name) ? data.catalog[name].value("Weight", 0) : 0) *
                         item.value("Amount", 1);
            if (view == 8 || (view == 3 && items.hold(name)))
                hold += weight;
            else
                carried += weight;
        }
    float maximum = data.rules["Character"].value("BaseLoad", 100.f) +
                    data.rules["Character"].value("LoadPerPracticeStuntLevel", 5) * extra;
    for (auto &item : items.slots(4)) {
        auto name = item["Name"].get<std::string>();
        if (data.catalog.contains(name) &&
            (data.catalog[name].value("DFGMax", 0) <= 0 ||
             item.value("WearLoss", 0) < data.catalog[name].value("DFGMax", 0)))
            maximum += data.catalog[name].value("AddMaxLoad", 0);
    }
    if (properties.value("Load", -1.f) != carried)
        set("Load", float(carried));
    if (properties.value("LoadMax", -1.f) != maximum)
        set("LoadMax", maximum);
    (void)hold;
    refresh_supplies();
}
void Player::use_item(int slot) {
    if (properties.value("HP", 0) <= 0 || trading() || stall.open)
        return;
    Items items(data, character());
    auto key = std::to_string(slot);
    auto &slots = items.slots(3);
    if (!slots.contains(key))
        return;
    auto item = slots[key];
    auto name = item["Name"].get<std::string>();
    auto goods = data.items["Goods"].value(name, Json::object());
    int heal = goods.value("Heal", 0), sp = goods.value("Sp", 0);
    int hp_now = properties.value("HP", 0), sp_now = properties.value("SP", 0),
        max_hp = properties.value("MaxHP", 100), max_sp = properties.value("MaxSP", 100);
    if (heal <= 0 && sp <= 0) {
        send(protocol::system_message(
            data.text("item.notConsumable", "This item cannot be consumed directly.")));
        return;
    }
    if (heal > 0 && hp_now >= max_hp && (sp <= 0 || sp_now >= max_sp)) {
        send(protocol::system_message(data.text("item.healthFull", "You are already at full health.")));
        return;
    }
    if (heal <= 0 && sp > 0 && sp_now >= max_sp) {
        send(protocol::system_message(data.text("item.spFull", "Your SP is already full.")));
        return;
    }
    auto props = data.catalog.value(name, Json::object());
    int kind = props.value("CoolingKind", 0);
    if (kind > 0 && cooling.contains(kind) && cooling[kind] > Clock::now()) {
        send(protocol::system_message("That article is cooling down.", 1));
        return;
    }
    if (goods.value("Instant", false)) {
        if (heal > 0)
            set("HP", std::min(max_hp, hp_now + heal));
        if (sp > 0)
            set("SP", std::min(max_sp, sp_now + sp));
    } else {
        if (heal > 0) {
            heal_pool += heal * (100 + 10 * unique("US_ALCHEMY3")) / 100;
            set("HealCondition", 1);
        }
        if (sp > 0) {
            sp_pool += sp * (100 + 10 * unique("US_ALCHEMY3")) / 100;
            set("FreshCondition", 1);
        }
    }
    int milliseconds = props.value("CoolTime", 0);
    if (kind > 0 && milliseconds > 0) {
        cooling[kind] = Clock::now() + std::chrono::milliseconds(milliseconds);
        send(protocol::script("ToolCooling " + std::to_string(kind) + " " + std::to_string(milliseconds)));
    }
    auto before = character();
    items.take(3, slot, 1);
    sync_inventory(before);
    dirty = true;
}
void Player::tick_second() {
    if (Clock::now() - last_second < std::chrono::seconds(1))
        return;
    last_second = Clock::now();
    if (sea_stance != 0 && Clock::now() >= stance_until)
        clear_sea_strategy();
    std::vector<std::string> expired;
    for (auto &[name, until] : states)
        if (until <= Clock::now())
            expired.push_back(name);
    for (auto &name : expired)
        end_state(name);
    int pulse = data.rules["Character"].value("PotionPerSecond", 5) +
                data.rules["Character"].value("PotionPerHealingLevel", 1) * unique("US_HEAL"),
        restored = 0;
    for (auto [pool, current, maximum, condition] :
         std::array<std::tuple<int *, const char *, const char *, const char *>, 2>{
             {{&heal_pool, "HP", "MaxHP", "HealCondition"}, {&sp_pool, "SP", "MaxSP", "FreshCondition"}}}) {
        if (*pool <= 0)
            continue;
        int amount = std::min(pulse, *pool);
        *pool -= amount;
        int before = properties.value(current, 0), max = properties.value(maximum, 100);
        if ((std::string(current) != "HP" || before > 0) && before < max)
            set(current, std::min(max, before + amount));
        restored += properties.value(current, 0) - before;
        if (*pool <= 0 || properties.value(current, 0) >= max ||
            (std::string(current) == "HP" && before <= 0)) {
            *pool = 0;
            set(condition, 0);
        }
    }
    if (restored > 0) {
        gain_skill("SKILL_LEECHCRAFT",
                   std::int64_t(restored) * data.rules["Skills"].value("MedicineExperiencePerPoint", 5));
        refresh_stats();
    }
    tick_voyage();
    auto &body = data.rules["Character"];
    if (++regeneration_tick >= std::max(1, body.value("RegenerationSeconds", 6))) {
        regeneration_tick = 0;
        if (properties.value("HP", 0) > 0) {
            int hp = properties.value("HP", 0), max_hp = properties.value("MaxHP", 100),
                sp = properties.value("SP", 0), max_sp = properties.value("MaxSP", 100);
            if (hp < max_hp)
                set("HP", std::min(max_hp, hp + std::max(1, int(std::int64_t(max_hp) *
                                                                body.value("HpRegenerationPermille", 50) *
                                                                (100 + 25 * unique("US_HAND3")) / 100000))));
            if (sp < max_sp)
                set("SP",
                    std::min(max_sp,
                             sp + std::max(1, max_sp * body.value("SpRegenerationPermille", 50) / 1000)));
            refresh_stats();
        }
    }
    if (Clock::now() >= logout_at) {
        logout_at = Clock::time_point::max();
        checkpoint();
        send(protocol::script("LogoutOK"));
    }
}
bool Player::inventory_command(const std::vector<std::string> &w) {
    if (shortcut_command(w))
        return true;
    auto &name = w[0];
    Items items(data, character());
    if (name == "Select" && w.size() == 4) {
        int view = integer(w, 1), how = integer(w, 2), index = integer(w, 3);
        if (view == data.stall_rules["StallView"])
            return true;
        if (view == 16) {
            if (how == 0)
                buy_from_stall(index, 1);
            return true;
        }
        if (trade_select(view, index))
            return true;
        if (warehouse_select(view, how, index))
            return true;
        if (how == 2 && (view == 1 || view == 4)) {
            auto before = character();
            auto &slots = items.slots(view);
            auto key = std::to_string(index);
            if (slots.contains(key) && view == 1 && !items.can_wear(slots[key]["Name"])) {
                send(protocol::system_message(data.text("equipment.anySkillRequired",
                                                        "One of the required skills must reach level {0}.",
                                                        {"1"}),
                                              1));
                return true;
            }
            if (items.equip(view, index)) {
                sync_inventory(before);
                dirty = true;
            }
            return true;
        }
        if (how == 2 && view == 3) {
            use_item(index);
            return true;
        }
        auto view_key = std::to_string(view), index_key = std::to_string(index);
        if (how == 0 && view == 9) {
            select_ammunition(index);
            return true;
        }
        if (how == 0 && shop.contains(view_key) && shop[view_key].contains(index_key)) {
            auto entry = shop[view_key][index_key];
            int price = entry["Cost"], most = most_buyable(entry);
            if (most > 0)
                send(protocol::script("BuyInfo " + std::to_string(view) + " " + std::to_string(index) + " " +
                                      std::to_string(price) + " " + std::to_string(most)));
            return true;
        }
        if (how == 0) {
            if (view == 1 || view == 3) {
                if (!cursor.item.is_null())
                    set_hand();
                else
                    pick_to_hand(view, index);
            } else
                set_hand();
        }
        return true;
    }
    if (name == "Unlay" && w.size() == 2) {
        auto before = character();
        if (items.equip(4, integer(w, 1))) {
            sync_inventory(before);
            dirty = true;
        }
        return true;
    }
    if (name == "Buy" && w.size() == 4) {
        buy(integer(w, 1), integer(w, 2), integer(w, 3));
        return true;
    }
    if (name == "Sell" && w.size() == 5) {
        sell(integer(w, 1), integer(w, 2), integer(w, 3), integer(w, 4));
        return true;
    }
    if (name == "RemoveItem" && w.size() == 3) {
        int view = integer(w, 1), slot = integer(w, 2);
        if (view == 3 && items.slots(3).contains(std::to_string(slot))) {
            auto before = character();
            items.slots(3).erase(std::to_string(slot));
            sync_inventory(before);
            dirty = true;
        }
        return true;
    }
    if ((name == "DepositMoney" || name == "EncashMoney") && w.size() == 2) {
        int amount = integer(w, 1);
        auto &c = character();
        int bank = c.value("Bank", 0), money = c.value("Money", 0),
            cap = data.rules["Economy"].value("SilverCap", 2100000000);
        if (amount <= 0)
            return true;
        if (name == "DepositMoney") {
            if (amount > money)
                return true;
            amount = std::min<std::int64_t>(amount, std::int64_t(cap) - bank);
            if (amount <= 0)
                return true;
            c["Bank"] = bank + amount;
            c["Money"] = money - amount;
        } else {
            if (amount > bank)
                return true;
            amount = std::min(amount, cap - money);
            if (amount <= 0 || amount > bank)
                return true;
            c["Bank"] = bank - amount;
            c["Money"] = money + amount;
        }
        set("BankMoney", c["Bank"]);
        set("Money", c["Money"]);
        dirty = true;
        return true;
    }
    if (name == "Repair" && w.size() == 4) {
        repair_equipment(integer(w, 1), integer(w, 2), integer(w, 3));
        return true;
    }
    return false;
}
} // namespace vco::game
