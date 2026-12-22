#include <charconv>
#include <iostream>
#include <string_view>
#include <system_error>

namespace {
constexpr unsigned max_events = 1'000'000;

bool parse_count(std::string_view input, unsigned& count) {
    const auto end = input.data() + input.size();
    const auto result = std::from_chars(input.data(), end, count);
    // A valid numeric prefix alone would also accept "5ticks".
    return result.ec == std::errc{} && result.ptr == end && count >= 1 && count <= max_events;
}

void write_feed(std::ostream& out, unsigned count) {
    out << "seq,symbol,price_ticks,qty\n";
    for (unsigned i = 0; i < count; ++i) {
        const auto price_ticks = 10'000 + i % 3;
        const auto quantity = 10 + i % 2;
        out << i + 1 << ",DEMO," << price_ticks << ',' << quantity << '\n';
    }
}
}  // namespace

int main(int argc, char* argv[]) {
    unsigned count = 5;
    if (argc > 2 || (argc == 2 && !parse_count(argv[1], count))) {
        std::cerr << "usage: pulse_demo [count] (1 to " << max_events << ")\n";
        return 2;
    }

    write_feed(std::cout, count);
    std::cout.flush();
    if (!std::cout) {
        std::cerr << "failed to write feed\n";
        return 1;
    }
    return 0;
}
