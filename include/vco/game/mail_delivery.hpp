#pragma once
#include "vco/game/account_actor.hpp"
#include "vco/game/data.hpp"
namespace vco::game {
std::string mail_date();
std::vector<std::shared_ptr<AccountActor>> delivery_accounts(const std::shared_ptr<AccountActor> &sender,
                                                             const std::vector<CharacterAddress> &targets);
void notify_delivery(const std::vector<CharacterAddress> &targets, bool parcel);
} // namespace vco::game
