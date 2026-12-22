#include "pulse/tick.hpp"

namespace pulse {
Wire encode(Tick t) {
    Wire w{};
    put(w.data(), t.seq);
    put(w.data() + 8, t.instrument);
    put(w.data() + 12, t.price);
    put(w.data() + 20, t.qty);
    return w;
}

Tick decode(std::span<const Byte> data) {
    if (data.size() != Wire{}.size()) throw std::invalid_argument("tick length");
    auto p = data.data();
    return {get<u64>(p), get<u32>(p + 8), get<u64>(p + 12), get<u32>(p + 20)};
}
}  // namespace pulse
