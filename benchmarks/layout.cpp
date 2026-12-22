#include "measure.hpp"
#include "pulse/region.hpp"
#include "pulse/spsc.hpp"
#include <thread>
using namespace bench;

namespace {
void report(const char* mode, int trial, int writer, int reader, u64 count,
            Usage before, u64 start) {
    auto elapsed = now()-start;
    auto after = usage();
    std::cout << mode << ',' << trial << ',' << writer << ',' << reader << ','
              << count << ',' << elapsed << ',' << after.cpu_us-before.cpu_us << ','
              << after.minor-before.minor << ',' << after.major-before.major << ','
              << count*1000000000ULL/elapsed << '\n';
}

template<bool Padded> void layout(int trial, int writer, int reader, u64 count) {
    Spsc<u64,1024,Padded> queue;
    std::atomic<bool> ready{false}, go{false}, done{false};
    std::thread consumer([&] {
        if (reader >= 0) pin(reader);
        ready.store(true);
        while (!go.load()) std::this_thread::yield();
        for (u64 i=0; i<count; ++i) {
            u64 value;
            while (!queue.try_pop(value)) {}
            if (i != value) std::abort();
        }
        done.store(true);
    });
    while (!ready.load()) std::this_thread::yield();
    auto before = usage();
    auto start = now();
    go.store(true);
    for (u64 i=0; i<count; ++i) while (!queue.try_push(i)) {}
    while (!done.load()) std::this_thread::yield();
    report(Padded ? "separate" : "adjacent",trial,writer,reader,count,before,start);
    consumer.join();
}

void pages(bool pretouch, int trial, int cpu) {
    const auto page = static_cast<std::size_t>(sysconf(_SC_PAGESIZE));
    constexpr std::size_t bytes = 8*1024*1024;
    Region region(bytes);
    auto* ptr = static_cast<volatile Byte*>(region.data());
    if (pretouch)
        for (std::size_t i=0;i<bytes;i+=page) ptr[i]=1;
    auto before = usage();
    auto start = now();
    for (std::size_t i=0;i<bytes;i+=page) ptr[i]=2;
    report(pretouch ? "pretouched" : "first_touch",trial,cpu,-1,bytes/page,before,start);
}
}  // namespace

int main(int argc, char**) {
    auto ids = cpus();
    int a=-1,b=-1;
    if (ids.size()>=2) {
        a=ids[0]; b=ids[1];
        pin(a);
    }
    std::cout << "experiment,trial,writer_cpu,reader_cpu,operations,elapsed_ns,cpu_us,minor,major,ops_s\n";
    for (int i=1;i<=5;++i) {
        u64 count = argc>1 ? 25000 : 1000000;
        if (i%2) layout<true>(i,a,b,count);
        layout<false>(i,a,b,count);
        if (!(i%2)) layout<true>(i,a,b,count);
        pages(false,i,a);
        pages(true,i,a);
    }
}
