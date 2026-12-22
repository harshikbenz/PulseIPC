#pragma once
#include <condition_variable>
#include <deque>
#include <functional>
#include <future>
#include <memory>
#include <mutex>
#include <stdexcept>
#include <thread>
#include <type_traits>
#include <utility>
#include <vector>

namespace pulse {
// A mutex protects all deques and shutdown state. Task bodies run unlocked.
// Prefer a worker's newest local job, otherwise steal the oldest remote job.
class Workers {
    using Job = std::function<void()>;
    std::vector<std::deque<Job>> queues_;
    std::vector<std::thread> threads_;
    std::mutex mutex_;
    std::condition_variable wake_;
    std::size_t pending_=0, stolen_=0, next_=0;
    bool closed_=false;

    void loop(std::size_t id) {
        for (;;) {
            Job job;
            {
                std::unique_lock lock(mutex_);
                wake_.wait(lock,[&]{ return closed_ || pending_; });
                if (!pending_) return;
                if (!queues_[id].empty()) {
                    job=std::move(queues_[id].back());
                    queues_[id].pop_back();
                } else {
                    for (auto& q : queues_) {
                        if (q.empty()) continue;
                        job=std::move(q.front());
                        q.pop_front();
                        ++stolen_;
                        break;
                    }
                }
                --pending_;
            }
            job();
        }
    }
public:
    explicit Workers(std::size_t n) : queues_(n) {
        if (!n) throw std::invalid_argument("empty worker pool");
        try {
            for (std::size_t i=0;i<n;++i) threads_.emplace_back([this,i]{ loop(i); });
        } catch (...) { shutdown(); throw; }
    }
    Workers(const Workers&)=delete;
    Workers& operator=(const Workers&)=delete;
    ~Workers() { shutdown(); }

    template<class Fn>
    auto submit(Fn&& fn, std::size_t home=static_cast<std::size_t>(-1)) {
        using Result=std::invoke_result_t<std::decay_t<Fn>&>;
        auto task=std::make_shared<std::packaged_task<Result()>>(std::forward<Fn>(fn));
        auto future=task->get_future();
        {
            std::lock_guard lock(mutex_);
            if (closed_) throw std::logic_error("submission after shutdown");
            if (home==static_cast<std::size_t>(-1)) home=next_++ % queues_.size();
            queues_.at(home).emplace_back([task]{ (*task)(); });
            ++pending_;
        }
        wake_.notify_one();
        return future;
    }
    std::size_t stolen() {
        std::lock_guard lock(mutex_);
        return stolen_;
    }
    // Called by the owning thread. Already accepted work drains before join.
    void shutdown() {
        {
            std::lock_guard lock(mutex_);
            closed_=true;
        }
        wake_.notify_all();
        for (auto& t:threads_) if (t.joinable()) t.join();
    }
};
}  // namespace pulse
