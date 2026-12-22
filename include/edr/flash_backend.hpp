#pragma once

#include <cstddef>
#include <cstdint>

namespace edr {

// The journal reserves sectors 0 and 1. Addresses are byte offsets.
class FlashBackend {
public:
    static constexpr std::size_t sector_size = 4096;
    static constexpr std::size_t page_size = 256;
    virtual ~FlashBackend() = default;
    virtual void read(std::size_t address, std::uint8_t* out, std::size_t count) const = 0;
    virtual void erase_sector(std::size_t sector) = 0;
    virtual void program(std::size_t address, const std::uint8_t* data, std::size_t count) = 0;
};

}  // namespace edr
