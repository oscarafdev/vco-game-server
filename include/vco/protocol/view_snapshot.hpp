#pragma once
#include "vco/protocol/packets.hpp"
namespace vco::protocol {
// Stable native slots: create once, then publish only additions, removals and changes.
class ViewSnapshot {
    int view_, capacity_;
    bool opened_ = false;
    Json previous_ = Json::object();

  public:
    ViewSnapshot(int view, int capacity) : view_(view), capacity_(capacity) {}
    Json snapshot() const {
        return {{"Opened", opened_}, {"Items", previous_}};
    }
    void restore(const Json &snapshot) {
        bool opened = snapshot.at("Opened");
        auto items = snapshot.at("Items");
        if (!items.is_object() || (!opened && !items.empty()))
            throw std::invalid_argument("Invalid transferred native view state");
        opened_ = opened;
        previous_ = std::move(items);
    }
    std::vector<Bytes> close() {
        if (!opened_)
            return {};
        opened_ = false;
        previous_ = Json::object();
        return {Writer(0x1d).u8(view_).data};
    }
    std::vector<Bytes> replace(const Packets &packets, const Json &items) {
        std::vector<Bytes> output;
        if (!opened_) {
            output.push_back(Writer(0x1c).u8(view_).u8(0).u16(capacity_).data);
            opened_ = true;
        }
        for (auto it = previous_.begin(); it != previous_.end(); ++it)
            if (!items.contains(it.key()))
                output.push_back(Writer(0x20).u8(view_).u32(std::stoi(it.key())).data);
        for (auto it = items.begin(); it != items.end(); ++it)
            if (!previous_.contains(it.key()) || previous_[it.key()] != it.value())
                output.push_back(
                    packets.view_item(view_, std::stoi(it.key()), it.value(), previous_.contains(it.key())));
        previous_ = items;
        return output;
    }
};
} // namespace vco::protocol
