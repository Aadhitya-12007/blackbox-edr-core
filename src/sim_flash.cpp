#include "edr/sim_flash.hpp"
#include <algorithm>

namespace edr {

SimFlash::SimFlash(FlashTiming timing) : timing_(timing) {
    memory_.fill(0xff);
}

void SimFlash::check_range(std::size_t address, std::size_t count) const {
    if (!powered_) throw PowerLoss();
    if (address >= capacity || count == 0 || count > capacity - address) {
        throw std::out_of_range("invalid flash range");
    }
}

void SimFlash::read(std::size_t address, std::uint8_t* out, std::size_t count) const {
    check_range(address, count);
    if (!out) throw std::invalid_argument("null read buffer");
    std::copy_n(memory_.data() + address, count, out);
}

void SimFlash::erase_sector(std::size_t sector) {
    if (!powered_) throw PowerLoss();
    if (sector >= capacity / sector_size) throw std::out_of_range("invalid sector");
    std::fill_n(memory_.data() + sector * sector_size, sector_size, std::uint8_t{0xff});
    elapsed_ += timing_.erase_us;
}

void SimFlash::program(std::size_t address, const std::uint8_t* data, std::size_t count) {
    check_range(address, count);
    if (!data || count > page_size - address % page_size) {
        throw std::invalid_argument("invalid page program");
    }
    // Reject the whole request before mutating any byte on a NOR rule violation.
    for (std::size_t i = 0; i < count; ++i) {
        if ((memory_[address + i] & data[i]) != data[i]) {
            throw std::logic_error("erase required for a zero-to-one transition");
        }
    }

    elapsed_ += timing_.program_us;
    for (std::size_t i = 0; i < count; ++i) {
        if (budget_ && *budget_ == 0) {
            powered_ = false;
            throw PowerLoss();
        }
        memory_[address + i] &= data[i];
        if (budget_) --*budget_;
    }
}

void SimFlash::cut_after(std::size_t bytes) {
    if (!powered_) throw PowerLoss();
    budget_ = bytes;
}

void SimFlash::power_cycle() {
    powered_ = true;
    budget_.reset();
}

void SimFlash::flip_bit(std::size_t address, unsigned bit) {
    check_range(address, 1);
    if (bit > 7) throw std::out_of_range("invalid bit index");
    memory_[address] ^= static_cast<std::uint8_t>(1u << bit);
}

}  // namespace edr
