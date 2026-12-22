#include "pulse/workers.hpp"
#include "check.hpp"
#include <chrono>
#include <iostream>

using namespace pulse;
using namespace std::chrono_literals;
int main() {
    expect<std::invalid_argument>([]{ Workers pool(0); });
    Workers pool(2);
    // The blocked job cannot execute the second job. At least one worker
    // must have stolen from queue 0 before the gate can be opened.
    std::promise<void> started, release;
    auto gate=release.get_future();
    auto first=pool.submit([&]{ started.set_value(); gate.wait(); },0);
    started.get_future().wait();
    auto second=pool.submit([]{ return 42; },0);
    auto ready=second.wait_for(3s);
    release.set_value();
    CHECK(ready==std::future_status::ready && second.get()==42);
    first.get();
    CHECK(pool.stolen()>=1);
    auto bad=pool.submit([]{ throw std::runtime_error("task failure"); });
    expect<std::runtime_error>([&]{ bad.get(); });
    auto unique=pool.submit([x=std::make_unique<int>(7)]{return *x;});
    std::vector<std::future<int>> jobs;
    for (int i=0;i<1000;++i) jobs.emplace_back(pool.submit([i]{return i;}));
    pool.shutdown();
    CHECK(unique.get()==7);
    int sum=0;
    for (auto& j:jobs) sum+=j.get();
    CHECK(sum==499500);
    expect<std::logic_error>([&]{ pool.submit([]{}); });
    std::cout << "1000 results drained, worker steals=" << pool.stolen() << '\n';
}
