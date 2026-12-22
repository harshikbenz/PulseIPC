#pragma once
#include <array>
#include <cstddef>
#include <stdexcept>

namespace pulse {
template<class T, std::size_t Max>
class Ring {
    std::array<T, Max> slots_{};
    std::size_t capacity_, read_ = 0, write_ = 0, used_ = 0;
public:
    explicit Ring(std::size_t capacity = Max) : capacity_(capacity) {
        if (!capacity || capacity > Max) throw std::invalid_argument("ring capacity");
    }
    bool empty() const { return !used_; }
    bool full() const { return used_ == capacity_; }
    bool try_push(const T& value) {
        if (full()) return false;
        slots_[write_] = value;
        write_ = (write_ + 1) % capacity_;
        ++used_;
        return true;
    }
    bool try_pop(T& value) {
        if (empty()) return false;
        value = slots_[read_];
        read_ = (read_ + 1) % capacity_;
        --used_;
        return true;
    }
};
}  // namespace pulse
