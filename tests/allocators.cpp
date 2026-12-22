#include "check.hpp"
#include "pulse/memory.hpp"
#include "pulse/locks.hpp"
#include <mutex>
#include <vector>
#include <iostream>

using namespace pulse;
struct alignas(64) Counted {
    static inline int live=0;
    explicit Counted(bool bad=false) {
        if (bad) throw std::logic_error("constructor failure");
        ++live;
    }
    ~Counted() { --live; }
};
template<class Lock>
void contend(const char* name) {
    Lock lock;
    CHECK(lock.try_lock());
    CHECK(!lock.try_lock());
    lock.unlock();
    u64 total=0;
    std::vector<std::thread> threads;
    for (int i=0;i<4;++i)
        threads.emplace_back([&]{
            for (int j=0;j<50000;++j) {
                std::lock_guard guard(lock);
                ++total;
            }
        });
    for (auto& t:threads) t.join();
    CHECK(total==200000);
    std::cout << name << " guarded increments=" << total << '\n';
}

int main() {
    {
        Slab<Counted,2> pool;
        expect<std::logic_error>([&]{ pool.create(true); });
        CHECK(pool.used()==0);
        auto* a=pool.create();
        pool.create();
        CHECK(Counted::live==2 && reinterpret_cast<std::uintptr_t>(a)%64==0);
        expect<std::bad_alloc>([&]{ pool.create(); });
        pool.destroy(a);
        expect<std::invalid_argument>([&]{ pool.destroy(a); });
        CHECK(pool.create()==a);
    }
    CHECK(Counted::live==0);
    Arena arena(4096);
    auto before=arena.largest_free();
    auto* a=arena.allocate(29);
    auto* b=arena.allocate(41);
    auto* c=arena.allocate(211);
    CHECK(reinterpret_cast<std::uintptr_t>(b)%alignof(std::max_align_t)==0);
    arena.release(b);
    CHECK(arena.allocate(40)==b);
    expect<std::bad_alloc>([&]{ arena.allocate(SIZE_MAX); });
    expect<std::bad_alloc>([&]{ arena.allocate(0); });
    expect<std::invalid_argument>([&]{ arena.release(&before); });
    arena.release(a);
    arena.release(c);
    arena.release(b);
    expect<std::invalid_argument>([&]{ arena.release(b); });
    CHECK(arena.largest_free()==before);
    arena.release(arena.allocate(before));
    contend<SpinLock>("spin");
#ifdef __linux__
    contend<FutexMutex>("futex");
#endif
}
