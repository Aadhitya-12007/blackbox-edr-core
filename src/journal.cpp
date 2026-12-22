#include "edr/journal.hpp"
#include <algorithm>

namespace edr {

static_assert(record_size <= FlashBackend::sector_size);
static_assert(FlashBackend::sector_size % FlashBackend::page_size == 0);

std::optional<Journal::Entry> Journal::scan() const {
    std::optional<Entry> newest;
    for (std::size_t sector = 0; sector < 2; ++sector) {
        RecordBytes bytes{};
        flash_.read(sector * FlashBackend::sector_size, bytes.data(), bytes.size());
        const auto candidate = decode(bytes);
        if (candidate && (!newest || candidate->sequence > newest->record.sequence)) {
            newest = Entry{sector, *candidate};
        }
    }
    return newest;
}

std::optional<CrashRecord> Journal::latest() const {
    const auto entry = scan();
    if (!entry) return std::nullopt;
    return entry->record;
}

void Journal::append(const CrashRecord& record) {
    const auto bytes = encode(record);
    const auto current = scan();
    if (current && record.sequence <= current->record.sequence) {
        throw std::invalid_argument("sequence must increase without wrapping");
    }
    const auto sector = current ? 1 - current->sector : 0;
    const auto base = sector * FlashBackend::sector_size;
    flash_.erase_sector(sector);

    // Every marker byte differs from erased 0xff. Any interrupted prefix is invalid.
    for (std::size_t pos = marker_size; pos < record_size;) {
        const auto room = FlashBackend::page_size - pos % FlashBackend::page_size;
        const auto count = std::min(room, record_size - pos);
        flash_.program(base + pos, bytes.data() + pos, count);
        pos += count;
    }
    flash_.program(base, bytes.data(), marker_size);
}

}  // namespace edr
