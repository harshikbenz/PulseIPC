#include "measure.hpp"
#include "pulse/child.hpp"
#include "pulse/region.hpp"
#include "pulse/spsc.hpp"
#include "pulse/notify.hpp"
#ifdef __linux__
#include "pulse/blocking.hpp"
#endif
#include <array>
#include <cstring>
#include <new>
#include <string_view>

using namespace bench;
namespace {
using Frame = std::array<Byte,32>;
constexpr unsigned capacity = 256;
constexpr unsigned warmup = 1000;
enum class Mode { pipe, socket, blocking, spin, event };
struct Route { Mode id; const char* name; };
constexpr Route routes[] = {
    {Mode::pipe,"pipe"}, {Mode::socket,"socket"},
#ifdef __linux__
    {Mode::blocking,"blocking"}, {Mode::spin,"spsc"}, {Mode::event,"event"},
#endif
};

struct Stats {
    u64 end = 0;
    u64 cpu = 0;
    long minor = 0, major = 0;
    unsigned received = 0;
};

struct Shared {
    Stats stats;
    Spsc<Frame,capacity> spsc;
#ifdef __linux__
    Blocking<Frame,capacity> blocking{capacity};
#endif
};

void trial(Route route, unsigned round, unsigned count, unsigned rate, u64 clock_ns) {
    auto mode = route.id;
    const bool stream = mode == Mode::pipe || mode == Mode::socket;
    Region mem(sizeof(Shared));
    auto* data = new(mem.data()) Shared;
    Region samples(sizeof(u64)*count);
    auto* latencies = new(samples.data()) u64[count]{};
    Bell bell(mode == Mode::event);
    Ends channel(mode == Mode::socket), ready;
    Child reader;
    reader.start([&] {
        channel.tx.reset();
        ready.rx.reset();
        Usage before{};
        Frame frame{};
        for (unsigned i=0; i<count+warmup; ++i) {
            if (i == warmup) {
                write_all(ready.tx.get(), std::array<Byte,1>{1});
                before = usage();
            }
            if (stream) {
                if (!read_frame(channel.rx.get(),frame)) _exit(3);
#ifdef __linux__
            } else if (mode == Mode::blocking) {
                if (data->blocking.pop(frame,5000) != State::ok) _exit(4);
#endif
            } else {
                while (!data->spsc.try_pop(frame)) {
                    if (mode == Mode::event) bell.wait(500);
                }
            }
            const auto end = now();
            if (decode(std::span(frame).subspan(8)) != sample(i)) _exit(5);
            if (i >= warmup) {
                latencies[i-warmup] = end-get<u64>(frame.data());
                ++data->stats.received;
                data->stats.end = end;
            }
        }
        auto after = usage();
        data->stats.cpu = after.cpu_us-before.cpu_us;
        data->stats.minor = after.minor-before.minor;
        data->stats.major = after.major-before.major;
    });

    channel.rx.reset();
    ready.tx.reset();
    Usage before{};
    u64 start = 0;
    unsigned late = 0;
    for (unsigned i=0;i<count+warmup;++i) {
        if (i == warmup) {
            std::array<Byte,1> token{};
            if (!read_frame(ready.rx.get(),token)) throw std::runtime_error("warmup failed");
            before = usage();
            start = now();
        }
        Frame f{};
        auto tick = encode(sample(i));
        std::copy(tick.begin(),tick.end(),f.begin()+8);
        if (rate && i >= warmup) {
            u64 due = start + (i-warmup)*1000000000ULL/rate;
            while (now()<due) {}
            if (now()-due > 1000000000ULL/rate) ++late;
        }
        const auto sent = now();
        put(f.data(),sent);
        if (stream) {
            write_all(channel.tx.get(),f);
#ifdef __linux__
        } else if (mode == Mode::blocking) {
            if (data->blocking.push(f,5000) != State::ok) throw std::runtime_error("blocked producer");
#endif
        } else {
            unsigned spins=0;
            while (!data->spsc.try_push(f)) {
                if (++spins % 4096 == 0 && (reader.done() || now()-sent > 5000000000ULL))
                    throw std::runtime_error("stalled reader");
            }
            bell.signal();
        }
    }
    auto after = usage();
    channel.tx.reset();
    if (reader.finish(Clock::now()+std::chrono::seconds(5)) || data->stats.received != count)
        throw std::runtime_error("incomplete run");
    auto stats = data->stats;
    auto elapsed = stats.end-start;
    std::sort(latencies,latencies+count);
    auto quantile = [&](u64 per_mille) { return latencies[(count*per_mille+999)/1000-1]; };
    std::cout << route.name << ',' << rate << ',' << round << ',' << (stream ? 0 : capacity) << ','
              << count << ',' << stats.received << ",0," << late << ',' << elapsed << ','
              << (1000000000ULL*count)/elapsed << ',' << after.cpu_us-before.cpu_us+stats.cpu << ','
              << after.minor-before.minor+stats.minor << ',' << after.major-before.major+stats.major
              << ',' << quantile(500) << ',' << quantile(990) << ',' << quantile(999)
              << ',' << clock_ns << '\n';
    data->~Shared();
}
}  // namespace

int main(int argc, char** argv) try {
    signal(SIGPIPE,SIG_IGN);
    bool quick = argc == 2 && std::string_view(argv[1]) == "--quick";
    if (argc != 1 && !quick) throw std::invalid_argument("usage: replay [--quick]");
    std::vector<u64> overhead;
    for (int i=0;i<10001;++i) {
        auto t=now();
        overhead.push_back(now()-t);
    }
    std::sort(overhead.begin(),overhead.end());
    std::cout << "mode,rate,trial,ring_slots,sent,received,dropped,late,elapsed_ns,events_s,cpu_us,minor,major,p50_ns,p99_ns,p999_ns,clock_ns\n";
    for (unsigned i=0;i<(quick?1u:5u);++i)
        for (auto rate : {0u,20000u})
            for (unsigned j=0;j<std::size(routes);++j)
                trial(routes[(i+j)%std::size(routes)],i+1,quick?2000:(rate?20000:100000),rate,overhead[5000]);
} catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
}
