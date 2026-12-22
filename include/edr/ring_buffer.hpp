#pragma once

#include <array>
#include <cstddef>
#include <stdexcept>

namespace edr {

template <typename T, std::size_t Capacity>
class RingBuffer {
    static_assert(Capacity > 0, "A ring must have storage");

public:
    void push(const T& value) {
        data_[next_] = value;
        next_ = (next_ + 1) % Capacity;
        if (size_ < Capacity) ++size_;
    }

    std::size_t size() const { return size_; }

    // Index zero always names the oldest retained element.
    const T& at(std::size_t index) const {
        if (index >= size_) throw std::out_of_range("ring index");
        const auto start = size_ == Capacity ? next_ : 0;
        return data_[(start + index) % Capacity];
    }

    void clear() { next_ = size_ = 0; }

private:
    std::array<T, Capacity> data_{};
    std::size_t next_ = 0;
    std::size_t size_ = 0;
};

}  // namespace edr
