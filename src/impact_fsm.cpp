#include "edr/impact_fsm.hpp"

namespace edr {
namespace {

bool above_threshold(Sample sample) {
    // Widen before multiplying. The sum of three int16 squares can exceed INT32_MAX.
    const std::int64_t x = sample.x_mg, y = sample.y_mg, z = sample.z_mg;
    return x * x + y * y + z * z > threshold_mg * threshold_mg;
}

}  // namespace

void ImpactFsm::push(Sample sample) {
    if (state_ == State::ready) return;
    history_.push(sample);
    if (state_ == State::armed) {
        if (history_.size() > trigger_index && above_threshold(sample)) {
            state_ = State::capturing;
            remaining_ = post_count;
        }
    } else if (--remaining_ == 0) {
        state_ = State::ready;
    }
}

Window ImpactFsm::window() const {
    if (state_ != State::ready) throw std::logic_error("capture incomplete");
    Window result{};
    for (std::size_t i = 0; i < result.size(); ++i) result[i] = history_.at(i);
    return result;
}

void ImpactFsm::reset() {
    history_.clear();
    remaining_ = 0;
    state_ = State::armed;
}

}  // namespace edr
