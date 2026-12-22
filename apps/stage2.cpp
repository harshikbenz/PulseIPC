#include "pulse/log.hpp"
#include "pulse/locks.hpp"
#include "pulse/memory.hpp"
#include "pulse/spsc.hpp"
#include "pulse/workers.hpp"
#include "pulse/multicast.hpp"
#include "pulse/reactor.hpp"
#include <iostream>
#include <string_view>

using namespace pulse;
namespace {
constexpr unsigned records=32;
using Queue=Spsc<Wire,8>;

// A slot is released only after validating and appending its tick.
void drain(Queue& queue, TickLog& log) {
    while (queue.try_consume([&](const Wire& w) {
        auto tick=decode(w);
        if (tick!=sample(log.size())) throw std::runtime_error("unexpected feed data or sequence gap");
        log.append(tick);
    })) {}
}

void generate(TickLog& log) {
    Queue queue;
    for (unsigned i=0;i<records;++i) {
        if (!queue.try_produce([&](Wire& w){ w=encode(sample(i)); return true; }))
            throw std::runtime_error("unexpected queue overflow");
        if (i%8==7) drain(queue,log);
    }
    drain(queue,log);
}

#ifdef __linux__
void multicast(TickLog& log) {
    using namespace std::chrono_literals;
    Queue queue;
    Multicast group;
    auto pacing=timer(2ms,true);
    Reactor reactor;
    unsigned sent=0;
    u64 source=0;
    source=reactor.watch(pacing.get(),[&](u32 flags){
        u64 expirations;
        if (!(flags&EPOLLIN) || read(pacing.get(),&expirations,sizeof(expirations))!=sizeof(expirations))
            throw std::runtime_error("timer read");
        group.send(encode(sample(sent++)));
        if (sent==records) reactor.remove(source);
    });
    reactor.watch(group.fd(),[&](u32 flags){
        if (!(flags&EPOLLIN)) throw std::runtime_error("multicast read error");
        // recv writes into the final ring slot. EAGAIN leaves the slot unpublished.
        while (queue.try_produce([&](Wire& slot){ return group.receive(slot); }))
            drain(queue,log);
    });
    const auto until=std::chrono::steady_clock::now()+10s;
    while (log.size()<records && std::chrono::steady_clock::now()<until)
        reactor.once(100);
    if (log.size()!=records || sent!=records) throw std::runtime_error("multicast incomplete");
}
#endif

struct Slice { unsigned begin, end; };
struct Total {
    u64 lots=0;
    u64 value=0;
    void add(Tick t) { lots+=t.qty; value+=t.price*t.qty; }
    bool operator==(const Total&) const = default;
};

void summarize(const TickLog& log) {
    if (log.size()!=records) throw std::runtime_error("incomplete log");
    using Results=std::array<Total,4>;
    Arena arena(4096);
    auto* results=::new(arena.allocate(sizeof(Results))) Results{};
    Slab<Slice,4> jobs;
    std::array<Slice*,4> batch{};
    std::array<std::future<void>,4> finished;
#ifdef __linux__
    FutexMutex guard;
#else
    SpinLock guard;
#endif
    unsigned completed=0;
    // Pool is destroyed first on exception, before any borrowed input.
    Workers pool(2);
    for (unsigned i=0;i<batch.size();++i) {
        auto* slice=jobs.create(Slice{i*8+1,i*8+9});
        batch[i]=slice;
        finished[i]=pool.submit([&,slice,i] {
            Total local;
            for (auto n=slice->begin;n<slice->end;++n) local.add(log.at(n));
            (*results)[i]=local;
            std::lock_guard lock(guard);
            ++completed;
        });
    }
    Total combined, oracle;
    for (unsigned i=0;i<batch.size();++i) {
        finished[i].get();
        jobs.destroy(batch[i]);
        combined.lots+=(*results)[i].lots;
        combined.value+=(*results)[i].value;
    }
    pool.shutdown();
    std::destroy_at(results);
    arena.release(results);
    for (unsigned i=0;i<records;++i) oracle.add(sample(i));
    if (completed!=4 || jobs.used()!=0 || combined!=oracle)
        throw std::runtime_error("replay totals differ");
    std::cout << "verified=" << records << " batches=" << completed << " lots=" << combined.lots
              << " tick_lots=" << combined.value << '\n';
}
}  // namespace

int main(int argc,char** argv) try {
    if (argc!=3) throw std::invalid_argument("usage: stage2 generated|multicast NEW_LOG");
    std::string_view mode(argv[1]);
    if (mode=="generated") {
        TickLog log(argv[2],records);
        generate(log);
#ifdef __linux__
    } else if (mode=="multicast") {
        TickLog log(argv[2],records);
        multicast(log);
#endif
    } else throw std::invalid_argument("unsupported mode on this platform");
    std::cout << mode << " ";
    TickLog replay(argv[2]);
    summarize(replay);
} catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
}
