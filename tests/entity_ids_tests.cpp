#include "vco/runtime/entity_ids.hpp"
#include <iostream>
#include <set>
#include <stdexcept>
namespace {
void check(bool value, const char *reason) {
    if (!value)
        throw std::runtime_error(reason);
}
} // namespace
void entity_ids_tests() {
    using namespace vco::runtime;
    EntityIds ids({100, 104}, {101});
    auto first = ids.acquire(), second = ids.acquire(), third = ids.acquire();
    check(first.get() == 100 && second.get() == 102 && third.get() == 103,
          "Public actor IDs skip reserved original scene objects");
    bool full = false;
    try {
        ids.acquire();
    } catch (const std::length_error &) {
        full = true;
    }
    check(full, "An exhausted range refuses entry instead of wrapping into another zone");
    auto moved = std::move(second);
    check(second.get() == 0 && moved.get() == 102, "Moving an ID lease transfers unique release ownership");
    moved.reset();
    moved.reset();
    auto reused = ids.acquire();
    check(reused.get() == 102, "Retired public IDs are reused without a double release");
    EntityIds many({4194304, 4204304});
    std::vector<EntityIds::Lease> active;
    std::set<std::uint32_t> unique;
    for (int i = 0; i < 10000; ++i) {
        active.push_back(many.acquire());
        unique.insert(active.back().get());
    }
    check(unique.size() == 10000, "Ten thousand concurrent public actor IDs remain unique");
    active.clear();
    for (int i = 0; i < 10000; ++i)
        active.push_back(many.acquire());
    unique.clear();
    for (auto &id : active)
        unique.insert(id.get());
    check(unique.size() == 10000,
          "A full login/disconnect cycle reuses the whole zone range without exhaustion");
    EntityIds::Lease survivor;
    {
        EntityIds temporary({20, 21});
        survivor = temporary.acquire();
    }
    check(survivor.get() == 20, "In-flight actor leases safely outlive their allocator facade");
    survivor.reset();
    std::cout << "PASS public actor ID ownership: reserved objects, disjoint ranges, move-only release, "
                 "capacity refusal and ten-thousand actor reuse\n";
}
