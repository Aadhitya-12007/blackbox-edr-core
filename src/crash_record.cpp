#include "edr/crash_record.hpp"
#include <algorithm>

namespace edr {
namespace {

constexpr std::array<std::uint8_t, marker_size> magic{'B', 'E', 'D', 'R'};
constexpr std::uint8_t version = 1;

void put_le(RecordBytes& bytes, std::size_t offset, std::uint32_t value, unsigned width) {
    for (unsigned i = 0; i < width; ++i) {
        bytes[offset + i] = static_cast<std::uint8_t>(value >> (8 * i));
    }
}

std::uint32_t get_le(const RecordBytes& bytes, std::size_t offset, unsigned width) {
    std::uint32_t value = 0;
    for (unsigned i = 0; i < width; ++i) {
        value |= static_cast<std::uint32_t>(bytes[offset + i]) << (8 * i);
    }
    return value;
}

std::int16_t axis(const RecordBytes& bytes, std::size_t offset) {
    const auto value = static_cast<std::int32_t>(get_le(bytes, offset, 2));
    return static_cast<std::int16_t>(value < 32768 ? value : value - 65536);
}

}  // namespace

std::uint32_t crc32_mpeg2(const std::uint8_t* bytes, std::size_t length) {
    std::uint32_t crc = 0xffffffffu;
    for (std::size_t i = 0; i < length; ++i) {
        crc ^= static_cast<std::uint32_t>(bytes[i]) << 24;
        for (int bit = 0; bit < 8; ++bit) {
            crc = (crc << 1) ^ ((crc & 0x80000000u) ? 0x04c11db7u : 0u);
        }
    }
    return crc;
}

RecordBytes encode(const CrashRecord& record) {
    if (record.rate_hz == 0) throw std::invalid_argument("zero sample rate");
    RecordBytes bytes{};
    std::copy(magic.begin(), magic.end(), bytes.begin());
    bytes[4] = version;
    bytes[5] = trigger_index;
    put_le(bytes, 6, record.rate_hz, 2);
    put_le(bytes, 8, record.sequence, 4);
    std::size_t offset = header_size;
    for (const auto& sample : record.samples) {
        for (const auto value : {sample.x_mg, sample.y_mg, sample.z_mg}) {
            put_le(bytes, offset, static_cast<std::uint16_t>(value), 2);
            offset += 2;
        }
    }
    put_le(bytes, crc_offset, crc32_mpeg2(bytes.data(), crc_offset), 4);
    return bytes;
}

std::optional<CrashRecord> decode(const RecordBytes& bytes) {
    if (!std::equal(magic.begin(), magic.end(), bytes.begin()) ||
        bytes[4] != version || bytes[5] != trigger_index ||
        get_le(bytes, crc_offset, 4) != crc32_mpeg2(bytes.data(), crc_offset)) {
        return std::nullopt;
    }
    const auto rate = static_cast<std::uint16_t>(get_le(bytes, 6, 2));
    if (rate == 0) return std::nullopt;
    CrashRecord result{get_le(bytes, 8, 4), rate, {}};
    std::size_t offset = header_size;
    for (auto& sample : result.samples) {
        sample = {axis(bytes, offset), axis(bytes, offset + 2), axis(bytes, offset + 4)};
        offset += 6;
    }
    return result;
}

}  // namespace edr
