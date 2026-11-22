#pragma once
#include "vco/common.hpp"
#include <set>
namespace vco::game {
class Data;
int quest_return_to(const Json &quest);
int quest_record_type(const Json &quest);
bool quest_unlocked(const Json &quest, const std::set<int> &completed);
void validate_quests(const Data &data);
} // namespace vco::game
