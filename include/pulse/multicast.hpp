#pragma once
#ifdef __linux__
#include "pulse/posix.hpp"
#include <arpa/inet.h>
#include <netinet/in.h>

namespace pulse {
// A local lab feed. The kernel chooses a free port. A TTL of zero and an
// explicit loopback interface keep the datagrams on this machine.
class Multicast {
    Fd rx_,tx_;
    sockaddr_in group_{};

    template<class T>
    static void option(int fd, int key, const T& value) {
        if (setsockopt(fd,IPPROTO_IP,key,&value,sizeof(value))) fail("multicast option");
    }
public:
    Multicast() : rx_(socket(AF_INET,SOCK_DGRAM|SOCK_NONBLOCK|SOCK_CLOEXEC,0)),
                  tx_(socket(AF_INET,SOCK_DGRAM|SOCK_NONBLOCK|SOCK_CLOEXEC,0)) {
        if (rx_.get()<0 || tx_.get()<0) fail("multicast socket");
        in_addr local{htonl(INADDR_LOOPBACK)};
        group_.sin_family=AF_INET;
        if (inet_pton(AF_INET,"239.255.42.19",&group_.sin_addr)!=1)
            throw std::invalid_argument("multicast group");
        if (bind(rx_.get(),reinterpret_cast<sockaddr*>(&group_),sizeof(group_)))
            fail("multicast bind");
        socklen_t len=sizeof(group_);
        if (getsockname(rx_.get(),reinterpret_cast<sockaddr*>(&group_),&len))
            fail("multicast port");
        option(rx_.get(),IP_MULTICAST_ALL,0);
        option(rx_.get(),IP_ADD_MEMBERSHIP,ip_mreq{group_.sin_addr,local});
        option(tx_.get(),IP_MULTICAST_IF,local);
        option(tx_.get(),IP_MULTICAST_LOOP,1);
        option(tx_.get(),IP_MULTICAST_TTL,0);
    }
    int fd() const { return rx_.get(); }
    void send(std::span<const Byte> data) {
        ssize_t n;
        do {
            n=sendto(tx_.get(),data.data(),data.size(),0,
                     reinterpret_cast<const sockaddr*>(&group_),sizeof(group_));
        } while (n<0 && errno==EINTR);
        if (n<0) fail("multicast send");
        if (static_cast<std::size_t>(n)!=data.size()) throw std::runtime_error("short datagram");
    }
    bool receive(Wire& slot) {
        ssize_t n;
        do {
            n=recv(rx_.get(),slot.data(),slot.size(),MSG_TRUNC);
        } while (n<0 && errno==EINTR);
        if (n<0 && (errno==EAGAIN || errno==EWOULDBLOCK)) return false;
        if (n<0) fail("multicast receive");
        if (n!=static_cast<ssize_t>(slot.size())) throw std::runtime_error("bad datagram size");
        return true;
    }
};
}  // namespace pulse
#endif
