#include "pulse/spsc.hpp"
#include "pulse/region.hpp"
#include "pulse/child.hpp"
#include "check.hpp"
#include <iostream>

using namespace pulse;
struct Payload {
    u64 number=0;
    Payload()=default;
    Payload(const Payload&)=delete;
    Payload& operator=(const Payload&)=delete;
};

int main() {
    Spsc<Payload,1> single;
    CHECK(!single.try_produce([](Payload& p){p.number=7; return false;}));
    CHECK(!single.try_consume([](const Payload&){ CHECK(false); }));
    expect<std::runtime_error>([&]{
        single.try_produce([](Payload&) -> bool { throw std::runtime_error("cancel"); });
    });
    Payload* address=nullptr;
    CHECK(single.try_produce([&](Payload& p){address=&p; p.number=8; return true;}));
    CHECK(!single.try_produce([](Payload&){ CHECK(false); return true; }));
    expect<std::runtime_error>([&]{
        single.try_consume([](const Payload&){throw std::runtime_error("try again");});
    });
    CHECK(single.try_consume([&](const Payload& p){CHECK(&p==address && p.number==8);}));

    using Queue=Spsc<Payload,16>;
    Region region(sizeof(Queue));
    auto* q=new(region.data()) Queue;
    Child consumer;
    consumer.start([&]{
        for (u64 i=1;i<=100000;++i) {
            while (!q->try_consume([&](const Payload& p){CHECK(p.number==i);}))
                std::this_thread::yield();
        }
    });
    for (u64 i=1;i<=100000;++i) {
        while (!q->try_produce([&](Payload& p){p.number=i; return true;})) {
            CHECK(!consumer.done());
            std::this_thread::yield();
        }
    }
    CHECK(consumer.finish(Clock::now()+std::chrono::seconds(3))==0);
    q->~Queue();
    std::cout << "100000 noncopyable payloads exchanged through shared slots\n";
}
