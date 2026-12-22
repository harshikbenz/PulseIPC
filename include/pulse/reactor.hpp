#pragma once
#ifdef __linux__
#include "pulse/posix.hpp"
#include <sys/epoll.h>
#include <sys/timerfd.h>
#include <chrono>
#include <functional>
#include <memory>
#include <unordered_map>

namespace pulse {
// Single-threaded dispatch. File descriptors belong to the caller, who
// unregisters before close. Tokens keep stale events from reaching reused fds.
class Reactor {
    using Handler=std::function<void(u32)>;
    struct Watch { int fd; std::shared_ptr<Handler> fn; };
    Fd epoll_{epoll_create1(EPOLL_CLOEXEC)};
    std::unordered_map<u64, Watch> watches_;
    u64 next_=1;
public:
    Reactor() {
        if (epoll_.get()<0) fail("epoll_create1");
    }
    u64 watch(int fd, Handler fn, u32 interest=EPOLLIN) {
        if (!fn) throw std::invalid_argument("empty handler");
        auto id=next_++;
        watches_.emplace(id,Watch{fd,std::make_shared<Handler>(std::move(fn))});
        epoll_event e{};
        e.events=interest;
        e.data.u64=id;
        if (epoll_ctl(epoll_.get(),EPOLL_CTL_ADD,fd,&e)) {
            int error=errno;
            watches_.erase(id);
            fail("register fd",error);
        }
        return id;
    }
    void remove(u64 id) {
        auto it=watches_.find(id);
        if (it==watches_.end()) return;
        if (epoll_ctl(epoll_.get(),EPOLL_CTL_DEL,it->second.fd,nullptr))
            fail("unregister fd");
        watches_.erase(it);
    }
    int once(int timeout_ms) {
        epoll_event events[16]{};
        int n=epoll_wait(epoll_.get(),events,16,timeout_ms);
        if (n<0 && errno==EINTR) return 0;
        if (n<0) fail("epoll_wait");
        int dispatched=0;
        for (int i=0;i<n;++i) {
            const u64 id=events[i].data.u64;
            auto it=watches_.find(id);
            if (it==watches_.end()) continue;
            auto callback=it->second.fn; // keep alive through self-removal
            (*callback)(events[i].events);
            ++dispatched;
        }
        return dispatched;
    }
};

inline Fd timer(std::chrono::milliseconds interval, bool periodic) {
    if (interval.count()<=0) throw std::invalid_argument("timer interval");
    Fd fd(timerfd_create(CLOCK_MONOTONIC,TFD_CLOEXEC|TFD_NONBLOCK));
    if (fd.get()<0) fail("timerfd_create");
    itimerspec spec{};
    spec.it_value.tv_sec=interval.count()/1000;
    spec.it_value.tv_nsec=interval.count()%1000*1000000;
    if (periodic) spec.it_interval=spec.it_value;
    if (timerfd_settime(fd.get(),0,&spec,nullptr)) fail("timerfd_settime");
    return fd;
}
}  // namespace pulse
#endif
