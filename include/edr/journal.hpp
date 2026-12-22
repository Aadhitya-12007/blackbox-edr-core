#pragma once

#include "edr/crash_record.hpp"
#include "edr/flash_backend.hpp"

namespace edr {

class Journal {
public:
    explicit Journal(FlashBackend& flash) : flash_(flash) {}
    void append(const CrashRecord& record);
    std::optional<CrashRecord> latest() const;

private:
    struct Entry {
        std::size_t sector;
        CrashRecord record;
    };
    std::optional<Entry> scan() const;
    FlashBackend& flash_;
};

}  // namespace edr
