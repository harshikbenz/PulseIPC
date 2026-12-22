#pragma once
#include "pulse/posix.hpp"
#include <atomic>
#include <thread>
#ifdef __linux__
#include <linux/futex.h>
#include <sys/syscall.h>
#endif

namespace pulse {
class SpinLock {
    std::atomic_flag held_ = ATOMIC_FLAG_INIT;
public:
    bool try_lock() noexcept { return !held_.test_and_set(std::memory_order_acquire); }
    void unlock() noexcept { held_.clear(std::memory_order_release); }
    void lock() noexcept {
        unsigned delay=1;
        while (!try_lock()) {
            for (unsigned i=0; i<delay && held_.test(std::memory_order_relaxed); ++i) {
#if defined(__x86_64__)
                __builtin_ia32_pause();
#elif defined(__aarch64__)
                __asm__ volatile("yield");
#else
                std::atomic_signal_fence(std::memory_order_seq_cst);
#endif
            }
            if (delay < 64) delay*=2;
            else std::this_thread::yield();
        }
    }
};

#ifdef __linux__
// In-process only. 0 = free, 1 = locked, 2 = locked with possible waiters.
// atomic_ref gives the syscall a naturally aligned address of a real u32.
class FutexMutex {
    alignas(std::atomic_ref<u32>::required_alignment) u32 word_ = 0;
    static_assert(std::atomic_ref<u32>::is_always_lock_free);
public:
    FutexMutex() = default;
    FutexMutex(const FutexMutex&) = delete;
    FutexMutex& operator=(const FutexMutex&) = delete;
    bool try_lock() {
        u32 expected=0;
        return std::atomic_ref<u32>(word_).compare_exchange_strong(
            expected,1,std::memory_order_acquire,std::memory_order_relaxed);
    }
    void lock() {
        if (try_lock()) return;
        while (std::atomic_ref<u32>(word_).exchange(2,std::memory_order_acquire) != 0) {
            if (syscall(SYS_futex,&word_,FUTEX_WAIT_PRIVATE,2,nullptr,nullptr,0) < 0 &&
                errno != EAGAIN && errno != EINTR) fail("futex wait");
        }
    }
    void unlock() noexcept {
        if (std::atomic_ref<u32>(word_).exchange(0,std::memory_order_release) == 2)
            if (syscall(SYS_futex,&word_,FUTEX_WAKE_PRIVATE,1,nullptr,nullptr,0) < 0)
                std::terminate();
    }
};
#endif
}  // namespace pulse
