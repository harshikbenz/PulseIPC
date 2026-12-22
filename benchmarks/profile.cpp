#include "pulse/posix.hpp"
#include "pulse/spsc.hpp"
#include <array>
#include <chrono>
#include <cstring>
#include <iostream>
#include <sys/resource.h>
#ifdef __linux__
#include <linux/perf_event.h>
#include <sys/ioctl.h>
#include <sys/syscall.h>
#endif

using namespace pulse;
namespace {
#ifdef __linux__
// Task-local, user-mode counters. Each event may have a different running time.
class Counter {
    Fd fd_;
    const char* name_;
    int error_=0;
public:
    Counter(const char* name,u64 event) : name_(name) {
        perf_event_attr attr{};
        attr.type=PERF_TYPE_HARDWARE;
        attr.config=event;
        attr.size=sizeof(attr);
        attr.disabled=1;
        attr.exclude_kernel=1;
        attr.exclude_hv=1;
        attr.read_format=PERF_FORMAT_TOTAL_TIME_ENABLED|PERF_FORMAT_TOTAL_TIME_RUNNING;
        fd_=Fd(static_cast<int>(syscall(SYS_perf_event_open,&attr,0,-1,-1,PERF_FLAG_FD_CLOEXEC)));
        if (fd_.get()<0) error_=errno;
    }
    void start() {
        if (!error_ && ioctl(fd_.get(),PERF_EVENT_IOC_ENABLE,0)<0) error_=errno;
    }
    void stop() {
        if (!error_ && ioctl(fd_.get(),PERF_EVENT_IOC_DISABLE,0)<0) error_=errno;
    }
    void report() const {
        struct Reading { u64 raw, enabled, running; } r{};
        std::cout << name_ << '=';
        if (error_) std::cout << "unavailable (" << std::strerror(error_) << ")";
        else if (read(fd_.get(),&r,sizeof(r))!=sizeof(r) || !r.running)
            std::cout << "unavailable (counter did not run)";
        else std::cout << r.raw << " raw, running_ns=" << r.running << " enabled_ns=" << r.enabled;
        std::cout << '\n';
    }
};
#endif
}  // namespace

int main() {
    Spsc<Wire,256> q;
#ifdef __linux__
    Counter counters[]={{"cycles",PERF_COUNT_HW_CPU_CYCLES},
                        {"instructions",PERF_COUNT_HW_INSTRUCTIONS},
                        {"cache_misses",PERF_COUNT_HW_CACHE_MISSES},
                        {"branch_misses",PERF_COUNT_HW_BRANCH_MISSES}};
    for (auto& c:counters) c.start();
#else
    std::cout << "hardware counters unavailable (requires Linux perf_event_open)\n";
#endif
    rusage a{}, b{};
    if (getrusage(RUSAGE_SELF,&a)) fail("getrusage");
    auto start=std::chrono::steady_clock::now();
    u64 sum=0;
    for (unsigned i=0;i<1000000;++i) {
        Wire w{};
        if (!q.try_push(encode(sample(i))) || !q.try_pop(w)) return 1;
        const auto t=decode(w);
        if (t!=sample(i)) return 1;
        sum+=t.seq;
    }
    auto elapsed=std::chrono::steady_clock::now()-start;
    if (getrusage(RUSAGE_SELF,&b)) fail("getrusage");
#ifdef __linux__
    for (auto& c:counters) c.stop();
    for (auto& c:counters) c.report();
#endif
    std::cout << "verified=1000000 sequence_sum=" << sum
              << " elapsed_ns=" << std::chrono::duration_cast<std::chrono::nanoseconds>(elapsed).count()
              << " minor_faults=" << b.ru_minflt-a.ru_minflt
              << " voluntary_switches=" << b.ru_nvcsw-a.ru_nvcsw
              << " involuntary_switches=" << b.ru_nivcsw-a.ru_nivcsw << '\n';
    return sum==500000500000ULL ? 0 : 1;
}
