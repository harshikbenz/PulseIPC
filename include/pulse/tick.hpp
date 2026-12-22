#pragma once
#include <array>
#include <cstdint>
#include <span>
#include <stdexcept>

namespace pulse {
using u64 = std::uint64_t;
using u32 = std::uint32_t;
using Byte = std::uint8_t;

struct Tick {
    u64 seq;
    u32 instrument;
    u64 price;
    u32 qty;
    bool operator==(const Tick&) const = default;
};

constexpr Tick sample(u64 i) {
    return {i + 1, 1, 10000 + i % 3, static_cast<u32>(10 + i % 2)};
}

template<class U>
constexpr void put(Byte* dst, U value) {
    for (unsigned i = 0; i < sizeof(U); ++i)
        dst[i] = static_cast<Byte>(value >> (8 * i));
}

template<class U>
constexpr U get(const Byte* src) {
    U value = 0;
    for (unsigned i = 0; i < sizeof(U); ++i)
        value |= U(src[i]) << (8 * i);
    return value;
}

using Wire = std::array<Byte, 24>;
Wire encode(Tick tick);
Tick decode(std::span<const Byte> data);
}  // namespace pulse
