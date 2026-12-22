#pragma once
#include "pulse/tick.hpp"
#include <cerrno>
#include <system_error>
#include <utility>
#include <unistd.h>
#include <sys/wait.h>
#include <sys/socket.h>

namespace pulse {
[[noreturn]] inline void fail(const char* operation, int code = errno) {
    throw std::system_error(code, std::generic_category(), operation);
}

class Fd {
    int fd_;
public:
    explicit Fd(int fd = -1) noexcept : fd_(fd) {}
    ~Fd() { reset(); }
    Fd(Fd&& other) noexcept : fd_(std::exchange(other.fd_, -1)) {}
    Fd& operator=(Fd&& other) noexcept {
        if (this != &other) { reset(); fd_ = std::exchange(other.fd_, -1); }
        return *this;
    }
    int get() const { return fd_; }
    void reset() { if (fd_ >= 0) ::close(std::exchange(fd_, -1)); }
};

struct Ends {
    Fd rx, tx;
    explicit Ends(bool duplex = false);
};

int reap(pid_t pid);
int launch(const char* path);
void write_all(int fd, std::span<const Byte> data);
bool read_frame(int fd, std::span<Byte> data);
void stream_replay(bool duplex, u64 count);
}  // namespace pulse
