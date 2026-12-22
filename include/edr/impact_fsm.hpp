#pragma once

#include "edr/ring_buffer.hpp"
#include <cstdint>

namespace edr {

struct Sample {
    std::int16_t x_mg, y_mg, z_mg;
};

inline constexpr std::size_t sample_count = 150;
inline constexpr std::size_t trigger_index = 99;
inline constexpr std::size_t post_count = sample_count - trigger_index - 1;
inline constexpr std::int64_t threshold_mg = 2500;
using Window = std::array<Sample, sample_count>;

class ImpactFsm {
public:
    enum class State { armed, capturing, ready };

    State state() const { return state_; }
    void push(Sample sample);
    Window window() const;
    void reset();

private:
    State state_ = State::armed;
    RingBuffer<Sample, sample_count> history_;
    std::size_t remaining_ = 0;
};

}  // namespace edr
