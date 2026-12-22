#include "pulse/posix.hpp"
#include "check.hpp"
#include <csignal>
#include <fcntl.h>
#include <iostream>
#include <thread>

using namespace pulse;

void codec() {
    Wire first{1,0,0,0,0,0,0,0, 1,0,0,0, 0x10,0x27,0,0,0,0,0,0, 10,0,0,0};
    CHECK(encode(sample(0)) == first);
    for (unsigned i = 0; i < 5; ++i) CHECK(decode(encode(sample(i))) == sample(i));
    Tick max{UINT64_MAX, UINT32_MAX, UINT64_MAX, UINT32_MAX};
    CHECK(decode(encode(max)) == max);
    std::array<Byte, 25> b{};
    for (auto n : {23, 25})
        expect<std::invalid_argument>([&]{ decode(std::span(b).first(n)); });
}

void fragments(bool duplex) {
    Ends s(duplex);
    Wire w{}, first = encode(sample(0));
    std::array<Byte,48> pair{};
    std::copy(first.begin(), first.end(), pair.begin());
    std::copy(first.begin(), first.end(), pair.begin()+24);
    write_all(s.tx.get(), pair);
    for (int i=0; i<2; ++i) CHECK(read_frame(s.rx.get(),w) && w == first);
    write_all(s.tx.get(), std::span(first).first(7));
    std::thread sender([&]{
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
        write_all(s.tx.get(), std::span(first).subspan(7));
    });
    CHECK(read_frame(s.rx.get(),w) && w == first);
    sender.join();
    write_all(s.tx.get(), std::span(first).first(23));
    s.tx.reset();
    expect<std::runtime_error>([&]{ read_frame(s.rx.get(),w); });
    CHECK(!read_frame(s.rx.get(),w));
    Ends broken(duplex);
    broken.rx.reset();
    expect<std::system_error>([&]{ write_all(broken.tx.get(), w); });
}

int main(int argc, char** argv) {
    signal(SIGPIPE, SIG_IGN);
    CHECK(argc == 2);
    codec();
    CHECK(launch(argv[1]) == 0);
    CHECK(launch("/no-such-pulse/worker") == 127);
    Ends f;
    int old = f.rx.get();
    Fd moved(std::move(f.rx));
    CHECK(f.rx.get() == -1 && moved.get() == old);
    moved.reset();
    CHECK(fcntl(old,F_GETFD) == -1 && errno == EBADF);
    for (bool duplex : {false,true}) {
        fragments(duplex);
        stream_replay(duplex,10000);
    }
    CHECK(waitpid(-1,nullptr,WNOHANG) == -1 && errno == ECHILD);
    std::cout << "codec, process and stream tests passed\n";
}
