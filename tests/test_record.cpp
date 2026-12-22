#include "edr/crash_record.hpp"
#include <gtest/gtest.h>

namespace {
using namespace edr;

TEST(Record, MatchesMpeg2CheckVector) {
    const std::uint8_t input[] = {'1','2','3','4','5','6','7','8','9'};
    EXPECT_EQ(crc32_mpeg2(input, sizeof(input)), 0x0376e6e7u);
    EXPECT_EQ(crc32_mpeg2(nullptr, 0), 0xffffffffu);
}

TEST(Record, UsesExplicitLittleEndianLayout) {
    CrashRecord record{0x12345678, 100, {}};
    record.samples.front() = {-32768, 32767, -1};
    record.samples.back() = {42, -43, 44};
    const auto bytes = encode(record);
    const std::uint8_t prefix[] = {
        'B','E','D','R',1,99,100,0,0x78,0x56,0x34,0x12,0,128,255,127,255,255
    };
    ASSERT_EQ(bytes.size(), 916u);
    for (std::size_t i = 0; i < sizeof(prefix); ++i) EXPECT_EQ(bytes[i], prefix[i]);
    const auto decoded = decode(bytes);
    ASSERT_TRUE(decoded);
    EXPECT_EQ(decoded->samples.front().x_mg, -32768);
    EXPECT_EQ(decoded->samples.back().y_mg, -43);
    EXPECT_EQ(encode(*decoded), bytes);
}

TEST(Record, DetectsEverySingleBitFlip) {
    auto bytes = encode({7, 400, {}});
    for (auto& byte : bytes) {
        for (unsigned bit = 0; bit < 8; ++bit) {
            const auto mask = static_cast<std::uint8_t>(1u << bit);
            byte ^= mask;
            ASSERT_FALSE(decode(bytes));
            byte ^= mask;
        }
    }
}

TEST(Record, RejectsInvalidFieldsEvenWhenRechecksummed) {
    EXPECT_THROW(encode({0, 0, {}}), std::invalid_argument);
    for (auto field : {0, 4, 5, 6}) {
        auto bytes = encode({1, 100, {}});
        bytes[field] = 0;
        const auto crc = crc32_mpeg2(bytes.data(), crc_offset);
        for (unsigned i = 0; i < 4; ++i) {
            bytes[crc_offset + i] = static_cast<std::uint8_t>(crc >> (8 * i));
        }
        EXPECT_FALSE(decode(bytes));
    }
}
}  // namespace
