#pragma once

#include "edr/impact_fsm.hpp"
#include <optional>

namespace edr {

struct CrashRecord {
    std::uint32_t sequence;
    std::uint16_t rate_hz;
    Window samples;
};

inline constexpr std::size_t marker_size = 4;
inline constexpr std::size_t header_size = 12;
inline constexpr std::size_t crc_offset = header_size + 6 * sample_count;
inline constexpr std::size_t record_size = crc_offset + 4;
static_assert(record_size == 916);
using RecordBytes = std::array<std::uint8_t, record_size>;

std::uint32_t crc32_mpeg2(const std::uint8_t* bytes, std::size_t length);
RecordBytes encode(const CrashRecord& record);
std::optional<CrashRecord> decode(const RecordBytes& bytes);

}  // namespace edr
