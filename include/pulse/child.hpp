#pragma once
#include "pulse/posix.hpp"
#include <csignal>
#include <chrono>
#include <thread>
#ifdef __linux__
#include <sys/prctl.h>
#endif

namespace pulse {
using Clock = std::chrono::steady_clock;

// Only the parent owns this handle. A child finishes with _exit, so it
// never runs destructors for the other child handles it inherited.
class Child {
    pid_t pid_ = -1;
    int status_ = -1;
public:
    Child() = default;
    Child(const Child&) = delete;
    ~Child() {
        if (pid_ > 0) {
            kill(pid_, SIGKILL);
            while (waitpid(pid_, nullptr, 0) < 0 && errno == EINTR) {}
        }
    }
    template<class Work> void start(Work work) {
        if (pid_ > 0) throw std::logic_error("worker already running");
        [[maybe_unused]] auto parent = getpid();
        pid_ = fork();
        if (pid_ < 0) fail("fork");
        if (pid_ == 0) {
            signal(SIGINT, SIG_IGN);
            signal(SIGTERM, SIG_DFL);
#ifdef __linux__
            if (prctl(PR_SET_PDEATHSIG, SIGKILL) || getppid() != parent) _exit(123);
#endif
            try { work(); _exit(0); }
            catch (...) { _exit(125); }
        }
    }
    bool done() {
        if (pid_ <= 0) return true;
        int s;
        auto r = waitpid(pid_, &s, WNOHANG);
        if (r < 0 && errno == EINTR) return false;
        if (r < 0) fail("waitpid");
        if (r == 0) return false;
        pid_ = -1;
        status_ = WIFEXITED(s) ? WEXITSTATUS(s) : 128 + WTERMSIG(s);
        return true;
    }
    void terminate() {
        if (pid_ > 0 && kill(pid_, SIGKILL) && errno != ESRCH) fail("kill");
    }
    int finish(Clock::time_point until) {
        while (!done()) {
            if (Clock::now() >= until) {
                terminate();
                status_ = reap(pid_);
                pid_ = -1;
                break;
            }
            std::this_thread::sleep_for(std::chrono::microseconds(200));
        }
        return status_;
    }
};
}  // namespace pulse
