#include "vco/runtime/entity_ids.hpp"
#include <algorithm>
#include <set>
#include <stdexcept>
#include <utility>
namespace vco::runtime {
struct EntityIds::State {
    std::uint32_t next, end;
    std::vector<std::uint32_t> free;
    std::set<std::uint32_t> reserved;
    std::size_t issued = 0;
};
EntityIds::EntityIds(EntityIdRange range, std::vector<std::uint32_t> reserved) {
    if (range.first < 2 || range.first >= range.end)
        throw std::invalid_argument("Invalid public entity ID range");
    state_ = std::make_shared<State>(
        State{range.first, range.end, {}, std::set<std::uint32_t>(reserved.begin(), reserved.end())});
}
EntityIds::Lease EntityIds::acquire() {
    if (!state_->free.empty()) {
        auto id = state_->free.back();
        state_->free.pop_back();
        return {state_, id};
    }
    while (state_->next < state_->end && state_->reserved.contains(state_->next))
        ++state_->next;
    if (state_->next == state_->end)
        throw std::length_error("World-zone public entity IDs exhausted");
    // Reserve at acquisition time, so retiring an actor never allocates in a destructor.
    // Capacity follows peak concurrent IDs rather than the size of the numeric namespace.
    if (state_->issued == state_->free.capacity())
        state_->free.reserve(std::max<std::size_t>(16, state_->free.capacity() * 2));
    ++state_->issued;
    return {state_, state_->next++};
}
void EntityIds::Lease::reset() noexcept {
    if (state_ && id_)
        state_->free.push_back(id_);
    state_.reset();
    id_ = 0;
}
EntityIds::Lease::~Lease() {
    reset();
}
EntityIds::Lease::Lease(Lease &&other) noexcept
    : state_(std::move(other.state_)), id_(std::exchange(other.id_, 0)) {}
EntityIds::Lease &EntityIds::Lease::operator=(Lease &&other) noexcept {
    if (this != &other) {
        reset();
        state_ = std::move(other.state_);
        id_ = std::exchange(other.id_, 0);
    }
    return *this;
}
} // namespace vco::runtime
