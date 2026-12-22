#include "pulse/region.hpp"
#include "pulse/ring.hpp"
#include "pulse/spsc.hpp"
#include "check.hpp"
#include <thread>
#include <cstring>
#include <iostream>
#include <new>

using namespace pulse;

void mapping() {
    Region map(sizeof(Header) + 5 * sizeof(Wire));
    auto* h = new(map.data()) Header{1, sizeof(Header), 5};
    auto* start = static_cast<Byte*>(map.data());
    expect<std::invalid_argument>([&]{ h->validate(map.size() - 1); });
    h->version = 2;
    expect<std::invalid_argument>([&]{ h->validate(map.size()); });
    h->version = 1;
    Ends ready;
    pid_t pid = fork();
    CHECK(pid >= 0);
    if (pid == 0) {
        ready.tx.reset();
        std::array<Byte,1> token{};
        CHECK(read_frame(ready.rx.get(), token));
        h->validate(map.size());
        for (u64 i = 0; i < h->records; ++i)
            CHECK(decode({start + h->offset + i*24, 24}) == sample(i));
        _exit(0);
    }
    ready.rx.reset();
    for (u64 i = 0; i < h->records; ++i)
        std::memcpy(start + h->offset + i*24, encode(sample(i)).data(), 24);
    write_all(ready.tx.get(), std::array<Byte,1>{1});
    CHECK(reap(pid) == 0);
    if (!map.name().empty()) CHECK(shm_open(map.name().c_str(), O_RDONLY, 0) == -1 && errno == ENOENT);
}

int main() {
    mapping();
    Ring<char,3> q;
    char c;
    CHECK(q.try_push('A') && q.try_push('B') && q.try_push('C') && !q.try_push('D'));
    CHECK(q.try_pop(c) && c == 'A' && q.try_push('D'));
    for (char ch : {'B','C','D'}) CHECK(q.try_pop(c) && c == ch);
    CHECK(!q.try_pop(c));
    Ring<int,1> one;
    for (int i=0; i<10000; ++i) {
        int v;
        CHECK(one.try_push(i) && !one.try_push(i) && one.try_pop(v) && v == i);
    }
    expect<std::invalid_argument>([]{ Spsc<Tick,8> bad(3); });
    Spsc<Tick,8> stream;
    constexpr u64 count = 1000000;
    std::thread producer([&]{
        for (u64 i=0; i<count; ++i)
            while (!stream.try_push(sample(i))) std::this_thread::yield();
    });
    Tick t{};
    for (u64 i=0; i<count; ++i) {
        if (i % 8192 == 0) std::this_thread::sleep_for(std::chrono::microseconds(20));
        while (!stream.try_pop(t)) std::this_thread::yield();
        CHECK(t == sample(i));
    }
    producer.join();
    CHECK(!stream.try_pop(t));
    std::cout << "mapping, ring and 1000000 SPSC records verified\n";
}
