#pragma once
#include "pulse/posix.hpp"
#ifdef __linux__
#include <sys/eventfd.h>
#include <sys/epoll.h>
#endif

namespace pulse {
// The event count is a hint. A single wakeup can cover several publications.
class Bell {
    Fd event_, poll_;
public:
    explicit Bell(bool enabled) {
        if (!enabled) return;
#ifdef __linux__
        event_ = Fd(eventfd(0, EFD_CLOEXEC | EFD_NONBLOCK));
        if (event_.get() < 0) fail("eventfd");
        poll_ = Fd(epoll_create1(EPOLL_CLOEXEC));
        if (poll_.get() < 0) fail("epoll_create1");
        epoll_event e{};
        e.events = EPOLLIN;
        e.data.fd = event_.get();
        if (epoll_ctl(poll_.get(), EPOLL_CTL_ADD, event_.get(), &e)) fail("epoll_ctl");
#else
        throw std::invalid_argument("event mode requires Linux");
#endif
    }
    void signal() const {
#ifdef __linux__
        if (event_.get() < 0) return;
        while (eventfd_write(event_.get(), 1)) {
            if (errno == EAGAIN) return; // counter already readable
            if (errno != EINTR) fail("eventfd_write");
        }
#endif
    }
    bool wait(int timeout_ms) const {
#ifdef __linux__
        epoll_event e{};
        int n;
        do { n = epoll_wait(poll_.get(), &e, 1, timeout_ms); } while (n < 0 && errno == EINTR);
        if (n < 0) fail("epoll_wait");
        if (!n) return false;
        eventfd_t count;
        while (eventfd_read(event_.get(), &count)) {
            if (errno == EAGAIN) return false;
            if (errno != EINTR) fail("eventfd_read");
        }
        return true;
#else
        (void)timeout_ms;
        return false;
#endif
    }
};
}  // namespace pulse
