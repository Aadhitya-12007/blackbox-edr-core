#pragma once

#include "edr/flash_backend.hpp"
#include <array>
#include <optional>
#include <stdexcept>

namespace edr {

struct FlashTiming {
    std::uint32_t erase_us = 45000;
    std::uint32_t program_us = 700;
};

class PowerLoss : public std::runtime_error {
public:
    PowerLoss() : std::runtime_error("flash power lost") {}
};

class SimFlash final : public FlashBackend {
public:
    static constexpr std::size_t capacity = 2 * sector_size;
    explicit SimFlash(FlashTiming timing = {});
    void read(std::size_t address, std::uint8_t* out, std::size_t count) const override;
    void erase_sector(std::size_t sector) override;
    void program(std::size_t address, const std::uint8_t* data, std::size_t count) override;

    std::uint64_t elapsed_us() const { return elapsed_; }
    void cut_after(std::size_t bytes);
    void power_cycle();
    void flip_bit(std::size_t address, unsigned bit);

private:
    void check_range(std::size_t address, std::size_t count) const;
    std::array<std::uint8_t, capacity> memory_;
    FlashTiming timing_;
    std::uint64_t elapsed_ = 0;
    bool powered_ = true;
    std::optional<std::size_t> budget_;
};

}  // namespace edr
