#include "edr/journal.hpp"
#include "edr/sim_flash.hpp"

#include <charconv>
#include <cstdio>
#include <fstream>
#include <iostream>
#include <string>
#include <string_view>

namespace {
using namespace edr;
using namespace std::literals;

constexpr auto usage =
    "edr demo OUTPUT.edr [--cut-after 0..916 | --flip-bit 0..7327]\n"
    "edr capture INPUT.csv OUTPUT.edr [--rate 1..65535]\n"
    "edr verify INPUT.edr\n";

int number(std::string_view text, int minimum, int maximum) {
    int value{};
    const auto end = text.data() + text.size();
    const auto parsed = std::from_chars(text.data(), end, value);
    if (parsed.ec != std::errc{} || parsed.ptr != end || value < minimum || value > maximum) {
        throw std::invalid_argument("invalid integer or value outside allowed range");
    }
    return value;
}

void describe(const CrashRecord& record) {
    std::cout << "sequence=" << record.sequence << " rate_hz=" << record.rate_hz
              << " samples=" << sample_count << " trigger_index=" << trigger_index << '\n';
}

void save(const char* path, const CrashRecord& record) {
    const auto bytes = encode(record);
    // Exclusive create protects input files and existing evidence from overwrites.
#ifdef _MSC_VER
    std::FILE* file = nullptr;
    fopen_s(&file, path, "wbx");
#else
    std::FILE* file = std::fopen(path, "wbx");
#endif
    if (!file) throw std::runtime_error("cannot create output (already exists or unavailable)");
    const auto written = std::fwrite(bytes.data(), 1, bytes.size(), file);
    if (std::fclose(file) != 0 || written != bytes.size()) {
        throw std::runtime_error("incomplete output write");
    }
    describe(record);
}

void verify(const char* path) {
    std::ifstream input(path, std::ios::binary);
    if (!input) throw std::runtime_error("cannot open input");
    RecordBytes bytes{};
    if (!input.read(reinterpret_cast<char*>(bytes.data()), bytes.size()) ||
        input.peek() != std::char_traits<char>::eof() || input.bad()) {
        throw std::runtime_error("expected exactly 916 bytes");
    }
    const auto record = decode(bytes);
    if (!record) throw std::runtime_error("invalid header or CRC mismatch");
    std::cout << "crc=ok ";
    describe(*record);
}

CrashRecord synthetic(std::uint32_t sequence, std::int16_t peak) {
    ImpactFsm fsm;
    for (int i = 0; i < 180; ++i) {
        const auto vibration = static_cast<std::int16_t>((i % 20 - 10) * 7);
        fsm.push({vibration, 25, 1000});
    }
    fsm.push({peak, -600, 1100});
    int rebound = -1800;
    for (std::size_t i = 0; i < post_count; ++i) {
        fsm.push({static_cast<std::int16_t>(rebound),
                  static_cast<std::int16_t>(-rebound / 3), 1000});
        rebound = -rebound * 7 / 8;
    }
    return {sequence, 100, fsm.window()};
}

void demo(const char* output, std::string_view fault, std::string_view value) {
    SimFlash flash;
    Journal journal(flash);
    journal.append(synthetic(1, 3200));
    if (fault == "--cut-after") {
        flash.cut_after(static_cast<std::size_t>(number(value, 0, record_size)));
    }
    try {
        journal.append(synthetic(2, 4100));
    } catch (const PowerLoss&) {
        std::cout << "power_loss_after_bytes=" << value << '\n';
    }
    if (fault == "--flip-bit") {
        const auto bit = static_cast<unsigned>(number(value, 0, record_size * 8 - 1));
        flash.flip_bit(SimFlash::sector_size + bit / 8, bit % 8);
        std::cout << "flipped_bit=" << bit << '\n';
    }
    flash.power_cycle();
    const auto recovered = Journal(flash).latest();
    if (!recovered) throw std::runtime_error("no valid record after restart");
    std::cout << "flash_us=" << flash.elapsed_us() << ' ';
    save(output, *recovered);
}

Sample parse_row(std::string_view line) {
    const auto axis = [](std::string_view field) {
        return static_cast<std::int16_t>(number(field, -32768, 32767));
    };
    const auto first = line.find(',');
    const auto second = line.find(',', first == line.npos ? 0 : first + 1);
    if (first == line.npos || second == line.npos) {
        throw std::invalid_argument("expected three columns");
    }
    return {axis(line.substr(0, first)), axis(line.substr(first + 1, second - first - 1)),
            axis(line.substr(second + 1))};
}

void capture(const char* input_path, const char* output, std::uint16_t rate) {
    std::ifstream input(input_path);
    if (!input) throw std::runtime_error("cannot open CSV");
    ImpactFsm fsm;
    std::string line;
    std::size_t row = 0;
    while (std::getline(input, line)) {
        ++row;
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (row == 1 && line == "x_mg,y_mg,z_mg") continue;
        try {
            fsm.push(parse_row(line));
        } catch (const std::invalid_argument& error) {
            throw std::invalid_argument("CSV row " + std::to_string(row) + ": " + error.what());
        }
        if (fsm.state() == ImpactFsm::State::ready) {
            save(output, {1, rate, fsm.window()});
            return;
        }
    }
    if (input.bad()) throw std::runtime_error("CSV read failed");
    throw std::runtime_error("input ended without a complete capture");
}
}  // namespace

int main(int argc, char** argv) {
    try {
        const std::string_view command = argc > 1 ? argv[1] : "";
        if (argc == 2 && command == "--help") {
            std::cout << usage;
        } else if (command == "verify" && argc == 3) {
            verify(argv[2]);
        } else if (command == "demo" && argc == 3) {
            demo(argv[2], {}, {});
        } else if (command == "demo" && argc == 5 &&
                   (argv[3] == "--cut-after"sv || argv[3] == "--flip-bit"sv)) {
            demo(argv[2], argv[3], argv[4]);
        } else if (command == "capture" && (argc == 4 || (argc == 6 && argv[4] == "--rate"sv))) {
            const auto rate = argc == 6 ? number(argv[5], 1, 65535) : 100;
            capture(argv[2], argv[3], static_cast<std::uint16_t>(rate));
        } else {
            std::cerr << usage;
            return 2;
        }
    } catch (const std::exception& error) {
        std::cerr << "edr: " << error.what() << '\n';
        return 1;
    }
    return 0;
}
