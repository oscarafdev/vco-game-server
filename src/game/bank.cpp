#include "vco/game/bank.hpp"
#include "vco/game/command_arguments.hpp"
#include "vco/game/player.hpp"

namespace vco::game::bank {
void open(Player &player) {
    if (!player.require_npc_service("Bank"))
        return;
    player.send(protocol::script("CloseMenu"));
    player.set("Money", player.character().value("Money", 0));
    player.set("BankMoney", player.character().value("Bank", 0));
    player.send(protocol::script("BankMoneyInfo"));
}

bool command(Player &player, const std::vector<std::string> &words) {
    if (words.size() != 2 || (words[0] != "DepositMoney" && words[0] != "EncashMoney"))
        return false;
    if (!player.require_npc_service("Bank"))
        return true;
    const auto requested = integer_argument(words[1]);
    if (!requested)
        throw std::invalid_argument("Invalid bank amount");
    auto amount = *requested;
    if (amount <= 0)
        return true;

    auto &record = player.character();
    const auto bank = record.value("Bank", 0), money = record.value("Money", 0);
    const auto cap = player.data.rules["Economy"].value("SilverCap", 2100000000);
    if (words[0] == "DepositMoney") {
        if (amount > money)
            return true;
        amount = std::min<std::int64_t>(amount, std::int64_t(cap) - bank);
        if (amount <= 0)
            return true;
        record["Bank"] = bank + amount;
        record["Money"] = money - amount;
    } else {
        if (amount > bank)
            return true;
        amount = std::min(amount, cap - money);
        if (amount <= 0 || amount > bank)
            return true;
        record["Bank"] = bank - amount;
        record["Money"] = money + amount;
    }
    player.set("BankMoney", record["Bank"]);
    player.set("Money", record["Money"]);
    player.dirty = true;
    return true;
}
} // namespace vco::game::bank
