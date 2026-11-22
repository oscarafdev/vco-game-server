#pragma once
#include "vco/game/data.hpp"
namespace vco::game {
class Warehouse {
    const Data &data_;
    Json &character_;

  public:
    Warehouse(const Data &data, Json &character) : data_(data), character_(character) {}
    int capacity() const;
    double load() const;
    double maximum() const;
    bool store(Json item, bool overflow = false);
    int compact_inventory();
};
} // namespace vco::game
