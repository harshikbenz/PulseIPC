#include "pulse/blocking.hpp"
#include "pulse/region.hpp"
#include "check.hpp"
#include <semaphore.h>
#include <new>

using namespace pulse;
using Queue = Blocking<Wire,2>;

void blocked(bool writer) {
    Region mem(sizeof(Queue));
    auto* q = new(mem.data()) Queue(2);
    Wire w{};
    if (writer) {
        CHECK(q->push(w) == State::ok && q->push(w) == State::ok);
        CHECK(q->push(w,5) == State::retry);
    } else CHECK(q->pop(w,5) == State::retry);
    Ends started;
    auto pid = fork();
    CHECK(pid >= 0);
    if (pid == 0) {
        started.rx.reset();
        write_all(started.tx.get(), std::array<Byte,1>{1});
        State s = writer ? q->push(w,3000) : q->pop(w,3000);
        _exit(s == State::closed ? 0 : 1);
    }
    started.tx.reset();
    std::array<Byte,1> token{};
    CHECK(read_frame(started.rx.get(), token));
    usleep(20000);
    q->close();
    CHECK(!reap(pid));
    if (writer) CHECK(q->pop(w) == State::ok && q->pop(w) == State::ok);
    CHECK(q->pop(w) == State::closed);
    q->~Queue();
}

// One-slot variant. Each successful wait transfers exclusive use of the slot.
struct Mailbox { sem_t space, data; Wire slot; };

int main() {
    blocked(false);
    blocked(true);
    Region mem(sizeof(Mailbox));
    auto* box = new(mem.data()) Mailbox{};
    CHECK(!sem_init(&box->space,1,1) && !sem_init(&box->data,1,0));
    auto pid = fork();
    CHECK(pid >= 0);
    if (!pid) {
        for (unsigned i=0;i<500;++i) {
            CHECK(!sem_wait(&box->data));
            CHECK(decode(box->slot) == sample(i));
            CHECK(!sem_post(&box->space));
        }
        _exit(0);
    }
    for (unsigned i=0;i<500;++i) {
        CHECK(!sem_wait(&box->space));
        box->slot = encode(sample(i));
        CHECK(!sem_post(&box->data));
    }
    CHECK(!reap(pid));
    CHECK(!sem_destroy(&box->data) && !sem_destroy(&box->space));
}
