#include "orders.hpp"
#include "lob/reference_book.hpp"
#include "pulse/child.hpp"
#include <iostream>
#include <vector>

using namespace orders;

namespace {
struct Sink {
    std::vector<lob::Event> events;
    void on_event(const lob::Event& e) { events.push_back(e); }
};
void require(bool ok) {
    if (!ok) throw std::runtime_error("order book replay mismatch");
}
template<class F> void reject(F f) {
    try { f(); } catch (const std::invalid_argument&) { return; }
    throw std::runtime_error("bad order accepted");
}
}  // namespace

int main() try {
    const std::array<Order,6> feed{{
        {Action::add,1,1,1,100,10},
        {Action::add,2,2,1,100,4},
        {Action::add,1,1,2,99,8},
        {Action::cancel,0,1,1,0,0},
        {Action::add,2,2,2,101,7},
        {Action::cancel,0,2,2,0,0},
    }};
    auto bad = pack(feed[0]);
    bad[0] = 2;
    reject([&]{ unpack(bad); });
    reject([&]{ unpack(std::span(bad).first(31)); });
    reject([]{ pack({Action::cancel,1,1,1,0,0}); });
    reject([]{ pack({Action::add,2,1,1,UINT64_MAX,1}); });

    signal(SIGPIPE,SIG_IGN);
    Ends pipe;
    Child publisher;
    publisher.start([&]{
        pipe.rx.reset();
        for (auto o : feed) write_all(pipe.tx.get(),pack(o));
    });
    pipe.tx.reset();

    lob::ReferenceBook direct(lob::EngineConfig{}), received(lob::EngineConfig{});
    Sink a,b;
    Packet p{};
    u64 seq=0;
    for (auto o : feed) {
        require(read_frame(pipe.rx.get(),p));
        auto decoded = unpack(p);
        require(decoded == o);
        ++seq;
        direct.apply({seq,static_cast<lob::TimeNs>(seq),command(o)},a);
        received.apply({seq,static_cast<lob::TimeNs>(seq),command(decoded)},b);
        require(a.events == b.events && direct.snapshot() == received.snapshot());
        require(!received.check_invariants().has_value());
        auto top = received.top();
        if (seq == 2) require(top.bid_price == 100 && top.bid_qty == 6 && !top.ask_qty);
        if (seq == 4) require(top.bid_price == 99 && top.bid_qty == 8);
        std::cout << "seq=" << seq << " bid=" << top.bid_qty << '@' << top.bid_price
                  << " ask=" << top.ask_qty << '@' << top.ask_price << '\n';
    }
    require(!read_frame(pipe.rx.get(),p));
    require(publisher.finish(Clock::now()+std::chrono::seconds(2)) == 0);
    unsigned trades=0;
    for (const auto& e : b.events) {
        require(e.type != lob::EventType::Reject);
        if (e.type == lob::EventType::Trade) {
            require(e.qty == 4 && e.price == 100);
            ++trades;
        }
    }
    require(trades==1 && received.live_orders()==1 && !received.top().ask_qty);
    std::cout << "Direct and pipe events, trades and snapshots agree\n";
} catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
}
