#include "pulse/blocking.hpp"
#include "pulse/child.hpp"
#include "pulse/notify.hpp"
#include "pulse/region.hpp"
#include "pulse/spsc.hpp"
#include "check.hpp"
#include <iostream>
#include <new>

using namespace pulse;
namespace {
constexpr u64 events = 1000000;

template<bool Locked>
void transfer() {
    using Queue = std::conditional_t<Locked, Blocking<Wire,256>, Spsc<Wire,256>>;
    Region region(sizeof(Queue));
    auto* q = new(region.data()) Queue(256);
    Child child;
    child.start([&]{
        for (u64 i=0; i<events; ++i) {
            if (i % 65536 == 0) usleep(1000);
            Wire w{};
            if constexpr (Locked) {
                CHECK(q->pop(w,3000) == State::ok);
            } else {
                while (!q->try_pop(w)) std::this_thread::yield();
            }
            CHECK(decode(w) == sample(i));
        }
        if constexpr (Locked) {
            Wire end{};
            CHECK(q->pop(end,3000) == State::closed);
        }
    });
    for (u64 i=0;i<events;++i) {
        auto w = encode(sample(i));
        if constexpr (Locked) {
            CHECK(q->push(w,3000) == State::ok);
        } else {
            unsigned spins = 0;
            while (!q->try_push(w)) {
                if (++spins % 4096 == 0) CHECK(!child.done());
                std::this_thread::yield();
            }
        }
    }
    if constexpr (Locked) q->close();
    CHECK(child.finish(Clock::now()+std::chrono::seconds(3)) == 0);
    q->~Queue();
}
}  // namespace

int main() {
    Bell bell(true);
    CHECK(!bell.wait(0));
    bell.signal();
    bell.signal();
    CHECK(bell.wait(50));
    CHECK(!bell.wait(0)); // one counter read consumed two signals
    transfer<true>();
    transfer<false>();
    std::cout << "two independent million-tick process transfers agree with the source\n";
}
