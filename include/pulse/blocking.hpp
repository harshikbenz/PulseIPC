#pragma once
#include "pulse/posix.hpp"
#include "pulse/ring.hpp"
#include <pthread.h>
#include <ctime>

namespace pulse {
inline void checked(int rc) { if (rc) fail("pthread", rc); }

inline timespec after_ms(long ms) {
    timespec t{};
    if (clock_gettime(CLOCK_REALTIME, &t)) fail("clock_gettime");
    t.tv_sec += ms / 1000;
    t.tv_nsec += (ms % 1000) * 1000000;
    if (t.tv_nsec >= 1000000000) { ++t.tv_sec; t.tv_nsec -= 1000000000; }
    return t;
}

enum class State { ok, retry, closed };

// A finite wait lets a supervisor check termination and peer liveness.
template<class T, std::size_t Max>
class Blocking {
    Ring<T,Max> q_;
    pthread_mutex_t mutex_;
    pthread_cond_t data_, space_;
    bool closed_ = false;

    struct Guard {
        pthread_mutex_t& m;
        explicit Guard(pthread_mutex_t& mutex) : m(mutex) {
            int rc = pthread_mutex_lock(&m);
            if (rc == EOWNERDEAD) pthread_mutex_unlock(&m); // retire poisoned session
            checked(rc);
        }
        ~Guard() { pthread_mutex_unlock(&m); }
    };

    bool wait(pthread_cond_t& condition, const timespec& until) {
        int rc = pthread_cond_timedwait(&condition, &mutex_, &until);
        if (rc == ETIMEDOUT) return false;
        checked(rc);
        return true;
    }
public:
    explicit Blocking(std::size_t capacity) : q_(capacity) {
        pthread_mutexattr_t m;
        pthread_condattr_t c;
        checked(pthread_mutexattr_init(&m));
        checked(pthread_condattr_init(&c));
        checked(pthread_mutexattr_setpshared(&m, PTHREAD_PROCESS_SHARED));
#ifdef __linux__
        checked(pthread_mutexattr_setrobust(&m, PTHREAD_MUTEX_ROBUST));
#endif
        checked(pthread_condattr_setpshared(&c, PTHREAD_PROCESS_SHARED));
        checked(pthread_mutex_init(&mutex_, &m));
        checked(pthread_cond_init(&data_, &c));
        checked(pthread_cond_init(&space_, &c));
        pthread_mutexattr_destroy(&m);
        pthread_condattr_destroy(&c);
    }
    Blocking(const Blocking&) = delete;
    ~Blocking() {
        pthread_cond_destroy(&space_);
        pthread_cond_destroy(&data_);
        pthread_mutex_destroy(&mutex_);
    }
    State push(const T& v, long ms = 50) {
        Guard lock(mutex_);
        if (q_.full() && !closed_) {
            auto until = after_ms(ms);
            while (q_.full() && !closed_)
                if (!wait(space_, until)) return State::retry;
        }
        if (closed_) return State::closed;
        q_.try_push(v);
        checked(pthread_cond_signal(&data_));
        return State::ok;
    }
    State pop(T& v, long ms = 50) {
        Guard lock(mutex_);
        if (q_.empty() && !closed_) {
            auto until = after_ms(ms);
            while (q_.empty() && !closed_)
                if (!wait(data_, until)) return State::retry;
        }
        if (!q_.try_pop(v)) return State::closed;
        checked(pthread_cond_signal(&space_));
        return State::ok;
    }
    void close() {
        Guard lock(mutex_);
        closed_ = true;
        checked(pthread_cond_broadcast(&space_));
        checked(pthread_cond_broadcast(&data_));
    }
};
}  // namespace pulse
