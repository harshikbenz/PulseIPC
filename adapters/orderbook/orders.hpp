#pragma once
#include "pulse/tick.hpp"
#include "lob/commands.hpp"
#include <limits>

namespace orders {
using namespace pulse;
enum class Action : Byte { add = 1, cancel = 2 };

struct Order {
    Action action;
    Byte side; // 1 buy, 2 sell, 0 for cancels
    u32 participant;
    u64 id, price, qty;
    bool operator==(const Order&) const = default;
};

using Packet = std::array<Byte,32>;

inline void validate(Order o) {
    if (!o.id || !o.participant) throw std::invalid_argument("missing order identity");
    if (o.action == Action::cancel) {
        if (o.side || o.qty || o.price) throw std::invalid_argument("noncanonical cancel");
    } else if (o.action != Action::add || (o.side != 1 && o.side != 2) ||
               !o.price || !o.qty || o.price > INT64_MAX || o.qty > INT64_MAX) {
        throw std::invalid_argument("invalid limit order");
    }
}

inline Packet pack(Order o) {
    validate(o);
    Packet p{1,static_cast<Byte>(o.action),o.side,0};
    put(p.data()+4,o.participant);
    put(p.data()+8,o.id);
    put(p.data()+16,o.price);
    put(p.data()+24,o.qty);
    return p;
}

inline Order unpack(std::span<const Byte> p) {
    if (p.size()!=32 || p[0]!=1 || p[3]!=0) throw std::invalid_argument("order header");
    Order o{static_cast<Action>(p[1]),p[2],get<u32>(p.data()+4),
            get<u64>(p.data()+8),get<u64>(p.data()+16),get<u64>(p.data()+24)};
    validate(o);
    return o;
}

inline lob::Command command(Order o) {
    validate(o);
    if (o.action==Action::cancel) return lob::Cancel{o.participant,o.id};
    return lob::NewOrder{o.participant,o.id,o.side==1 ? lob::Side::Buy : lob::Side::Sell,
                         lob::OrderType::Limit,lob::Tif::Gtc,false,
                         static_cast<lob::Price>(o.price),static_cast<lob::Qty>(o.qty)};
}
}  // namespace orders
