#include "vco/game/mail_delivery.hpp"
#include "vco/game/player.hpp"
#include <ctime>
#include <iomanip>
#include <set>
#include <sstream>
namespace vco::game {
std::string mail_date() {
    auto now = std::time(nullptr);
    std::tm date{};
    localtime_r(&now, &date);
    std::ostringstream text;
    text << std::put_time(&date, "%Y-%m-%d %H:%M");
    return text.str();
}
std::vector<std::shared_ptr<AccountActor>> delivery_accounts(const std::shared_ptr<AccountActor> &sender,
                                                             const std::vector<CharacterAddress> &targets) {
    std::vector<std::shared_ptr<AccountActor>> actors{sender};
    std::set<std::string> accounts{sender->account};
    for (auto &target : targets)
        if (accounts.insert(target.actor->account).second)
            actors.push_back(target.actor);
    return actors;
}
void notify_delivery(const std::vector<CharacterAddress> &targets, bool parcel) {
    for (auto &target : targets) {
        auto player = std::dynamic_pointer_cast<Player>(target.actor);
        if (!player || player->slot != target.slot || player->leaving || !player->fault.empty())
            continue;
        if (parcel) {
            player->send_parcels();
            player->send(protocol::script("HaveRecvItem"));
        } else
            player->announce_letters();
    }
}
} // namespace vco::game
