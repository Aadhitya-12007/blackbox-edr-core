#include "edr/impact_fsm.hpp"
#include <gtest/gtest.h>

namespace {
using namespace edr;
using State = ImpactFsm::State;

TEST(Ring, PreservesOrderAcrossWrapsAndClear) {
    RingBuffer<int, 3> buffer;
    EXPECT_THROW(buffer.at(0), std::out_of_range);
    for (int i = 0; i < 10; ++i) buffer.push(i);
    EXPECT_EQ(buffer.size(), 3u);
    EXPECT_EQ(buffer.at(0), 7);
    EXPECT_EQ(buffer.at(2), 9);
    EXPECT_THROW(buffer.at(3), std::out_of_range);
    buffer.clear();
    buffer.push(12);
    EXPECT_EQ(buffer.at(0), 12);
    EXPECT_THROW(buffer.at(1), std::out_of_range);
}

TEST(Impact, RequiresHistoryAndStrictVectorThreshold) {
    ImpactFsm fsm;
    for (std::size_t i = 0; i < trigger_index; ++i) fsm.push({3000, 0, 0});
    EXPECT_EQ(fsm.state(), State::armed);
    fsm.push({-1500, 2000, 0});
    EXPECT_EQ(fsm.state(), State::armed);
    fsm.push({-1500, 2000, 1});
    EXPECT_EQ(fsm.state(), State::capturing);
    EXPECT_THROW(fsm.window(), std::logic_error);
}

TEST(Impact, RetainsExactlyOneTriggerAndFreezes) {
    ImpactFsm fsm;
    for (std::int16_t i = 0; i < 500; ++i) fsm.push({i, 0, 0});
    fsm.push({-32768, -32768, -32768});
    for (std::int16_t i = 1; i < 50; ++i) fsm.push({3000, i, 0});
    EXPECT_EQ(fsm.state(), State::capturing);
    fsm.push({0, 50, 0});
    ASSERT_EQ(fsm.state(), State::ready);
    fsm.push({0, 51, 0});
    const auto window = fsm.window();
    EXPECT_EQ(window.front().x_mg, 401);
    EXPECT_EQ(window[98].x_mg, 499);
    EXPECT_EQ(window[99].x_mg, -32768);
    EXPECT_EQ(window.back().y_mg, 50);
    fsm.reset();
    fsm.push({2501, 0, 0});
    EXPECT_EQ(fsm.state(), State::armed);
    EXPECT_THROW(fsm.window(), std::logic_error);
}

TEST(Impact, FirstEligibleSampleCanTrigger) {
    ImpactFsm fsm;
    for (std::size_t i = 0; i < 99; ++i) fsm.push({0, 0, 1000});
    fsm.push({0, 0, -2501});
    EXPECT_EQ(fsm.state(), State::capturing);
    fsm.reset();
    EXPECT_EQ(fsm.state(), State::armed);
}
}  // namespace
