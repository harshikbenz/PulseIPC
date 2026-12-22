#include "pulse/reactor.hpp"
#include "pulse/multicast.hpp"
#include "check.hpp"
#include <sys/eventfd.h>
#include <iostream>

using namespace pulse;
using namespace std::chrono_literals;

int main() {
    Reactor reactor;
    Fd event(eventfd(0,EFD_NONBLOCK|EFD_CLOEXEC));
    CHECK(event.get()>=0);
    int wakes=0;
    u64 id=0;
    id=reactor.watch(event.get(),[&](u32 flags){
        eventfd_t n=0;
        CHECK((flags&EPOLLIN) && eventfd_read(event.get(),&n)==0 && n==2);
        ++wakes;
        reactor.remove(id);
    });
    expect<std::system_error>([&]{ reactor.watch(event.get(),[](u32){}); });
    CHECK(reactor.once(0)==0);
    CHECK(eventfd_write(event.get(),2)==0 && reactor.once(1000)==1);
    CHECK(eventfd_write(event.get(),1)==0 && reactor.once(0)==0 && wakes==1);
    auto t=timer(5ms,false);
    bool fired=false;
    auto token=reactor.watch(t.get(),[&](u32){
        u64 n;
        CHECK(read(t.get(),&n,sizeof(n))==sizeof(n) && n==1);
        fired=true;
    });
    CHECK(reactor.once(1500)==1 && fired);
    reactor.remove(token);
    Multicast group;
    Wire slot{};
    CHECK(!group.receive(slot));
    unsigned bad=0, good=0;
    reactor.watch(group.fd(),[&](u32){
        try {
            if (group.receive(slot)) ++good;
        } catch (const std::runtime_error& e) {
            if (std::string_view(e.what())!="bad datagram size") throw;
            ++bad;
        }
    });
    group.send(std::array<Byte,23>{});
    group.send(std::array<Byte,25>{});
    group.send(encode(sample(0)));
    for (int i=0;i<3;++i) CHECK(reactor.once(1000)==1);
    CHECK(bad==2 && good==1 && decode(slot)==sample(0));
    std::cout << "self-removal, timer and loopback datagram framing verified\n";
}
