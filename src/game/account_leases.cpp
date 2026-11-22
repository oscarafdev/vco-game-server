#include "vco/game/account_directory.hpp"
#include <chrono>
namespace vco::game {
void AccountDirectory::tick() {
    for (auto it = leased_.begin(); it != leased_.end();) {
        auto actor = it->second.lock();
        if (!actor) {
            it = leased_.erase(it);
            continue;
        }
        ++it;
        if (std::chrono::steady_clock::now() - actor->lease_at < std::chrono::seconds(15))
            continue;
        actor->lease_at = std::chrono::steady_clock::now();
        request_({{"op", "renew"}, {"account", actor->account}, {"owner", actor->lease_owner()}},
                 [actor](Json result) {
                     if (!result.value("ok", false))
                         actor->fault = "Offline account lease renewal failed";
                 });
    }
}
void AccountDirectory::shutdown() {
    closing_ = true;
    for (auto &[id, weak] : leased_) {
        (void)id;
        if (auto actor = weak.lock())
            actor->leaving = true;
    }
    start();
}
bool AccountDirectory::idle() {
    if (working_ || !pending_.empty() || releasing_)
        return false;
    for (auto &[id, weak] : leased_) {
        (void)id;
        if (!weak.expired())
            return false;
    }
    return true;
}
} // namespace vco::game
