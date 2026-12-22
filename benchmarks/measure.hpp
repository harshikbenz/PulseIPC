#pragma once
#include "pulse/posix.hpp"
#include <sys/resource.h>
#include <algorithm>
#include <ctime>
#include <iostream>
#include <vector>
#ifdef __linux__
#include <sched.h>
#endif

namespace bench {
using namespace pulse;
inline u64 now() {
    timespec t{};
    if (clock_gettime(CLOCK_MONOTONIC, &t)) fail("clock_gettime");
    return u64(t.tv_sec)*1000000000 + t.tv_nsec;
}

struct Usage {
    u64 cpu_us;
    long minor, major;
};
inline Usage usage() {
    rusage r{};
    if (getrusage(RUSAGE_SELF,&r)) fail("getrusage");
    return {u64(r.ru_utime.tv_sec + r.ru_stime.tv_sec)*1000000 +
             r.ru_utime.tv_usec + r.ru_stime.tv_usec, r.ru_minflt, r.ru_majflt};
}

inline std::vector<int> cpus() {
    std::vector<int> result;
#ifdef __linux__
    cpu_set_t set;
    if (sched_getaffinity(0,sizeof(set),&set)) fail("sched_getaffinity");
    for (int i=0;i<CPU_SETSIZE;++i) if (CPU_ISSET(i,&set)) result.push_back(i);
#endif
    return result;
}

inline void pin(int cpu) {
#ifdef __linux__
    cpu_set_t set;
    CPU_ZERO(&set);
    CPU_SET(cpu,&set);
    if (sched_setaffinity(0,sizeof(set),&set)) fail("sched_setaffinity");
#else
    (void)cpu;
#endif
}
}  // namespace bench
