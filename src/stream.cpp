#include "pulse/posix.hpp"
#include <csignal>

namespace pulse {
void write_all(int fd, std::span<const Byte> data) {
    while (!data.empty()) {
        auto n = write(fd, data.data(), data.size());
        if (n < 0 && errno == EINTR) continue;
        if (n < 0) fail("write");
        if (!n) fail("zero write", EIO);
        data = data.subspan(n);
    }
}

bool read_frame(int fd, std::span<Byte> data) {
    auto remaining = data;
    while (!remaining.empty()) {
        auto n = read(fd, remaining.data(), remaining.size());
        if (n < 0 && errno == EINTR) continue;
        if (n < 0) fail("read");
        if (!n) {
            if (remaining.size() != data.size()) throw std::runtime_error("truncated frame");
            return false;
        }
        remaining = remaining.subspan(n);
    }
    return true;
}

// The caller ignores SIGPIPE so a disconnected reader produces an ordinary error.
void stream_replay(bool duplex, u64 count) {
    Ends stream(duplex);
    pid_t pid = fork();
    if (pid < 0) fail("fork");
    if (!pid) {
        stream.tx.reset();
        try {
            Wire w{};
            u64 received = 0;
            while (read_frame(stream.rx.get(), w)) {
                if (decode(w) != sample(received++)) _exit(2);
            }
            if (duplex) {
                std::array<Byte, 8> ack{};
                put(ack.data(), received);
                write_all(stream.rx.get(), ack);
            }
            _exit(received == count ? 0 : 3);
        } catch (...) { _exit(4); }
    }
    stream.rx.reset();
    try {
        for (u64 i = 0; i < count; ++i) write_all(stream.tx.get(), encode(sample(i)));
        if (duplex) {
            if (shutdown(stream.tx.get(), SHUT_WR)) fail("shutdown");
            std::array<Byte, 8> ack{};
            if (!read_frame(stream.tx.get(), ack) || get<u64>(ack.data()) != count)
                throw std::runtime_error("wrong acknowledgement");
        }
        stream.tx.reset();
    } catch (...) {
        stream.tx.reset();
        reap(pid);
        throw;
    }
    if (reap(pid)) throw std::runtime_error("reader failed");
}
}  // namespace pulse
