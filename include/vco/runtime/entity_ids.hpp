#pragma once
#include <cstdint>
#include <memory>
#include <vector>
namespace vco::runtime {
struct EntityIdRange {
    std::uint32_t first, end;
}; // End is exclusive.
// Move-only leases avoid duplicate releases and recycle public IDs after their actors retire.
class EntityIds {
    struct State;
    std::shared_ptr<State> state_;

  public:
    class Lease {
        std::shared_ptr<State> state_;
        std::uint32_t id_ = 0;
        Lease(std::shared_ptr<State> state, std::uint32_t id) : state_(std::move(state)), id_(id) {}
        friend class EntityIds;

      public:
        Lease() = default;
        Lease(const Lease &) = delete;
        Lease &operator=(const Lease &) = delete;
        Lease(Lease &&other) noexcept;
        Lease &operator=(Lease &&other) noexcept;
        ~Lease();
        std::uint32_t get() const {
            return id_;
        }
        void reset() noexcept;
    };
    explicit EntityIds(EntityIdRange range, std::vector<std::uint32_t> reserved = {});
    Lease acquire();
};
} // namespace vco::runtime
