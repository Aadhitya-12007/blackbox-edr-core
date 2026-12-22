#include "edr/journal.hpp"
#include "edr/sim_flash.hpp"
#include <gtest/gtest.h>
#include <limits>

namespace {
using namespace edr;

TEST(Flash, HonorsPageAndDeviceBoundaries) {
    SimFlash flash;
    std::uint8_t data[2]{};
    EXPECT_THROW(flash.program(255, data, 2), std::invalid_argument);
    EXPECT_THROW(flash.program(SimFlash::capacity - 1, data, 2), std::out_of_range);
    EXPECT_THROW(flash.read(1, data, std::numeric_limits<std::size_t>::max()), std::out_of_range);
    EXPECT_THROW(flash.read(0, data, 0), std::out_of_range);
    EXPECT_THROW(flash.read(0, nullptr, 1), std::invalid_argument);
    EXPECT_THROW(flash.erase_sector(2), std::out_of_range);
    EXPECT_THROW(flash.flip_bit(0, 8), std::out_of_range);
    EXPECT_EQ(flash.elapsed_us(), 0u);
    flash.program(SimFlash::capacity - 2, data, 2);
    flash.erase_sector(0);
    flash.read(SimFlash::capacity - 2, data, 2);
    EXPECT_EQ(data[1], 0);
}

TEST(Flash, EnforcesOneWayProgrammingAndErase) {
    SimFlash flash({50, 2});
    const std::uint8_t first[]{0xf0, 0x00}, next[]{0x00, 0x01};
    std::uint8_t out[2]{};
    flash.program(0, first, 2);
    EXPECT_THROW(flash.program(0, next, 2), std::logic_error);
    flash.read(0, out, 2);
    EXPECT_EQ(out[0], 0xf0);
    flash.erase_sector(0);
    flash.read(0, out, 2);
    EXPECT_EQ(out[0], 0xff);
    EXPECT_EQ(out[1], 0xff);
    flash.program(0, next, 2);
    EXPECT_EQ(flash.elapsed_us(), 54u);
}

TEST(Flash, CutPreservesOnlyProgrammedPrefix) {
    SimFlash flash;
    const std::uint8_t data[]{1, 2, 3};
    std::uint8_t out[3]{};
    flash.cut_after(2);
    EXPECT_THROW(flash.program(0, data, 3), PowerLoss);
    EXPECT_THROW(flash.read(0, out, 3), PowerLoss);
    EXPECT_THROW(flash.erase_sector(0), PowerLoss);
    flash.power_cycle();
    flash.read(0, out, 3);
    EXPECT_EQ(out[0], 1);
    EXPECT_EQ(out[1], 2);
    EXPECT_EQ(out[2], 0xff);
}

TEST(Journal, RejectsPartialFirstRecord) {
    SimFlash flash;
    Journal journal(flash);
    EXPECT_FALSE(journal.latest());
    flash.cut_after(915);
    EXPECT_THROW(journal.append({0, 100, {}}), PowerLoss);
    flash.power_cycle();
    EXPECT_FALSE(journal.latest());
    journal.append({0, 100, {}});
    ASSERT_TRUE(journal.latest());
    EXPECT_EQ(journal.latest()->sequence, 0u);
}

TEST(Journal, RecoversAtEveryProgramByteBoundaryIncludingSectorReuse) {
    SimFlash initial;
    Journal seed(initial);
    seed.append({1, 100, {}});
    seed.append({2, 200, {}});
    EXPECT_EQ(initial.elapsed_us(), 2u * (45000u + 5u * 700u));
    CrashRecord third{3, 400, {}};
    third.samples.back() = {-2000, 9, 0};
    for (std::size_t cut = 0; cut <= record_size; ++cut) {
        SCOPED_TRACE(cut);
        auto flash = initial;
        flash.cut_after(cut);
        if (cut < record_size) {
            EXPECT_THROW(Journal(flash).append(third), PowerLoss);
        } else {
            Journal(flash).append(third);
        }
        flash.power_cycle();
        const auto recovered = Journal(flash).latest();
        ASSERT_TRUE(recovered);
        const CrashRecord previous{2, 200, {}};
        EXPECT_EQ(encode(*recovered), encode(cut == record_size ? third : previous));
    }
}

TEST(Journal, FallsBackAfterBitRotAndRejectsStaleWrites) {
    SimFlash flash;
    Journal journal(flash);
    journal.append({4, 100, {}});
    journal.append({5, 100, {}});
    const auto time = flash.elapsed_us();
    EXPECT_THROW(journal.append({5, 100, {}}), std::invalid_argument);
    EXPECT_THROW(journal.append({1, 100, {}}), std::invalid_argument);
    EXPECT_EQ(flash.elapsed_us(), time);
    flash.flip_bit(SimFlash::sector_size + 42, 3);
    const auto recovered = journal.latest();
    ASSERT_TRUE(recovered);
    EXPECT_EQ(recovered->sequence, 4u);
    flash.flip_bit(0, 0);
    EXPECT_FALSE(journal.latest());
}
}  // namespace
