#pragma once
#include "pulse/tick.hpp"
#include <atomic>
#include <bit>

namespace pulse {
// One writer for each counter. Power-of-two capacities keep slot addressing
// consistent even if the unsigned position wraps at 2^64.
template<class T, std::size_t Max, bool Padded = true>
class Spsc {
    static_assert(std::atomic<u64>::is_always_lock_free);
    alignas(64) std::atomic<u64> tail_{0};
    alignas(Padded ? 64 : alignof(std::atomic<u64>)) std::atomic<u64> head_{0};
    alignas(64) std::array<T, Max> slots_{};
    std::size_t mask_;
public:
    explicit Spsc(std::size_t capacity = Max) : mask_(capacity - 1) {
        if (!std::has_single_bit(capacity) || capacity > Max)
            throw std::invalid_argument("SPSC capacity must be a power of two");
    }
    // The callback borrows a slot only for the duration of this call.
    // False or an exception cancels publication. Never re-enter this queue.
    template<class Fill>
    bool try_produce(Fill&& fill) {
        const auto pos = tail_.load(std::memory_order_relaxed);
        if (pos - head_.load(std::memory_order_acquire) > mask_) return false;
        if (!fill(slots_[pos & mask_])) return false;
        tail_.store(pos + 1, std::memory_order_release);
        return true;
    }
    // The slot stays occupied until the callback completes successfully.
    template<class Visit>
    bool try_consume(Visit&& visit) {
        const auto pos = head_.load(std::memory_order_relaxed);
        if (pos == tail_.load(std::memory_order_acquire)) return false;
        visit(static_cast<const T&>(slots_[pos & mask_]));
        head_.store(pos + 1, std::memory_order_release);
        return true;
    }
    bool try_push(const T& value) {
        return try_produce([&](T& slot){ slot=value; return true; });
    }
    bool try_pop(T& value) {
        return try_consume([&](const T& slot){ value=slot; });
    }
};
}  // namespace pulse
