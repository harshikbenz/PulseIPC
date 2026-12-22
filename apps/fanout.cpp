#include "pulse/child.hpp"
#include "pulse/notify.hpp"
#include "pulse/region.hpp"
#include "pulse/spsc.hpp"
#include <iostream>
#include <memory>
#include <string_view>
#include <vector>

using namespace pulse;
using namespace std::chrono_literals;
namespace {
volatile std::sig_atomic_t stopping = 0;
void stop(int) { stopping = 1; }

struct Slot {
    Spsc<Wire,64> q;
    std::atomic<u64> delivered{0};
    std::atomic<u64> gaps{0};
    std::atomic<u64> closed{0};
    std::atomic<u64> ready{0};
    explicit Slot(unsigned capacity) : q(capacity) {}
};

struct Reader {
    Region region{sizeof(Slot)};
    Slot& slot;
    Bell bell;
    Child child;
    u64 dropped = 0;
    Reader(unsigned capacity, bool events)
        : slot(*new(region.data()) Slot(capacity)), bell(events) {}

    void consume(bool events, bool slow, bool hold, bool crash) {
        slot.ready.store(1, std::memory_order_release);
        if (crash) for (;;) pause();
        if (hold) {
            while (!slot.closed.load(std::memory_order_acquire)) usleep(500);
        } else if (slow) usleep(50000);
        u64 last = 0, gaps = 0, delivered = 0;
        for (;;) {
            if (events) bell.wait(500);
            // Acquire close before draining so a last publication cannot be missed.
            bool final = slot.closed.load(std::memory_order_acquire);
            Wire w{};
            while (slot.q.try_pop(w)) {
                auto t = decode(w);
                if (t.seq <= last || t != sample(t.seq - 1)) _exit(4);
                gaps += t.seq - last - 1;
                last = t.seq;
                slot.delivered.store(++delivered, std::memory_order_release);
            }
            if (final) {
                auto offered = slot.closed.load(std::memory_order_relaxed) - 1;
                slot.gaps.store(gaps + offered - last, std::memory_order_release);
                return;
            }
            if (!events) std::this_thread::yield();
        }
    }
};

int session(std::string_view mode, bool events) {
    const bool drop = mode == "drop";
    const bool crash = mode == "crash";
    const bool idle = mode == "idle";
    const bool burst = mode == "burst";
    const unsigned capacity = burst ? 64 : 2;
    std::vector<std::unique_ptr<Reader>> readers;
    for (int i = 0; i < 3; ++i) {
        auto r = std::make_unique<Reader>(capacity, events);
        r->child.start([&]{ r->consume(events, i == 0, i == 0 && drop, i == 0 && crash); });
        readers.push_back(std::move(r));
    }
    auto deadline = Clock::now() + 3s;
    for (auto& r : readers)
        while (!r->slot.ready.load(std::memory_order_acquire)) {
            if (Clock::now() > deadline || r->child.done()) throw std::runtime_error("reader startup");
            usleep(100);
        }
    u64 offered = 0;
    bool failed = false;
    if (idle) usleep(50000);
    const u64 target = idle ? 0 : (burst ? 256 : 10000);
    while (offered < target && !stopping && !failed) {
        if (burst && offered % 32 == 0) usleep(30000);
        Wire w = encode(sample(offered));
        ++offered;
        for (auto& r : readers) {
            auto until = Clock::now() + 2s;
            while (!r->slot.q.try_push(w)) {
                if (drop) { ++r->dropped; break; }
                if (r->child.done() || Clock::now() > until) {
                    failed = true;
                    break;
                }
                std::this_thread::yield();
            }
            if (failed) break;
            r->bell.signal();
        }
        // The first reader has deliberately never consumed its two entries.
        if (crash && offered == capacity) readers.front()->child.terminate();
        if (mode == "interrupt" && offered == 64) raise(SIGTERM);
    }
    for (auto& r : readers) {
        r->slot.closed.store(offered + 1, std::memory_order_release);
        r->bell.signal();
    }
    deadline = Clock::now() + 2s;
    unsigned id = 0;
    for (auto& r : readers) {
        int status = r->child.finish(deadline);
        u64 n = r->slot.delivered.load(), lost = offered - n - r->dropped;
        u64 gaps = r->slot.gaps.load();
        std::cout << "reader=" << id++ << " offered=" << offered << " received=" << n
                  << " dropped=" << r->dropped << " gaps=" << gaps
                  << " missing=" << lost << " status=" << status << '\n';
        if (status || lost || gaps != r->dropped || (!drop && r->dropped)) failed = true;
    }
    return failed ? 1 : 0;
}
}  // namespace

int main(int argc, char** argv) try {
    signal(SIGINT, stop);
    signal(SIGTERM, stop);
    std::string_view mode = argc >= 2 ? argv[1] : "lossless";
    std::string_view wait = argc >= 3 ? argv[2] : "spin";
    if (argc > 3 || (wait != "event" && wait != "spin") ||
        (mode != "lossless" && mode != "drop" && mode != "crash" && mode != "burst" &&
         mode != "idle" && mode != "interrupt" && mode != "recover")) {
        std::cerr << "usage: fanout lossless|drop|crash|recover|burst|idle|interrupt [spin|event]\n";
        return 2;
    }
    if (mode == "recover") {
        if (session("crash",wait=="event") != 1) return 1;
        int rc = session("lossless",wait=="event");
        if (waitpid(-1,nullptr,WNOHANG) != -1 || errno != ECHILD) return 1;
        return rc;
    }
    return session(mode,wait=="event");
} catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
}
